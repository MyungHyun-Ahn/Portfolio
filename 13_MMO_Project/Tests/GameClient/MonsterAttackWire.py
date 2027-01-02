"""공격 자세와 방향을 확인한다. --shots로 30fps 화면의 물기를 검사하고(Pillow 필요), --forest로 숲에서 실행한다."""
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

from WorldEntryWire import ROOT, command, frame, send

BITE = 100001
CLAW = 100002
Sample = namedtuple('Sample', 'world_seconds clip position_seconds rate yaw_deg hp head_cm paw_cm x_cm y_cm')


def read_samples(path):
    groups = {1: [], 2: []}
    # UE가 쓰는 중인 마지막 줄은 다음 표본에서 읽는다.
    for row in csv.reader(path.read_text(encoding='utf-8').split('\n')[:-1]):
        assert len(row) == 14, ('Hyena mesh and animations required', row)
        entity, _, x_cm, y_cm, yaw_deg, box_deg, hp, now_seconds, asset, pos_seconds, rate, _, head_cm, paw_cm = row
        assert math.isclose(float(yaw_deg), float(box_deg), abs_tol=.01), row
        groups[int(entity)].append(Sample(float(now_seconds), asset.rsplit('_', 1)[-1], float(pos_seconds),
                                          float(rate), float(yaw_deg), int(hp), float(head_cm), float(paw_cm),
                                          float(x_cm), float(y_cm)))
    return groups


def verify_attack(rows, clip, cast_seconds, contact_seconds, duration_seconds):
    attack = [s for s in rows if s.clip == clip]
    assert attack and rows[-1].clip == 'Idle', (clip, rows[-2:])
    start_seconds = attack[0].world_seconds
    end_seconds = next(s.world_seconds for s in rows if s.world_seconds > start_seconds and s.clip == 'Idle')
    assert abs(end_seconds - start_seconds - duration_seconds) < .08, (clip, end_seconds - start_seconds)
    assert all(math.isclose(s.rate, contact_seconds / cast_seconds, abs_tol=.001) for s in attack)
    assert all(abs(s.position_seconds - (s.world_seconds - start_seconds) * s.rate) < .01 for s in attack), clip
    # 메시의 +Y 방향으로 머리나 앞발이 가장 멀리 나간 표본을 찾는다. 첫 표본은 전환 직전의 자세일 수 있다.
    peak = max(attack[1:], key=lambda s: s.head_cm if clip == 'Atk' else s.paw_cm)
    assert (peak.head_cm > 120 if clip == 'Atk' else peak.paw_cm > 180), peak
    assert abs(peak.world_seconds - start_seconds - cast_seconds) < .06, peak
    contact = min(attack, key=lambda s: abs(s.world_seconds - start_seconds - cast_seconds))
    assert abs(contact.position_seconds - contact_seconds) < .035, contact
    assert (contact.head_cm > 120 if clip == 'Atk' else contact.paw_cm > 175), contact
    print(clip, 'contact/peak/end (s)', round(contact.world_seconds - start_seconds, 3),
          round(peak.world_seconds - start_seconds, 3), round(end_seconds - start_seconds, 3))
    return contact


def scenario(conn, log, frame_seconds, map_id):
    path = Path(str(log) + '.positions.csv')

    def until(label, predicate):
        deadline_seconds = time.monotonic() + 40
        while time.monotonic() < deadline_seconds:
            if path.exists():
                groups = read_samples(path)
                if groups[1] and groups[2] and predicate(groups[1][-1], groups[2][-1]):
                    return groups
            time.sleep(.005)
        raise AssertionError((label, path))

    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(conn, 'HBQI', 2, 0, 23, map_id)
    assert frame(conn) == struct.pack('<HIQ', 3, map_id, 0)
    send(conn, 'HBIQ', 4, 0, map_id, 9000000000 + map_id)
    assert frame(conn) == struct.pack('<H', 5)
    # 평지와 숲의 나무 그늘에서 같은 간격과 방향으로 공격한다.
    x_cm, y_cm = (520, -530) if map_id == 2 else (0, 0)
    hyena_y_cm, boss_y_cm = y_cm - 100, y_cm + 155
    send(conn, 'HBQii', 6, 0, 23, x_cm, y_cm)
    for entity, spawn_y_cm, hp in [(1, hyena_y_cm, 50), (2, boss_y_cm, 150)]:
        send(conn, 'HBQiiBiiIII', 7, 2, entity, x_cm, spawn_y_cm, 0, 0, 0, entity, hp, hp)
    until('spawn', lambda a, b: a.clip == b.clip == 'Idle' and a.position_seconds > 1)

    send(conn, 'HQIiiii', 18, 1, BITE, x_cm, hyena_y_cm, x_cm + 100, hyena_y_cm)
    send(conn, 'HQIiiii', 18, 2, CLAW, x_cm, boss_y_cm, x_cm, y_cm)
    start = until('cast', lambda a, b: a.clip == 'Atk' and b.clip == 'Atk3')
    assert start[1][-1].yaw_deg == 0 and start[2][-1].yaw_deg == -90
    # 정지 통지가 한 번 더 와도 공격은 계속되어야 한다.
    send(conn, 'HQii', 14, 2, x_cm, boss_y_cm)
    # 클립 배율이 틀려도 발동 시각이 따라 바뀌지 않게 월드 시간으로 통지를 예약한다. 다음 프레임에 UE가 받는다.
    bite_start_seconds = next(s.world_seconds for s in start[1] if s.clip == 'Atk')
    claw_start_seconds = next(s.world_seconds for s in start[2] if s.clip == 'Atk3')
    until('bite contact', lambda a, b: a.world_seconds - bite_start_seconds >= .3 - frame_seconds - .00001)
    send(conn, 'HQIiiii', 19, 1, BITE, x_cm, hyena_y_cm, x_cm, y_cm)
    until('bite turns', lambda a, b: a.clip == 'Atk' and a.yaw_deg == 90)
    until('claw contact', lambda a, b: b.world_seconds - claw_start_seconds >= .6 - frame_seconds - .00001)
    # 할퀴기의 서버 발동 방향은 시전 때와 같다. 앞발과 발톱 궤적을 같은 화면에서 비교한다.
    send(conn, 'HQIiiii', 19, 2, CLAW, x_cm, boss_y_cm, x_cm, y_cm)
    end = until('return to idle', lambda a, b: a.clip == b.clip == 'Idle')
    verify_attack(end[1], 'Atk', .3, .3, .6)
    verify_attack(end[2], 'Atk3', .6, .5, 1.6)
    assert end[1][-1].yaw_deg == 90 and end[2][-1].yaw_deg == -90

    # 크기가 다른 우두머리도 같은 물기 메시가 입에 닿는지 촬영한다.
    send(conn, 'HQIiiii', 18, 2, BITE, x_cm, boss_y_cm, x_cm, y_cm)
    boss = until('boss cast', lambda a, b: b.clip == 'Atk')
    boss_start_seconds = next(s.world_seconds for s in boss[2] if s.clip == 'Atk')
    until('boss contact', lambda a, b: b.world_seconds - boss_start_seconds >= .3 - frame_seconds - .00001)
    send(conn, 'HQIiiii', 19, 2, BITE, x_cm, boss_y_cm, x_cm, y_cm)
    after_bite = until('boss idle', lambda a, b: b.clip == 'Idle')
    verify_attack(after_bite[2][len(end[2]):], 'Atk', .3, .3, .6)

    # 같은 물기도 다음 시전은 처음부터 재생한다. 조준점이 시전 위치와 같으면 이전 방향을 유지한다.
    send(conn, 'HQIiiii', 18, 2, BITE, x_cm, boss_y_cm, x_cm, boss_y_cm)
    before = until('boss bite', lambda a, b: b.clip == 'Atk' and b.position_seconds > .2)
    assert before[2][-1].yaw_deg == -90
    send(conn, 'HQIiiii', 18, 2, BITE, x_cm, boss_y_cm, x_cm + 100, boss_y_cm)
    until('next cast', lambda a, b: b.clip == 'Atk' and b.yaw_deg == 0 and b.position_seconds < .1)
    send(conn, 'HQIiiii', 18, 2, CLAW, x_cm, boss_y_cm, x_cm, y_cm)
    recovery = until('claw recovery', lambda a, b: b.clip == 'Atk3' and b.position_seconds > .8)
    send(conn, 'HHQiiii', 23, 1, 2, x_cm, boss_y_cm, x_cm, y_cm + 360)
    # 이동 통지를 받은 표본에서 방향이 -Y에서 +Y로 바뀐다. 좌표가 바뀌기 전부터 달려야 한다.
    moving = until('interrupt by movement', lambda a, b: b.yaw_deg == 90 and b.position_seconds > 0)
    first_move = next(s for s in moving[2][len(recovery[2]):] if s.yaw_deg == 90)
    assert first_move.clip == 'Run', first_move
    until('arrival', lambda a, b: b.clip == 'Idle')

    # 서버의 몬스터는 도착해 시전하는데 화면에서는 아직 걷고 있다. 시전 좌표에 서서 공격이 끝까지 이어져야 한다.
    send(conn, 'HHQiiii', 23, 1, 2, x_cm, y_cm + 360, x_cm, boss_y_cm)
    walking = until('walk back', lambda a, b: b.clip == 'Run' and b.yaw_deg == -90 and b.position_seconds > 0)
    send(conn, 'HQIiiii', 18, 2, BITE, x_cm, boss_y_cm, x_cm, y_cm)
    attacked = until('cast while walking', lambda a, b: b.clip == 'Idle')[2][len(walking[2]):]
    clips = [s.clip for s in attacked]
    assert 'Run' not in clips[clips.index('Atk'):], ('attack interrupted by walking', clips)
    # 벌어진 거리는 0.1초 동안 좁혀지므로, 이빨이 닿을 때는 시전 좌표에 있어야 한다.
    contact = verify_attack(attacked, 'Atk', .3, .3, .6)
    assert abs(contact.x_cm - x_cm) < .01 and abs(contact.y_cm - boss_y_cm) < .01, ('attack away from the cast origin', contact)

    send(conn, 'HQIiiii', 18, 1, BITE, x_cm, hyena_y_cm, x_cm, y_cm)
    until('before lethal hit', lambda a, b: a.clip == 'Atk' and a.position_seconds > .1)
    send(conn, 'HQIIHQII', 20, 23, 1, 1, 1, 1, 50, 0)
    dead = until('death', lambda a, b: a.hp == 0)
    first_dead = next(s for s in dead[1] if s.hp == 0)
    assert first_dead.clip == 'Die', first_dead
    send(conn, 'HQIiiii', 19, 1, BITE, x_cm, hyena_y_cm, x_cm + 100, hyena_y_cm)
    send(conn, 'HQIiiii', 18, 1, CLAW, x_cm, hyena_y_cm, x_cm + 100, hyena_y_cm)
    until('death wins', lambda a, b: a.clip == 'Die' and a.position_seconds > .7 and a.yaw_deg == 90)
    try:
        extra = frame(conn)
    except (EOFError, ConnectionResetError):
        return
    raise AssertionError(('unexpected client request', extra.hex()))


def verify_bite_frames(log):
    from PIL import Image, ImageChops

    # 이 장면의 카메라(1600×900)에서 두 물기의 위아래 턱은 화면 좌우에 놓인다.
    # Phase가 정상이어도 두 UV 마스크가 모두 RG이면 테두리가 먼저 사라진다.
    path = Path(str(log) + '.positions.csv')
    groups = read_samples(path)
    for entity, center_px in ((1, 796), (2, 830)):
        start_seconds = next(s.world_seconds for s in groups[entity] if s.clip == 'Atk')
        contact_seconds = start_seconds + .3
        counts = []
        for offset in (1, 2, 3, 4, 5, 8):
            seconds = contact_seconds + offset / 30
            with Image.open(f'{path}-{seconds:.3f}.png') as frame_image:
                assert frame_image.size == (1600, 900), frame_image.size
                crop = frame_image.crop((center_px - 32, 406, center_px + 32, 481)).convert('RGB')
            # 흰 바닥과 캐릭터를 빼고 중앙의 이빨이 아닌 양쪽 붉은 테두리를 각각 센다.
            r, g, b = crop.split()
            red = ImageChops.subtract(r, ImageChops.lighter(g, b))
            left = sum(red.crop((0, 0, 23, 75)).histogram()[66:])
            right = sum(red.crop((41, 0, 64, 75)).histogram()[66:])
            counts.append((left, right))
        print('bite rim pixels', entity, counts)
        # 발동 뒤 첫 5프레임 중 4프레임 이상 양쪽 턱이 모두 보이고, 8프레임째에는 양쪽 다 사라진다.
        assert sum(min(pair) >= 20 for pair in counts[:5]) >= 4, ('missing bite rims', entity, counts)
        assert max(counts[-1]) < 20, ('bite still visible', entity, counts)


def run(should_capture_shots, map_id):
    output = ROOT / 'Build/Tests/MonsterAttack'
    output.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=output)) / 'UE.log'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(120)
        args = command(listener, log)
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.MonsterMovement'
        args[args.index('-seconds=8')] = '-seconds=14'
        args += ['-MonsterAttack']
        if should_capture_shots:
            args.remove('-nullrhi')
            args.remove('-forcelogflush')
            args += ['-UseFixedTimeStep', '-FPS=30', '-MonsterMotionShots', '-RenderOffScreen', '-windowed',
                     '-ForceRes', '-ResX=1600', '-ResY=900', '-d3d11', '-ddc=(InstalledEnginePak,Local)',
                     '-NoZenAutoLaunch', f'-LocalDataCachePath={ROOT / "Build/Tests/SlashWire/DDC"}']
        else:
            # PC가 바빠 프레임이 밀려도 게임 시간은 1/60초씩만 흐르게 한다. 앞발이 닿는 순간은 짧아서, 한 번만 밀려도 뻗기 전의 자세를 보게 된다.
            args.append('-ini:Engine:[/Script/Engine.Engine]:bUseFixedFrameRate=True,[/Script/Engine.Engine]:FixedFrameRate=60')
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(100 if should_capture_shots else 30)
                scenario(conn, log, 1 / (30 if should_capture_shots else 60), map_id)
            assert proc.wait(timeout=45) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    if should_capture_shots:
        assert len(list(log.parent.glob('*.png'))) > 100, 'incomplete capture'
        verify_bite_frames(log)
    print('PASS monster attacks over TCP')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run('--shots' in sys.argv, 2 if '--forest' in sys.argv else 1)
