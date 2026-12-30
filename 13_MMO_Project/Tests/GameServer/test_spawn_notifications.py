"""Exercise NotiSpawn and NotiDespawn between players that share a map."""
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile

from net_frame import get_my_status, has_pending, read_frame
from test_dynamic_maps import SECOND_SPAWN, TOWN_SPAWN, create_fixture
from test_login import (ROOT, completion_frame, connect, read_login, send_login, wait_player_disconnected,
                        world_move_frame)

CHARACTER = 1
# CharacterBaseStats 표의 최대 체력이다. 아무도 맞지 않으므로 체력도 같다.
FULL_HP = (100, 100)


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
        # 객체 종류 -> 공통 필드(이동 상태 포함) -> 종류별 필드(캐릭터는 닉네임, 체력, 최대 체력) 순서다.
        object_type, net_entity_id, x_cm, y_cm, is_moving, _, _, code_units = struct.unpack_from('<BQiiBiiI', body, 2)
        hp_offset = 32 + code_units * 2
        assert size == hp_offset + 8, 'a character spawn carries a nickname, hp and max hp after the common fields'
        assert is_moving == 0, 'players do not move before movement sync is implemented'
        return ('spawn', object_type, net_entity_id, x_cm, y_cm, body[32:hp_offset].decode('utf-16-le'),
                *struct.unpack_from('<II', body, hp_offset))
    if opcode == 8:
        assert size == 10
        return ('despawn', struct.unpack_from('<Q', body, 2)[0])
    raise AssertionError(f'unexpected opcode {opcode}')


def assert_silent(peer, reason):
    assert not has_pending(peer), reason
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
            # 루프백 로그인은 로그인 ID를 닉네임으로 쓴다. 스폰 통지를 비교할 때 PlayerId로 찾는다.
            nicknames = {}

            def load(login_id, map_id=1, instance_id=0):
                """Log in and stop at the loading state of the requested channel."""
                peer = connect(port, server)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(map_id, instance_id))
                kind, result, moved_map_id, moved_instance_id = read_packet(peer)
                assert (kind, result, moved_map_id) == ('world_move', 0, map_id) and moved_instance_id > 1
                nicknames[player_id] = str(login_id)
                return peer, player_id, moved_instance_id

            def spawn_of(player_id, net_entity_id, position):
                return ('spawn', CHARACTER, net_entity_id, *position, nicknames[player_id], *FULL_HP)

            first, first_id, channel = load(301)
            second, second_id, _ = load(302, instance_id=channel)
            loading, loading_id, _ = load(303, instance_id=channel)
            with first, second, loading:
                # 혼자 입장하면 주변 목록 없이 내 상태와 완료 응답만 받는다. 상태의 순서와 횟수는 read_frame이 모든 입장에서 확인한다.
                first.sendall(completion_frame())
                kind, result, first_entity, *first_spawn = read_packet(first)
                assert (kind, result, tuple(first_spawn)) == ('completion', 0, TOWN_SPAWN) and first_entity != 0
                assert get_my_status(first) == FULL_HP

                # 둘째가 입장하면 먼저 있던 플레이어를 완료 응답보다 앞서 받고, 먼저 있던 플레이어는 둘째의 입장을 받는다.
                # 로딩 중인 셋째는 아직 공개되지 않아 어느 쪽 목록에도 없다.
                second.sendall(completion_frame())
                assert read_packet(second) == spawn_of(first_id, first_entity, TOWN_SPAWN), 'the list precedes the completion response'
                kind, result, second_entity, *second_spawn = read_packet(second)
                assert (kind, result, tuple(second_spawn)) == ('completion', 0, TOWN_SPAWN)
                assert second_entity not in (0, first_entity) and get_my_status(second) == FULL_HP
                assert read_packet(first) == spawn_of(second_id, second_entity, TOWN_SPAWN)

                # 완료 요청을 다시 보내도 거절될 뿐 입장 통지는 다시 나가지 않는다.
                second.sendall(completion_frame())
                assert read_packet(second) == ('completion', 1, 0, 0, 0)
                assert_silent(first, 'a repeated completion must not notify again')
                assert_silent(second, 'a player never receives its own spawn')
                assert_silent(loading, 'a loading player receives no notification')

                # 다른 맵으로 옮기면 출발 맵의 주변 플레이어가 퇴장을 받는다. 옮겨 간 맵에는 아무도 없다.
                second.sendall(world_move_frame(2))
                kind, result, moved_map_id, second_channel = read_packet(second)
                assert (kind, result, moved_map_id) == ('world_move', 0, 2)
                assert read_packet(first) == ('despawn', second_entity)
                second.sendall(completion_frame())
                assert read_packet(second) == ('completion', 0, second_entity, *SECOND_SPAWN), 'an empty map sends no list'
                assert get_my_status(second) == FULL_HP
                assert_silent(first, 'entry into another map is not visible here')

                # 빈 자리로 들어온 넷째는 입장한 플레이어만 받는다. 로딩 중인 셋째와 떠난 둘째는 받지 않는다.
                fourth, fourth_id, _ = load(304, instance_id=channel)
                with fourth:
                    fourth.sendall(completion_frame())
                    assert read_packet(fourth) == spawn_of(first_id, first_entity, TOWN_SPAWN)
                    kind, result, fourth_entity, *fourth_spawn = read_packet(fourth)
                    assert (kind, result, tuple(fourth_spawn)) == ('completion', 0, TOWN_SPAWN)
                    assert read_packet(first) == spawn_of(fourth_id, fourth_entity, TOWN_SPAWN)

                    # 로딩 중에 끊긴 플레이어는 공개된 적이 없으므로 퇴장도 알리지 않는다.
                    loading.close()
                    wait_player_disconnected(server, log_path, loading_id, 1)
                    assert_silent(first, 'a player that never entered must not despawn')
                    assert_silent(fourth, 'a player that never entered must not despawn')

                    # 관찰자가 둘이면 입장자는 둘을 순서와 무관하게 한 번씩 받고, 두 관찰자는 각각 입장과 퇴장을 한 번씩 받는다.
                    fifth, fifth_id, _ = load(305, instance_id=channel)
                    with fifth:
                        fifth.sendall(completion_frame())
                        listed = sorted((read_packet(fifth), read_packet(fifth)), key=lambda packet: packet[2])
                        assert listed == sorted((spawn_of(first_id, first_entity, TOWN_SPAWN),
                                                 spawn_of(fourth_id, fourth_entity, TOWN_SPAWN)), key=lambda packet: packet[2])
                        kind, result, fifth_entity, *fifth_spawn = read_packet(fifth)
                        assert (kind, result, tuple(fifth_spawn)) == ('completion', 0, TOWN_SPAWN), 'the list ends before the response'
                        for observer in (first, fourth):
                            assert read_packet(observer) == spawn_of(fifth_id, fifth_entity, TOWN_SPAWN)
                    wait_player_disconnected(server, log_path, fifth_id, 1)
                    for observer in (first, fourth):
                        assert read_packet(observer) == ('despawn', fifth_entity)
                        assert_silent(observer, 'every observer receives one entry and one departure exactly once')
                # 입장한 플레이어가 끊기면 남은 주변 플레이어가 퇴장을 한 번 받는다.
                wait_player_disconnected(server, log_path, fourth_id, 1)
                assert read_packet(first) == ('despawn', fourth_entity)
                assert_silent(first, 'one departure produces one notification')
                assert_silent(second, 'a departure in another map is not visible here')
            for player_id in (first_id, second_id):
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
          'spawn list, my status and completion in order, entry and departure notifications to one and two observers, '
          'hidden loading players, map-to-map departure')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-spawn-notifications-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
