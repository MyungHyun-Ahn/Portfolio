"""UE automatic revival over one TCP connection: a player that died in the field asks once, then opens the town level and enters it alive.

Run from the checkout after building MMO_ClientEditor (UE_EDITOR may override the exe).
"""
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log

SELF = 9000000055
MONSTER = 9100000001
# GlobalKey의 자동 부활 시간(초)이다.
AUTO_REVIVE_SECONDS = 15


def enter(conn, log, map_id, x_cm, y_cm):
    """승인받은 맵의 레벨이 준비되면 UE가 완료 요청을 보낸다. 본인은 가득 찬 체력으로 들어온다."""
    assert frame(conn) == struct.pack('<H', 5)
    send(conn, 'HII', 25, 100, 100)
    send(conn, 'HBQii', 6, 0, SELF, x_cm, y_cm)
    wait_log(log, rf'event=self_spawned id={SELF} x={x_cm} y={y_cm}')


def run():
    assert __debug__
    out = ROOT / 'Build/Tests/ReviveWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=out)) / 'UE.log'
    print('UE evidence:', log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = command(listener, log)
        cmd[cmd.index('-seconds=8')] = '-seconds=30'
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(45)
                login = frame(conn)
                assert login[:2] == b'\x01\x00', login.hex()
                send(conn, 'HBQI', 2, 0, 23, 2)
                assert frame(conn) == struct.pack('<HIQ', 3, 2, 0)
                send(conn, 'HBIQ', 4, 0, 2, 9000000002)
                enter(conn, log, 2, 100, -100)

                # 필드에서 몬스터에게 물려 죽는다.
                send(conn, 'HBQiiBiiIII', 7, 2, MONSTER, 200, -100, 0, 0, 0, 1, 50, 50)
                died = time.monotonic()
                send(conn, 'HQIIHQII', 20, MONSTER, 0, 100001, 1, SELF, 100, 0)
                # 부활 화면이 없어도 시간이 되면 마을 부활을 요청한다.
                assert frame(conn) == struct.pack('<HB', 26, 0)
                assert time.monotonic() - died >= AUTO_REVIVE_SECONDS, time.monotonic() - died
                send(conn, 'HBIQii', 27, 0, 1, 9000000001, 0, 0)
                enter(conn, log, 1, 0, 0)
                # 살아난 뒤에는 더 요청하지 않고, UE가 시험 시간을 채우고 끝낸다.
                try:
                    extra = frame(conn)
                except (EOFError, ConnectionResetError):
                    extra = None
                assert extra is None, extra.hex()
            assert proc.wait(timeout=60) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    assert 'event=world_travel_requested map=2 instance=9000000002 package=/Game/Maps/Lvl_HyenaForest' in text
    assert 'event=world_travel_requested map=1 instance=9000000001 package=/Game/Maps/Lvl_FlatTest' in text
    assert text.count('event=world_ready') == 2 and text.count('event=self_spawned') == 2, text[-3000:]
    # 맵 이동을 따로 요청하지 않는다. 떠난 필드의 몬스터는 지운다.
    assert 'event=world_move_requested' not in text
    assert text.count('event=nearby_monster_spawned') == 1
    print('PASS: a dead player asks for a revival once after the automatic delay and enters the town level alive')


if __name__ == '__main__':
    run()
