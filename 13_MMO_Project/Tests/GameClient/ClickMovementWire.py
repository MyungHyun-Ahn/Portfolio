"""Headless UE game input + real TCP. Does not exercise Slate or a physical mouse."""
import math
from pathlib import Path
import re
import select
import socket
import struct
import subprocess
import tempfile

from LocomotionPose import verify_pose
from WorldEntryWire import ROOT, command, frame, send, wait_log

# GameData/Generated/Data/Client/World/Map.cdat: row 1, bounds +/-5000 cm.
MAP = 1
SPAWN = (-121, 212)
ENTITY = 9000000055
NUMBER = r'(-?\d+\.\d+)'
POS = rf'pawn=(\d+) x={NUMBER} y={NUMBER}'


def angle_error(a, b):
    return abs((a - b + 180) % 360 - 180)


def optical_target(frame, observation):
    # Independent flat-map oracle: intersect the camera component's optical axis
    # with the measured floor plane, not the production collision trace.
    ex, ey, ez, yaw, pitch, floor = map(float, observation)
    distance = (floor - ez) / math.tan(math.radians(pitch))
    expected = (ex + distance * math.cos(math.radians(yaw)),
                ey + distance * math.sin(math.radians(yaw)))
    print('optical target:', expected, 'wire:', frame, 'pitch:', pitch, flush=True)
    assert math.dist(frame[1:3], expected) <= 2, (frame, expected)
    return math.dist(frame[3:], expected)


def verify(log, start, stop, toggle_held, repeat=None):
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    press = re.findall(rf'event=click_wire press pawn=(\d+) entity=(\d+) x={NUMBER} y={NUMBER} hitX={NUMBER} hitY={NUMBER}', text)
    assert len(press) == 1, press
    obj, entity, x, y, hx, hy = press[0]
    assert int(entity) == ENTITY and (float(x), float(y)) == SPAWN, press
    target = start[1:3]
    assert start[0] == 9 and start[3:] == SPAWN, start
    origin = SPAWN
    if repeat is None:
        assert max(abs(v - float(h)) for v, h in zip(target, (hx, hy))) <= 1, (start, press)
    else:
        press_view = re.search('event=forward_press yaw=' + NUMBER + ' pitch=' + NUMBER + ' capture=1', text)
        assert press_view, "missing initial-press capture policy or view"
        yaw, pitch = map(float, press_view.groups())
        assert abs(pitch) > 10 and math.dist(target, (float(hx), float(hy))) > 50
        optics = re.findall('event=optics eye=' + ':'.join([NUMBER] * 3) + ' view=' + NUMBER + ':' + NUMBER + ' floor=' + NUMBER, text)
        optics = optics[1:]  # Ready observation precedes both held samples.
        assert len(optics) == 2, optics
        first_distance = optical_target(start, optics[0])
        turn = re.search('event=forward_turn ' + POS + ' yaw=' + NUMBER + ' mesh=' + NUMBER, text)
        assert turn, "missing held orbit sample"
        obj2, px, py, view, mesh = turn.groups()
        traveled = (float(px) - SPAWN[0], float(py) - SPAWN[1])
        assert obj2 == obj and math.hypot(*traveled) > 10
        assert angle_error(math.degrees(math.atan2(traveled[1], traveled[0])), yaw) < 1
        assert angle_error(float(mesh) + 90, yaw) < 1 and angle_error(float(view), yaw) > 30
        second_distance = optical_target(repeat, optics[1])
        assert abs(first_distance - second_distance) > 100 and abs(first_distance - 500) > 100
        assert abs(float(optics[0][4]) - float(optics[1][4])) > 10
        target, origin = repeat[1:3], repeat[3:]
        assert math.dist(origin, SPAWN) > 10

    assert stop[0] == 12, stop
    # World mesh yaw includes Manny's -90 degree forward offset. Use observed travel.
    travel_yaw = math.degrees(math.atan2(stop[2] - origin[1], stop[1] - origin[0])) - 90
    facing = re.findall(r'event=click_wire (?:release|settled) [^\r\n]*mesh=' + NUMBER, text)
    assert len(facing) == 5, facing
    if toggle_held:
        toggle = re.findall('event=moving_toggle before=' + NUMBER + ' after=' + NUMBER, text)
        assert len(toggle) == 1 and abs((float(toggle[0][1]) - float(toggle[0][0]) + 180) % 360 - 180) < .05, toggle
        facing.extend(toggle[0])
    assert all(abs((float(yaw) - travel_yaw + 180) % 360 - 180) < 1 for yaw in facing), (travel_yaw, facing)
    events = re.findall(r'event=click_wire (release|stop|settled) ' + POS, text)
    assert [e[0] for e in events] == ['release', 'stop'] + ['settled'] * 4, events
    assert all(e[1] == obj for e in events), events
    positions = [(float(e[2]), float(e[3])) for e in events]
    # Release must leave the Pawn travelling. Explicit stop must freeze that same
    # Pawn at its wire coordinate, short of the destination, over multiple ticks.
    distances = [math.dist(p, target) for p in (origin, *positions[:2], stop[1:])]
    assert (repeat is not None or distances[0] > distances[1] + 10) and distances[1] > distances[2] + 10, distances
    assert distances[3] > 10 and all(math.dist(p, stop[1:]) <= 1 for p in positions[2:]), (events, stop)


def verify_look(log, forward):
    rows = re.findall(r'event=look_probe step=(\d+) cursor=(\d) root=' + NUMBER + ':' + NUMBER + ':' + NUMBER + ' view=' + NUMBER + ':' + NUMBER + ' mesh=' + NUMBER, log.read_text(encoding='utf-8-sig', errors='replace'))
    assert [int(r[0]) for r in rows] == list(range(3 if forward else 10)), rows
    assert [int(r[1]) for r in rows] == ([0] * 3 if forward else [0] * 4 + [1] * 6), rows
    angles = [list(map(float, r[2:])) for r in rows]
    def delta(a, b):
        return (a - b + 180) % 360 - 180
    a, b, c = angles[:3]
    assert all(abs(delta(row[5], a[5])) < .05 for row in angles), angles
    assert abs(delta(b[0], a[0])) < .05 and abs(delta(b[3], a[3])) > .05, (a, b)
    assert abs(delta(b[4], a[4])) < .05 and abs(delta(c[4], b[4])) > .05, (a, b, c)
    assert all(abs(v) < .05 for row in angles for v in row[1:3]), angles
    assert all(abs(delta(c[i], b[i])) < .05 for i in (0, 3)), (b, c)
    assert all(abs(delta(v, ref)) < .05 for row in angles[3:] for v, ref in zip(row, c)), angles


def run(toggle_held=False, forward=False, width=1280):
    assert __debug__
    out = ROOT / 'Build/Tests/ClickMovementWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=out)) / 'UE.log'
    print('UE evidence:', log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(60)
        cmd = command(listener, log)
        cmd[cmd.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.ClickMovement'
        # On Windows RenderOffScreen selects UE's NullApplication (virtual cursor).
        cmd.remove('-forcelogflush')  # Avoid a synchronous disk flush for every pose sample.
        cmd.remove('-nullrhi')  # The cursor trace needs a projected scene view, not visible pixels.
        cmd += ['-ClickMovementWire', '-RenderOffScreen', '-d3d11', '-AllowSoftwareRendering',
                '-windowed', '-ForceRes', f'-ResX={width}', '-ResY=720']
        permit = log.with_name("allow-click")
        cmd += ["-PoseWire", f"-ClickPermit={permit.as_posix()}"]
        cmd[cmd.index('-seconds=8')] = '-seconds=12'
        if forward:
            cmd.append('-ForwardClick')
        if toggle_held:
            cmd.extend(['-ToggleHeld', '-LoadingFocusTest'])
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(12)
                def receive():
                    data = frame(conn)
                    print('wire rx:', data.hex(), flush=True)
                    return data

                assert receive() == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                send(conn, 'HBQI', 2, 0, 23, MAP)
                assert receive() == struct.pack('<HIQ', 3, MAP, 0)
                send(conn, 'HBIQ', 4, 0, MAP, 9000000001)
                assert receive() == struct.pack('<H', 5)
                if toggle_held:
                    wait_log(log, 'event=loading_focus lost')
                send(conn, 'HBQii', 6, 0, ENTITY, *SPAWN)
                if toggle_held:
                    away = wait_log(log, r'event=loading_focus possessed cursor=(\d)').group(1)
                    assert away == '1', 'look input was applied while unfocused'
                ready = wait_log(log, r'event=click_wire ready controller=\w+ cursor=(\d)').group(1)
                assert ready == '0', ('first possession must hide cursor', ready)
                wait_log(log, 'event=look_probe step=2 ')
                observation = wait_log(log, 'event=optics eye=' + ':'.join([NUMBER] * 3) + ' view=' + NUMBER + ':' + NUMBER + ' floor=' + NUMBER)
                ex, ey, ez, yaw, pitch, floor = map(float, observation.groups())
                ray = (floor - ez) / math.tan(math.radians(pitch))
                ahead = ray + (ex-SPAWN[0])*math.cos(math.radians(yaw)) + (ey-SPAWN[1])*math.sin(math.radians(yaw))
                projection = wait_log(log, r'event=self_frame size=(\d+)x(\d+) projected=(\d) bounds=' + ':'.join([NUMBER] * 4))
                w, h, projected, left, top, right, bottom = map(float, projection.groups())
                print('default framing:', projection.group(), 'forward cm:', ahead, flush=True)
                assert (w, h, projected) == (width, 720, 1), projection.group()
                assert .08 <= left < right <= .92 and .08 <= top < bottom <= .92, projection.group()
                guide = wait_log(log, r'event=guide step=0 transparent=(\d)').group(1)
                assert 700 <= ahead <= 1000 and guide == '1', (ahead, guide)
                error, w, h = map(float, wait_log(log, 'event=guide_layout error=' + NUMBER + ' size=' + NUMBER + ':' + NUMBER).groups())
                assert error <= 1 and 2 <= w == h <= 10, (error, w, h)
                assert not select.select([conn], [], [], 0.25)[0], 'camera-only input sent a packet'
                permit.write_text("allow\n", encoding="ascii")
                if forward:
                    wait_log(log, 'event=missing_floor held=1')
                    assert not select.select([conn], [], [], 0.25)[0], 'no-floor press/hold sent a packet'
                    permit.with_suffix('.floor').touch()
                wait_log(log, 'event=click_wire press ')
                verify_look(log, forward)
                guides = re.findall(r'event=guide step=\d+ transparent=(\d)', log.read_text(encoding='utf-8-sig'))
                assert guides == (['1']*3 if forward else ['1']*4 + ['0']*6), guides
                start = struct.unpack('<Hiiii', receive())
                assert start[0] == 9, start
                # Hold the first reply across multiple held-repeat intervals. Any
                # repeat while pending, or extra start/stop on release, fails the
                # exact packet stream (including after the explicit stop).
                repeat = None
                if forward:
                    wait_log(log, 'event=forward_turn ')
                    assert not select.select([conn], [], [], 0)[0], 'repeated before ACK'
                    send(conn, 'HB', 10, 0)
                    repeat = struct.unpack('<Hiiii', receive())
                    assert repeat[0] == 9, repeat
                    permit.with_suffix('.release').touch()
                if forward:
                    wait_log(log, 'event=forward_focus lost held=1')
                elif toggle_held:
                    wait_log(log, 'event=held_toggle cursor=0 held=1')
                else:
                    wait_log(log, r'event=click_wire release [^\r\n]*held=1')
                send(conn, 'HB', 10, 0)
                if forward:
                    wait_log(log, r'event=click_wire release [^\r\n]*held=1')
                stop = struct.unpack('<Hii', receive())
                assert stop[0] == 12, stop
                send(conn, 'HB', 13, 0)
                try:
                    extra = receive()
                except (EOFError, ConnectionResetError):
                    pass
                else:
                    raise AssertionError(('unexpected client packet', extra.hex()))
            assert proc.wait(timeout=30) == 0
            verify(log, start, stop, toggle_held, repeat)
            if forward:
                wait_log(log, 'event=guide_blur present=0')
                wait_log(log, 'event=guide_refocus present=1')
                behind = float(wait_log(log, 'event=steep_orbit behind=' + NUMBER).group(1))
                assert behind > 0, ('camera crossed over pawn', behind)
            verify_pose(log, "Self", [SPAWN, stop[1:]])
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print('PASS: controller key injection, TCP start/explicit stop, possessed Pawn travel and rest')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run(forward=True)
    run(False)
    run(True, width=1680)
