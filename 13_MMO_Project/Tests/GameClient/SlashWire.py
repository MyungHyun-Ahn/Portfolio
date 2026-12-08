"""Exercise Q through a real UE controller and verify the target request on TCP."""
import math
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
        args[args.index('-seconds=8')] = '-seconds=40'
        args += ['-logflushinterval=0.1']
        args += ['-ddc=(InstalledEnginePak,Local)', f'-LocalDataCachePath={out / "DDC"}', '-NoZenAutoLaunch']
        args += ['-windowed', '-ForceRes', '-ResX=1280', '-ResY=720', '-RenderOffScreen', '-d3d11', '-AllowSoftwareRendering', '-MMOLanguage=en', f'-SlashPermit={permit.as_posix()}']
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
                ray = wait_log(log, r'event=slash_ray x=(-?\d+) y=(-?\d+)')
                x, y = map(int, ray.groups())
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

                send(c, 'HBQiiBiiIII', 7, 2, 77, x, y, 0, 0, 0, 1, 90, 100)
                wait_log(log, 'event=nearby_monster_spawned id=77')
                key('rmb')
                wait_log(log, r'target=\[Hyena +90/100\]')
                key('q')
                assert x*x + y*y > 290**2, (x, y)
                send(c, 'HBQiiBiiIII', 7, 2, 99, 180, -80, 0, 0, 0, 1, 80, 100)
                send(c, 'HBQiiBiiIII', 7, 2, 88, 500, 50, 0, 0, 0, 2, 150, 150)
                wait_log(log, 'event=nearby_monster_spawned id=88')
                key('cursor')
                key('near')
                key('rmb')
                wait_log(log, r'target=\[Hyena +80/100\]')
                key('q')
                assert struct.unpack('<HIIQiiH', frame(c)) == (16, 2, 1, 99, 180, -80, 0)
                key('far')
                key('rmb')
                wait_log(log, r'target=\[Alpha Hyena +150/150\]')
                time.sleep(.85)
                key('q')
                key('disabled')
                key('corner')
                key('rmb')
                start = log.read_text(encoding='utf-8-sig', errors='replace').split('cmd=corner')[-1]
                assert 'target=[]' in start, start[-800:]
                key('far')
                key('rmb')
                send(c, 'HQ', 8, 88)
                wait_log(log, r'event=nearby_monster_despawned id=88')
                time.sleep(.2)
                end = log.read_text(encoding='utf-8-sig', errors='replace').split('event=nearby_monster_despawned id=88')[-1]
                assert 'target=[]' in end, end[-800:]

                key('capture')
                if select.select([c], [], [], .2)[0]:
                    raise AssertionError('unexpected additional frame')
                assert p.wait(timeout=48) == 0
                for name in ('input-cooldown.png', 'input-ui.png'):
                    assert (directory / name).stat().st_size > 0, name
                print('PASS look/cursor selection, fallback and selected Q, HP, poses and slot cooldown', flush=True)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run()
