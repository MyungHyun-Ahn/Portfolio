"""Headless UE game input + real TCP. Does not exercise Slate or a physical mouse."""
import configparser
import math
from pathlib import Path
import re
import select
import socket
import struct
import subprocess
import sys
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


def verify(log, start, stop, repeat=None):
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    press = re.findall(rf'event=click_wire press pawn=(\d+) entity=(\d+) x={NUMBER} y={NUMBER} hitX={NUMBER} hitY={NUMBER}', text)
    assert len(press) == 1, press
    obj, entity, x, y, hx, hy = press[0]
    assert int(entity) == ENTITY and (float(x), float(y)) == SPAWN, press
    target = start[1:3]
    assert start[0] == 9 and start[3:] == SPAWN, start
    origin = SPAWN
    assert math.dist(target, (float(hx), float(hy))) <= 2, (start, press)
    assert math.dist(origin, target) > 500, start
    held = re.search('event=held_input held=1 mesh=' + NUMBER, text)
    heading = math.degrees(math.atan2(target[1] - origin[1], target[0] - origin[0]))
    assert held and angle_error(float(held[1]) + 90, heading) < 1, (start, held)
    if repeat is not None:
        sample = re.search('event=held_target x=' + NUMBER + ' y=' + NUMBER + ' hitX=' + NUMBER + ' hitY=' + NUMBER, text)
        px, py, hx, hy = map(float, sample.groups())
        assert math.dist(repeat[3:], (px, py)) <= 2 and math.dist(target, repeat[3:]) <= 2, repeat
        assert math.dist(repeat[1:3], (hx, hy)) <= 2 and math.dist(repeat[1:3], target) > 500, repeat
        target, origin = repeat[1:3], repeat[3:]

    assert stop[0] == 12, stop
    # World mesh yaw includes Manny's -90 degree forward offset. Use observed travel.
    travel_yaw = math.degrees(math.atan2(stop[2] - origin[1], stop[1] - origin[0])) - 90
    facing = re.findall(r'event=click_wire (?:release|settled) [^\r\n]*mesh=' + NUMBER, text)
    assert len(facing) == 5, facing
    assert all(abs((float(yaw) - travel_yaw + 180) % 360 - 180) < 1 for yaw in facing), (travel_yaw, facing)
    events = re.findall(r'event=click_wire (release|stop|settled) ' + POS, text)
    assert [e[0] for e in events] == ['release', 'stop'] + ['settled'] * 4, events
    assert all(e[1] == obj for e in events), events
    positions = [(float(e[2]), float(e[3])) for e in events]
    # Release must leave the Pawn travelling. Explicit stop must freeze that same
    # Pawn at its wire coordinate, short of the destination, over multiple ticks.
    distances = [math.dist(p, target) for p in (origin, *positions[:2], stop[1:])]
    assert distances[0] > distances[1] + 10 and distances[1] > distances[2] + 10, distances
    assert distances[3] > 10 and all(math.dist(p, stop[1:]) <= 1 for p in positions[2:]), (events, stop)


def verify_view(log):
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    triple = ':'.join([NUMBER] * 3)
    rows = re.findall(r'event=fixed_view phase=(\w+) xy=' + NUMBER + ':' + NUMBER + ' center=' + NUMBER
                      + ' offset=' + triple + ' angle=' + triple + r' cursor=(\d) guide=(\d) combat=(\d) map=(\d) unlocked=(\d) play=(\d)', text)
    assert [r[0] for r in rows] == ['rest'] * 11 + ['moving', 'moving_input', 'release', 'settled'], rows
    offset = tuple(map(float, rows[0][4:7]))
    angles = tuple(map(float, rows[0][7:10]))
    config = configparser.ConfigParser(strict=False, interpolation=None)
    config.read(ROOT / 'Client/MMO_Client/Config/DefaultGame.ini', encoding='utf-8-sig')
    camera = config['/Script/MMO_Client.MMOPlayerControlSettings']
    expected = (camera.getfloat('CameraYaw'), camera.getfloat('CameraPitch'), 0)
    assert all(angle_error(a, b) < .05 for a, b in zip(angles, expected)), (angles, expected)
    assert abs(math.hypot(*offset) - camera.getfloat('CameraDistanceCm')) <= 2, offset
    for phase, x, y, center, dx, dy, dz, yaw, pitch, roll, *ui in rows:
        assert ui == ['1', '0', '1', '1', '1', '1'], (phase, ui)
        assert 0 <= float(center) <= 3, (phase, center)
        assert math.dist(tuple(map(float, (dx, dy, dz))), offset) <= 10, (phase, dx, dy, dz, offset)
        assert all(angle_error(float(a), b) < .05 for a, b in zip((yaw, pitch, roll), angles)), (phase, yaw, pitch, roll)
    positions = [tuple(map(float, r[1:3])) for r in rows]
    assert positions[:11] == [SPAWN] * 11 and math.dist(positions[11], SPAWN) > 10
    assert math.dist(positions[11], positions[12]) > 10, positions
    pose = re.findall('event=rest_pose root=' + triple + ' mesh=' + NUMBER, text)
    assert len(pose) == 11 and all(row == pose[0] for row in pose), pose
    assert all(abs(float(v)) < .05 for v in pose[0][1:3]), pose[0]


def run(loading_focus=False, retarget=False, width=1280):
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
        cmd += ['-ClickMovementWire', '-logflushinterval=0.1', '-RenderOffScreen', '-d3d11', '-AllowSoftwareRendering',
                '-windowed', '-ForceRes', f'-ResX={width}', '-ResY=720']
        permit = log.with_name("allow-click")
        cmd += ["-PoseWire", f"-ClickPermit={permit.as_posix()}"]
        cmd[cmd.index('-seconds=8')] = '-seconds=18'
        if retarget:
            cmd.append('-RetargetHeld')
        if loading_focus:
            cmd.append('-LoadingFocusTest')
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
                if loading_focus:
                    wait_log(log, 'event=loading_focus lost')
                send(conn, 'HBQii', 6, 0, ENTITY, *SPAWN)
                if loading_focus:
                    away = wait_log(log, r'event=loading_focus possessed cursor=(\d) blocked=1').group(1)
                    assert away == '1', 'cursor hidden while unfocused'
                ready = wait_log(log, r'event=click_wire ready controller=\w+ cursor=(\d)').group(1)
                assert ready == '1', ('first possession must show cursor', ready)
                wait_log(log, 'event=rest_inputs_done')
                projection = wait_log(log, r'event=self_frame size=(\d+)x(\d+) projected=(\d) bounds=' + ':'.join([NUMBER] * 4))
                w, h, projected, left, top, right, bottom = map(float, projection.groups())
                print('default framing:', projection.group(), flush=True)
                assert (w, h, projected) == (width, 720, 1), projection.group()
                assert .08 <= left < right <= .92 and .08 <= top < bottom <= .92, projection.group()
                assert not select.select([conn], [], [], 0.25)[0], 'mouse or Ctrl sent a packet'
                permit.write_text("allow\n", encoding="ascii")
                if retarget:
                    wait_log(log, 'event=missing_floor held=1')
                    assert not select.select([conn], [], [], 0.25)[0], 'no-floor press/hold sent a packet'
                    permit.with_suffix('.floor').touch()
                wait_log(log, 'event=click_wire press ')
                start = struct.unpack('<Hiiii', receive())
                assert start[0] == 9, start
                # Hold the first reply across multiple held-repeat intervals. Any
                # repeat while pending, or extra start/stop on release, fails the
                # exact packet stream (including after the explicit stop).
                repeat = None
                if retarget:
                    wait_log(log, 'event=held_target ')
                    assert not select.select([conn], [], [], 0)[0], 'repeated before ACK'
                    send(conn, 'HB', 10, 0)
                    repeat = struct.unpack('<Hiiii', receive())
                    assert repeat[0] == 9, repeat
                    permit.with_suffix('.blur').touch()
                    wait_log(log, 'event=held_blur held=1')
                    send(conn, 'HB', 10, 0)
                    assert not select.select([conn], [], [], .25)[0], 'continued holding after blur'
                    permit.with_suffix('.restore').touch()
                wait_log(log, r'event=click_wire release [^\r\n]*held=1')
                if not retarget:
                    send(conn, 'HB', 10, 0)
                stop = struct.unpack('<Hii', receive())
                assert stop[0] == 12, stop
                send(conn, 'HB', 13, 0)
                # Keep checking for stray frames through the end of the 18-second UE run.
                conn.settimeout(30)
                try:
                    extra = receive()
                except (EOFError, ConnectionResetError):
                    pass
                else:
                    raise AssertionError(('unexpected client packet', extra.hex()))
            assert proc.wait(timeout=30) == 0
            verify(log, start, stop, repeat)
            verify_view(log)
            verify_pose(log, "Self", [SPAWN, stop[1:]])
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print('PASS: controller key injection, TCP start/explicit stop, possessed Pawn travel and rest')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    cases = {'retarget': {'retarget': True}, 'press': {}, 'loading_focus': {'loading_focus': True, 'width': 1680}}
    for case in sys.argv[1:] or cases:
        run(**cases[case])
