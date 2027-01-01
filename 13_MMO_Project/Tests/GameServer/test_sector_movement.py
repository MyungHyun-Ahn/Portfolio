"""Exercise sector moves: spawn and despawn by view difference, and no notifications outside the view."""
import csv
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile

from test_login import (GAME_DATA_TABLES, ROOT, add_flat_navmesh, completion_frame, connect, copy_town_csv, read_login, send_login,
                        wait_player_disconnected, world_move_frame)
from test_movement import CHARACTER, SUCCESS, assert_silent, move_start_frame, move_stop_frame, read_packet, wait_arrival

# 이 시험 전용 맵 4는 섹터 500 cm로 6칸 × 1행이다. 조회 반경 1이면 칸 n은 n-1..n+1을 본다.
SECTOR_MAP_ID = 4
SECTOR_SIZE_CM = 500
MAP_MIN = (0, 0)
MAP_MAX = (3000, 500)
SPAWN = (250, 250)
VIEW_RADIUS = 1
# 450 cm/s, 20 Hz의 한 틱 이동 거리다. 섹터 경계를 넘는 틱의 좌표 범위를 정할 때 쓴다.
STEP_CM = 22.5


def create_fixture(workspace):
    """Copy the game data and add the six-sector map 4."""
    source = workspace / 'Csv'
    copy_town_csv(source)
    map_csv = source / 'Map.csv'
    with map_csv.open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    row = next(row for row in rows if row[0] == '' and row[fields.index('MapId')] == '1').copy()
    for field, value in (('MapId', SECTOR_MAP_ID), ('MinXCm', MAP_MIN[0]), ('MinYCm', MAP_MIN[1]), ('MaxXCm', MAP_MAX[0]),
                         ('MaxYCm', MAP_MAX[1]), ('SpawnXCm', SPAWN[0]), ('SpawnYCm', SPAWN[1]), ('SectorSizeCm', SECTOR_SIZE_CM)):
        row[fields.index(field)] = str(value)
    with map_csv.open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows([*rows, row])
    generated = workspace / 'Generated'
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release',
                    '--', '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT, stdout=subprocess.DEVNULL)
    return add_flat_navmesh(source, generated / 'Data/Server')


def assert_crossing(packet, net_entity_id, boundary_x, destination, name):
    """A mover is spawned on the tick it crosses into view, so its x is just past the sector boundary."""
    kind, object_type, spawned_id, x_cm, y_cm, spawned_destination, spawned_name = packet
    assert (kind, object_type, spawned_id, spawned_destination, spawned_name) == \
        ('spawn', CHARACTER, net_entity_id, destination, name), packet
    assert boundary_x <= x_cm <= boundary_x + STEP_CM + 1 and y_cm == SPAWN[1], packet


def run(executable, workspace, worker_count, data):
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in (('PORT', port), ('CONTENTS_WORKER_COUNT', worker_count), ('CONSOLE_LOG_LEVEL', 'Debug'),
                       ('SECTOR_VIEW_RADIUS', VIEW_RADIUS)):
        config, count = re.subn(rf'(?m)^(\s*- {key} = )\w+(;)', lambda match: f'{match[1]}{value}{match[2]}', config)
        assert count == 1, key
    (workspace / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            # 루프백 로그인은 로그인 ID를 닉네임으로 쓴다. 스폰 통지를 비교할 때 PlayerId로 찾는다.
            nicknames = {}

            def enter(login_id, instance_id=0):
                """Log in and enter the sector map. Return the socket, player ID, entity ID and instance ID."""
                peer = connect(port, server)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(SECTOR_MAP_ID, instance_id))
                kind, result, _, moved_instance_id = read_packet(peer)
                assert (kind, result) == ('world_move', SUCCESS) and moved_instance_id > 1
                nicknames[player_id] = str(login_id)
                return peer, player_id, moved_instance_id

            def spawn_of(player_id, net_entity_id, position, destination=None):
                return ('spawn', CHARACTER, net_entity_id, *position, destination, nicknames[player_id])

            first, first_id, channel = enter(501)
            second, second_id, _ = enter(502, instance_id=channel)
            with first, second:
                first.sendall(completion_frame())
                _, _, first_entity, *_ = read_packet(first)
                second.sendall(completion_frame())
                assert read_packet(second) == spawn_of(first_id, first_entity, SPAWN)
                _, _, second_entity, *_ = read_packet(second)
                assert read_packet(first) == spawn_of(second_id, second_entity, SPAWN)

                # 1. 둘째가 칸 3으로 간다. 칸 2에 들어서는 틱에 칸 0이 범위에서 빠져 서로 사라진다.
                #    칸 1은 아직 범위 안이라 그 경계에서는 아무것도 오지 않는다.
                second_home = (1750, 250)
                second.sendall(move_start_frame(second_home, SPAWN))
                assert read_packet(second) == ('res_move_start', SUCCESS)
                assert read_packet(first) == ('noti_move_start', second_entity, *SPAWN, *second_home)
                wait_arrival(server, log_path, second_entity, second_home)
                assert read_packet(first) == ('despawn', second_entity)
                assert read_packet(second) == ('despawn', first_entity)
                for peer in (first, second):
                    assert_silent(peer, 'later sector crossings meet nobody')

                # 2. 범위 밖 플레이어의 이동과 정지는 받지 않는다.
                second.sendall(move_start_frame((1700, 250), second_home))
                assert read_packet(second) == ('res_move_start', SUCCESS)
                wait_arrival(server, log_path, second_entity, (1700, 250))
                second.sendall(move_stop_frame((1700, 250)))
                assert read_packet(second) == ('res_move_stop', SUCCESS)
                second_home = (1700, 250)
                first.sendall(move_start_frame((400, 250), SPAWN))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                wait_arrival(server, log_path, first_entity, (400, 250))
                for peer in (first, second):
                    assert_silent(peer, 'players outside the view are not notified')

                # 3. 첫째가 칸 2로 간다. 칸 2에 들어서는 틱에 칸 3이 범위에 들어와 서로 나타난다.
                #    첫째는 멈춘 둘째를, 둘째는 이동 중인 첫째를 목적지와 함께 받는다.
                first_target = (1250, 250)
                first.sendall(move_start_frame(first_target, (400, 250)))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert_crossing(read_packet(second), first_entity, 2 * SECTOR_SIZE_CM, first_target, nicknames[first_id])
                assert read_packet(first) == spawn_of(second_id, second_entity, second_home)
                wait_arrival(server, log_path, first_entity, first_target)

                # 4. 이제 서로의 범위 안이라 이동 통지가 간다.
                #    첫째가 칸 5로 가면 칸 5에 들어서는 틱에 칸 3이 범위에서 빠져 다시 서로 사라진다.
                first_far = (2750, 250)
                first.sendall(move_start_frame(first_far, first_target))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, *first_target, *first_far)
                wait_arrival(server, log_path, first_entity, first_far)
                assert read_packet(first) == ('despawn', second_entity)
                assert read_packet(second) == ('despawn', first_entity)
                for peer in (first, second):
                    assert_silent(peer, 'each crossing produces exactly its own packets')

                # 5. 범위 밖에서 연결이 끊겨도 퇴장을 받지 않는다.
                first.close()
                wait_player_disconnected(server, log_path, first_id, 1)
                assert_silent(second, 'a departure outside the view is not notified')
            wait_player_disconnected(server, log_path, second_id, 1)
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
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: '
          'despawn when leaving the view, no notifications outside the view, spawn with move state when entering the view, '
          'move notifications inside the view, no departure outside the view')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-sector-movement-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            # 워커 수가 바꾸는 것은 맵 사이의 인계다. 1개와 2개는 test_dynamic_maps, test_spawn_notifications,
            # test_world_entry_timeout이 나눠 보므로 여기서는 2개로만 돈다.
            run(executable, workspace / configuration, 2, data)
