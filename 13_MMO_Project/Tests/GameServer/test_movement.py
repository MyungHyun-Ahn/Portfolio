"""Exercise move requests: responses, corrections and observer notifications inside one sector."""
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile

from test_dynamic_maps import TOWN_SPAWN, create_fixture
from test_login import ROOT, completion_frame, connect, read_exact, read_login, send_login, wait_player_disconnected, world_move_frame

CHARACTER = 1
SUCCESS = 0
REJECTED = 1
# 시험 데이터의 맵 경계(cm)와 GlobalKey 키 3의 이동 좌표 허용 오차(cm)다.
MAP_MIN = (-5000, -5000)
MAP_MAX = (5000, 5000)
TOLERANCE_CM = 150


def frame(body):
    return struct.pack('<BHBB', 0x77, len(body), 0, 0) + body


def move_start_frame(destination, client):
    return frame(struct.pack('<Hiiii', 9, *destination, *client))


def move_stop_frame(client):
    return frame(struct.pack('<Hii', 12, *client))


def read_packet(peer):
    """Read one packet of any kind and return it in a comparable form."""
    code, size, _, _ = struct.unpack('<BHBB', read_exact(peer, 5))
    assert code == 0x77
    body = read_exact(peer, size)
    opcode = struct.unpack_from('<H', body)[0]
    if opcode == 4:
        return ('world_move', *struct.unpack_from('<BIQ', body, 2))
    if opcode == 6:
        return ('completion', *struct.unpack_from('<BQii', body, 2))
    if opcode == 7:
        object_type, net_entity_id, x_cm, y_cm, is_moving, dest_x_cm, dest_y_cm, code_units = \
            struct.unpack_from('<BQiiBiiI', body, 2)
        assert size == 32 + code_units * 2
        destination = (dest_x_cm, dest_y_cm) if is_moving else None
        return ('spawn', object_type, net_entity_id, x_cm, y_cm, destination, body[32:].decode('utf-16-le'))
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
    raise AssertionError(f'unexpected opcode {opcode}')


def assert_silent(peer, reason):
    peer.settimeout(0.3)
    try:
        data = peer.recv(1)
    except TimeoutError:
        peer.settimeout(5)
        return
    raise AssertionError(f'{reason}: {data!r}')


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
            def load(login_id, instance_id=0):
                """Log in and stop at the loading state of the town channel."""
                peer = connect(port, server)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(1, instance_id))
                kind, result, _, moved_instance_id = read_packet(peer)
                assert (kind, result) == ('world_move', 0) and moved_instance_id > 1
                return peer, player_id, moved_instance_id

            def spawn_of(player_id, net_entity_id, position, destination=None):
                return ('spawn', CHARACTER, net_entity_id, *position, destination, str(player_id))

            first, first_id, channel = load(401)
            second, second_id, _ = load(402, instance_id=channel)
            loading, loading_id, _ = load(403, instance_id=channel)
            with first, second, loading:
                first.sendall(completion_frame())
                _, _, first_entity, *_ = read_packet(first)
                second.sendall(completion_frame())
                assert read_packet(second) == spawn_of(first_id, first_entity, TOWN_SPAWN)
                _, _, second_entity, *_ = read_packet(second)
                assert read_packet(first) == spawn_of(second_id, second_entity, TOWN_SPAWN)

                # 입장 대기 중인 플레이어의 이동 요청은 거절되고 아무에게도 알리지 않는다.
                loading.sendall(move_start_frame((1000, 2000), TOWN_SPAWN) + move_stop_frame(TOWN_SPAWN))
                assert read_packet(loading) == ('res_move_start', REJECTED)
                assert read_packet(loading) == ('res_move_stop', REJECTED)
                assert_silent(first, 'a loading player is not visible')

                # 오차가 허용치와 같으면 보정하지 않는다. 요청자는 응답만, 관찰자는 시작점과 목적지를 받는다.
                spawn_x, spawn_y = TOWN_SPAWN
                first.sendall(move_start_frame((1000, 2000), (spawn_x + TOLERANCE_CM, spawn_y)))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, *TOWN_SPAWN, 1000, 2000)
                assert_silent(first, 'the requester receives neither its own notification nor a correction')

                # 1 cm 넘으면 보정이 응답보다 먼저 온다. 맵 밖 목적지는 경계로 잘려 관찰자에게 간다.
                first.sendall(move_start_frame((9000, -9000), (spawn_x + TOLERANCE_CM + 1, spawn_y)))
                assert read_packet(first) == ('noti_move_sync', first_entity, *TOWN_SPAWN), 'the correction precedes the response'
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, *TOWN_SPAWN, MAP_MAX[0], MAP_MIN[1])

                # 늦게 입장한 플레이어는 이동 중인 대상을 목적지와 함께 받는다.
                loading.sendall(completion_frame())
                listed = sorted((read_packet(loading), read_packet(loading)), key=lambda packet: packet[2])
                assert listed == sorted((spawn_of(first_id, first_entity, TOWN_SPAWN, (MAP_MAX[0], MAP_MIN[1])),
                                         spawn_of(second_id, second_entity, TOWN_SPAWN)), key=lambda packet: packet[2])
                _, result, loading_entity, *_ = read_packet(loading)
                assert result == SUCCESS
                for observer in (first, second):
                    assert read_packet(observer) == spawn_of(loading_id, loading_entity, TOWN_SPAWN)

                # 정지하면 요청자는 응답만, 관찰자 둘은 서버 정지 좌표를 받는다.
                first.sendall(move_stop_frame(TOWN_SPAWN))
                assert read_packet(first) == ('res_move_stop', SUCCESS)
                for observer in (second, loading):
                    assert read_packet(observer) == ('noti_move_stop', first_entity, *TOWN_SPAWN)

                # 멈춰 있을 때의 정지 요청은 응답만 받는다. 오차가 크면 보정이 응답보다 먼저 온다.
                first.sendall(move_stop_frame(TOWN_SPAWN))
                assert read_packet(first) == ('res_move_stop', SUCCESS)
                second.sendall(move_stop_frame((0, 0)))
                assert read_packet(second) == ('noti_move_sync', second_entity, *TOWN_SPAWN)
                assert read_packet(second) == ('res_move_stop', SUCCESS)
                for observer in (first, second, loading):
                    assert_silent(observer, 'stopping while idle notifies nobody')

                # 한 번에 보낸 요청은 받은 순서대로 하나씩 처리된다.
                first.sendall(move_start_frame((300, 400), TOWN_SPAWN) + move_start_frame((-300, -400), TOWN_SPAWN))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(first) == ('res_move_start', SUCCESS)
                for observer in (second, loading):
                    assert read_packet(observer) == ('noti_move_start', first_entity, *TOWN_SPAWN, 300, 400)
                    assert read_packet(observer) == ('noti_move_start', first_entity, *TOWN_SPAWN, -300, -400)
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
          'rejection while loading, tolerance boundary, correction before response, clamped destination, '
          'moving spawn for a late entry, stop notifications, idle stop, ordered requests')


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
