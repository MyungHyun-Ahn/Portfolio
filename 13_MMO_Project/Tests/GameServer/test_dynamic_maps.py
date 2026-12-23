from contextlib import ExitStack
import csv
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from test_login import (GAME_DATA_TABLES, ROOT, add_flat_navmesh, completion_frame, connect, copy_town_csv, read_completion, read_login,
                        read_world_move, send_login, wait_player_disconnected, world_move_frame)

# 원점 고정과 X/Y 뒤바뀜을 구분하도록 맵마다 두 축이 다른 스폰 좌표를 쓴다.
TOWN_SPAWN = (125, -250)
SECOND_SPAWN = (-375, 500)


def create_fixture(workspace):
    source = workspace / 'Csv'
    copy_town_csv(source)
    map_csv = source / 'Map.csv'
    with map_csv.open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    town = next(row for row in rows if row[0] == '' and row[fields.index('MapId')] == '1')
    town[fields.index('MaxUserCount')] = '3'
    town[fields.index('IdleTimeoutSeconds')] = '1'
    second = town.copy()
    second[fields.index('MapId')] = '2'
    for row, (spawn_x_cm, spawn_y_cm) in ((town, TOWN_SPAWN), (second, SECOND_SPAWN)):
        row[fields.index('SpawnXCm')] = str(spawn_x_cm)
        row[fields.index('SpawnYCm')] = str(spawn_y_cm)
    with map_csv.open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows([*rows, second])
    generated = workspace / 'Generated'
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release',
                    '--', '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT)
    return add_flat_navmesh(source, generated / 'Data/Server')


def wait_retired(server, log_path, instance_ids):
    deadline = time.monotonic() + 5
    while server.poll() is None and time.monotonic() < deadline:
        text = log_path.read_text(encoding='utf-8', errors='replace')
        # 해제 요청(GameServer)이 아니라 런타임이 실제로 파괴한 로그를 기다린다.
        retired = list(map(int, re.findall(r'event=contents_unregistered instance_id=(\d+) ', text)))
        if set(instance_ids).issubset(retired):
            assert all(retired.count(instance) == 1 for instance in instance_ids), retired
            return
        time.sleep(0.025)
    raise AssertionError(f'maps were not retired: {instance_ids}')


def run(executable, workspace, worker_count, data):
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in (('PORT', port), ('CONTENTS_WORKER_COUNT', worker_count), ('CONSOLE_LOG_LEVEL', 'Debug')):
        config, count = re.subn(rf'(?m)^(\s*- {key} = )\w+(;)', lambda match: f'{match[1]}{value}{match[2]}', config)
        assert count == 1, key
    (workspace / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            with ExitStack() as clients:
                def login(login_id):
                    peer = clients.enter_context(connect(port, server))
                    send_login(peer, str(login_id))
                    result, player_id, map_id = read_login(peer)
                    assert result == 0 and player_id > 0 and map_id == 1
                    return peer, player_id

                def move(peer, map_id=1, instance_id=0, accepted=True):
                    peer.sendall(world_move_frame(map_id, instance_id))
                    result = read_world_move(peer)
                    if not accepted:
                        assert result == (1, 0, 0), result
                        return None
                    assert result[:2] == (0, map_id) and result[2] > 1, result
                    return result[2]

                first, first_id = login(101)
                second, second_id = login(102)
                third, third_id = login(103)
                # 첫 이동을 묶어서 보내도 동일한 인스턴스의 정원 세 자리를 사용한다.
                for peer in (first, second, third):
                    peer.sendall(world_move_frame(1))
                arrivals = [read_world_move(peer) for peer in (first, second, third)]
                assert arrivals[0][:2] == (0, 1) and arrivals[0][2] > 1 and arrivals == [arrivals[0]] * 3, arrivals
                channel_a = arrivals[0][2]
                fourth, fourth_id = login(104)
                move(fourth, instance_id=channel_a, accepted=False)
                channel_b = move(fourth)
                assert channel_b != channel_a
                third.close()
                wait_player_disconnected(server, log_path, third_id, 1)
                fifth, fifth_id = login(105)
                assert move(fifth) == channel_a, 'pack into the more occupied channel with a free slot'
                sixth, sixth_id = login(106)
                move(sixth, map_id=2, instance_id=channel_b, accepted=False)
                other = move(sixth, map_id=2)
                assert other not in (channel_a, channel_b)

                # 입장 완료는 그 맵의 테이블 스폰 좌표를 회신한다.
                first.sendall(completion_frame())
                result, net_entity_id, spawn_x_cm, spawn_y_cm = read_completion(first)
                assert result == 0 and net_entity_id != 0 and (spawn_x_cm, spawn_y_cm) == TOWN_SPAWN, (
                    'entry must use the spawn of map 1', result, net_entity_id, spawn_x_cm, spawn_y_cm)
                # 입장을 마친 플레이어가 다른 맵으로 옮기면 출발 채널의 자리가 바로 반환된다.
                seventh, seventh_id = login(108)
                move(seventh, instance_id=channel_a, accepted=False)
                assert move(first, map_id=2) == other, 'an entered player moves into the open channel of map 2'
                assert move(seventh, instance_id=channel_a) == channel_a, 'the source channel slot is reusable after the handoff'
                # 옮겨 간 맵에서 같은 객체가 그 맵의 스폰 좌표로 다시 입장한다.
                first.sendall(completion_frame())
                assert read_completion(first) == (0, net_entity_id, *SECOND_SPAWN), 'the same entity enters map 2 at its spawn'
                first.sendall(completion_frame())
                assert read_completion(first) == (1, 0, 0, 0), 'entry is confirmed once per map'

                for peer, player_id in ((first, first_id), (second, second_id), (fourth, fourth_id), (fifth, fifth_id), (sixth, sixth_id),
                                        (seventh, seventh_id)):
                    peer.close()
                    wait_player_disconnected(server, log_path, player_id, 1)
                wait_retired(server, log_path, (channel_a, channel_b, other))
                fresh, _ = login(107)
                move(fresh, instance_id=channel_a, accepted=False)
                assert move(fresh) > max(channel_a, channel_b, other), 'recreated map must have a fresh instance ID'
                server.stdin.write(b'/exit\n')
                server.stdin.flush()
                assert server.wait(timeout=10) == 0
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: shared creation, full/explicit/packed allocation, '
          'table spawn on entry, map-to-map handoff after entry, idle retirement, recreation')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-maps-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
