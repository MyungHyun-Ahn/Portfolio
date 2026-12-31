"""Inspect every client frame through connection close, including its payload."""
import os
from pathlib import Path
import tempfile
from SkillClientWire import fixture_data
import socket
import struct
import subprocess
import sys
from WorldEntryWire import frame, send


def expect_closed(peer):
    try:
        assert peer.recv(1) == b'', 'unexpected trailing frame'
    except ConnectionResetError:
        pass


def expect_silent(peer, seconds):
    peer.settimeout(seconds)
    try:
        data = peer.recv(1)
    except socket.timeout:
        data = None
    finally:
        peer.settimeout(7)
    assert data is None, 'frame before the move response'


def run(exe, case, data=None):
    ids = []
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen()
        listener.settimeout(7)
        env = dict(os.environ, TEST_PORT=str(listener.getsockname()[1]), TEST_CASE=case)
        if data:
            env['TEST_CLIENT_DATA'] = str(data)
        with subprocess.Popen([exe], env=env) as process:
            try:
                with listener.accept()[0] as c:
                    c.settimeout(7)

                    def expect(fmt, *values):
                        actual = frame(c)
                        assert actual == struct.pack('<' + fmt, *values), (case, values, actual.hex())
                        ids.append(values[0])

                    def monster(entity, x):
                        send(c, 'HBQiiBiiIII', 7, 2, entity, x, 0, 0, 0, 0, 1, 100, 100)

                    def slash(entity, x):
                        expect('HIIQiiH', 16, 1, 1, entity, x, 0, 0)

                    def updated_approach():
                        # 281 cm requires movement; 280 cm permits casting with the updated margin.
                        expect('Hiiii', 9, 281, 0, 0, 0)
                        send(c, 'HB', 10, 0)
                        # Tick advances the refresh timer, not observed movement; publish the new position.
                        send(c, 'HQii', 14, 56, 400, 0)
                        monster(57, 1200)
                        expect('Hiiii', 9, 400, 0, 0, 0)
                        send(c, 'HB', 10, 0)
                        send(c, 'HQii', 14, 56, 280, 0)
                        expect('Hii', 12, 0, 0)
                        slash(56, 280)

                    expect('HI6s', 1, 3, '407'.encode('utf-16le'))
                    send(c, 'HBQI', 2, 0, 23, 1)
                    expect('HIQ', 3, 1, 0)
                    send(c, 'HBIQ', 4, 0, 1, 111)
                    expect('H', 5)
                    send(c, 'HBQii', 6, 0, 23, 0, 0)
                    x = 260 if case == 'near' else 261 if case in ('far', 'far_rejected') else 700
                    if case == 'areas':
                        for skill, aim in ((8, (-120, 45)), (9, (-120, -955)), (10, (880, 45))):
                            send(c, 'HBQiiBiiQIii', 7, 3, 700 + skill, -120, 45, 0, 0, 0, 77, skill, *aim)
                    monster(55, x)
                    monster(56, 281 if case == 'reconnect' else 900)
                    if case == 'areas':
                        expect('HIIQiiH', 16, 1, 10, 0, 1500, -200, 0)
                    elif case == 'near':
                        slash(55, x)
                        # 잠금은 승인 응답부터 센다. 뒤의 스폰(57)으로 클라이언트가 응답까지 받았는지 확인한다.
                        send(c, 'HBIIii', 17, 0, 1, 1, 0, 0)
                        monster(57, 1000)
                    else:
                        expect('Hiiii', 9, x, 0, 0, 0)
                        if case == 'far':
                            # 클라이언트가 예측 위치로 사거리에 든 뒤에 승인한다. 승인 뒤에야 정지와 베기가 온다.
                            expect_silent(c, 0.5)
                            send(c, 'HB', 10, 0)
                            expect('Hii', 12, 45, 0)
                            slash(55, x)
                        elif case == 'far_rejected':
                            # 이동을 거절하면 접근이 취소되고 정지·베기는 오지 않는다.
                            expect_silent(c, 0.5)
                            send(c, 'HB', 10, 1)
                        elif case == 'moving':
                            send(c, 'HB', 10, 0)
                            send(c, 'HHQiiii', 23, 1, 55, 700, 0, 850, 0)
                            monster(57, 1200)
                            expect('Hiiii', 9, 850, 0, 225, 0)
                            send(c, 'HB', 10, 0)
                            expect('Hii', 12, 675, 0)
                            slash(55, 850)
                        elif case == 'replace':
                            expect('Hiiii', 9, 900, 0, 0, 0)
                            # 첫 접근(55)의 이동은 거절하고 바뀐 접근(56)의 이동은 승인한다. 응답은 요청 순서대로 온다.
                            send(c, 'HB', 10, 1)
                            send(c, 'HB', 10, 0)
                            expect('Hii', 12, 900, 0)
                            slash(56, 900)
                        elif case == 'skill':
                            expect('HIIQiiH', 16, 1, 5, 0, 0, 0, 0)
                        elif case == 'casting':
                            expect('HIIQiiH', 16, 1, 3, 0, -500, 0, 0)
                        elif case == 'entry_rejected':
                            expect('HIQ', 3, 2, 0)
                            send(c, 'HBIQ', 4, 0, 2, 222)
                            expect('H', 5)
                            send(c, 'HBQii', 6, 1, 0, 0, 0)
                        elif case == 'space':
                            expect('Hii', 12, 0, 0)
                        elif case == 'click':
                            expect('Hiiii', 9, -100, 0, 0, 0)
                        elif case == 'sessions':
                            with listener.accept()[0] as other:
                                other.settimeout(7)
                                assert frame(other) == struct.pack('<HI6s', 1, 3, '408'.encode('utf-16le'))
                                send(other, 'HBQI', 2, 0, 24, 1)
                                assert frame(other) == struct.pack('<HIQ', 3, 1, 0)
                                send(other, 'HBIQ', 4, 0, 1, 111)
                                assert frame(other) == struct.pack('<H', 5)
                                send(other, 'HBQii', 6, 0, 24, 0, 0)
                                send(other, 'HBQiiBiiIII', 7, 2, 56, 290, 0, 0, 0, 0, 1, 100, 100)
                                assert frame(other) == struct.pack('<HIIQiiH', 16, 1, 1, 56, 290, 0, 0)
                                assert frame(other) == struct.pack('<HIQ', 3, 2, 0)
                                send(other, 'HBIQ', 4, 1, 0, 0)
                                expect_closed(other)
                        elif case == 'map':
                            expect('HIQ', 3, 2, 0)
                            send(c, 'HBIQ', 4, 1, 0, 0)
                        elif case == 'rejected':
                            send(c, 'HB', 10, 1)
                        elif case in ('disconnect', 'reconnect'):
                            if case == 'reconnect':
                                send(c, 'HB', 10, 0)
                                updated_approach()
                            c.shutdown(socket.SHUT_WR)
                        elif case == 'fallen':
                            # 내가 죽으면 접근이 끝난다. 정지도 스킬도 맵 이동도 보내지 않는다.
                            send(c, 'HQIIHQII', 20, 55, 0, 100001, 1, 23, 100, 0)
                        elif case in ('death', 'despawn'):
                            if case == 'death':
                                send(c, 'HQIIHQII', 20, 23, 1, 1, 1, 55, 100, 0)
                            else:
                                send(c, 'HQ', 8, 55)
                            expect('Hii', 12, 0, 0)
                    if case not in ('disconnect', 'reconnect', 'entry_rejected', 'fallen'):
                        expect('HIQ', 3, 2, 0)
                        send(c, 'HBIQ', 4, 1, 0, 0)
                    expect_closed(c)
                if case == 'reconnect':
                    with listener.accept()[0] as c:
                        c.settimeout(7)
                        expect('HI6s', 1, 3, '407'.encode('utf-16le'))
                        send(c, 'HBQI', 2, 0, 24, 1)
                        expect('HIQ', 3, 1, 0)
                        send(c, 'HBIQ', 4, 0, 1, 222)
                        expect('H', 5)
                        send(c, 'HBQii', 6, 0, 24, 0, 0)
                        monster(56, 281)
                        updated_approach()
                        expect('HIQ', 3, 2, 0)
                        send(c, 'HBIQ', 4, 1, 0, 0)
                        expect_closed(c)
                assert process.wait(timeout=7) == 0, case
            finally:
                if process.poll() is None:
                    process.kill()
    print(f'PASS {case}: ids={ids} count={len(ids)}', flush=True)


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    with tempfile.TemporaryDirectory(dir=Path(sys.argv[1]).parent) as temp:
        data = Path(temp) / 'Client'
        fixture_data(data)
        run(sys.argv[1], 'areas', data)
    for scenario in ('near', 'far', 'far_rejected', 'moving', 'click', 'space', 'skill', 'invalid_skill', 'replace',
                     'held', 'casting', 'blocked', 'rejected', 'death', 'fallen',
                     'despawn', 'map', 'entry_rejected', 'sessions', 'disconnect', 'reconnect'):
        run(sys.argv[1], scenario)

