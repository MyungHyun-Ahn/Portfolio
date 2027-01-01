"""Exercise events in the same map tick: entry, crossing into or out of view, and what follows a move start."""
from datetime import datetime
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

from net_frame import NOTI_MOVE_START_LIST, read_raw_frame, split_list
from test_login import ROOT, completion_frame, connect, read_login, send_login, wait_player_disconnected, world_move_frame
from test_movement import (CHARACTER, SUCCESS, assert_silent, move_start_frame, move_stop_frame, read_packet,
                           wait_arrival)
from test_sector_movement import SECTOR_MAP_ID, SECTOR_SIZE_CM, SPAWN, VIEW_RADIUS, assert_crossing, create_fixture

# 같은 틱이면 두 로그가 한 프레임 안에서 남는다. 다음 틱은 50 ms 뒤라 그 절반을 기준으로 가른다.
SAME_TICK_MS = 25
ROUNDS = 3
# 칸 0과 칸 5에서 마주 보고 걸으면 34번째 스텝에 각각 칸 2와 칸 3에 들어서 동시에 서로 보이게 된다.
WEST_HOME = SPAWN
EAST_HOME = (2750, 250)
WEST_MEET = (1250, 250)
EAST_MEET = (1750, 250)
# 목록 하나의 최대 개수(NotiMoveStartList kMaxMoves)를 넘기는 이동 시작 수. 정지까지 더해도 한 틱에 처리하는 64개 안이다.
MOVE_LIST_MAX = 42
BURST = 45
RES_WORLD_MOVE = 4


def log_times(log_path, pattern):
    """Return (player_id, time) of the log lines that match the event pattern, in log order."""
    text = log_path.read_text(encoding='utf-8', errors='replace')
    found = []
    for match in re.finditer(r'\[(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3})Z\][^\n]*?' + pattern, text):
        found.append((int(match['player']), datetime.fromisoformat(match[1])))
    return found


def same_tick_count(first, second):
    """Count the pairs whose two events were logged within the same tick."""
    assert len(first) == len(second), (first, second)
    return sum(abs((a[1] - b[1]).total_seconds()) * 1000 < SAME_TICK_MS for a, b in zip(first, second))


def sector_moves(log_path, player_id, from_x, to_x):
    pattern = (rf'event=sector_moved player_id=(?P<player>{player_id}) net_entity_id=\d+ '
               rf'from_x={from_x} from_y=0 to_x={to_x} to_y=0 \|')
    # 동쪽 플레이어가 처음 칸 5로 갈 때 남긴 이동은 빼고, 회차마다 한 번씩인 마지막 기록만 본다.
    return log_times(log_path, pattern)[-ROUNDS:]


def start_server(executable, workspace, worker_count, data):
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
    return port


# 루프백 로그인은 로그인 ID를 닉네임으로 쓴다. 스폰 통지를 비교할 때 PlayerId로 찾는다.
nicknames = {}


def load(port, server, login_id, instance_id=0):
    """Log in and stop at the loading state of the sector map."""
    peer = connect(port, server)
    send_login(peer, str(login_id))
    result, player_id, _ = read_login(peer)
    assert result == 0 and player_id > 0
    peer.sendall(world_move_frame(SECTOR_MAP_ID, instance_id))
    kind, result, _, moved_instance_id = read_packet(peer)
    assert (kind, result) == ('world_move', SUCCESS) and moved_instance_id > 1
    nicknames[player_id] = str(login_id)
    return peer, player_id, moved_instance_id


def check_simultaneous_entry(port, server, log_path):
    """Two completion requests in the same tick: each player sees the other exactly once."""
    for round_index in range(ROUNDS):
        first, first_id, channel = load(port, server, 600 + round_index * 2)
        second, second_id, _ = load(port, server, 601 + round_index * 2, instance_id=channel)
        with first, second:
            first.sendall(completion_frame())
            second.sendall(completion_frame())
            # 먼저 처리된 쪽은 완료 응답 뒤에 상대의 입장을, 나중 쪽은 상대가 담긴 목록 뒤에 완료 응답을 받는다.
            entities = {}
            received = {}
            for peer, player_id in ((first, first_id), (second, second_id)):
                packets = [read_packet(peer), read_packet(peer)]
                completion = next(packet for packet in packets if packet[0] == 'completion')
                assert completion[1] == SUCCESS and completion[3:] == SPAWN, packets
                entities[player_id] = completion[2]
                received[player_id] = [packet for packet in packets if packet[0] == 'spawn']
            for player_id, other_id in ((first_id, second_id), (second_id, first_id)):
                assert received[player_id] == [('spawn', CHARACTER, entities[other_id], *SPAWN, None, nicknames[other_id])], received
            for peer in (first, second):
                assert_silent(peer, 'each player sees the other exactly once')
        for player_id in (first_id, second_id):
            wait_player_disconnected(server, log_path, player_id, 1)
    time.sleep(0.1)
    entered = log_times(log_path, r'event=world_entered player_id=(?P<player>\d+) ')
    return same_tick_count(entered[0::2], entered[1::2])


def check_simultaneous_crossing(port, server, log_path):
    """Two players cross into and out of each other's view in the same tick: one spawn and one despawn each."""
    west, west_id, channel = load(port, server, 700)
    east, east_id, _ = load(port, server, 701, instance_id=channel)
    with west, east:
        west.sendall(completion_frame())
        _, _, west_entity, *_ = read_packet(west)
        east.sendall(completion_frame())
        assert read_packet(east)[:3] == ('spawn', CHARACTER, west_entity)
        _, _, east_entity, *_ = read_packet(east)
        assert read_packet(west)[:3] == ('spawn', CHARACTER, east_entity)

        # 동쪽 플레이어를 칸 5로 보낸다. 칸 2에 들어서는 틱에 서로 사라진다.
        east.sendall(move_start_frame(EAST_HOME, SPAWN))
        assert read_packet(east) == ('res_move_start', SUCCESS)
        assert read_packet(west) == ('noti_move_start', east_entity, *SPAWN, *EAST_HOME)
        wait_arrival(server, log_path, east_entity, EAST_HOME)
        assert read_packet(west) == ('despawn', east_entity)
        assert read_packet(east) == ('despawn', west_entity)

        for round_index in range(ROUNDS):
            # 마주 보고 걷는다. 출발할 때는 서로 범위 밖이라 이동 통지가 없다.
            west.sendall(move_start_frame(WEST_MEET, WEST_HOME))
            east.sendall(move_start_frame(EAST_MEET, EAST_HOME))
            assert read_packet(west) == ('res_move_start', SUCCESS)
            assert read_packet(east) == ('res_move_start', SUCCESS)
            wait_arrival(server, log_path, west_entity, WEST_MEET, round_index + 1)
            wait_arrival(server, log_path, east_entity, EAST_MEET, round_index + 1)
            for peer, other_entity, other_id, other_home, other_meet in (
                    (west, east_entity, east_id, EAST_HOME, EAST_MEET), (east, west_entity, west_id, WEST_HOME, WEST_MEET)):
                kind, object_type, spawned, x_cm, y_cm, destination, name = read_packet(peer)
                assert (kind, object_type, spawned, destination, name) == \
                    ('spawn', CHARACTER, other_entity, other_meet, nicknames[other_id])
                assert min(other_home[0], other_meet[0]) <= x_cm <= max(other_home[0], other_meet[0]) and y_cm == SPAWN[1]
            for peer in (west, east):
                assert_silent(peer, 'each player is spawned to the other exactly once')

            # 서로 보이는 채로 반대로 걷는다. 출발은 서로 통지되고, 같은 틱에 범위를 벗어나 한 번씩 사라진다.
            west.sendall(move_start_frame(WEST_HOME, WEST_MEET))
            east.sendall(move_start_frame(EAST_HOME, EAST_MEET))
            for peer, other_entity, other_meet, other_home in (
                    (west, east_entity, EAST_MEET, EAST_HOME), (east, west_entity, WEST_MEET, WEST_HOME)):
                packets = [read_packet(peer), read_packet(peer)]
                assert sorted(packets) == sorted([('res_move_start', SUCCESS),
                                                  ('noti_move_start', other_entity, *other_meet, *other_home)]), packets
            # 서쪽은 스폰 좌표에서 출발했고, 동쪽은 처음에 한 번 걸어가 도착했다.
            wait_arrival(server, log_path, west_entity, WEST_HOME, round_index + 1)
            wait_arrival(server, log_path, east_entity, EAST_HOME, round_index + 2)
            assert read_packet(west) == ('despawn', east_entity)
            assert read_packet(east) == ('despawn', west_entity)
            for peer in (west, east):
                assert_silent(peer, 'each player is despawned to the other exactly once')
    for player_id in (west_id, east_id):
        wait_player_disconnected(server, log_path, player_id, 1)
    time.sleep(0.1)
    approaching = same_tick_count(sector_moves(log_path, west_id, 1, 2), sector_moves(log_path, east_id, 4, 3))
    leaving = same_tick_count(sector_moves(log_path, west_id, 2, 1), sector_moves(log_path, east_id, 3, 4))
    return approaching, leaving


def check_move_start_order(port, server, log_path):
    """Move starts are collected per sector and sent before anything that follows them in the same tick."""
    west, _, channel = load(port, server, 800)
    east, _, _ = load(port, server, 801, instance_id=channel)
    mover, mover_id, _ = load(port, server, 802, instance_id=channel)
    with west, east, mover:
        # 동쪽 관찰자를 칸 3에 세운다. 칸 2~4를 본다. 서쪽 관찰자는 칸 0에 남아 칸 0~1을 본다.
        east.sendall(completion_frame())
        _, _, east_entity, *_ = read_packet(east)
        east.sendall(move_start_frame(EAST_MEET, SPAWN))
        assert read_packet(east) == ('res_move_start', SUCCESS)
        wait_arrival(server, log_path, east_entity, EAST_MEET)
        west.sendall(completion_frame())
        _, _, west_entity, *_ = read_packet(west)
        mover.sendall(completion_frame())
        assert read_packet(mover)[0] == 'spawn'
        _, _, mover_entity, *_ = read_packet(mover)
        assert read_packet(west)[:3] == ('spawn', CHARACTER, mover_entity)

        # 1. 이동 시작 → 정지. 한 번에 보낸 이동 시작이 최대 개수마다 나뉜 목록으로 요청 순서대로 온 뒤에 정지가 온다.
        #    걸어갈 수 없는 자리에서 멈췄다고 해야 서버가 바로 세우고 정지를 알린다.
        same_tick = 0
        position = SPAWN
        for _ in range(ROUNDS):
            targets = [(SPAWN[0] + 100 + index, SPAWN[1]) for index in range(BURST)]
            mover.sendall(b''.join(move_start_frame(target, position) for target in targets) +
                          move_stop_frame((position[0], position[1] + 1000)))
            sizes, moves = [], []
            while len(moves) < BURST:
                body = read_raw_frame(west)
                assert struct.unpack_from('<H', body)[0] == NOTI_MOVE_START_LIST, body
                singles = split_list(body)
                sizes.append(len(singles))
                moves += [struct.unpack_from('<Qiiii', single, 2) for single in singles]
            assert max(sizes) <= MOVE_LIST_MAX, sizes
            assert [(move[0], move[3:]) for move in moves] == [(mover_entity, target) for target in targets], moves
            kind, stopped_entity, *stopped = read_packet(west)
            assert (kind, stopped_entity) == ('noti_move_stop', mover_entity)
            # 요청이 여러 틱에 나뉘어 처리되면 그 사이에 걸어서 정지 좌표가 시작 좌표와 달라진다.
            if tuple(stopped) == position:
                assert sizes == [MOVE_LIST_MAX, BURST - MOVE_LIST_MAX], sizes
                same_tick += 1
            position = tuple(stopped)
            replies = [read_packet(mover) for _ in range(BURST + 2)]
            assert replies == [('res_move_start', SUCCESS)] * BURST + [('noti_move_sync', mover_entity, *stopped),
                                                                       ('res_move_stop', SUCCESS)], replies

        # 2. 이동 시작 → 섹터 이동. 칸 1의 끝에서 출발하면 같은 틱의 첫 걸음에 칸 2로 넘어간다.
        #    시야에서 잃는 쪽은 이동 시작을 받은 뒤 제거를 받고, 새로 보는 쪽은 목적지가 담긴 생성만 받는다.
        edge = (2 * SECTOR_SIZE_CM - 10, SPAWN[1])
        mover.sendall(move_start_frame(edge, position))
        assert read_packet(mover) == ('res_move_start', SUCCESS)
        assert read_packet(west) == ('noti_move_start', mover_entity, *position, *edge)
        wait_arrival(server, log_path, mover_entity, edge)
        mover.sendall(move_start_frame(WEST_MEET, edge))
        assert read_packet(mover) == ('res_move_start', SUCCESS)
        assert read_packet(west) == ('noti_move_start', mover_entity, *edge, *WEST_MEET)
        assert read_packet(west) == ('despawn', mover_entity)
        assert_crossing(read_packet(east), mover_entity, 2 * SECTOR_SIZE_CM, WEST_MEET, nicknames[mover_id])
        assert read_packet(mover) == ('despawn', west_entity)
        assert read_packet(mover)[:3] == ('spawn', CHARACTER, east_entity)
        for peer in (west, east):
            assert_silent(peer, 'the collected move start was sent before the crossing')
        wait_arrival(server, log_path, mover_entity, WEST_MEET)

        # 3. 이동 시작 → 퇴장. 이동을 시작하고 바로 다른 맵으로 떠나면 관찰자는 이동 시작을 제거보다 먼저 받는다.
        #    떠난 뒤 돌아오면 스폰 좌표에 서므로 두 번째부터는 서쪽 관찰자가 본다.
        departure = 0
        for observer, position in ((east, WEST_MEET), *[(west, SPAWN)] * (ROUNDS - 1)):
            target = (position[0] + 100, position[1])
            mover.sendall(move_start_frame(target, position) + world_move_frame(1))
            assert read_packet(observer) == ('noti_move_start', mover_entity, *position, *target)
            assert read_packet(observer) == ('despawn', mover_entity)
            assert_silent(observer, 'nothing follows the departure')
            # 같은 틱이면 섹터에서 빠진 뒤에 목록이 나가 본인은 받지 않는다. 다른 틱이면 앞 틱이 끝날 때 자기 이동이 담긴 목록을 받는다.
            assert read_packet(mover) == ('res_move_start', SUCCESS)
            body = read_raw_frame(mover)
            if struct.unpack_from('<H', body)[0] == NOTI_MOVE_START_LIST:
                body = read_raw_frame(mover)
            else:
                departure += 1
            assert struct.unpack_from('<HBI', body) == (RES_WORLD_MOVE, SUCCESS, 1), body

            mover.sendall(completion_frame())
            assert read_packet(mover)[:3] == ('completion', SUCCESS, mover_entity)
            mover.sendall(world_move_frame(SECTOR_MAP_ID, channel))
            assert read_packet(mover) == ('world_move', SUCCESS, SECTOR_MAP_ID, channel)
            mover.sendall(completion_frame())
            assert read_packet(mover)[0] == 'spawn'
            assert read_packet(mover) == ('completion', SUCCESS, mover_entity, *SPAWN)
            assert read_packet(west)[:3] == ('spawn', CHARACTER, mover_entity)
    return same_tick, departure


def run(executable, workspace, worker_count, data):
    port = start_server(executable, workspace, worker_count, data)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            entry = check_simultaneous_entry(port, server, log_path)
            approaching, leaving = check_simultaneous_crossing(port, server, log_path)
            burst, departure = check_move_start_order(port, server, log_path)
            server.stdin.write(b'/exit\n')
            server.stdin.flush()
            assert server.wait(timeout=10) == 0
            # 결과 검사는 처리 시점과 무관하게 모든 회차에서 했다. 같은 틱에 처리된 회차가 실제로 있었는지 확인한다.
            assert min(entry, approaching, leaving, burst, departure) >= 1, (entry, approaching, leaving, burst, departure)
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: same-tick entry {entry}/{ROUNDS}, '
          f'same-tick view entry {approaching}/{ROUNDS}, same-tick view exit {leaving}/{ROUNDS}, '
          f'move starts before stop (same tick {burst}/{ROUNDS}), crossing and departure (same tick {departure}/{ROUNDS})')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-same-tick-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            # 워커 수가 바꾸는 것은 맵 사이의 인계다. 1개와 2개는 test_dynamic_maps, test_spawn_notifications,
            # test_world_entry_timeout이 나눠 보므로 여기서는 2개로만 돈다.
            run(executable, workspace / configuration, 2, data)
