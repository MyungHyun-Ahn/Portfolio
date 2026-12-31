"""Independent Net-mode peer for the native GameClient skill fixture."""
import contextlib
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from WorldEntryWire import frame, send

# 시험 내내 이동 요청에 답하지 않다가 죽은 뒤에 한꺼번에 거절한다: 80, 80, 90, 90, 90, 60으로 가는 요청.
PENDING_MOVES = 6
# 부활 대기 시간과 자동 부활 시간(초). 시험이 짧게 끝나도록 GlobalKey의 5초와 15초 대신 쓴다.
REVIVE_DELAY_SECONDS, AUTO_REVIVE_SECONDS = 2, 3


def fixture_data(path):
    shutil.copytree(os.environ['TEST_CLIENT_DATA'], path)
    # GlobalKey의 마지막 두 행이 7번과 8번이다. 한 행은 KeyId와, 있는지를 나타내는 1바이트가 앞에 붙은 ClientValue다.
    keys = path / 'Global/GlobalKey.cdat'
    rows = keys.read_bytes()
    assert rows.endswith(struct.pack('<IBIIBI', 7, 1, 5, 8, 1, 15))
    keys.write_bytes(rows[:-18] + struct.pack('<IBIIBI', 7, 1, REVIVE_DELAY_SECONDS, 8, 1, AUTO_REVIVE_SECONDS))
    skill = path / 'Skill/Skill.cdat'
    data = bytearray(skill.read_bytes())
    # GDAT header, table name, schema hash, row count. A Skill row is 14 uint32 columns, the optional SkillObjectType
    # (presence byte, then uint32), 5 uint32 columns, then the client effect columns: three optional uint32 and an
    # optional string, each led by a presence byte. A row below is the 19 uint32 columns without SkillObjectType.
    count_at = 11 + struct.unpack_from('<I', data, 7)[0] + 32
    count, = struct.unpack_from('<I', data, count_at)
    starts = []
    at = count_at + 4
    for _ in range(count):
        starts.append(at)
        at += 56
        at += 1 + 4 * data[at]
        at += 20
        for _ in range(3):
            at += 1 + 4 * data[at]
        at += 1 + (4 + struct.unpack_from('<I', data, at + 1)[0] if data[at] else 0)
    assert at == len(data)
    no_effects = b'\x00' * 4

    def read_row(start):
        head = struct.unpack_from('<14I', data, start)
        after = start + 56 + 1 + 4 * data[start + 56]
        return list(head + struct.unpack_from('<5I', data, after))

    def pack_row(skill_row, object_type):
        kind = struct.pack('<BI', 1, object_type) if object_type else b'\x00'
        return struct.pack('<14I', *skill_row[:14]) + kind + struct.pack('<5I', *skill_row[14:])

    row = read_row(starts[0])
    assert row[0] == 1
    # Pierce: a tie straddles the fixture's smaller target limit.
    pierce = starts[2]
    assert struct.unpack_from('<I', data, pierce)[0] == 3
    struct.pack_into('<I', data, pierce + 10 * 4, 3)
    row[0], row[12], row[13] = 7, 500, 250
    whirlwind = read_row(starts[4])
    assert whirlwind[0] == 5 and whirlwind[14] == 0
    # 표 검증을 통과하는 지속 원형 스킬: 지속 시간과 피해 간격을 함께 설정한다.
    whirlwind[0], whirlwind[14], whirlwind[15] = 8, 1000, 500
    cone = whirlwind.copy()
    cone[0], cone[4], cone[6], cone[7] = 9, 2, 350, 120
    rectangle = whirlwind.copy()
    rectangle[0], rectangle[4], rectangle[6], rectangle[8], rectangle[9] = 10, 3, 0, 150, 600
    # 지속 범위는 SkillObjectType이 AreaEffect(3)다.
    area_effect = 3
    extra = ((row, None), (whirlwind, area_effect), (cone, area_effect), (rectangle, area_effect))
    struct.pack_into('<I', data, count_at, count + len(extra))
    skill.write_bytes(data + b''.join(pack_row(skill_row, object_type) + no_effects for skill_row, object_type in extra))


def wait_closed(c):
    """끊으면서 보낸 부활 요청은 버려질 수 있다. 연결 종료는 FIN 또는 RST로 관찰될 수 있다.

    두 경우 모두 호출자가 네이티브 시험의 정상 종료를 별도로 확인한다."""
    with contextlib.suppress(EOFError, ConnectionResetError):
        assert frame(c) == struct.pack('<HB', 26, 1)
        extra = frame(c)
        raise AssertionError(extra.hex())


def exchange(c, bad_area=None):
    def expect(fmt, *args):
        actual = frame(c)
        expected = struct.pack('<' + fmt, *args)
        assert actual == expected, (actual.hex(), expected.hex())

    expect('HI6s', 1, 3, '407'.encode('utf-16le'))
    for op in (18, 19):
        send(c, 'HQIiiii', op, 999, 4, -4, 7, 11, 13)
    send(c, 'HQIIHQII', 20, 999, 1, 1, 1, 777, 10, 0)
    send(c, 'HQI', 24, 777, 100)
    send(c, 'HBQI', 2, 0, 23, 7)
    expect('HIQ', 3, 7, 0)
    send(c, 'HBIQ', 4, 0, 7, 111)
    expect('H', 5)
    send(c, 'HII', 25, 100, 100)
    send(c, 'HBQii', 6, 0, 23, 0, 0)
    if bad_area:
        expect('HIIQiiH', 16, 1, 4, 0, 200, -100, 0)
        if bad_area == 'zero_projectile':
            send(c, 'HBQiiBiiQI', 7, 4, 711, 200, -100, 0, 0, 0, 0, 6)
        else:
            skill, caster, moving = bad_area
            send(c, 'HBQiiBiiQIii', 7, 3, 710, 200, -100, moving, 0, 0, caster, skill, 200, -100)
        try:
            assert c.recv(1) == b''
        except ConnectionResetError:
            pass
        return
    for target, x in ((55, 290), (56, 291)):
        send(c, 'HBQiiBiiIII', 7, 2, target, x, 0, 0, 0, 0, 1, 100, 100)
    send(c, 'HBQiiBiiIHII', 7, 1, 57, 0, 0, 0, 0, 0, 1, ord('a'), 100, 100)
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
    for entity in (56, 777):
        send(c, 'HQI', 24, entity, 100)
    send(c, 'HBIIii', 17, 0, 2, 7, -80, -40)
    # Caster (22,14) faces north. Radius 40: side contact at 115, cone tip at 390.
    for entity, dx, dy, hp in ((83, 0, 180, 100), (82, 0, 180, 100), (81, 0, 180, 100),
                               (80, 115, 100, 100), (84, 116, 100, 100), (85, 0, 390, 100),
                               (86, 0, 391, 100), (87, 0, 90, 0), (88, 0, 100, 100)):
        send(c, 'HBQiiBiiIII', 7, 2, entity, 22+dx, 14+dy, 0, 0, 0, 1, hp, 100)
    send(c, 'HQ', 8, 88)
    send(c, 'HBQiiBiiQIii', 7, 3, 89, 22, 74, 0, 0, 0, 23, 4, 22, 74)
    # 57(캐릭터)과 56(몬스터)이 걷는 중에 시전 통지가 온다. 56의 물기는 이동 잠금이 있어 (291, 30)에 서서 시전한다.
    send(c, 'HHQiiiiQiiii', 23, 2, 57, 0, 0, 0, 200, 56, 291, 0, 291, 200)
    send(c, 'HQIiiii', 18, 57, 4, 0, 0, 0, 100)
    send(c, 'HQIiiii', 18, 56, 100001, 291, 30, 22, 14)
    # 56의 물기에 내가 맞고, 이어서 내 체력이 바뀐다.
    send(c, 'HQIIHQII', 20, 56, 0, 100001, 1, 23, 3, 97)
    send(c, 'HQI', 24, 23, 99)
    send(c, 'HBQiiBiiQI', 7, 4, 90, 22, 74, 1, 622, 74, 23, 6)
    expect('HIIQiiH6Q', 16, 3, 2, 0, 22, 700, 6, 80, 84, 81, 82, 83, 85)
    expect('HIIQiiH3Q', 16, 4, 3, 0, 22, 700, 3, 80, 81, 82)
    expect('HIIQiiH', 16, 5, 2, 0, 22, -700, 0)
    # 잠금은 승인 응답부터 센다. 응답이 와야 클라이언트가 이동할 수 있다.
    for request, skill in ((3, 2), (4, 3), (5, 2)):
        send(c, 'HBIIii', 17, 0, request, skill, 22, 14)
    expect('Hiiii', 9, 90, 14, 22, 14)
    expect('HIIQiiH', 16, 6, 5, 0, 22, 14, 0)
    send(c, 'HBIIii', 17, 0, 6, 5, -80, -40)
    expect('HIIQiiH', 16, 7, 6, 0, -400, 210, 0)
    send(c, 'HBIIii', 17, 0, 7, 6, 32, 14)
    expect('HIIQiiH', 16, 8, 4, 0, 832, 14, 0)
    expect('HIQ', 3, 9, 0)
    send(c, 'HQIIHQII', 20, 23, 7, 6, 1, 80, 25, 75)
    send(c, 'HQ', 8, 90)
    send(c, 'HBQiiBiiQI', 7, 4, 91, -120, 40, 1, 480, 40, 57, 6)
    send(c, 'HQ', 8, 55)
    send(c, 'HBIQ', 4, 1, 0, 0)
    # 시전하면서 걷다가 죽는다. 체력 0인 타격 둘, 남은 이동 요청의 거절 순서로 온다.
    expect('HIIQiiH', 16, 9, 4, 0, 32, 14, 0)
    expect('Hiiii', 9, 90, 14, 32, 14)
    expect('Hiiii', 9, 60, 14, 32, 14)
    send(c, 'HQIIHQIIQII', 20, 56, 0, 100001, 2, 23, 99, 0, 23, 99, 0)
    for _ in range(PENDING_MOVES):
        send(c, 'HB', 10, 1)
    # 아이템으로 부활한다. 서버가 알려 준 자리에서 걸으면서 스킬을 쓰다가 다시 죽는다.
    expect('HB', 26, 1)
    send(c, 'HQI', 24, 23, 100)
    send(c, 'HBIQii', 27, 0, 7, 111, 60, 20)
    expect('Hiiii', 9, 90, 14, 60, 20)
    expect('HIIQiiH', 16, 10, 5, 0, 60, 20, 0)
    died = time.monotonic()
    send(c, 'HQIIHQII', 20, 56, 0, 100001, 1, 23, 99, 0)
    send(c, 'HB', 10, 1)
    # 자동 부활 시간이 지나면 마을 부활이 한 번 온다. 거절하면 부활 대기 시간이 다시 지난 뒤에 온다.
    expect('HB', 26, 0)
    rejected = time.monotonic()
    assert rejected - died >= AUTO_REVIVE_SECONDS, rejected - died
    send(c, 'HBIQii', 27, 1, 0, 0, 0, 0)
    expect('HB', 26, 0)
    assert time.monotonic() - rejected >= REVIVE_DELAY_SECONDS, time.monotonic() - rejected
    # 마을에서 부활했다. 그 뒤는 맵 이동과 같다.
    send(c, 'HBIQii', 27, 0, 1, 222, 0, 0)
    expect('H', 5)
    send(c, 'HII', 25, 90, 100)
    send(c, 'HBQii', 6, 0, 23, 5, 6)
    # 걷다가 또 죽는다. 클라이언트가 부활을 요청하자마자 끊는다.
    expect('Hiiii', 9, 90, 14, 5, 6)
    send(c, 'HQIIHQII', 20, 56, 0, 100001, 1, 23, 99, 0)
    wait_closed(c)


def exchange_again(c):
    """The same client connects again, dies and asks for a revival again."""
    assert frame(c) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(c, 'HBQI', 2, 0, 23, 7)
    assert frame(c) == struct.pack('<HIQ', 3, 7, 0)
    send(c, 'HBIQ', 4, 0, 7, 111)
    assert frame(c) == struct.pack('<H', 5)
    send(c, 'HII', 25, 90, 100)
    send(c, 'HBQii', 6, 0, 23, 0, 0)
    send(c, 'HQIIHQII', 20, 56, 0, 100001, 1, 23, 99, 0)
    wait_closed(c)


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
        for bad_area in (None, (999, 23, 0), (5, 23, 0), (4, 0, 0), (4, 23, 1), 'zero_projectile'):
            if bad_area:
                env['TEST_BAD_AREA'] = '1'
            with subprocess.Popen([sys.argv[1]], env=env) as proc:
                try:
                    with listener.accept()[0] as conn:
                        conn.settimeout(8)
                        exchange(conn, bad_area)
                    if not bad_area:
                        with listener.accept()[0] as conn:
                            conn.settimeout(8)
                            exchange_again(conn)
                    assert proc.wait(timeout=8) == 0
                finally:
                    if proc.poll() is None:
                        proc.kill()
    print('PASS: native Target, AutoTarget whirlwind and fireball skill frames, hooks, movement, stale approvals, visibility, '
          'death/despawn and revival; pillar range/IDs, HP and malformed AreaEffect rejection')
