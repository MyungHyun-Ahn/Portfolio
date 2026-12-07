"""Exercise monster spawners: fill on activation, the list for a late player, and spawning inside a radius."""
import contextlib
import csv
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

from test_login import (GAME_DATA_TABLES, ROOT, completion_frame, connect, read_exact, read_login, send_login, world_move_frame)
from test_movement import move_start_frame

CHARACTER = 1
MONSTER = 2
FIELD_MAP_ID = 2
SPAWN = (0, 0)
VIEW_RADIUS = 1
# 필드는 -5000부터 300 cm 섹터다. x 섹터 16이 -200..100이고, 조회 반경 1이면 섹터 n은 n-1..n+1을 본다.
# - 가까운 스포너: 입장 좌표와 같은 섹터, 반경 0. 입장하면 바로 활성이 된다.
# - 먼 스포너: x 섹터 19(700..1000)의 가운데, 반경 100. 입장 좌표(섹터 16)에서는 보이지 않고 x 섹터 18에 가면 보인다.
# - 걸친 스포너: x 섹터 18(400..700), y 섹터 19(700..1000)의 위쪽 끝, 허용되는 가장 큰 반경 299.
#   y 섹터 18에 선 플레이어는 y 섹터 17..19를 보므로 y 1000 이상에 놓인 몬스터(원의 절반쯤)는 받지 않는다.
NEAR = (200001, 0, 0, 0)
FAR = (200002, 850, 0, 100)
EDGE = (200003, 550, 990, 299)
EDGE_VIEW_MAX_Y = 1000
SECTOR_SIZE_CM = 300
# 그룹 1의 구성: 하이에나(1) 3 + 우두머리(2) 1.
COMPOSITION = [1, 1, 1, 2]


def create_fixture(workspace, spawners):
    """Copy the game data and replace the placements of the field map with the given spawners."""
    source = workspace / 'Csv'
    shutil.copytree(ROOT / 'GameData/Csv', source)
    for name, rows_to_add in (('MapPlacement.csv', [['', placement_id, FIELD_MAP_ID, 'Spawner', x_cm, y_cm]
                                                    for placement_id, x_cm, y_cm, _ in spawners]),
                              ('MapSpawnerPlacement.csv', [['', placement_id, 1, radius_cm]
                                                           for placement_id, _, _, radius_cm in spawners])):
        path = source / name
        with path.open(encoding='utf-8-sig', newline='') as file:
            rows = [row for row in csv.reader(file) if row[0] != '']
        with path.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows([*rows, *rows_to_add])
    generated = workspace / 'Generated'
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release',
                    '--', '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT, stdout=subprocess.DEVNULL)
    return generated / 'Data/Server'


def read_packet(peer):
    """Read one packet and return spawns in a comparable form. Movement packets are returned by opcode only."""
    code, size, _, _ = struct.unpack('<BHBB', read_exact(peer, 5))
    assert code == 0x77
    body = read_exact(peer, size)
    opcode = struct.unpack_from('<H', body)[0]
    if opcode == 4:
        return ('world_move', *struct.unpack_from('<BIQ', body, 2))
    if opcode == 6:
        return ('completion', *struct.unpack_from('<BQii', body, 2))
    if opcode == 7:
        # 객체 종류 -> 공통 필드 -> 종류별 필드(몬스터는 MonsterId, 캐릭터는 닉네임) 순서다.
        object_type, net_entity_id, x_cm, y_cm, is_moving = struct.unpack_from('<BQiiB', body, 2)
        if object_type == MONSTER:
            assert size == 32 and is_moving == 0, 'a monster spawn carries one MonsterId and does not move'
            return ('monster', net_entity_id, x_cm, y_cm, struct.unpack_from('<I', body, 28)[0])
        assert object_type == CHARACTER
        return ('character', net_entity_id, x_cm, y_cm)
    return ('other', opcode)


def spawn_logs(log_path, placement_id):
    """Return (monster_id, net_entity_id, x_cm, y_cm) of every monster the spawner has put into a map so far."""
    text = log_path.read_text(encoding='utf-8', errors='replace')
    return [tuple(map(int, match)) for match in re.findall(
        rf'event=monster_spawned entered=1 instance_id=\d+ placement_id={placement_id} monster_id=(\d+) net_entity_id=(\d+)'
        r' x_cm=(-?\d+) y_cm=(-?\d+) \|', text)]


def wait_spawn_logs(server, log_path, placement_id, count):
    deadline = time.monotonic() + 5
    while server.poll() is None and time.monotonic() < deadline:
        spawned = spawn_logs(log_path, placement_id)
        if len(spawned) >= count:
            return spawned
        time.sleep(0.025)
    raise AssertionError(f'spawner {placement_id} did not spawn {count} monsters: {spawn_logs(log_path, placement_id)}')


def write_config(executable, workspace, port, worker_count):
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in (('PORT', port), ('CONTENTS_WORKER_COUNT', worker_count), ('CONSOLE_LOG_LEVEL', 'Debug'),
                       ('SECTOR_VIEW_RADIUS', VIEW_RADIUS)):
        config, count = re.subn(rf'(?m)^(\s*- {key} = )\w+(;)', lambda match: f'{match[1]}{value}{match[2]}', config)
        assert count == 1, key
    (workspace / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')


def check_start_rejected(executable, workspace, data, expected):
    """The server refuses to start with these placements and reports the expected event."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    result = subprocess.run([str(workspace / executable.name)], cwd=workspace, input=b'/exit\n', capture_output=True, timeout=10)
    assert result.returncode == 1 and expected.encode() in result.stdout, result


def run(executable, workspace, worker_count, data):
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, worker_count)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            def load(login_id, instance_id=0):
                """Log in and stop at the loading state of a field channel."""
                peer = connect(port, server)
                peer.settimeout(5)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(FIELD_MAP_ID, instance_id))
                kind, result, moved_map_id, moved_instance_id = read_packet(peer)
                assert (kind, result, moved_map_id) == ('world_move', 0, FIELD_MAP_ID)
                return peer, moved_instance_id

            first, channel = load(401)
            with first, contextlib.ExitStack() as peers:
                # 맵이 만들어져도 보는 플레이어가 없으면 스폰하지 않는다. 로딩 중인 플레이어는 아직 섹터에 없다.
                time.sleep(0.3)
                assert spawn_logs(log_path, NEAR[0]) == [] and spawn_logs(log_path, FAR[0]) == []

                # 입장하면 그 틱에 가까운 스포너가 구성 전체를 중심점에 낸다. 입장할 때는 비어 있었으므로 완료 응답 뒤에 받는다.
                first.sendall(completion_frame())
                kind, result, first_entity, *first_spawn = read_packet(first)
                assert (kind, result, *first_spawn) == ('completion', 0, *SPAWN)
                near_packets = [read_packet(first) for _ in COMPOSITION]
                assert all(packet[0] == 'monster' and packet[2:4] == NEAR[1:3] for packet in near_packets), near_packets
                assert sorted(packet[4] for packet in near_packets) == COMPOSITION
                near_entities = {packet[1] for packet in near_packets}
                assert len(near_entities) == len(COMPOSITION) and first_entity not in near_entities
                near_logged = wait_spawn_logs(server, log_path, NEAR[0], len(COMPOSITION))
                assert sorted((entity, x_cm, y_cm, monster) for monster, entity, x_cm, y_cm in near_logged) == \
                    sorted(packet[1:] for packet in near_packets), 'the log and the notifications describe the same monsters'

                # 먼 스포너는 시야 밖이라 그대로 멈춰 있다. 가까운 스포너도 다시 내지 않는다.
                time.sleep(0.3)
                assert spawn_logs(log_path, FAR[0]) == [] and len(spawn_logs(log_path, NEAR[0])) == len(COMPOSITION)

                # 늦게 들어온 플레이어는 이미 있는 몬스터와 플레이어를 완료 응답보다 앞서 목록으로 받는다. 새로 스폰되지는 않는다.
                second, _ = load(402, channel)
                peers.enter_context(second)
                second.sendall(completion_frame())
                listed = [read_packet(second) for _ in range(len(COMPOSITION) + 1)]
                assert sorted(packet for packet in listed if packet[0] == 'monster') == sorted(near_packets), listed
                assert [packet for packet in listed if packet[0] == 'character'] == [('character', first_entity, *SPAWN)]
                kind, result, _, *second_spawn = read_packet(second)
                assert (kind, result, *second_spawn) == ('completion', 0, *SPAWN)
                assert len(spawn_logs(log_path, NEAR[0])) == len(COMPOSITION)

                # 먼 스포너의 중심 섹터가 보이는 곳으로 걸어가면 그때 구성 전체가 반경 안에 나온다.
                first.sendall(move_start_frame((550, 0), SPAWN))
                far_logged = wait_spawn_logs(server, log_path, FAR[0], len(COMPOSITION))
                assert sorted(monster for monster, *_ in far_logged) == COMPOSITION
                for _, _, x_cm, y_cm in far_logged:
                    assert (x_cm - FAR[1]) ** 2 + (y_cm - FAR[2]) ** 2 <= FAR[3] ** 2, far_logged
                assert len({(x_cm, y_cm) for _, _, x_cm, y_cm in far_logged}) > 1, 'positions are drawn inside the radius'
                # 반경이 중심 섹터 안에 들어가게 잡았으므로 걸어간 플레이어는 넷을 모두 받는다. 그 사이의 이동·퇴장 통지는 건너뛴다.
                far_packets = []
                while len(far_packets) < len(COMPOSITION):
                    packet = read_packet(first)
                    if packet[0] == 'monster':
                        far_packets.append(packet)
                assert sorted((entity, x_cm, y_cm, monster) for monster, entity, x_cm, y_cm in far_logged) == \
                    sorted(packet[1:] for packet in far_packets)
                time.sleep(0.3)
                assert len(spawn_logs(log_path, FAR[0])) == len(COMPOSITION) and len(spawn_logs(log_path, NEAR[0])) == len(COMPOSITION)
                # 입장 좌표에 남은 플레이어는 먼 스포너의 섹터를 보지 않으므로 그 몬스터를 하나도 받지 않는다.
                # 난수와 무관하게 매 회차 시야 밖 제외를 확인한다. 걸어간 플레이어의 이동·퇴장 통지는 건너뛴다.
                second.settimeout(0.5)
                with contextlib.suppress(TimeoutError):
                    while True:
                        assert read_packet(second)[0] != 'monster', 'a player outside the view receives no monster spawn'
                assert spawn_logs(log_path, EDGE[0]) == [], 'the straddling spawner is still out of view'

                # 걸친 스포너의 중심 섹터가 시야 끝에 오는 곳으로 가면 구성 전체가 생성되지만, 시야 밖 섹터에 놓인 몬스터는 받지 않는다.
                # 무엇이 시야 밖에 놓였는지는 서버 로그의 생성 좌표로 정한다. 받은 수를 구성 수와 비교하지 않는다.
                first.sendall(move_start_frame((550, 500), (550, 0)))
                edge_logged = wait_spawn_logs(server, log_path, EDGE[0], len(COMPOSITION))
                assert sorted(monster for monster, *_ in edge_logged) == COMPOSITION
                for _, _, x_cm, y_cm in edge_logged:
                    assert (x_cm - EDGE[1]) ** 2 + (y_cm - EDGE[2]) ** 2 <= EDGE[3] ** 2, edge_logged
                # 스폰 좌표는 정수 cm라 로그 좌표로 섹터가 정확히 정해진다.
                must_receive = {entity for _, entity, _, y_cm in edge_logged if y_cm < EDGE_VIEW_MAX_Y}
                must_not_receive = {entity for _, entity, _, y_cm in edge_logged if y_cm >= EDGE_VIEW_MAX_Y}
                received = set()
                first.settimeout(1)
                try:
                    while True:
                        packet = read_packet(first)
                        if packet[0] == 'monster':
                            assert packet[1:] in {(entity, x_cm, y_cm, monster) for monster, entity, x_cm, y_cm in edge_logged}, packet
                            assert packet[1] not in received, 'a monster is announced once'
                            received.add(packet[1])
                except TimeoutError:
                    pass
                assert received == must_receive, (edge_logged, received)
                hidden = len(must_not_receive)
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
          'no spawn without a viewer, fill on activation at the centre, list for a late player, spawn inside a radius on approach, '
          f'no notification for monsters outside the view ({hidden} of {len(COMPOSITION)} hidden this run)')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-monster-spawner-') as temp:
        workspace = Path(temp)
        # 반경 0과 허용되는 가장 큰 반경 299는 서버가 시작한다. 한계와 같은 300은 시작을 거절한다.
        assert EDGE[3] == VIEW_RADIUS * SECTOR_SIZE_CM - 1
        data = create_fixture(workspace / 'accepted', (NEAR, FAR, EDGE))
        rejected = create_fixture(workspace / 'rejected', ((*NEAR[:3], VIEW_RADIUS * SECTOR_SIZE_CM),))
        # 스폰 범위가 맵 경계(±5000)를 1 cm라도 넘으면 게임 데이터 검증이 거절한다. 경계에 딱 맞는 범위는 EDGE와 같은 검사를 지난다.
        outside = create_fixture(workspace / 'outside', ((NEAR[0], 4801, 0, 200),))
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            check_start_rejected(executable, workspace / f'{configuration}-rejected', rejected,
                                 f'event=spawn_radius_rejected placement_id={NEAR[0]} sector_view_radius={VIEW_RADIUS} |')
            check_start_rejected(executable, workspace / f'{configuration}-outside', outside, 'event=game_data_start_failed |')
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
