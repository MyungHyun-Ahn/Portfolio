"""하이에나 에셋이 있는 환경에서 재생 구간과 시체 수명을 확인한다. --shots는 게임 화면도 남긴다."""
import csv
import math
import socket
import struct
import subprocess
import sys
import tempfile
import time
from collections import namedtuple
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log

Sample = namedtuple('Sample', 'x_cm y_cm hp world_seconds clip position_seconds rate paw_z_cm')


def verify_loop(rows, clip, length_seconds, rate):
    assert len(rows) > 2, (clip, len(rows))
    assert all(s.clip == clip and 0 <= s.position_seconds < length_seconds for s in rows), (clip, rows[:2], rows[-2:])
    assert all(math.isclose(s.rate, rate, abs_tol=.001) for s in rows), (clip, rows[0].rate, rate)
    positions_seconds = [s.position_seconds for s in rows]
    wraps = [curr for prev, curr in zip(rows, rows[1:]) if curr.position_seconds < prev.position_seconds]
    assert wraps and max(positions_seconds) > .8 * length_seconds, (clip, len(wraps), max(positions_seconds))
    if clip == 'Run':
        # 원본 왼쪽 앞발은 첫 0.1초 동안 56cm에서 내려간다. 반복 직전의 정지 자세는 약 62cm다.
        early = [s for s in wraps if s.position_seconds < .1]
        assert early, (clip, 'no samples near loop start')
        for sample in early:
            assert sample.paw_z_cm < 58, ('padded pose at loop start', sample)
        print('first wrap (s, cm)', early[0].position_seconds, early[0].paw_z_cm)
    print(clip, 'rate', rows[0].rate, 'wraps', len(wraps), 'max time', max(positions_seconds))


def read_samples(path):
    samples = {1: [], 2: []}
    # UE가 마지막 행을 쓰는 도중이면 다음 확인 때 읽는다.
    for row in csv.reader(path.read_text(encoding='utf-8').split('\n')[:-1]):
        assert len(row) == 12, ('Hyena mesh and animations required', row)
        entity, _, x_cm, y_cm, _, _, hp, now_seconds, asset, position_seconds, rate, paw_z_cm = row
        samples[int(entity)].append(Sample(float(x_cm), float(y_cm), int(hp), float(now_seconds), asset.rsplit('_', 1)[-1],
                                           float(position_seconds), float(rate), float(paw_z_cm)))
    return samples


def verify(path):
    samples = read_samples(path)
    for entity, speed_cm_per_second, scale in [(1, 400, .55), (2, 350, .8)]:
        rows = samples[entity]
        idle = [s for s in rows if s.y_cm == -560 and s.clip != 'Run']
        moving = [s for s in rows if -560 < s.y_cm < 560]
        stopped = [s for s in rows if s.y_cm == 560 and s.hp > 0]
        verify_loop(idle, 'Idle', 2.5, 1.)
        verify_loop(moving, 'Run', .5, speed_cm_per_second / (900 * scale))
        heights_cm = [s.paw_z_cm for s in moving]
        assert max(heights_cm) - min(heights_cm) > 20, (entity, 'frozen paw')
        assert stopped and all(s.clip == 'Idle' for s in stopped), (entity, stopped[:2])

    dead = [s for s in samples[1] if s.hp == 0]
    assert dead and all(s.clip == 'Die' and 0 <= s.position_seconds <= 1.671 for s in dead), dead[:2]
    assert any(.25 < s.position_seconds < 1.4 for s in dead), 'death motion missing'
    assert all(a.position_seconds <= b.position_seconds for a, b in zip(dead, dead[1:])), 'death restarted'
    assert all(abs(s.position_seconds - 1.67) < .002 for s in dead if s.world_seconds - dead[0].world_seconds > 1.9)
    last_seen_seconds = dead[-1].world_seconds
    first_absent_seconds = next(s.world_seconds for s in samples[2] if s.world_seconds > last_seen_seconds)
    last_age_seconds = last_seen_seconds - dead[0].world_seconds
    absent_age_seconds = first_absent_seconds - dead[0].world_seconds
    assert last_age_seconds < 5.01 and absent_age_seconds >= 4.99, (last_age_seconds, absent_age_seconds)
    assert samples[2][-1].world_seconds - dead[0].world_seconds > 5.3
    print('corpse last seen / first absent (s)', round(last_age_seconds, 3), round(absent_age_seconds, 3))


def wait_samples(path, predicate):
    # 첫 렌더링과 캡처에 걸리는 시간은 PC마다 다르므로 실제 월드의 표본으로 다음 통지를 결정한다.
    deadline_seconds = time.monotonic() + 60
    while time.monotonic() < deadline_seconds:
        if path.exists():
            samples = read_samples(path)
            if samples[1] and samples[2] and predicate(samples):
                return
        time.sleep(.05)
    raise AssertionError(f'no matching monster motion samples: {path}')


def scenario(conn, log):
    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(conn, 'HBQI', 2, 0, 23, 1)
    assert frame(conn) == struct.pack('<HIQ', 3, 1, 0)
    send(conn, 'HBIQ', 4, 0, 1, 9000000001)
    assert frame(conn) == struct.pack('<H', 5)
    send(conn, 'HBQii', 6, 0, 23, 0, 0)
    for entity, x_cm, hp in [(1, 200, 50), (2, -200, 150)]:
        send(conn, 'HBQiiBiiIII', 7, 2, entity, x_cm, -560, 0, 0, 0, entity, hp, hp)
    path = Path(str(log) + '.positions.csv')
    wait_samples(path, lambda groups: all(rows[-1].world_seconds - rows[0].world_seconds >= 3.3 for rows in groups.values()))
    send(conn, 'HHQiiiiQiiii', 23, 2, 1, 200, -560, 200, 560, 2, -200, -560, -200, 560)
    wait_samples(path, lambda groups: all(len(rows) >= 10 and rows[-10].y_cm == 560 for rows in groups.values()))
    send(conn, 'HQIIHQII', 20, 23, 1, 1, 1, 1, 50, 0)
    # 마지막 타와 제거 통지가 늦어도 수명은 첫 사망 시점부터 센다. 우두머리는 계속 관찰한다.
    wait_samples(path, lambda groups: groups[1][-10].hp == 0)
    send(conn, 'HQIIHQII', 20, 23, 1, 1, 1, 1, 3, 0)
    send(conn, 'HQ', 8, 1)
    wait_log(log, 'event=nearby_monster_despawned id=1')
    try:
        extra = frame(conn)
    except (EOFError, ConnectionResetError):
        return
    raise AssertionError(('unexpected client request', extra.hex()))


def run(shots):
    output = ROOT / 'Build/Tests/MonsterMotion'
    output.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=output)) / 'UE.log'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(120)
        args = command(listener, log)
        fps = 10 if '--low-fps' in sys.argv and not shots else 60
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += f',t.MaxFPS {fps},MMO.Test.MonsterMovement'
        args[args.index('-seconds=8')] = '-seconds=20'
        args += ['-MonsterMotion']
        if fps == 10:
            args += ['-UseFixedTimeStep', '-FPS=10']
        if shots:
            # PNG 저장에 걸리는 실시간과 무관하게 게임 시간으로 초당 30장을 찍는다.
            args += ['-UseFixedTimeStep', '-FPS=30']
            args[args.index('-seconds=20')] = '-seconds=15'
            args.remove('-nullrhi')
            args.remove('-forcelogflush')
            args += ['-logflushinterval=0.1', '-ddc=(InstalledEnginePak,Local)', '-NoZenAutoLaunch',
                     f'-LocalDataCachePath={ROOT / "Build/Tests/SlashWire/DDC"}']
            args += ['-MonsterMotionShots', '-RenderOffScreen', '-windowed', '-ForceRes', '-ResX=1600', '-ResY=900', '-d3d11']
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(120 if shots else 35)
                scenario(conn, log)
            assert proc.wait(timeout=45) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    verify(Path(str(log) + '.positions.csv'))
    if shots:
        assert len(list(log.parent.glob('*.png'))) > 100, 'incomplete capture'
    print('PASS monster motion over TCP')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run('--shots' in sys.argv)
