"""가짜 서버의 이동 통지와 실제 UE 몬스터 및 선택 상자의 위치·방향을 대조한다."""
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log

ENTITY = 0x100000007


def scenario(conn, log):
    samples = Path(str(log) + '.positions.csv')
    cursor = 0
    actor = None

    def until(label, matches):
        nonlocal cursor, actor
        deadline = time.monotonic() + 5
        last = None
        while time.monotonic() < deadline:
            if samples.exists():
                # 쓰는 중인 마지막 줄은 다음에 읽는다. 이전 단계에서 확인한 표본은 다시 쓰지 않는다.
                rows = samples.read_text(encoding='utf-8').split('\n')[:-1]
                for row in rows[cursor:]:
                    cursor += 1
                    entity, instance, x_cm, y_cm, yaw_deg, box_yaw_deg, hp = row.split(',')
                    assert int(entity) == ENTITY and actor in (None, instance), row
                    actor = instance
                    assert float(yaw_deg) == float(box_yaw_deg), row
                    last = float(x_cm), float(y_cm), float(yaw_deg), int(hp)
                    if matches(*last):
                        print(label, last, flush=True)
                        return
            time.sleep(.01)
        raise AssertionError((label, last))

    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(conn, 'HBQI', 2, 0, 23, 1)
    assert frame(conn) == struct.pack('<HIQ', 3, 1, 0)
    send(conn, 'HBIQ', 4, 0, 1, 9000000001)
    assert frame(conn) == struct.pack('<H', 5)
    send(conn, 'HBQii', 6, 0, 23, 0, 0)
    send(conn, 'HBQiiBiiIII', 7, 2, ENTITY, -120, -80, 0, 0, 0, 1, 50, 50)
    until('spawn', lambda x_cm, y_cm, yaw_deg, hp: (x_cm, y_cm, yaw_deg, hp) == (-120, -80, 0, 50))

    send(conn, 'HHQiiii', 23, 1, ENTITY, -120, -80, -120, 120)
    until('moving', lambda x_cm, y_cm, yaw_deg, hp: x_cm == -120 and -80 < y_cm < 120 and yaw_deg == 90)
    until('arrival', lambda x_cm, y_cm, yaw_deg, hp: (x_cm, y_cm, yaw_deg) == (-120, 120, 90))
    send(conn, 'HHQiiii', 23, 1, ENTITY, -120, 120, -120, -900)
    until('turn', lambda x_cm, y_cm, yaw_deg, hp: x_cm == -120 and -900 < y_cm < 120 and yaw_deg == -90)
    send(conn, 'HQii', 14, ENTITY, 240, 40)
    until('correcting', lambda x_cm, y_cm, yaw_deg, hp: -120 < x_cm < 240 and yaw_deg == -90)
    until('stop', lambda x_cm, y_cm, yaw_deg, hp: (x_cm, y_cm, yaw_deg) == (240, 40, -90))

    send(conn, 'HQ', 8, ENTITY)
    wait_log(log, f'event=nearby_monster_despawned id={ENTITY}')
    cursor = samples.read_bytes().count(b'\n')
    actor = None
    send(conn, 'HBQiiBiiIII', 7, 2, ENTITY, 50, -70, 0, 0, 0, 2, 150, 150)
    until('respawn', lambda x_cm, y_cm, yaw_deg, hp: (x_cm, y_cm, yaw_deg, hp) == (50, -70, 0, 150))
    try:
        extra = frame(conn)
    except (EOFError, ConnectionResetError):
        return
    raise AssertionError(('unexpected client request', extra.hex()))


def run():
    out = ROOT / 'Build/Tests/MonsterMovementWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=out)) / 'UE.log'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        args = command(listener, log)
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.MonsterMovement'
        args[args.index('-seconds=8')] = '-seconds=12'
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(30)
                scenario(conn, log)
            assert proc.wait(timeout=30) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    print('PASS monster movement over TCP')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
