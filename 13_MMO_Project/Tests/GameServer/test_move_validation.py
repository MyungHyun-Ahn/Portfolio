"""Exercise the server's validation of each requested move segment on a map split by a thin wall."""
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

from net_frame import read_frame
from test_login import ROOT, completion_frame, connect, read_login, send_login, wait_player_disconnected, world_move_frame
from test_movement import (MAP_MAX, MAP_MIN, MOVE_MAP_ID, MOVE_SPAWN, REJECTED, SUCCESS, arrivals, assert_silent, create_fixture,
                           move_start_frame, move_stop_frame, read_packet, skill_frame, wait_arrival)
from test_same_tick import start_server

# 맵 (0, -600)~(600, 0)을 두께 20 cm의 벽이 좌우로 나눈다. 벽은 아래 경계에 붙어 있어 위로만 돌아갈 수 있다.
WALL_LEFT, WALL_RIGHT, WALL_TOP = 290, 310, -200
LEFT_CORNER = (WALL_LEFT, WALL_TOP)
RIGHT_CORNER = (WALL_RIGHT, WALL_TOP)
# 왼쪽 방의 위쪽 구석은 비스듬히 잘려 있다. 이 변을 따라 걷는 좌표를 반올림하면 절반은 땅 밖이다.
SLOPE_LOW, SLOPE_HIGH = (0, -100), (270, 0)
# 시전과 이동 잠금이 600 ms인 스킬(Skill.csv의 3)
PIERCE = 3


def wall_navmesh():
    """Left room, the gap above the wall, right room. Layout: MMOExportNavMeshCommandlet.h."""
    (min_x, min_y), (max_x, max_y) = MAP_MIN, MAP_MAX
    rooms = ((min_x, min_y, WALL_LEFT, max_y), (WALL_LEFT, WALL_TOP, WALL_RIGHT, max_y), (WALL_RIGHT, min_y, max_x, max_y))
    vertices = [corner for left, bottom, right, top in rooms
                for corner in ((left, bottom), (right, bottom), (right, top), (left, top))]
    vertices[3] = SLOPE_LOW
    vertices.append(SLOPE_HIGH)
    left_gap = (*LEFT_CORNER, WALL_LEFT, max_y)
    right_gap = (*RIGHT_CORNER, WALL_RIGHT, max_y)
    polygons = [5, 0, 1, 2, 12, 3, 1, 1, *left_gap,
                4, 4, 5, 6, 7, 2, 2, *right_gap, 0, *left_gap,
                4, 8, 9, 10, 11, 1, 1, *right_gap]
    values = [0x56414E4D, 1, MOVE_MAP_ID, len(vertices), len(rooms), 4, *(value for vertex in vertices for value in vertex), *polygons]
    return struct.pack(f'<{len(values)}i', *values)


def is_below_slope(point):
    return (point[1] - SLOPE_LOW[1]) * SLOPE_HIGH[0] <= point[0] * -SLOPE_LOW[1]


def distance_to_path(point, path):
    """Distance from the point to the polyline."""
    def to_segment(a, b):
        dx, dy = b[0] - a[0], b[1] - a[1]
        ratio = min(1, max(0, ((point[0] - a[0]) * dx + (point[1] - a[1]) * dy) / (dx * dx + dy * dy)))
        return math.dist(point, (a[0] + dx * ratio, a[1] + dy * ratio))
    return min(to_segment(a, b) for a, b in zip(path, path[1:]))


def check(server, log_path, mover, observer, entity):
    def send(*segments):
        """Send (destination, client) requests at once, so the server has not walked the earlier segments yet."""
        mover.sendall(b''.join(move_start_frame(destination, client) for destination, client in segments))

    def expect_mover(*packets):
        for packet in packets:
            actual = read_packet(mover)
            assert actual == packet, (actual, packet)

    def expect_starts(*segments):
        for start, destination in segments:
            actual = read_packet(observer)
            assert actual == ('noti_move_start', entity, *start, *destination), (actual, start, destination)

    def expect_stop(near, tolerance_cm):
        """The observer sees the mover stop and the mover is corrected to the same place."""
        packet = read_packet(observer)
        assert packet[:2] == ('noti_move_stop', entity), packet
        assert math.dist(packet[2:], near) <= tolerance_cm, (packet, near)
        assert read_packet(mover) == ('noti_move_sync', *packet[1:]), 'the mover is corrected to where the server stopped'
        return packet[2:]

    success = ('res_move_start', SUCCESS)
    rejected = ('res_move_start', REJECTED)

    def walk(destination, client):
        # 짧은 구간은 응답을 읽기 전에 도착할 수 있으므로 보내기 전에 센다.
        count = arrivals(log_path, entity, destination)
        send((destination, client))
        expect_mover(success)
        expect_starts((client, destination))
        wait_arrival(server, log_path, entity, destination, count + 1)

    # 1. 벽을 도는 짧은 구간 셋이 한꺼번에 온다. 서버도 두 모서리를 지나 걷고, 통지의 시작 좌표는 꺾는 자리다.
    home = (250, -260)
    walk(home, MOVE_SPAWN)
    far = (400, -330)
    send((LEFT_CORNER, home), (RIGHT_CORNER, LEFT_CORNER), (far, RIGHT_CORNER))
    expect_mover(success, success, success)
    expect_starts((home, LEFT_CORNER), (LEFT_CORNER, RIGHT_CORNER), (RIGHT_CORNER, far))
    time.sleep(0.3)
    # 걸어갈 수 없는 자리에서 멈췄다고 하면 서버는 지금 자리에 서고 본인을 보정한다. 그 좌표로 서버가 걷던 길을 본다.
    mover.sendall(move_stop_frame((590, -590)))
    stopped = expect_stop(RIGHT_CORNER, 200)
    expect_mover(('res_move_stop', SUCCESS))
    # 벽을 가로지르면 이 길에서 수십 cm 벗어난다. 좌표를 정수로 반올림한 만큼만 다를 수 있다.
    path = (home, LEFT_CORNER, RIGHT_CORNER, far)
    assert stopped != home and distance_to_path(stopped, path) < 1, f'{stopped} is not on the path around the wall'
    walk(far, stopped)

    # 2. 얇은 벽의 반대편에 있다고 속여도 통과하지 못한다. 서 있던 객체라 주변에는 아무것도 알리지 않는다.
    wall_side = (320, -400)
    behind_wall = (280, -400)
    walk(wall_side, far)
    send(((100, -400), behind_wall))
    expect_mover(('noti_move_sync', entity, *wall_side), rejected)
    assert_silent(observer, 'a rejected request of a standing player notifies nobody')

    # 3. 보고한 자리까지는 막혔지만 서버 좌표에서 목적지까지 갈 수 있으면 보정하고 받아들인다.
    open_side = (500, -400)
    send((open_side, behind_wall))
    expect_mover(('noti_move_sync', entity, *wall_side), success)
    expect_starts((wall_side, open_side))
    wait_arrival(server, log_path, entity, open_side)

    # 4. 걷다가 막힌 목적지를 요청하면 그 자리에 서고, 관찰자도 멈춘다. 보정은 한 번이다.
    count = arrivals(log_path, entity, wall_side)
    send((wall_side, open_side), ((100, -400), open_side))
    expect_mover(success)
    expect_starts((open_side, wall_side))
    stopped = expect_stop(open_side, 50)
    expect_mover(rejected)
    time.sleep(0.6)
    assert arrivals(log_path, entity, wall_side) == count, 'a rejected request must stop the previous move'

    # 5. 걷는 중에 보정해서 받아들이면 남은 모서리를 버린다. 관찰자는 정지를 먼저 받아 버린 모서리로 가지 않는다.
    near_corner = (350, -260)
    walk(near_corner, stopped)
    left_room = (100, -400)
    unreachable, bottom = (590, -10), (590, -590)
    send((RIGHT_CORNER, near_corner), (LEFT_CORNER, RIGHT_CORNER), (left_room, LEFT_CORNER), (bottom, unreachable))
    expect_mover(success, success, success)
    expect_starts((near_corner, RIGHT_CORNER), (RIGHT_CORNER, LEFT_CORNER), (LEFT_CORNER, left_room))
    stopped = expect_stop(near_corner, 50)
    expect_mover(success)
    expect_starts((stopped, bottom))
    #    가는 도중에 세워 보면 보정한 자리와 새 목적지를 잇는 직선 위다. 버린 모서리로 갔다면 수십 cm 벗어난다.
    time.sleep(0.3)
    mover.sendall(move_stop_frame(unreachable))
    corrected, stopped = stopped, expect_stop(near_corner, 400)
    expect_mover(('res_move_stop', SUCCESS))
    assert stopped != corrected and distance_to_path(stopped, (corrected, bottom)) < 2, f'{stopped} is not on the way from {corrected}'
    assert arrivals(log_path, entity, left_room) == 0, 'the dropped corners must not be walked'

    # 6. 뒤처진 거리는 남은 모서리를 따라 잰다. 벽 너머 직선으로는 138 cm지만 돌아가면 252 cm라 받아들이지 않는다.
    start = (320, -250)
    walk(start, stopped)
    send((RIGHT_CORNER, start), (LEFT_CORNER, RIGHT_CORNER), ((270, -400), LEFT_CORNER), ((280, -420), (272, -380)))
    expect_mover(success, success, success)
    expect_starts((start, RIGHT_CORNER), (RIGHT_CORNER, LEFT_CORNER), (LEFT_CORNER, (270, -400)))
    stopped = expect_stop(start, 50)
    expect_mover(rejected)

    # 7. 앞 요청이 거절돼도 뒤 요청은 새로 판정한다.
    count = arrivals(log_path, entity, (500, -300))
    send(((100, -400), stopped), ((500, -300), stopped))
    expect_mover(('noti_move_sync', entity, *stopped), rejected, success)
    expect_starts((stopped, (500, -300)))
    wait_arrival(server, log_path, entity, (500, -300), count + 1)

    # 8. 맵 밖의 목적지는 자르지 않고 거절한다.
    send(((9000, -9000), (500, -300)))
    expect_mover(('noti_move_sync', entity, 500, -300), rejected)

    # 9. 모서리를 돌자마자 멈춰도 보정하지 않는다. 서버는 남은 모서리를 지나 클라이언트가 선 자리까지 걸어가서 선다.
    def go_home():
        walk(RIGHT_CORNER, (500, -300))
        walk(LEFT_CORNER, RIGHT_CORNER)
        walk(home, LEFT_CORNER)

    go_home()
    past_corner = (328, -226)
    count = arrivals(log_path, entity, far)
    send((LEFT_CORNER, home), (RIGHT_CORNER, LEFT_CORNER), (far, RIGHT_CORNER))
    mover.sendall(move_stop_frame(past_corner))
    expect_mover(success, success, success, ('res_move_stop', SUCCESS))
    expect_starts((home, LEFT_CORNER), (LEFT_CORNER, RIGHT_CORNER), (RIGHT_CORNER, far), (past_corner, past_corner))
    wait_arrival(server, log_path, entity, past_corner)
    assert arrivals(log_path, entity, far) == count, 'the stop replaces the destination'
    walk((500, -300), past_corner)

    #    서버가 거기까지 걸어가기 전에 다시 클릭해도 보정 없이 이어서 걷는다.
    go_home()
    count = arrivals(log_path, entity, (500, -300))
    send((LEFT_CORNER, home), (RIGHT_CORNER, LEFT_CORNER), (far, RIGHT_CORNER))
    mover.sendall(move_stop_frame(past_corner) + move_start_frame((500, -300), past_corner))
    expect_mover(success, success, success, ('res_move_stop', SUCCESS), success)
    expect_starts((home, LEFT_CORNER), (LEFT_CORNER, RIGHT_CORNER), (RIGHT_CORNER, far),
                  (past_corner, past_corner), (past_corner, (500, -300)))
    wait_arrival(server, log_path, entity, (500, -300), count + 1)

    # 10. 서 있는 자리를 목적지로 요청하면 받아들이고 그대로 서 있는다.
    send(((500, -300), (500, -300)))
    expect_mover(success)
    expect_starts(((500, -300), (500, -300)))
    mover.sendall(move_stop_frame((500, -300)))
    expect_mover(('res_move_stop', SUCCESS))

    # 11. 모서리를 스치는 길 위의 자리를 반올림하면 직선이 벽을 1 cm 안쪽으로 지난다. 정상 요청이므로 보정하지 않는다.
    go_home()
    grazing = (370, -80)
    past_graze = (291, -199)
    send((grazing, home), ((250, -100), past_graze))
    expect_mover(success, success)
    expect_starts((home, grazing), (past_graze, (250, -100)))
    wait_arrival(server, log_path, entity, (250, -100))

    # 12. 비스듬한 변을 따라 걷다 보정해도 알려 준 좌표는 땅 위다. 땅 밖이면 그 자리에서 다시 출발할 수 없다.
    walk(SLOPE_HIGH, (250, -100))
    stopped = SLOPE_HIGH
    for _ in range(5):
        # 한 번에 한두 틱(최대 45 cm)만 걸으므로 288 cm인 변의 끝까지 가지 않는다.
        send((SLOPE_LOW, stopped))
        expect_mover(success)
        expect_starts((stopped, SLOPE_LOW))
        time.sleep(0.03)
        mover.sendall(move_stop_frame((590, -590)))
        kind, _, x, y = read_packet(mover)
        assert kind == 'noti_move_sync', kind
        assert is_below_slope((x, y)), f'corrected to {x, y}, which is off the ground'
        stopped = (x, y)
        expect_mover(('res_move_stop', SUCCESS))
        packet = read_packet(observer)
        assert packet[:2] == ('noti_move_stop', entity) and math.dist(packet[2:], stopped) < 2, (packet, stopped)

    # 13. 같은 변에서 이동 잠금이 있는 스킬을 쓴다. 한두 틱 걸은 자리는 반올림하면 땅 밖이다.
    walk(SLOPE_LOW, stopped)
    count = arrivals(log_path, entity, SLOPE_HIGH)
    send((SLOPE_HIGH, SLOPE_LOW))
    expect_mover(success)
    expect_starts((SLOPE_LOW, SLOPE_HIGH))
    time.sleep(0.06)
    aim = (500, -300)
    mover.sendall(skill_frame(1, PIERCE, 0, aim, ()))
    #    본인은 응답의 기준점에 서므로 땅 위의 점을 받는다.
    packet = read_packet(mover)
    assert packet[:4] == ('res_skill', SUCCESS, 1, PIERCE), packet
    standing = packet[4:]
    assert is_below_slope(standing), f'the caster stands at {standing}, which is off the ground'
    #    관찰자가 받는 정지, 시전, 발동의 자리는 모두 같다.
    packet = read_packet(observer)
    assert packet[:2] == ('noti_move_stop', entity), packet
    origin = packet[2:]
    for opcode in (18, 19):
        assert struct.unpack('<HQIiiii', read_frame(observer)) == (opcode, entity, PIERCE, *origin, *aim), (opcode, origin)
    #    잠금이 끝나면 선 자리에서 보정 없이 다시 걷는다.
    walk(SLOPE_HIGH, standing)
    assert arrivals(log_path, entity, SLOPE_HIGH) == count + 1

    for peer in (mover, observer):
        assert_silent(peer, 'each request produces exactly its own packets')

    text = log_path.read_text(encoding='utf-8', errors='replace')
    assert text.count('event=move_start_rejected reason=blocked') == 5


def run(executable, workspace, worker_count, data):
    port = start_server(executable, workspace, worker_count, data)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            def enter(login_id, instance_id=0):
                peer = connect(port, server)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0
                peer.sendall(world_move_frame(MOVE_MAP_ID, instance_id))
                kind, result, _, channel = read_packet(peer)
                assert (kind, result) == ('world_move', SUCCESS)
                peer.sendall(completion_frame())
                while (packet := read_packet(peer))[0] != 'completion':
                    pass
                return peer, player_id, packet[2], channel

            observer, observer_id, _, channel = enter(801)
            mover, mover_id, entity, _ = enter(802, channel)
            with observer, mover:
                assert read_packet(observer)[0] == 'spawn'
                check(server, log_path, mover, observer, entity)
            for player_id in (observer_id, mover_id):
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
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: walk around the wall, no pass through a thin wall, '
          'corrected approval, rejection while walking, dropped corners, lag measured along corners, later request after a rejection, '
          'destination outside the map, stop across a corner, click right after the stop, grazing a corner, correction on the ground, '
          'skill origin next to a slanted wall')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-move-validation-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        (data / f'NavMesh/{MOVE_MAP_ID}.navmesh').write_bytes(wall_navmesh())
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
