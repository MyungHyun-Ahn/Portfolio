"""UE 체력·피해 숫자 확인. --shots는 UI 포함 30fps 촬영, --nameplates는 10fps 이동 중 이름표 경계 시험."""
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send

# 하위 32비트가 같은 객체가 서로의 체력이나 피해 숫자를 바꾸면 안 된다.
SELF = 23
ALLY = (1 << 32) + SELF
MONSTER = (2 << 32) + SELF


def read_sample(row):
    seconds, *labels = row.split('|')
    return float(seconds), tuple(text.rsplit('  ', 1)[-1].replace(' ', '') for text in labels)


def verify_damage(rows, marks):
    # 회복한 체력이 처음 보인 프레임부터 전부 확인한다. 잘못 뜬 숫자가 사라진 뒤만 보면 놓친다.
    active = [[], [], []]
    previous = [(), (), ()]
    for row in rows:
        seconds, labels = read_sample(row)
        if seconds < marks['spawn']:
            continue
        for target, label in enumerate(labels):
            numbers = tuple(label.split(':')[1:])
            if numbers != previous[target]:
                active[target].append((seconds, numbers))
                previous[target] = numbers

    # 모의 서버가 보낸 타격 숫자만 순서대로 떠야 한다. 회복 중에도 앞선 숫자의 수명은 그대로다.
    expected = [[('35',), ('35', '17'), ('17',), ()], [('24',), ()], [('38',), ()]]
    for changes, sequence in zip(active, expected, strict=True):
        assert [values for _, values in changes] == sequence, ('unexpected damage', changes)
        assert changes[0][0] >= marks['return'] + .45, ('damage before hit', changes)
    first, second, first_end, second_end = (t for t, _ in active[0])
    interval = second - first
    lifetimes = [first_end - first, second_end - second]
    print('damage interval / lifetimes (s)', round(interval, 3), [round(t, 3) for t in lifetimes])
    # 30 Hz 촬영에서도 한 프레임의 반올림과 경계 오차만 허용한다.
    assert abs(interval - .1) < .04, interval
    assert all(abs(t - 1.5) < .04 for t in lifetimes), lifetimes


def enter(conn, map_id):
    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(conn, 'HBQI', 2, 0, SELF, map_id)
    assert frame(conn) == struct.pack('<HIQ', 3, map_id, 0)
    send(conn, 'HBIQ', 4, 0, map_id, 9000000000 + map_id)
    assert frame(conn) == struct.pack('<H', 5)


def moving_nameplates(conn, log):
    # 본인과 경계의 두 사람이 180cm씩 함께 이동한다. 나머지 49명은 계속 두 사람보다 가깝다.
    def player(entity, x_cm, hp, is_moving):
        name = f'P{entity}'.encode('utf-16le')
        return struct.pack(f'<BQiiBiiI{len(name)}sII', 1, entity, x_cm, 0, is_moving, x_cm + 180 if is_moving else 0,
                           0, len(name) // 2, name, hp, 100)

    def spawn(entries):
        body = b''.join(entries)
        send(conn, f'HH{len(body)}s', 21, len(entries), body)

    close = [player(100 + i, i + 1, 70, False) for i in range(49)]
    for start in range(0, len(close), 13):
        spawn(close[start:start + 13])
    send(conn, 'HII', 25, 100, 100)
    send(conn, 'HBQii', 6, 0, SELF, 0, 0)
    # 입장과 주변 49명 표시를 먼저 확인해 시작 프레임을 네트워크 도착 시각에 의존하지 않게 한다.
    samples = Path(str(log) + '.health')
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        if samples.exists() and any(row.count('70/100') == 49 for row in samples.read_text('utf8').split('\n')[:-1]):
            break
        time.sleep(.005)
    else:
        raise AssertionError('49 nearby players not ready')
    spawn([player(201, 500, 80, True), player(202, -510, 90, True)])
    move = struct.unpack('<Hiiii', frame(conn))
    assert move == (9, 180, 0, 0, 0), move
    send(conn, 'HB', 10, 0)


def verify_nameplates(rows):
    steps = []
    for row in rows:
        fields = row.split('|')
        if len(fields) == 4 and not steps:
            continue
        _, _, labels, _, x, front, back = fields
        x, front, back = float(x), float(front), float(back)
        assert abs(front - x - 500) < .01 and abs(x - back - 510) < .01, ('not moving together', x, front, back)
        assert labels.count('70/100') == 49, (x, labels)
        edge = labels.replace('70/100', '')
        assert edge == '80/100', ('wrong 50th nameplate', x, front, back, edge)
        steps.append(x)
    # 10fps에서는 한 틱에 45cm 움직인다. 본인만 한 틱 전 좌표를 쓰면 10% 보정 후에도 앞뒤 순위가 뒤집힌다.
    assert steps[:5] == [0, 45, 90, 135, 180], steps[:5]
    print('PASS moving nameplates over TCP', steps[:5])


def scenario(conn, log):
    marks = {}
    samples = Path(str(log) + '.health')
    offset = 0

    def expect(label, expected, hold_seconds=0.):
        nonlocal offset
        deadline = time.monotonic() + 35
        first = None
        last = None
        while time.monotonic() < deadline:
            if samples.exists():
                rows = samples.read_text(encoding='utf-8').split('\n')[:-1]
                for row in rows[offset:]:
                    offset += 1
                    seconds, last = read_sample(row)
                    if label in ('return', 'recover', 'full'):
                        for value, wanted in zip(last, expected, strict=True):
                            if value.partition(':')[0] == wanted.partition(':')[0]:
                                assert value == wanted, ('unexpected damage on recovery', label, row)
                    if last != expected:
                        assert first is None, (label, 'changed too soon', row)
                        continue
                    if first is None:
                        first = seconds
                    if seconds - first >= hold_seconds:
                        marks[label] = first
                        print(label, first, last, flush=True)
                        return
            time.sleep(.005)
        raise AssertionError((label, expected, last, samples))

    # 실제 입장 순서: 주변 객체 목록, 본인 상태, 완료 응답.
    name = 'Aster'.encode('utf-16le')
    ally = struct.pack(f'<BQiiBiiI{len(name)}sII', 1, ALLY, 100, -420, 0, 0, 0, len(name) // 2, name, 80, 160)
    monster = struct.pack('<BQiiBiiIII', 2, MONSTER, 80, 380, 0, 0, 0, 2, 60, 150)
    send(conn, f'HH{len(ally)}s{len(monster)}s', 21, 2, ally, monster)
    send(conn, 'HII', 25, 135, 180)
    send(conn, 'HBQii', 6, 0, SELF, 0, 0)
    expect('spawn', ('135/180', '80/160', '60/150'), .6)
    send(conn, 'HQI', 24, MONSTER, 150)
    expect('return', ('135/180', '80/160', '150/150'), .45)
    # 한 번에 도착한 연타를 재현한다. 몬스터는 요청 ID가 0이고 할퀴기 스킬 ID는 100002다.
    send(conn, 'HQIIHQIIQIIQII', 20, MONSTER, 0, 100002, 3, SELF, 35, 100, ALLY, 24, 56, SELF, 17, 83)
    send(conn, 'HQIIHQII', 20, SELF, 1, 1, 1, MONSTER, 38, 112)
    expect('hits', ('83/180:35:17', '56/160:24', '112/150:38'), .45)
    send(conn, 'HQI', 24, ALLY, 128)
    send(conn, 'HQI', 24, MONSTER, 150)
    send(conn, 'HQI', 24, SELF, 180)
    expect('recover', ('180/180:35:17', '128/160:24', '150/150:38'), .2)
    expect('expired', ('180/180', '128/160', '150/150'), .35)
    send(conn, 'HQ', 8, ALLY)
    expect('gone', ('180/180', '', '150/150'))
    send(conn, f'HBQiiBiiI{len(name)}sII', 7, 1, ALLY, 100, -420, 0, 0, 0, len(name) // 2, name, 0, 140)
    expect('respawn', ('180/180', '0/140', '150/150'))
    send(conn, 'HQI', 24, ALLY, 140)
    expect('full', ('180/180', '140/140', '150/150'), .3)
    return marks


def self_damage_rows(image):
    crop = image.crop((714, 288, 871, 412))
    return [i // crop.width for i, (r, g, b) in enumerate(struct.iter_unpack('BBB', crop.tobytes()))
            if r >= 175 and r - b > 72 and r - g > 95]


def verify_damage_pixels(image, label):
    # 본인·주변 캐릭터·몬스터의 머리 위에서 각각 빨강·살구색·주황 숫자를 찾는다.
    regions = [(540, 262, 690, 356), (883, 292, 1056, 381)]
    counts = [len(self_damage_rows(image))]
    for target, region in enumerate(regions):
        count = 0
        for r, g, b in struct.iter_unpack('BBB', image.crop(region).tobytes()):
            if r < 175 or r - b <= 72:
                continue
            if target == 0:
                count += 24 <= r - g <= 100
            else:
                count += r - g > 80 and g - b > 36
        counts.append(count)
    print('damage pixels', label, counts)
    if label in ('hits', 'recover'):
        assert min(counts) > 60, ('missing damage pixels', label, counts)
    else:
        assert max(counts) < 40, ('unexpected damage pixels', label, counts)


def verify_monster_label(crop):
    # 귀환 직후에는 피해 숫자가 없다. 가득 찬 빨간 막대를 기준으로 그 위의 이름과 체력을 검사한다.
    bar = [(i % crop.width, i // crop.width) for i, (r, g, b) in enumerate(struct.iter_unpack('BBB', crop.tobytes()))
           if r > 180 and r - g > 130 and r - b > 130]
    assert bar, 'missing monster bar'
    xs, ys = zip(*bar)
    # 1600×900 촬영에서는 Slate 폭 78이 65px이다. 긴 이름 때문에 막대가 늘어나면 안 된다.
    width = max(xs) - min(xs) + 1
    assert abs(width - 65) <= 1, ('monster bar width', width)
    # 막대보다 긴 우두머리 이름과 체력 수치까지 포함한다.
    center = (min(xs) + max(xs) + 1) // 2
    top = min(ys)
    label = crop.crop((center - 84, top - 21, center + 84, top - 2))
    # 사각 배경이 돌아오면 글자 사이와 위아래 여백까지 어두워진다.
    pixels = list(struct.iter_unpack('BBB', label.tobytes()))
    assert sum(max(rgb) < 95 for rgb in pixels) < len(pixels) * .6, 'dark monster label background'
    assert sum(min(rgb) > 230 for rgb in pixels) > 100, 'missing white monster text'
    assert sum(max(rgb) < 35 for rgb in pixels) > 50, 'missing black monster outline'


def verify_bars(log, marks):
    from itertools import groupby
    from PIL import Image

    def fill_width(image, box, is_character):
        # 화면 위쪽의 본인 막대와 화면 중앙 좌우의 두 막대를 색으로 찾는다.
        # 특정 픽셀 좌표 대신 채움색이 끊기지 않고 이어지는 가장 긴 행을 잰다.
        crop = image.crop(box)
        longest = 0
        for y in range(crop.height):
            row = crop.crop((0, y, crop.width, y + 1)).tobytes()
            if is_character:
                fill = (g > 110 and g - r > 40 and b - r > 25 for r, g, b in struct.iter_unpack('BBB', row))
            else:
                fill = (r > 115 and r - g > 70 and r - b > 60 for r, g, b in struct.iter_unpack('BBB', row))
            for visible, run in groupby(fill):
                if visible:
                    longest = max(longest, len(list(run)))
        return longest

    # 30fps에서 두 타격은 3프레임 간격이다. 각 숫자가 뜬 다음 프레임끼리 비교한다.
    def damage_bounds(frame_offset):
        seconds = marks['hits'] + frame_offset / 30
        with Image.open(f'{log}-{seconds:.3f}.png') as shot:
            rows = self_damage_rows(shot.convert('RGB'))
        assert rows, ('missing self damage', seconds)
        return min(rows), max(rows)

    first = damage_bounds(-2)
    both = damage_bounds(1)
    assert abs(first[1] - both[1]) <= 2 and both[0] < first[0] - 15, ('self damage must stack upward', first, both)

    monster_box = (845, 290, 1230, 450)
    widths = {}
    for label, delay_frames in [('spawn', 13), ('return', 6), ('hits', 7), ('recover', 4), ('full', 6)]:
        seconds = marks[label] + delay_frames / 30
        with Image.open(f'{log}-{seconds:.3f}.png') as shot:
            assert shot.size == (1600, 900), shot.size
            image = shot.convert('RGB')
        verify_damage_pixels(image, label)
        if label == 'return':
            verify_monster_label(image.crop(monster_box))
        widths[label] = (fill_width(image, (0, 0, 520, 140), False),
                         fill_width(image, (350, 290, 740, 450), True),
                         fill_width(image, monster_box, False))
    print('fill widths (px)', widths)
    assert min(widths['full']) > 45, widths
    expected = {'spawn': (.75, .5, .4), 'return': (.75, .5, 1.), 'hits': (83 / 180, 56 / 160, 112 / 150), 'recover': (1., .8, 1.)}
    for label, fractions in expected.items():
        for actual, full, fraction in zip(widths[label], widths['full'], fractions):
            assert abs(actual / full - fraction) < .05, (label, actual, full, fraction)


def run(should_capture, map_id, check_nameplates):
    output = ROOT / 'Build/Tests/HealthDisplay'
    output.mkdir(exist_ok=True, parents=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=output)) / 'UE.log'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(100)
        args = command(listener, log)
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.Health'
        if check_nameplates:
            args += ['-NameplateMove', '-UseFixedTimeStep', '-FPS=10']
        if should_capture:
            args.remove('-nullrhi')
            args.remove('-forcelogflush')
            args += ['-UseFixedTimeStep', '-FPS=30', '-HealthShots', '-RenderOffScreen', '-windowed', '-ForceRes',
                     '-ResX=1600', '-ResY=900', '-d3d11', '-ddc=(InstalledEnginePak,Local)', '-NoZenAutoLaunch',
                     f'-LocalDataCachePath={ROOT / "Build/Tests/SlashWire/DDC"}']
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(90 if should_capture else 30)
                enter(conn, map_id)
                if check_nameplates:
                    moving_nameplates(conn, log)
                    marks = None
                else:
                    marks = scenario(conn, log)
                try:
                    extra = frame(conn)
                except (EOFError, ConnectionResetError):
                    pass
                else:
                    raise AssertionError(('unexpected client request', extra.hex()))
            assert proc.wait(timeout=45) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    rows = Path(str(log) + '.health').read_text(encoding='utf-8').splitlines()
    if marks is None:
        verify_nameplates(rows)
        return
    verify_damage(rows, marks)
    if should_capture:
        verify_bars(log, marks)
    print('PASS health display over TCP')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    if '--nameplates' in sys.argv and ('--shots' in sys.argv or '--forest' in sys.argv):
        raise SystemExit('--nameplates requires the flat map and fixed 10 fps')
    run('--shots' in sys.argv, 2 if '--forest' in sys.argv else 1, '--nameplates' in sys.argv)
