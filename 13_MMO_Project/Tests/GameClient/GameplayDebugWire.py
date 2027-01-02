"""Controller F3 input and the possessed pawn's real line batch, over loopback."""
import csv
import math
import re
import socket
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send


def outlines():
    # Read the authored dimensions, not the staged client data or renderer.
    with (ROOT / 'GameData/Csv/Skill.csv').open(encoding='utf-8-sig', newline='') as f:
        rows = csv.reader(f)
        fields = next(row for row in rows if row[0] == '#Field')
        skills = {int(row[1]): dict(zip(fields, row)) for row in rows if row and not row[0]}
    shapes = {}
    for skill in range(1, 7):
        row = skills[skill]
        shape = row['AreaShape']
        if skill in (1, 6):
            assert shape == 'None' and (row['Targeting'] == 'Target' if skill == 1 else int(row['ProjectileSpeedCmPerSec']) > 0)
            continue
        assert shape == {2: 'Cone', 3: 'Rectangle', 4: 'Circle', 5: 'Circle'}[skill]
        # Cast packets point due north (+Y); the point anchor is 500 cm ahead.
        x = skill * 1000
        y = {'Caster': -50, 'Point': 450}[row['AreaAnchor']]
        def arc(degrees):
            a = math.radians(degrees)
            r = int(row['AreaRadiusCm'])
            return (x + r * math.cos(a), y + r * math.sin(a), 2)
        if shape == 'Circle':
            vertices = [arc(i * 360 / 48) for i in range(48)]
        elif shape == 'Cone':
            sweep = int(row['AreaAngleDeg'])
            vertices = [(x, y, 2)] + [arc(90 + sweep * (i / 16 - .5)) for i in range(17)]
        else:
            w, length = int(row['AreaWidthCm']) / 2, int(row['AreaLengthCm'])
            vertices = [(x + dx, y + dy, 2) for dx, dy in ((-w, 0), (w, 0), (w, length), (-w, length))]
        shapes[skill] = list(zip(vertices, vertices[1:] + vertices[:1]))
    return shapes


def check_edges(text, stage, expected):
    remaining = list(expected)
    for a, b in re.findall(rf'event=debug_edge stage={stage} a=(\S+) b=(\S+)', text):
        a, b = (tuple(map(float, p.split(':'))) for p in (a, b))
        # Three-decimal log coordinates; ignore batch order and edge winding only.
        for i, (u, v) in enumerate(remaining):
            if any(math.dist(a, p) <= .002 and math.dist(b, q) <= .002 for p, q in ((u, v), (v, u))):
                remaining.pop(i)
                break
        else:
            raise AssertionError(('unexpected red edge', stage, a, b))
    assert not remaining, ('missing red edges', stage, remaining[:2])


def run_path():
    """Forest: the green line follows the path around the obstacles, corner by corner."""
    out = ROOT / 'Build/Tests/GameplayDebugWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(dir=out)) / 'UE.log'
    print(log, flush=True)
    moves = []
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = [arg.replace('MMO.Test.WorldEntry', 'MMO.Test.WorldEntry,MMO.Test.GameplayDebug') for arg in command(listener, log)] + ['-GameplayDebugWire']
        with subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT) as proc:
            try:
                conn, _ = listener.accept()
                with conn:
                    conn.settimeout(60)
                    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                    send(conn, 'HBQI', 2, 0, 23, 2)
                    assert frame(conn) == struct.pack('<HIQ', 3, 2, 0)
                    send(conn, 'HBIQ', 4, 0, 2, 9000000001)
                    assert frame(conn) == struct.pack('<H', 5)
                    send(conn, 'HBQii', 6, 0, 9000000055, 0, 0)
                    while True:
                        try:
                            data = frame(conn)
                        except (EOFError, ConnectionResetError):
                            break
                        if data[:2] == struct.pack('<H', 12):
                            send(conn, 'HB', 13, 0)
                            continue
                        moves.append(struct.unpack('<Hiiii', data))
                        assert moves[-1][0] == 9, moves
                        send(conn, 'HB', 10, 0)
                assert proc.wait(timeout=30) == 0
            finally:
                if proc.poll() is None:
                    proc.kill()
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    for stage in (2, 5):
        lines = [tuple(map(float, m)) for m in re.findall(
            rf'event=debug_line stage={stage} green=1 origin=\d offset=\S+ level=1 end=([-\d.]+):([-\d.]+) start=([-\d.]+):([-\d.]+)', text)]
        assert len(lines) >= 2, (stage, lines)
        assert re.search(rf'event=debug_line stage={stage} green=1 origin=1', text), stage
        assert all(a[:2] == b[2:] for a, b in zip(lines, lines[1:])), ('broken line', lines)
        assert lines[0][:2] in [move[1:3] for move in moves], ('the current segment was not requested', lines[0], moves)
        print(f'stage {stage}: path {[line[:2] for line in lines]}')
    assert not re.search(r'event=debug_line stage=6 green=1', text), 'F3 off keeps the line'
    print('PASS forest path line', moves)


def run():
    out = ROOT / 'Build/Tests/GameplayDebugWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(dir=out)) / 'UE.log'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = [arg.replace('MMO.Test.WorldEntry', 'MMO.Test.WorldEntry,MMO.Test.GameplayDebug') for arg in command(listener, log)] + ['-GameplayDebugWire']
        with subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT) as proc:
            try:
                conn, _ = listener.accept()
                with conn:
                    conn.settimeout(30)
                    conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                    send(conn, 'HBQI', 2, 0, 23, 1)
                    assert frame(conn) == struct.pack('<HIQ', 3, 1, 0)
                    send(conn, 'HBIQ', 4, 0, 1, 9000000001)
                    assert frame(conn) == struct.pack('<H', 5)
                    for skill in range(1, 7):
                        caster = (skill << 32) + 55
                        send(conn, 'HBQiiBiiIHII', 7, 1, caster, 0, 0, 0, 0, 0, 1, ord('a'), 100, 100)
                        send(conn, 'HQIiiii', 18, caster, skill, 1000 * skill, -50, 1000 * skill, 450)
                    send(conn, 'HBQii', 6, 0, 9000000055, -121, 212)
                    for dest in [(4956, 212), (731, -4200)]:  # The navmesh ends 44 cm inside the floor.
                        move = struct.unpack('<Hiiii', frame(conn))
                        assert move[:3] == (9, *dest), move
                        if dest[0] == 731:
                            send(conn, 'HQii', 15, 9000000055, -2000, -300)
                        send(conn, 'HB', 10, 0)
                    assert struct.unpack('<Hii', frame(conn))[0] == 12
                    send(conn, 'HB', 13, 0)
                    # Shift the activation so a stale cast cannot mimic its flash.
                    send(conn, 'HQIiiii', 19, (2 << 32) + 55, 2, 2100, -50, 2100, 450)
                    send(conn, 'HQ', 8, (3 << 32) + 55)
                    try:
                        extra = frame(conn)
                    except (EOFError, ConnectionResetError):
                        pass
                    else:
                        raise AssertionError(('unexpected gameplay packet', extra.hex()))
                assert proc.wait(timeout=30) == 0
            finally:
                if proc.poll() is None:
                    proc.kill()
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    shapes = outlines()
    edges = sum(shapes.values(), [])
    check_edges(text, 2, edges)
    flash = [tuple((x + 100, y, z) for x, y, z in edge) for edge in shapes[2]]
    circles = shapes[4] + shapes[5]
    check_edges(text, 9, flash + circles)
    green = [0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0]
    full = len(edges)
    red = [0, 0, full, full, full, full, 0, full] + [len(flash + circles)] * 2 + [len(circles)] * 4
    summaries = [tuple(map(int, m)) for m in re.findall(r'event=debug_edges stage=(\d+) red=(\d+) total=(\d+)', text)]
    assert summaries == [(i, r, r + green[i]) for i, r in enumerate(red)], summaries
    counts = re.findall(r'event=debug_probe stage=(\d+) lines=(\d+) cursor=(\d)', text)
    assert counts == [(str(i), str(n), '1') for i, n in enumerate(green)], counts
    for i in (2, 3, 4, 5, 7):
        line = re.search(rf'event=debug_line stage={i} green=1 origin=1 offset=([\d.]+) level=1 end=([-\d.]+):([-\d.]+)', text)
        assert line, i
        z, x, y = map(float, line.groups())
        assert 0 < z <= 5 and (x, y) == ((4956, 212) if i < 4 else (731, -4200)), line.group()
    print('PASS local debug geometry and packet sequence')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    cases = {'shapes': run, 'path': run_path}
    for case in sys.argv[1:] or cases:
        cases[case]()
