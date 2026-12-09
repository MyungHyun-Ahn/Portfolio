"""Independent Net-mode peer for the native GameClient skill fixture."""
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
from WorldEntryWire import frame, send


def fixture_data(path):
    shutil.copytree(os.environ['TEST_CLIENT_DATA'], path)
    skill = path / 'Skill/Skill.cdat'
    data = bytearray(skill.read_bytes())
    # GDAT header, table name, schema hash, row count; Skill has 19 uint32 columns.
    count_at = 11 + struct.unpack_from('<I', data, 7)[0] + 32
    count, = struct.unpack_from('<I', data, count_at)
    row = list(struct.unpack_from('<19I', data, count_at + 4))
    assert row[0] == 1 and len(data) == count_at + 4 + count * 76
    # Pierce: a tie straddles the fixture's smaller target limit.
    pierce = count_at + 4 + 2 * 76
    assert struct.unpack_from('<I', data, pierce)[0] == 3
    struct.pack_into('<I', data, pierce + 10 * 4, 3)
    row[0], row[12], row[13] = 7, 500, 250
    whirlwind = list(struct.unpack_from('<19I', data, count_at + 4 + 4 * 76))
    assert whirlwind[0] == 5 and whirlwind[14] == 0
    # 표 검증을 통과하는 지속 원형 스킬: 지속 시간과 피해 간격을 함께 설정한다.
    whirlwind[0], whirlwind[14], whirlwind[15] = 8, 1000, 500
    struct.pack_into('<I', data, count_at, count + 2)
    skill.write_bytes(data + struct.pack('<19I', *row) + struct.pack('<19I', *whirlwind))


def exchange(c):
    def expect(fmt, *args):
        actual = frame(c)
        expected = struct.pack('<' + fmt, *args)
        assert actual == expected, (actual.hex(), expected.hex())

    expect('HI6s', 1, 3, '407'.encode('utf-16le'))
    for op in (18, 19):
        send(c, 'HQIiiii', op, 999, 4, -4, 7, 11, 13)
    send(c, 'HQIIHQII', 20, 999, 1, 1, 1, 777, 10, 0)
    send(c, 'HBQI', 2, 0, 23, 7)
    expect('HIQ', 3, 7, 0)
    send(c, 'HBIQ', 4, 0, 7, 111)
    expect('H', 5)
    send(c, 'HBQii', 6, 0, 23, 0, 0)
    for target, x in ((55, 290), (56, 291)):
        send(c, 'HBQiiBiiIII', 7, 2, target, x, 0, 0, 0, 0, 1, 100, 100)
    send(c, 'HBQiiBiiIH', 7, 1, 57, 0, 0, 0, 0, 0, 1, ord('a'))
    expect('Hiiii', 9, 80, 0, 0, 0)
    expect('HIIQiiH', 16, 1, 1, 55, 290, 0, 0)
    for reason in (4, 5, 6, 1, 2):
        send(c, 'HBIIii', 17, reason, 1, 1, -12, -14)
    expect('Hiiii', 9, 80, 0, 0, 0)
    send(c, 'HBIIii', 17, 0, 1, 1, -18, -21)
    expect('HIIQiiH', 16, 2, 7, 55, 290, 0, 0)
    send(c, 'HBIIii', 17, 6, 1, 1, -50, -60)
    send(c, 'HBIIii', 17, 0, 1, 1, -8, -4)
    send(c, 'HBIIii', 17, 0, 2, 7, 12, 14)
    expect('Hiiii', 9, 90, 14, 12, 14)
    for op in (18, 19):
        for caster in (55, 999):
            send(c, 'HQIiiii', op, caster, 4, -4, 7, 11, 13)
    send(c, 'HQIIHQIIQIIQII', 20, 999, 1, 1, 3, 56, 30, 70, 777, 1, 0, 55, 100, 0)
    send(c, 'HBIIii', 17, 0, 2, 7, -80, -40)
    # Caster (22,14) faces north. Radius 40: side contact at 115, cone tip at 390.
    for entity, dx, dy, hp in ((83, 0, 180, 100), (82, 0, 180, 100), (81, 0, 180, 100),
                               (80, 115, 100, 100), (84, 116, 100, 100), (85, 0, 390, 100),
                               (86, 0, 391, 100), (87, 0, 90, 0), (88, 0, 100, 100)):
        send(c, 'HBQiiBiiIII', 7, 2, entity, 22+dx, 14+dy, 0, 0, 0, 1, hp, 100)
    send(c, 'HQ', 8, 88)
    send(c, 'HBQiiBiiQIii', 7, 3, 89, 22, 74, 0, 0, 0, 23, 4, 22, 114)
    send(c, 'HBQiiBiiQI', 7, 4, 90, 22, 74, 0, 0, 0, 23, 6)
    expect('HIIQiiH6Q', 16, 3, 2, 0, 22, 700, 6, 80, 84, 81, 82, 83, 85)
    expect('HIIQiiH3Q', 16, 4, 3, 0, 22, 700, 3, 80, 81, 82)
    expect('HIIQiiH', 16, 5, 2, 0, 22, -700, 0)
    expect('Hiiii', 9, 90, 14, 22, 14)
    expect('HIIQiiH', 16, 6, 5, 0, 22, 14, 0)
    send(c, 'HBIIii', 17, 0, 6, 5, -80, -40)
    expect('HIQ', 3, 9, 0)
    send(c, 'HQ', 8, 55)
    send(c, 'HBIQ', 4, 1, 0, 0)
    # 마지막 응답 이후 추가 데이터는 오류다. 연결 종료는 FIN 또는 RST로 관찰될 수 있다.
    # 두 경우 모두 호출자가 네이티브 시험의 정상 종료를 별도로 확인한다.
    try:
        assert c.recv(1) == b''
    except ConnectionResetError:
        pass


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    with tempfile.TemporaryDirectory(dir=Path(sys.argv[1]).parent) as temp, socket.socket() as listener:
        data = Path(temp) / 'Client'
        fixture_data(data)
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(8)
        env = dict(os.environ, TEST_PORT=str(listener.getsockname()[1]), TEST_CLIENT_DATA=str(data))
        with subprocess.Popen([sys.argv[1]], env=env) as proc:
            try:
                with listener.accept()[0] as conn:
                    conn.settimeout(8)
                    exchange(conn)
                assert proc.wait(timeout=8) == 0
            finally:
                if proc.poll() is None:
                    proc.kill()
    print('PASS: native Target, AutoTarget and whirlwind skill frames, hooks, movement, stale approvals, visibility and death/despawn')
