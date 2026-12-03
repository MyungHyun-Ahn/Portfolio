"""Fixture-only second world request, using real native packet dispatch on one TCP connection."""
import os
import socket
import struct
import subprocess
import sys

from WorldEntryWire import frame, send


def run(executable):
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(10)
        with subprocess.Popen([executable], env=dict(os.environ, TEST_PORT=str(listener.getsockname()[1]))) as proc:
            try:
                conn, _ = listener.accept()
                with conn:
                    conn.settimeout(10)
                    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                    send(conn, 'HBQI', 2, 0, 23, 7)
                    for instance in (0x100000001, 0x200000001):
                        assert frame(conn) == struct.pack('<HIQ', 3, 7, 0)
                        send(conn, 'HBIQ', 4, 0, 7, instance)
                        assert frame(conn) == struct.pack('<H', 5)
                        send(conn, 'HBQii', 6, 0, instance, -5, 2)
                        if instance == 0x100000001:
                            assert frame(conn) == struct.pack('<Hiiii', 9, 90, 20, -5, 2)
                    assert proc.wait(timeout=10) == 0
            finally:
                if proc.poll() is None:
                    proc.kill()
    print('PASS: new instance clears pending movement and invalidates old configuration')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run(sys.argv[1])
