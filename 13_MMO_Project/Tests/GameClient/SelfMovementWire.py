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


def ring():
    """3x3 cells of 1000 cm without the middle one. Same layout as GameData/NavMesh (MMOExportNavMeshCommandlet.h)."""
    cells = [(c, r) for r in range(3) for c in range(3) if (c, r) != (1, 1)]
    vertices, body, links = [], [], 0
    for c, r in cells:
        corners = [((c + dx) * 1000, (r + dy) * 1000) for dx, dy in ((0, 0), (1, 0), (1, 1), (0, 1))]
        first = len(vertices)
        vertices += corners
        # Edge i runs from corner i to corner i + 1: bottom, right, top, left.
        near = [(cells.index((c + dx, r + dy)), *corners[i], *corners[(i + 1) % 4])
                for i, (dx, dy) in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0))) if (c + dx, r + dy) in cells]
        body += [4, *range(first, first + 4), len(near), *(value for link in near for value in link)]
        links += len(near)
    values = [0x56414E4D, 1, 7, len(vertices), len(cells), links, *(v for vertex in vertices for v in vertex), *body]
    return struct.pack(f'<{len(values)}i', *values)


def path(conn):
    """The peer of CheckPath: every segment starts where the previous one ended."""
    entity = 9000000055

    def move(x, y, from_x, from_y, result=0, sync=None):
        expect(conn, 'Hiiii', 9, x, y, from_x, from_y)
        if sync:
            send(conn, 'HQii', 15, entity, *sync)
        send(conn, 'HB', 10, result)

    assert frame(conn).endswith('407'.encode('utf-16le'))
    send(conn, 'HBQI', 2, 0, 23, 7)
    expect(conn, 'HIQ', 3, 7, 0)
    send(conn, 'HBIQ', 4, 0, 7, 9000000001)
    expect(conn, 'H', 5)
    send(conn, 'HBQii', 6, 0, entity, 500, 1400)
    # 1. Both requests are out before the first reply; the rejection of the first one must not stop the walk.
    expect(conn, 'Hiiii', 9, 1000, 1000, 500, 1400)
    expect(conn, 'Hiiii', 9, 2000, 1000, 1000, 1000)
    send(conn, 'HB', 10, 1)
    send(conn, 'HQii', 15, entity, 1100, 1000)
    send(conn, 'HB', 10, 0)
    move(2500, 1400, 2000, 1000)
    # 2. The last request is rejected.
    move(2000, 1000, 2500, 1400, result=1, sync=(2400, 1300))
    # 3. No segment request while the map move is pending.
    move(2000, 1000, 2400, 1300)
    expect(conn, 'HIQ', 3, 9, 0)
    send(conn, 'HBIQ', 4, 1, 0, 0)
    send(conn, 'HBQiiBiiIII', 7, 2, 55, 500, 1400, 0, 0, 0, 1, 100, 100)
    # 4. Approach around the obstacle, then stop at the corner.
    move(1000, 1000, 2000, 1000)
    move(500, 1400, 1000, 1000)
    expect(conn, 'Hii', 12, 1000, 1000)
    send(conn, 'HB', 13, 0)
    # 5. A click inside the obstacle goes to its edge.
    move(1500, 1000, 1000, 1000)
    # 6. Another click while walking starts from the rounded position.
    move(1500, 1000, 1033, 1000)


navmesh = ROOT / 'Build/Tests/SelfMovement/ring.navmesh'
navmesh.write_bytes(ring())
with socket.socket() as listener:
    listener.bind(('127.0.0.1', 0))
    listener.listen(1)
    listener.settimeout(8)
    with subprocess.Popen([ROOT / 'Build/Tests/SelfMovement/SelfMovementTests.exe'],
                          env=dict(os.environ, TEST_PORT=str(listener.getsockname()[1]), TEST_NAVMESH=str(navmesh))) as proc:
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
                    send(conn, 'HBQiiBiiI2sII', 7, 1, entity, x, y, moving, dx, dy, 1, b'N\0', 100, 100)

                spawn(nearby, 1, 4, 0, 80, 70)
                spawn(7, 8, 3, 1, 8, 18)
                # 서 있던 객체는 시작 좌표로 바로 옮기고, 걷던 7은 앞에 있는 시작 좌표까지 걸어간다.
                send(conn, 'HHQiiiiQiiii', 23, 2, nearby, -30, 17, 5, 17, 7, 8, 5, 8, 18)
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
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(8)
                path(conn)
            assert proc.wait(timeout=8) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
print('PASS native self movement')
