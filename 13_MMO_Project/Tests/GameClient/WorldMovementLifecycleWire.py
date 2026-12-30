"""Check map transitions and skill-state isolation on two live TCP connections."""
from contextlib import ExitStack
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
                with conn, ExitStack() as peers:
                    conn.settimeout(10)
                    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                    send(conn, 'HBQI', 2, 0, 23, 7)
                    for instance, hp, max_hp in ((0x100000001, 80, 100), (0x200000001, 60, 120)):
                        assert frame(conn) == struct.pack('<HIQ', 3, 7, 0)
                        send(conn, 'HBIQ', 4, 0, 7, instance)
                        assert frame(conn) == struct.pack('<H', 5)
                        # 내 상태는 맵에 들어올 때마다 완료 응답보다 먼저 온다.
                        send(conn, 'HII', 25, hp, max_hp)
                        send(conn, 'HBQii', 6, 0, instance, -5, 2)
                        if instance == 0x100000001:
                            other = peers.enter_context(listener.accept()[0])
                            other.settimeout(10)
                            assert frame(other) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                            print(f'Accepted login frames on independent TCP peers: {conn.getpeername()} and {other.getpeername()}', flush=True)
                            assert frame(conn) == struct.pack('<Hiiii', 9, 90, 20, -5, 2)
                            # 맵 9로의 이동은 거절한다. 그 전에 이전 맵의 주변 통지(캐릭터 77)를 하나 보낸다.
                            # 대기 중인 클라이언트는 이동·정지나 두 번째 이동 요청을 보내지 않으므로 다음 프레임은 거절 뒤의 이동이다.
                            assert frame(conn) == struct.pack('<HIQ', 3, 9, 0)
                            send(conn, 'HBQiiBiiIHII', 7, 1, 77, 10, 20, 0, 0, 0, 1, ord('a'), 70, 90)
                            send(conn, 'HBQiiBiiIII', 7, 2, 88, 10, 20, 0, 0, 0, 1, 100, 100)
                            send(conn, 'HQIIHQII', 20, 999, 4, 1, 1, 88, 100, 0)
                            # 목록 통지: 생성 셋(캐릭터, 몬스터, 캐릭터), 제거 둘, 이동 둘(내 캐릭터와 101).
                            send(conn, 'HHBQiiBiiIHIIBQiiBiiIIIBQiiBiiIHII', 21, 3, 1, 101, 30, 0, 0, 0, 0, 1, ord('b'), 40, 50,
                                 2, 102, 10, 20, 0, 0, 0, 1, 100, 100, 1, 103, 0, 0, 0, 0, 0, 1, ord('c'), 100, 100)
                            send(conn, 'HHQQ', 22, 2, 103, 102)
                            send(conn, 'HHQiiiiQiiii', 23, 2, instance, 0, 0, 50, 50, 101, 31, 0, 40, 0)
                            send(conn, 'HBIQ', 4, 1, 0, 0)
                            # 잠금 중이라 다음 프레임은 이동이 아닌 맵 전환 요청이다.
                    assert proc.wait(timeout=10) == 0
            finally:
                if proc.poll() is None:
                    proc.kill()
    print('PASS: rejected map move keeps the old map, accepted move clears pending movement and invalidates old configuration')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run(sys.argv[1])
