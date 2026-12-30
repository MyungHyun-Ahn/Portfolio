"""Exercise move requests and server-side movement inside a single-sector map."""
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

from net_frame import encode_frame, read_frame
from test_dynamic_maps import SECOND_SPAWN, TOWN_SPAWN
from test_login import (GAME_DATA_TABLES, ROOT, add_flat_navmesh, completion_frame, connect, copy_town_csv, read_login,
                        send_login, wait_player_disconnected, world_move_frame)

CHARACTER = 1
SUCCESS = 0
REJECTED = 1
# 이 시험 전용 맵 3은 섹터 하나짜리다. 섹터 간 이동(016 4단계) 없이 모든 이동이 한 섹터 안에서 끝난다.
MOVE_MAP_ID = 3
MAP_MIN = (0, -600)
MAP_MAX = (600, 0)
MOVE_SPAWN = TOWN_SPAWN
# GameCheckKey 키 1의 이동 좌표 허용 오차(cm)다.
TOLERANCE_CM = 150


def create_fixture(workspace):
    """Copy the game data and add map 2 for the handoff and the single-sector map 3."""
    source = workspace / 'Csv'
    copy_town_csv(source)
    map_csv = source / 'Map.csv'
    with map_csv.open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    town = next(row for row in rows if row[0] == '' and row[fields.index('MapId')] == '1')

    def derive(map_id, values):
        row = town.copy()
        row[fields.index('MapId')] = str(map_id)
        for field, value in values.items():
            row[fields.index(field)] = str(value)
        return row

    second = derive(2, {'SpawnXCm': SECOND_SPAWN[0], 'SpawnYCm': SECOND_SPAWN[1]})
    single_sector = derive(MOVE_MAP_ID, {'MinXCm': MAP_MIN[0], 'MinYCm': MAP_MIN[1], 'MaxXCm': MAP_MAX[0], 'MaxYCm': MAP_MAX[1],
                                         'SpawnXCm': MOVE_SPAWN[0], 'SpawnYCm': MOVE_SPAWN[1], 'SectorSizeCm': 1000})
    with map_csv.open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows([*rows, second, single_sector])
    generated = workspace / 'Generated'
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release',
                    '--', '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT, stdout=subprocess.DEVNULL)
    return add_flat_navmesh(source, generated / 'Data/Server')


def frame(body):
    return encode_frame(body)


def move_start_frame(destination, client):
    return frame(struct.pack('<Hiiii', 9, *destination, *client))


def move_stop_frame(client):
    return frame(struct.pack('<Hii', 12, *client))


def skill_frame(request_id, skill_id, target_id, aim, target_ids):
    return frame(struct.pack(f'<HIIQiiH{len(target_ids)}Q', 16, request_id, skill_id, target_id, *aim,
                             len(target_ids), *target_ids))


def read_packet(peer):
    """Read one packet of any kind and return it in a comparable form."""
    body = read_frame(peer)
    size = len(body)
    opcode = struct.unpack_from('<H', body)[0]
    if opcode == 4:
        return ('world_move', *struct.unpack_from('<BIQ', body, 2))
    if opcode == 6:
        return ('completion', *struct.unpack_from('<BQii', body, 2))
    if opcode == 7:
        object_type, net_entity_id, x_cm, y_cm, is_moving, dest_x_cm, dest_y_cm, code_units = \
            struct.unpack_from('<BQiiBiiI', body, 2)
        hp_offset = 32 + code_units * 2
        assert size == hp_offset + 8
        hp, max_hp = struct.unpack_from('<II', body, hp_offset)
        assert hp == max_hp > 0, 'nobody is hurt in these tests'
        destination = (dest_x_cm, dest_y_cm) if is_moving else None
        return ('spawn', object_type, net_entity_id, x_cm, y_cm, destination, body[32:hp_offset].decode('utf-16-le'))
    if opcode == 8:
        return ('despawn', struct.unpack_from('<Q', body, 2)[0])
    if opcode == 10:
        assert size == 3
        return ('res_move_start', body[2])
    if opcode == 11:
        assert size == 26
        return ('noti_move_start', *struct.unpack_from('<Qiiii', body, 2))
    if opcode == 13:
        assert size == 3
        return ('res_move_stop', body[2])
    if opcode == 14:
        assert size == 18
        return ('noti_move_stop', *struct.unpack_from('<Qii', body, 2))
    if opcode == 15:
        assert size == 18
        return ('noti_move_sync', *struct.unpack_from('<Qii', body, 2))
    if opcode == 17:
        assert size == 19
        return ('res_skill', *struct.unpack_from('<BIIii', body, 2))
    raise AssertionError(f'unexpected opcode {opcode}')


def assert_silent(peer, reason):
    peer.settimeout(0.3)
    try:
        data = read_frame(peer)
    except TimeoutError:
        peer.settimeout(5)
        return
    raise AssertionError(f'{reason}: {data!r}')


def assert_closed(peer, reason):
    """The server closes the connection without sending anything."""
    peer.settimeout(5)
    try:
        data = peer.recv(1)
    except (ConnectionResetError, ConnectionAbortedError):
        return
    assert data == b'', f'{reason}: {data!r}'


def arrivals(log_path, net_entity_id, position):
    text = log_path.read_text(encoding='utf-8', errors='replace')
    return len(re.findall(rf'event=move_arrived player_id=\d+ net_entity_id={net_entity_id} '
                          rf'x_cm={position[0]} y_cm={position[1]} \|', text))


def wait_arrival(server, log_path, net_entity_id, position, count=1):
    """Arrival sends no packet, so the server log is the only place to see the arrival coordinate."""
    # 맵 한쪽 끝에서 반대쪽까지 걷는 시험도 있어 450 cm/s로 4,500 cm까지 기다린다.
    deadline = time.monotonic() + 10
    while server.poll() is None and time.monotonic() < deadline:
        if arrivals(log_path, net_entity_id, position) >= count:
            return
        time.sleep(0.05)
    raise AssertionError(f'no arrival of {net_entity_id} at {position}')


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
            # 루프백 로그인은 로그인 ID를 닉네임으로 쓴다. 스폰 통지를 비교할 때 PlayerId로 찾는다.
            nicknames = {}

            def load(login_id, instance_id=0):
                """Log in and stop at the loading state of the single-sector map."""
                peer = connect(port, server)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(MOVE_MAP_ID, instance_id))
                kind, result, _, moved_instance_id = read_packet(peer)
                assert (kind, result) == ('world_move', 0) and moved_instance_id > 1
                nicknames[player_id] = str(login_id)
                return peer, player_id, moved_instance_id

            def spawn_of(player_id, net_entity_id, position, destination=None):
                return ('spawn', CHARACTER, net_entity_id, *position, destination, nicknames[player_id])

            first, first_id, channel = load(401)
            second, second_id, _ = load(402, instance_id=channel)
            loading, loading_id, _ = load(403, instance_id=channel)
            with first, second, loading:
                first.sendall(completion_frame())
                _, _, first_entity, *_ = read_packet(first)
                second.sendall(completion_frame())
                assert read_packet(second) == spawn_of(first_id, first_entity, MOVE_SPAWN)
                _, _, second_entity, *_ = read_packet(second)
                assert read_packet(first) == spawn_of(second_id, second_entity, MOVE_SPAWN)

                # 입장 대기 중에 온 이동 요청은 잘못된 요청이다. 응답 없이 연결을 끊고 아무에게도 알리지 않는다.
                for login_id, early_request in ((404, move_start_frame((400, -250), MOVE_SPAWN)), (405, move_stop_frame(MOVE_SPAWN))):
                    early, _, _ = load(login_id, instance_id=channel)
                    with early:
                        early.sendall(early_request)
                        assert_closed(early, 'a move request while loading closes the connection')
                assert_silent(first, 'a loading player is not visible')

                # 멈춘 상태에서 오차가 허용치와 같으면 보정하지 않는다. 서버는 목적지에 도착하고 도착은 통지하지 않는다.
                spawn_x, spawn_y = MOVE_SPAWN
                # 통지의 시작 좌표는 클라이언트가 보고한 자리다. 서버 캐릭터도 그 자리를 거쳐 간다.
                reported = (spawn_x + TOLERANCE_CM, spawn_y)
                first.sendall(move_start_frame((400, -250), reported))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, *reported, 400, -250)
                wait_arrival(server, log_path, first_entity, (400, -250))
                for peer in (first, second):
                    assert_silent(peer, 'arrival sends nothing and the requester gets no correction')

                # 조준점이 시전자 자리라 방향이 없는 투사체(화염구) 요청은 거절한다. 요청은 거절 응답만 받고 연결은 유지되며
                # 다른 플레이어에게는 아무것도 가지 않는다. 처리하는 스킬은 test_skill.py가 본다.
                first.sendall(skill_frame(41, 6, 0, (400, -250), []))
                # 응답은 요청의 번호를 그대로 돌려준다. 거절이라 기준점은 0이다.
                assert read_packet(first) == ('res_skill', REJECTED, 41, 6, 0, 0)
                assert_silent(second, 'a rejected skill notifies nobody')

                # 맵 밖 목적지는 거절한다. 서 있던 자리이므로 아무에게도 알리지 않는다.
                first.sendall(move_start_frame((9000, -9000), (400, -250)))
                assert read_packet(first) == ('noti_move_sync', first_entity, 400, -250), 'the correction precedes the response'
                assert read_packet(first) == ('res_move_start', REJECTED)
                assert_silent(second, 'a rejected move notifies nobody')

                # 1 cm 넘으면 보정이 응답보다 먼저 오고, 서버 좌표에서 출발한다.
                corner = (MAP_MAX[0], MAP_MIN[1])
                first.sendall(move_start_frame(corner, (400 + TOLERANCE_CM + 1, -250)))
                assert read_packet(first) == ('noti_move_sync', first_entity, 400, -250), 'the correction precedes the response'
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, 400, -250, *corner)
                wait_arrival(server, log_path, first_entity, corner)

                # 늦게 입장한 플레이어는 이동 중인 대상을 목적지와 함께, 지나는 길 위의 좌표로 받는다.
                first.sendall(move_start_frame((0, 0), corner))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, *corner, 0, 0)
                loading.sendall(completion_frame())
                listed = {packet[2]: packet for packet in (read_packet(loading), read_packet(loading))}
                moving = listed[first_entity]
                assert moving[5] == (0, 0), 'a moving player spawns with its destination'
                x_cm, y_cm = moving[3:5]
                assert 0 <= x_cm <= corner[0] and abs(x_cm + y_cm) <= 1, f'{(x_cm, y_cm)} is not on the path'
                assert listed[second_entity] == spawn_of(second_id, second_entity, MOVE_SPAWN)
                _, result, loading_entity, *_ = read_packet(loading)
                assert result == SUCCESS
                for observer in (first, second):
                    assert read_packet(observer) == spawn_of(loading_id, loading_entity, MOVE_SPAWN)
                wait_arrival(server, log_path, first_entity, (0, 0))

                # 이동 중에 멈추면 목적지만 클라이언트가 선 자리로 바뀐다. 서버는 거기까지 걸어가서 서고 관찰자 둘도 같은 자리를 받는다.
                first.sendall(move_start_frame((600, 0), (0, 0)))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                for observer in (second, loading):
                    assert read_packet(observer) == ('noti_move_start', first_entity, 0, 0, 600, 0)
                time.sleep(0.2)
                stopped = (180, 0)
                first.sendall(move_stop_frame(stopped))
                assert read_packet(first) == ('res_move_stop', SUCCESS)
                for observer in (second, loading):
                    assert read_packet(observer) == ('noti_move_start', first_entity, *stopped, *stopped)
                wait_arrival(server, log_path, first_entity, stopped)
                time.sleep(1.5)
                assert arrivals(log_path, first_entity, (600, 0)) == 0, 'a stopped player must not keep walking'
                first.sendall(move_stop_frame(stopped))
                assert read_packet(first) == ('res_move_stop', SUCCESS), 'the server is still at the stop coordinate'
                for peer in (first, second, loading):
                    assert_silent(peer, 'stopping while idle notifies nobody')

                # 응답 전에 보낸 두 요청은 순서대로 처리된다. 앞 요청만 보정되고 서버는 뒤 요청의 목적지에 도착한다.
                first.sendall(move_start_frame((300, -300), (stopped[0], stopped[1] + TOLERANCE_CM + 1)) +
                              move_start_frame((100, -500), stopped))
                assert read_packet(first) == ('noti_move_sync', first_entity, *stopped)
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(first) == ('res_move_start', SUCCESS)
                for observer in (second, loading):
                    assert read_packet(observer) == ('noti_move_start', first_entity, *stopped, 300, -300)
                    following = read_packet(observer)
                    assert following[:2] == ('noti_move_start', first_entity) and following[4:] == (100, -500)
                wait_arrival(server, log_path, first_entity, (100, -500))
                assert arrivals(log_path, first_entity, (300, -300)) == 0, 'the later request replaces the earlier destination'

                # 이동 중에 다른 맵으로 옮기면 새 맵의 스폰 좌표에 머문다. 이전 목적지로 걷지 않는다.
                first.sendall(move_start_frame(corner, (100, -500)))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                for observer in (second, loading):
                    assert read_packet(observer)[:2] == ('noti_move_start', first_entity)
                first.sendall(world_move_frame(2))
                kind, result, moved_map_id, _ = read_packet(first)
                assert (kind, result, moved_map_id) == ('world_move', SUCCESS, 2)
                for observer in (second, loading):
                    assert read_packet(observer) == ('despawn', first_entity)
                first.sendall(completion_frame())
                assert read_packet(first) == ('completion', SUCCESS, first_entity, *SECOND_SPAWN)
                time.sleep(0.5)
                first.sendall(move_stop_frame(SECOND_SPAWN))
                assert read_packet(first) == ('res_move_stop', SUCCESS), 'the player did not move after the handoff'
                assert arrivals(log_path, first_entity, corner) == 1
                for peer in (first, second, loading):
                    assert_silent(peer, 'each request produces exactly its own packets')
            for player_id in (first_id, second_id, loading_id):
                wait_player_disconnected(server, log_path, player_id, 1)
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
          'disconnect while loading, tolerance boundary, correction before response, arrival without packets, '
          'destination outside the map rejected, moving spawn for a late entry, stop walks to the reported position, ordered requests, '
          'move state cleared by a map handoff')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-movement-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
