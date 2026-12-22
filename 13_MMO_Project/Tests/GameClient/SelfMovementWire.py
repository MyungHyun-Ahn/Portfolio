"""A controlled TCP peer; requests come from the native GameClient."""
from WorldEntryWire import ROOT, frame, send
import os
import socket
import struct
import subprocess


def expect(conn, fmt, *values):
    actual = frame(conn)
    assert actual == struct.pack('<' + fmt, *values), actual.hex()
    print('wire', actual.hex(), flush=True)


with socket.socket() as listener:
    listener.bind(('127.0.0.1', 0))
    listener.listen(1)
    listener.settimeout(8)
    with subprocess.Popen([ROOT / 'Build/Tests/SelfMovement/SelfMovementTests.exe'],
                          env=dict(os.environ, TEST_PORT=str(listener.getsockname()[1]))) as proc:
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(8)
                assert frame(conn).endswith('407'.encode('utf-16le'))
                send(conn, 'HBQI', 2, 0, 23, 7)
                expect(conn, 'HIQ', 3, 7, 0)
                send(conn, 'HBIQ', 4, 0, 7, 9000000001)
                expect(conn, 'H', 5)
                nearby = 0x100000007
                def spawn(entity, x, y, moving, dx, dy):
                    send(conn, 'HBQiiBiiI2s', 7, 1, entity, x, y, moving, dx, dy, 1, b'N\0')

                spawn(nearby, 1, 4, 0, 80, 70)
                spawn(7, 8, 3, 1, 8, 18)
                send(conn, 'HHQiiii', 23, 1, nearby, -30, 17, 5, 17)
                send(conn, 'HBQii', 6, 0, 9000000055, -5, 2)
                # Start -> stop twice: stale start sync in both branches. Only
                # the second stop receives a correction of its own before Res.
                entity = 9000000055
                for correct_stop, x in ((False, -5), (True, 5)):
                    expect(conn, 'Hiiii', 9, 65, 2, x, 2)
                    expect(conn, 'Hii', 12, x + 10, 2)
                    if not correct_stop:
                        send(conn, 'HQii', 14, nearby, -11, -9)
                        send(conn, 'HQ', 8, 7)
                        send(conn, 'HHQiiii', 23, 1, 7, 0, 0, 1, 1)
                        send(conn, 'HQii', 14, 7, 10, 10)
                        # 모순 통지: 퇴장한 객체의 재퇴장, 이미 보이는 객체의 재입장(같은 정지 좌표라 이후 상태는 같다).
                        send(conn, 'HQ', 8, 7)
                        spawn(nearby, -11, -9, 0, -11, -9)
                        # 스킬 효과(지속 범위 3, 투사체 4)의 입장과 퇴장은 모순 통지가 아니다.
                        send(conn, 'HBQiiBiiQIii', 7, 3, 9200000001, 0, 0, 0, 0, 0, entity, 4, 0, 0)
                        send(conn, 'HBQiiBiiQI', 7, 4, 9200000002, 0, 0, 1, 500, 0, entity, 6)
                        send(conn, 'HQ', 8, 9200000001)
                        send(conn, 'HQ', 8, 9200000002)
                        send(conn, 'HQii', 15, nearby, 1, 1)  # 다른 개체 대상 보정은 훅을 부르지 않는다.
                    send(conn, 'HQii', 15, entity, -70, 40)
                    send(conn, 'HB', 10, 0)
                    if correct_stop:
                        send(conn, 'HQii', 15, entity, 20, -8)
                    send(conn, 'HB', 13, 0)

                # The native client steps to arrival before pumping these replies.
                expect(conn, 'Hiiii', 9, 30, -8, 20, -8)
                send(conn, 'HQii', 15, entity, 10, -8)
                send(conn, 'HB', 10, 0)

                # A newer click replaces the first while its response is outstanding.
                expect(conn, 'Hiiii', 9, 80, -8, 30, -8)
                expect(conn, 'Hiiii', 9, 40, 22, 40, -8)
                send(conn, 'HQii', 15, entity, -60, -50)
                send(conn, 'HB', 10, 1)  # 이전 요청의 거절은 새 이동을 취소하지 않는다.
                send(conn, 'HB', 10, 0)
                expect(conn, 'Hiiii', 9, 0, 22, 40, 22)
                send(conn, 'HQii', 15, entity, 18, 12)
                send(conn, 'HB', 10, 1)
                # 거절 처리로 정지 요청을 보내지 않는다. 다음 패킷은 새 클릭이다.
                expect(conn, 'Hiiii', 9, 0, 22, 18, 12)
                # Close with that final request still pending.
            assert proc.wait(timeout=8) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
print('PASS native self movement')
