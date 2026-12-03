"""Headless UE game input + real TCP. Does not exercise Slate or a physical mouse."""
import math
from pathlib import Path
import re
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


def verify(log, start, stop):
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    press = re.findall(rf'event=click_wire press pawn=(\d+) entity=(\d+) x={NUMBER} y={NUMBER} hitX={NUMBER} hitY={NUMBER}', text)
    assert len(press) == 1, press
    obj, entity, x, y, hx, hy = press[0]
    assert int(entity) == ENTITY and (float(x), float(y)) == SPAWN, press
    target = start[1:3]
    assert start[0] == 9 and start[3:] == SPAWN, start
    assert max(abs(v - float(h)) for v, h in zip(target, (hx, hy))) <= 1, (start, press)
    assert stop[0] == 12, stop
    events = re.findall(r'event=click_wire (release|stop|settled) ' + POS, text)
    assert [e[0] for e in events] == ['release', 'stop'] + ['settled'] * 4, events
    assert all(e[1] == obj for e in events), events
    positions = [(float(e[2]), float(e[3])) for e in events]
    # Release must leave the Pawn travelling. Explicit stop must freeze that same
    # Pawn at its wire coordinate, short of the destination, over multiple ticks.
    distances = [math.dist(p, target) for p in (SPAWN, *positions[:2], stop[1:])]
    assert distances[0] > distances[1] + 10 and distances[1] > distances[2] + 10, distances
    assert distances[3] > 10 and all(math.dist(p, stop[1:]) <= 1 for p in positions[2:]), (events, stop)


def run():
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
        cmd[cmd.index('-ExecCmds=MMO.Test.WorldEntry')] += ',MMO.Test.ClickMovement'
        # On Windows RenderOffScreen selects UE's NullApplication (virtual cursor).
        cmd.remove('-nullrhi')  # The cursor trace needs a projected scene view, not visible pixels.
        cmd += ['-ClickMovementWire', '-RenderOffScreen', '-d3d11', '-AllowSoftwareRendering',
                '-windowed', '-ResX=1280', '-ResY=720']
        cmd.append("-PoseWire")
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
                send(conn, 'HBQii', 6, 0, ENTITY, *SPAWN)
                wait_log(log, 'event=click_wire press ')
                start = struct.unpack('<Hiiii', receive())
                assert start[0] == 9, start
                # Hold the first reply across multiple held-repeat intervals. Any
                # repeat while pending, or extra start/stop on release, fails the
                # exact packet stream (including after the explicit stop).
                wait_log(log, r'event=click_wire release [^\r\n]*held=1')
                send(conn, 'HB', 10, 0)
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
            verify(log, start, stop)
            verify_pose(log, "Self", [SPAWN, stop[1:]])
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print('PASS: controller key injection, TCP start/explicit stop, possessed Pawn travel and rest')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
