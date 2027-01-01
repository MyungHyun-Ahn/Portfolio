"""Exercise Q/W/E/A through the UE controller and verify exact skill requests on TCP."""
import math
import os
import re
import select
import time
import socket
import struct
import subprocess
import tempfile
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log


def run():
    out = Path(os.environ.get('SLASH_WIRE_OUT', ROOT / 'Build/Tests/SlashWire'))
    out.mkdir(parents=True, exist_ok=True)
    directory = Path(tempfile.mkdtemp(dir=out))
    log = directory / 'UE.log'
    permit = directory / 'input'
    print(log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(120)
        args = command(listener, log)
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.Combat'
        args.remove('-nullrhi')
        args.remove('-forcelogflush')
        strict_fx = os.environ.get('REQUIRE_WHIRLWIND_FX') == '1'
        args[args.index('-seconds=8')] = '-seconds=150'
        args += ['-logflushinterval=0.1']
        args += ['-ddc=(InstalledEnginePak,Local)', f'-LocalDataCachePath={ROOT / "Build/Tests/SlashWire/DDC"}', '-NoZenAutoLaunch']
        args += ['-windowed', '-ForceRes', '-ResX=1280', '-ResY=720', '-RenderOffScreen', '-d3d11', '-AllowSoftwareRendering', '-MMOLanguage=en', f'-SlashPermit={permit.as_posix()}']
        if strict_fx:
            args.append('-ObserveWhirlwind')
        p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as c:
                c.settimeout(5)
                assert frame(c) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                send(c, 'HBQI', 2, 0, 23, 1)
                assert frame(c) == struct.pack('<HIQ', 3, 1, 0)
                send(c, 'HBIQ', 4, 0, 1, 111)
                assert frame(c) == struct.pack('<H', 5)
                send(c, 'HBQii', 6, 0, 23, 0, 0)
                send(c, 'HBQiiBiiIHII', 7, 1, 57, 0, 120, 0, 0, 0, 1, ord('a'), 100, 100)
                send(c, 'HBQiiBiiIII', 7, 2, 55, 120, 0, 0, 0, 0, 1, 100, 100)
                wait_log(log, 'event=nearby_monster_spawned id=55')
                permit.touch()
                wait_log(log, 'event=slash_input')
                first_move = struct.unpack('<Hiiii', frame(c))
                assert first_move[0] == 9, first_move
                send(c, 'HB', 10, 0)
                request = struct.unpack('<HIIQiiH', frame(c))
                assert request == (16, 1, 1, 55, 120, 0, 0), request
                print('ReqSkill', request, flush=True)
                wait_log(log, r'event=slash_view self=MM_Attack_01 observed=BS_Idle_Walk_Run target=\[Hyena +100/100\] head=\[Hyena +100/100\]')
                send(c, 'HBIIii', 17, 0, 1, 1, 0, 0)
                send(c, 'HQIiiii', 19, 57, 1, 0, 120, 120, 0)
                send(c, 'HQIIHQII', 20, 23, 1, 1, 1, 55, 28, 72)
                wait_log(log, r'observed=MM_Attack_01 target=\[Hyena +72/100\] head=\[Hyena +72/100\]')
                wait_log(log, r'self=BS_Idle_Walk_Run observed=BS_Idle_Walk_Run target=\[Hyena +72/100\]')
                # 처음부터 가득 찬 표본을 다시 읽지 않도록 피격 뒤의 회복 통지만 확인한다.
                send(c, 'HQI', 24, 55, 95)
                wait_log(log, r'target=\[Hyena +95/100\] head=\[Hyena +95/100\]')
                send(c, 'HQIIHQII', 20, 23, 1, 1, 1, 55, 95, 0)
                wait_log(log, r'head=\[Hyena +0/100\]')
                send(c, 'HQ', 8, 55)
                wait_log(log, r'event=nearby_monster_despawned id=55')
                # 외부 메시의 사망 클립 길이가 임시 도형보다 길 수 있다.
                deadline = time.monotonic() + 24
                while 'target=[] head=[]' not in log.read_text(encoding='utf-8-sig', errors='replace'):
                    assert time.monotonic() < deadline, 'death animation never released the despawned actor'
                    time.sleep(.05)
                text = log.read_text(encoding='utf-8-sig', errors='replace')
                fractions = [float(v) for v in re.findall(r'event=slash_icon ready=([.\d]+)', text)]
                assert fractions[0] == fractions[-1] == 1 and min(fractions) < .25, fractions
                print('Q material', fractions, flush=True)
                for role in ('self', 'peer'):
                    saw = re.findall(rf'event=slash_hand role={role} time=([.\d]+) hand=([-.:\d]+)', text)
                    assert saw and max(float(t) for t, _ in saw) > .6, (role, saw)
                    positions = [tuple(map(float, hand.split(':'))) for _, hand in saw]
                    travel = max(math.dist(positions[0], hand) for hand in positions)
                    assert travel > 5, (role, travel)
                    print(role, 'attack hand excursion cm', travel, flush=True)
                step = 0

                def key(cmd):
                    nonlocal step
                    step += 1
                    path = Path(str(permit) + str(step))
                    temp = path.with_suffix('.pending')
                    temp.write_text(cmd, encoding='ascii')
                    temp.rename(path)
                    wait_log(log, f'event=slash_command step={step} cmd={cmd}')
                    time.sleep(.06)

                send(c, 'HBQiiBiiIII', 7, 2, 99, 180, -80, 0, 0, 0, 1, 80, 100)
                send(c, 'HBQiiBiiIII', 7, 2, 88, 500, 50, 0, 0, 0, 2, 150, 150)
                wait_log(log, 'event=nearby_monster_spawned id=88')
                key('near')
                key('corner')
                key('q')
                assert not select.select([c], [], [], .2)[0], 'empty cursor selected a nearby monster'
                key('near')
                key('rmb')
                wait_log(log, rf'event=rmb_target step={step} label=\[\]')
                key('q')
                assert not select.select([c], [], [], .2)[0], 'hover without selection sent Q'
                key('click')
                hit = wait_log(log, rf'event=selection_ground step={step} x=(-?\d+) y=(-?\d+)')
                move = struct.unpack('<Hiiii', frame(c))
                assert move[:3] == (9, *map(int, hit.groups())), move
                send(c, 'HB', 10, 0)
                key('corner')
                key('q')
                assert struct.unpack('<HIIQiiH', frame(c)) == (16, 2, 1, 99, 180, -80, 0)
                wait_log(log, r'target=\[Hyena +80/100\]')
                send(c, 'HBIIii', 17, 0, 2, 1, 0, 0)
                key('far')
                key('rmb')
                wait_log(log, rf'event=rmb_target step={step} label=\[Hyena +80/100\]')
                assert not select.select([c], [], [], .2)[0], 'RMB sent a frame'
                send(c, 'HQ', 8, 88)
                wait_log(log, 'event=nearby_monster_despawned id=88')
                key('rmb')
                wait_log(log, rf'event=rmb_target step={step} label=\[Hyena +80/100\]')
                send(c, 'HQii', 15, 23, 0, 0)
                time.sleep(.4)

                key('near')
                key('disabled')
                assert not select.select([c], [], [], .2)[0], 'inactive skill key sent a frame'

                def expect_area(cmd, sequence, skill, candidates, origin=(0, 0)):
                    key(cmd)
                    match = wait_log(log, rf'event=skill_ground step={step} x=(-?\d+) y=(-?\d+)')
                    aim = tuple(map(int, match.groups()))
                    actual = frame(c)
                    expected = struct.pack('<HIIQiiH' + 'Q' * len(candidates),
                                           16, sequence, skill, 0, *aim, len(candidates), *candidates)
                    assert actual == expected, (cmd, expected.hex(), actual.hex())
                    send(c, 'HBIIii', 17, 0, sequence, skill, *origin)
                    return aim

                cursor_aim = expect_area('w', 3, 2, (99,))
                send(c, 'HQ', 8, 99)
                wait_log(log, 'event=nearby_monster_despawned id=99')
                key('ahead')
                ahead_aim = expect_area('e', 4, 3, ())
                assert ahead_aim != cursor_aim and (0, 0) not in (ahead_aim, cursor_aim), (ahead_aim, cursor_aim)
                active_step = step + 1  # The driver advances its step after dispatching the key.
                wait_log(log, rf'(?s)event=cast_view step={active_step} shown=1.*?event=cast_view step={active_step} shown=0')
                samples = re.findall(r'event=cast_view step=(\d+) shown=(\d) passive=(\d) fill=([.\d]+) gridY=([.\d]+) gap=([- .\d]+) center=([- .\d]+)',
                                     log.read_text(encoding='utf-8-sig', errors='replace'))
                visible = [(float(fill), float(gap), float(center)) for s, shown, passive, fill, _, gap, center in samples
                           if shown == '1' and int(s) == active_step and passive == '1' and float(fill) > 0]
                assert len(visible) >= 2 and visible[-1][0] > visible[0][0], visible
                assert all(0 < gap < 12 and abs(center) < 1 for _, gap, center in visible), visible
                assert all(int(s) == active_step for s, shown, *_ in samples if shown == '1'), samples
                assert len({y for _, _, _, _, y, _, _ in samples}) == 1, 'hotbar moved' 
                # 좌클릭을 누른 채 첫 이동 응답을 A 요청 뒤까지 보류한다. 응답을 받은 뒤에도 홀드 이동이 재개되면 안 된다.
                send(c, 'HBQiiBiiIII', 7, 2, 101, 100, 0, 0, 0, 0, 1, 100, 100)
                wait_log(log, 'event=nearby_monster_spawned id=101')
                if strict_fx:
                    # 촬영은 이동 입력 전에 별도의 관찰자 발동으로 끝낸다.
                    key('spin_capture')
                    def wait_image(name):
                        image = directory / name
                        deadline = time.monotonic() + 60
                        while not image.exists() or image.stat().st_size == 0:
                            assert p.poll() is None and time.monotonic() < deadline, name
                            time.sleep(.03)
                    wait_image('input-spin-base.png')
                    send(c, 'HQIiiii', 19, 57, 5, 0, 120, 0, 120)
                    for i in range(10):
                        wait_image(f'input-spin-{i:02}.png')
                    key('spin_done')
                key('hold')
                op, dest_x, dest_y, ox, oy = struct.unpack('<Hiiii', frame(c))
                assert (op, ox, oy) == (9, 0, 0) and dest_x > 0
                key('a')
                spin_step = step + 1
                op, seq, skill, target, ax, ay, count = struct.unpack('<HIIQiiH', frame(c))
                assert (op, seq, skill, target, count) == (16, 5, 5, 0, 0)
                assert 0 < ax < dest_x and ay == dest_y == 0, (ax, ay, dest_x, dest_y)
                if strict_fx:
                    send(c, 'HQIiiii', 19, 57, 5, -90, 120, -90, 120)
                send(c, 'HBIIii', 17, 0, 5, 5, ax, ay)
                wait_log(log, rf'event=spin_icon step={spin_step} quarter=0')
                key('a')  # new press during cooldown, not just key repeat
                send(c, 'HB', 10, 0)
                # A는 새 목적지 입력만 끊는다. 기존 목적지까지 도착하고 쿨다운이 끝날 때까지 추가 요청이 없어야 한다.
                wait_log(log, rf'(?s)event=slash_command step={step} cmd=a\b.*?event=entry_test_observation '
                              rf'[^\n]*pawn=1 [^\n]* x={dest_x}\.00 y={dest_y}\.00\b')
                wait_log(log, rf'(?s)event=spin_icon step={spin_step} quarter=0.*?event=spin_icon step=\d+ quarter=4')
                assert not select.select([c], [], [], 0)[0], 'unexpected packet after A cancelled held movement'
                final_x, final_y = dest_x, dest_y
                print('held A', (seq, skill, ax, ay), 'arrived without another request', (final_x, final_y), flush=True)
                key('release')
                key('repeat')  # ready, but not a press edge
                assert not select.select([c], [], [], .2)[0], 'repeat-only A sent a packet'
                # S uses the cursor even with a selected monster. Separate cast and spawn by a peer barrier.
                key('ahead')
                key('overlay')
                key('s')
                assert not select.select([c], [], [], .2)[0], 'UI sent S'
                key('uncover')
                expect_area('s', 6, 6, (), (final_x, final_y))
                fire_step = step + 1
                wait_log(log, rf'event=cast_view step={fire_step} shown=1')
                wait_log(log, rf'event=fireball_icon step={fire_step} quarter=0')
                wait_log(log, rf'(?s)event=cast_view step={fire_step} shown=1.*?event=cast_view step={fire_step} shown=0')
                key('s')
                assert not select.select([c], [], [], .1)[0], 'cooldown sent S'

                def count_projectiles(count):
                    key('projectiles')
                    wait_log(log, rf'event=projectile_count step={step} count={count}')

                send(c, 'HQIiiii', 18, 57, 6, -200, 120, 550, 120)
                send(c, 'HQIiiii', 19, 57, 6, -200, 120, 550, 120)
                count_projectiles(0)
                # A later observer may see this same object without seeing the caster.
                send(c, 'HBQiiBiiQI', 7, 4, 701, -200, 120, 1, 1300, 120, 57, 6)
                # 첫 에셋 로딩 프레임은 이동 전일 수 있어 실제 중간 좌표를 기다린다.
                wait_log(log, 'event=actor_fire_spawn role=S id=701')
                deadline = time.monotonic() + 3
                while True:
                    count_projectiles(1)
                    sample = wait_log(log, rf'event=projectile_view step={step} x=([-\d.]+) y=120.0 radius=60.0')
                    if float(sample.group(1)) != -200 or time.monotonic() >= deadline:
                        break
                assert -200 < float(sample.group(1)) < 1300, sample.group(0)
                # Existing projectile stays on its own trajectory across another cast and activation by its caster.
                send(c, 'HQIiiii', 18, 57, 6, 200, -40, -360, -40)
                send(c, 'HQIiiii', 19, 57, 6, 200, -40, -360, -40)
                time.sleep(1.4)
                count_projectiles(1)
                wait_log(log, rf'event=projectile_view step={step} x=1300.0 y=120.0 radius=60.0')
                send(c, 'HQ', 8, 701)
                time.sleep(.1)
                count_projectiles(0)
                wait_log(log, r'(?s)event=fireball_icon step=\d+ quarter=0.*?event=fireball_icon step=\d+ quarter=4')
                def areas(centers, hp):
                    key('areas')
                    wait_log(log, rf'event=area_count step={step} count={len(centers)}\b')
                    wait_log(log, rf'event=area_hp step={step} hp={hp}\b')
                    for x, y in centers:
                        wait_log(log, rf'event=area_view step={step} x={x} y={y} radius=250 visible=1')

                key('pillar_far')
                key('r')
                ground = wait_log(log, rf'event=skill_ground step={step} x=(-?\d+) y=(-?\d+)')
                assert math.dist(tuple(map(int, ground.groups())), (final_x, final_y)) > 800, ground.groups()
                assert not select.select([c], [], [], .2)[0], 'out-of-range R sent a frame'
                key('pillar_aim')
                aim = expect_area('r', 7, 4, (), (final_x, final_y))
                assert math.dist(aim, (final_x + 215, final_y - 310)) < 6, (aim, final_x, final_y)
                pillar_step = step + 1
                wait_log(log, rf'event=cast_view step={pillar_step} shown=1')
                wait_log(log, rf'event=pillar_icon step={pillar_step} quarter=0')
                send(c, 'HQIiiii', 18, 57, 4, -130, 120, *aim)
                send(c, 'HQIiiii', 19, 57, 4, -130, 120, *aim)
                areas([], 100)
                key('r')
                assert not select.select([c], [], [], .2)[0], 'cooldown sent R'
                # Both entities belong to the same observer-side caster. Only entity IDs distinguish them.
                send(c, 'HBQiiBiiQIii', 7, 3, 710, *aim, 0, 0, 0, 57, 4, *aim)
                second = (final_x - 200, final_y + 95)
                send(c, 'HBQiiBiiQIii', 7, 3, 711, *second, 0, 0, 0, 57, 4, *second)
                send(c, 'HQ', 8, 57)
                time.sleep(5.5)
                areas([aim, second], 100)
                key('pillar_photo')
                send(c, 'HQIIHQII', 20, 57, 122, 4, 1, 101, 30, 70)
                send(c, 'HQ', 8, 710)
                time.sleep(.15)
                areas([second], 70)
                wait_log(log, r'(?s)event=pillar_icon step=\d+ quarter=0.*?event=pillar_icon step=\d+ quarter=4')
                key('watch_area')
                key('sky')
                key('s')
                assert not select.select([c], [], [], .2)[0], 'sky sent S'
                key('sky_a')
                wait_log(log, rf'event=spin_ground step={step} hit=0')
                assert struct.unpack('<HIIQiiH', frame(c)) == (16, 8, 5, 0, final_x, final_y, 0)
                wait_log(log, rf'event=spin_icon step={step + 1} quarter=0')
                text = log.read_text(encoding='utf-8-sig', errors='replace')
                gauges = re.findall(r'event=cast_view step=(\d+) shown=(\d)', text)
                assert {int(s) for s, _ in gauges if int(s) >= spin_step} >= {spin_step, step + 1}
                assert not any(int(s) >= spin_step and int(s) not in (fire_step, pillar_step, pillar_step + 1, pillar_step + 2) and shown == '1' for s, shown in gauges)
                key('capture')
                if select.select([c], [], [], .2)[0]:
                    raise AssertionError('unexpected additional frame')
                if strict_fx:
                    wait_log(log, rf'event=spin_fx x={ax} y={ay} ')
                    wait_log(log, r'event=spin_fx x=-90 y=120 ')
                send(c, 'HBQiiBiiQI', 7, 4, 702, 90, -70, 0, 0, 0, 900, 6)
                time.sleep(.1)
                count_projectiles(1)
                key('watch_teardown')
                c.shutdown(socket.SHUT_WR)
                wait_log(log, 'event=projectile_teardown area_alive=0')
                assert p.wait(timeout=48) == 0
                for name in ('input-cooldown.png', 'input-ui.png', 'input-pillar.png'):
                    assert (directory / name).stat().st_size > 0, name
                print('PASS cursor selection, Q, cursor W and E, moving A, HP, S cast/cooldown and authoritative projectile movement; R range, cast/cooldown, two persistent ground actors, HP, despawn and teardown', flush=True)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
