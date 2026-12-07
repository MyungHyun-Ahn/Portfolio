"""Controller F3 input and the possessed pawn's real line batch, over loopback."""
import re
import socket
import struct
import subprocess
import tempfile
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send


def run():
    out = ROOT / 'Build/Tests/GameplayDebugWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(dir=out)) / 'UE.log'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = [arg.replace('MMO.Test.WorldEntry', 'MMO.Test.WorldEntry,MMO.Test.GameplayDebug') for arg in command(listener, log)]
        with subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT) as proc:
            try:
                conn, _ = listener.accept()
                with conn:
                    conn.settimeout(30)
                    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                    send(conn, 'HBQI', 2, 0, 23, 1)
                    assert frame(conn) == struct.pack('<HIQ', 3, 1, 0)
                    send(conn, 'HBIQ', 4, 0, 1, 9000000001)
                    assert frame(conn) == struct.pack('<H', 5)
                    send(conn, 'HBQii', 6, 0, 9000000055, -121, 212)
                    for dest in [(5000, 212), (731, -4200)]:
                        move = struct.unpack('<Hiiii', frame(conn))
                        assert move[:3] == (9, *dest), move
                        if dest[0] == 731:
                            send(conn, 'HQii', 15, 9000000055, -2000, -300)
                        send(conn, 'HB', 10, 0)
                    assert struct.unpack('<Hii', frame(conn))[0] == 12
                    send(conn, 'HB', 13, 0)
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
    counts = re.findall(r'event=debug_probe stage=(\d+) lines=(\d+)', text)
    assert counts == [(str(i), str(n)) for i, n in enumerate([0, 0, 1, 1, 1, 1, 0, 1, 0])], counts
    for i in (2, 3, 4, 5, 7):
        line = re.search(rf'event=debug_line stage={i} green=1 origin=1 offset=([\d.]+) level=1 end=([-\d.]+):([-\d.]+)', text)
        assert line, i
        z, x, y = map(float, line.groups())
        assert 0 < z <= 5 and (x, y) == ((5000, 212) if i < 4 else (731, -4200)), line.group()
    print('PASS local debug geometry and packet sequence')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
