"""Exercise events that two players cause in the same map tick: entry and crossing into or out of each other's view."""
from datetime import datetime
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from test_login import ROOT, completion_frame, connect, read_login, send_login, wait_player_disconnected, world_move_frame
from test_movement import CHARACTER, SUCCESS, assert_silent, move_start_frame, read_packet, wait_arrival
from test_sector_movement import SECTOR_MAP_ID, SPAWN, VIEW_RADIUS, create_fixture

# 같은 틱이면 두 로그가 한 프레임 안에서 남는다. 다음 틱은 50 ms 뒤라 그 절반을 기준으로 가른다.
SAME_TICK_MS = 25
ROUNDS = 3
# 칸 0과 칸 5에서 마주 보고 걸으면 34번째 스텝에 각각 칸 2와 칸 3에 들어서 동시에 서로 보이게 된다.
WEST_HOME = SPAWN
EAST_HOME = (2750, 250)
WEST_MEET = (1250, 250)
EAST_MEET = (1750, 250)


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


def run(executable, workspace, worker_count, data):
    port = start_server(executable, workspace, worker_count, data)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            entry = check_simultaneous_entry(port, server, log_path)
            approaching, leaving = check_simultaneous_crossing(port, server, log_path)
            server.stdin.write(b'/exit\n')
            server.stdin.flush()
            assert server.wait(timeout=10) == 0
            # 결과 검사는 처리 시점과 무관하게 모든 회차에서 했다. 같은 틱에 처리된 회차가 실제로 있었는지 확인한다.
            assert entry >= 1 and approaching >= 1 and leaving >= 1, (entry, approaching, leaving)
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: same-tick entry {entry}/{ROUNDS}, '
          f'same-tick view entry {approaching}/{ROUNDS}, same-tick view exit {leaving}/{ROUNDS}')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-same-tick-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
