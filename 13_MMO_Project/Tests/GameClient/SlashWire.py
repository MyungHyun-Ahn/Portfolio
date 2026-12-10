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
    out = ROOT / 'Build/Tests/SlashWire'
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
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.Slash'
        args.remove('-nullrhi')
        args.remove('-forcelogflush')
        strict_fx = os.environ.get('REQUIRE_WHIRLWIND_FX') == '1'
        args[args.index('-seconds=8')] = '-seconds=150'
        args += ['-logflushinterval=0.1']
        args += ['-ddc=(InstalledEnginePak,Local)', f'-LocalDataCachePath={out / "DDC"}', '-NoZenAutoLaunch']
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
                send(c, 'HBQiiBiiIH', 7, 1, 57, 0, 120, 0, 0, 0, 1, ord('a'))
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
                send(c, 'HQIIHQII', 20, 23, 1, 1, 1, 55, 72, 0)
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

                def expect_area(cmd, sequence, skill, candidates):
                    key(cmd)
                    match = wait_log(log, rf'event=skill_ground step={step} x=(-?\d+) y=(-?\d+)')
                    aim = tuple(map(int, match.groups()))
                    actual = frame(c)
                    expected = struct.pack('<HIIQiiH' + 'Q' * len(candidates),
                                           16, sequence, skill, 0, *aim, len(candidates), *candidates)
                    assert actual == expected, (cmd, expected.hex(), actual.hex())
                    send(c, 'HBIIii', 17, 0, sequence, skill, 0, 0)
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
                # Keep LMB held and its first request pending across A. After the ACK,
                # another start must come from held sampling, not another press.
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
                op, final_x, final_y, rx, ry = struct.unpack('<Hiiii', frame(c))
                assert op == 9 and rx > ax and ry == ay, (op, rx, ry, ax, ay)
                print('held A', (seq, skill, ax, ay), 'resumed move', (op, final_x, final_y, rx, ry), flush=True)
                key('release')
                send(c, 'HB', 10, 0)
                wait_log(log, rf'(?s)event=spin_icon step={spin_step} quarter=0.*?event=spin_icon step=\d+ quarter=4')
                key('repeat')  # ready, but not a press edge
                assert not select.select([c], [], [], .2)[0], 'repeat-only A sent a packet'
                key('sky')
                key('sky_a')
                wait_log(log, rf'event=spin_ground step={step} hit=0')
                assert struct.unpack('<HIIQiiH', frame(c)) == (16, 6, 5, 0, final_x, final_y, 0)
                wait_log(log, rf'event=spin_icon step={step + 1} quarter=0')
                text = log.read_text(encoding='utf-8-sig', errors='replace')
                gauges = re.findall(r'event=cast_view step=(\d+) shown=(\d)', text)
                assert {int(s) for s, _ in gauges if int(s) >= spin_step} >= {spin_step, step + 1}
                assert not any(int(s) >= spin_step and shown == '1' for s, shown in gauges)
                key('capture')
                if select.select([c], [], [], .2)[0]:
                    raise AssertionError('unexpected additional frame')
                if strict_fx:
                    wait_log(log, rf'event=spin_fx x={ax} y={ay} ')
                    wait_log(log, r'event=spin_fx x=-90 y=120 ')
                key('finish')
                assert p.wait(timeout=48) == 0
                for name in ('input-cooldown.png', 'input-ui.png'):
                    assert (directory / name).stat().st_size > 0, name
                print('PASS cursor selection, Q, cursor W and E, moving A, HP, poses and slot cooldown', flush=True)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
