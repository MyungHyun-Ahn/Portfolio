"""Headless UE actor transforms over TCP; reuses MMO.Test.WorldEntry's change-only observer."""
import re
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

from LocomotionPose import verify_pose
from WorldEntryWire import ROOT, command, frame, send

MAP = 1
REMOTE, CONTROL, SELF = 0x100000007, 0x200000007, 9000000055
SAMPLE = re.compile(r'event=nearby_wire owner=(\d+) world=([0-9A-Fa-f]{32}) failed=(\d) pawns=(\d+) self=(\d+) xy=([^ ]+) rows=\[([^\]]*)\]')


def scenario(conn, log):
    cursor = 0
    world = pawn = actor = control = None
    completed = despawned = False
    last = None

    def until(label, predicate):
        nonlocal cursor, world, pawn, actor, control, last
        deadline = time.monotonic() + 4
        while time.monotonic() < deadline:
            samples = list(SAMPLE.finditer(log.read_text(encoding='utf-8-sig', errors='replace')))
            while cursor < len(samples):
                m = samples[cursor]
                cursor += 1
                owner, ticket, failed, count, obj, xy, rows = m.groups()
                last = m.group()
                assert world in (None, (owner, ticket)) and failed == '0', last
                world = owner, ticket
                if obj != '0':
                    assert completed and pawn in (None, obj) and count == '1' and xy == '-121:212', last
                    pawn = obj
                else:
                    assert pawn is None and count == '0', last
                remote = fence = None
                for row in filter(None, rows.split(',')):
                    ident, x, y, name = row.split(':')
                    if name == 'Remote':
                        assert not despawned and remote is None and actor in (None, ident), last
                        actor, remote = ident, (float(x), float(y))
                    else:
                        assert name.startswith('Fence') and control in (None, ident) and fence is None, last
                        assert ident != actor and (x, y) == ('-411', '312'), last
                        control, fence = ident, name
                if actor and not despawned and label != 'despawn':
                    assert remote is not None, last
                if predicate(remote, fence):
                    print(label, last, flush=True)
                    return remote
            time.sleep(.01)
        raise AssertionError(f'{label}: no matching actor sample; last={last}')

    def spawn(entity, x, y, moving, dx, dy, name):
        raw = name.encode('utf-16le')
        send(conn, f'HBQiiBiiI{len(raw)}sII', 7, 1, entity, x, y, moving, dx, dy, len(raw)//2, raw, 100, 100)

    def fence(name):
        spawn(CONTROL, -411, 312, 0, 0, 0, name)

    def stable(position, marker):
        # The ticker logs changes only. A second real actor forces a fresh sample
        # after multiple simulation steps; inspect every intervening change too.
        time.sleep(.4)
        fence(marker)
        def check(remote, seen):
            assert remote == position, (marker, remote, position)
            return seen == marker
        until(marker, check)

    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(conn, 'HBQI', 2, 0, 23, MAP)
    assert frame(conn) == struct.pack('<HIQ', 3, MAP, 0)
    send(conn, 'HBIQ', 4, 0, MAP, 9000000001)
    assert frame(conn) == struct.pack('<H', 5)
    until('empty before completion', lambda r, f: r is None and f is None)
    spawn(REMOTE, -900, 40, 1, 3000, 40, 'Remote')
    first = until('moving spawn', lambda r, f: r and -900 <= r[0] < 3000 and r[1] == 40)
    assert first is not None
    until('pre-completion displacement', lambda r, f: first[0] < r[0] < 3000 and r[1] == 40)
    completed = True
    send(conn, 'HBQii', 6, 0, SELF, -121, 212)
    until('self possessed', lambda r, f: pawn is not None)

    send(conn, 'HHQiiii', 23, 1, REMOTE, 140, -700, 140, 3000)
    first = until('start', lambda r, f: r[0] == 140 and -700 <= r[1] < 3000)
    assert first is not None
    until('start displacement', lambda r, f: r[0] == 140 and first[1] < r[1] < 3000)
    send(conn, 'HHQiiii', 23, 1, REMOTE, 380, -230, -3000, -230)
    first = until('retarget', lambda r, f: r[1] == -230 and -3000 < r[0] <= 380)
    assert first is not None
    until('retarget displacement', lambda r, f: r[1] == -230 and -3000 < r[0] < first[0])
    send(conn, 'HQii', 14, REMOTE, -347, 91)
    until('authoritative stop', lambda r, f: r == (-347, 91))
    stable((-347, 91), 'FenceStop')
    send(conn, 'HHQiiii', 23, 1, REMOTE, -347, 91, -247, 91)
    until('arrival', lambda r, f: r == (-247, 91))
    stable((-247, 91), 'FenceArrival')

    # 걷다가 죽으면 피격이 먼저 오고 정지 좌표가 뒤따른다. 제자리 부활은 체력만 보낸다.
    send(conn, 'HHQiiii', 23, 1, REMOTE, -247, 91, 3000, 91)
    until('walking before death', lambda r, f: -247 < r[0] < 3000 and r[1] == 91)
    send(conn, 'HQIIHQII', 20, 57, 0, 100001, 1, REMOTE, 100, 0)
    send(conn, 'HQii', 14, REMOTE, -207, 91)
    until('stop after death', lambda r, f: r == (-207, 91))
    stable((-207, 91), 'FenceDead')
    send(conn, 'HQI', 24, REMOTE, 100)
    stable((-207, 91), 'FenceRevived')
    send(conn, 'HQ', 8, REMOTE)
    until('despawn', lambda r, f: r is None and f == 'FenceRevived')
    despawned = True
    send(conn, 'HHQiiii', 23, 1, REMOTE, -411, 312, 100, 100)
    send(conn, 'HQii', 14, REMOTE, -555, -222)
    send(conn, 'HQ', 8, REMOTE)
    stable(None, 'FenceUnknown')
    try:
        extra = frame(conn)
    except (EOFError, ConnectionResetError):
        pass
    else:
        raise AssertionError(('unexpected client request', extra.hex()))
    assert len(SAMPLE.findall(log.read_text(encoding='utf-8-sig', errors='replace'))) == cursor, 'scene changed after final fence'


def run():
    out = ROOT / 'Build/Tests/NearbyMovementWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=out)) / 'UE.log'
    print('UE evidence:', log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(60)
        # 매 프레임 자세 로그를 줄마다 디스크에 flush하면 로그가 실제 시간보다 몇 초씩 늦어져 시나리오 대기가 시간 초과된다.
        cmd = [arg for arg in command(listener, log) if not arg.startswith('-seconds=') and arg != '-forcelogflush']
        cmd += ['-NearbyWire', '-seconds=25', '-FPS=60']
        cmd.append("-PoseWire")
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(35)
                scenario(conn, log)
            assert proc.wait(timeout=30) == 0
            verify_pose(log, "Remote", [(-347, 91), (-247, 91), (-207, 91)])
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print('PASS nearby actor movement over TCP')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
