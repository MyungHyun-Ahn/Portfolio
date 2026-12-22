"""Render server-owned R and S through a local scripted peer; --fallback masks the optional art."""
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from WorldEntryWire import ROOT, command, frame, send, wait_log


def run(fallback):
    base = ROOT / 'Build/Tests/ActorFireWire'
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='fallback-' if fallback else 'fire-', dir=base))
    log, permit = out/'UE.log', out/'input'
    print(out, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(100)
        args = command(listener, log)
        args.remove('-nullrhi')
        args.remove('-forcelogflush')
        args += ['-logflushinterval=0.1', '-AllowSoftwareRendering', '-NoAsyncShaderCompile']
        args[args.index('-seconds=8')] = '-seconds=40'
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.Combat'
        args += ['-windowed', '-ForceRes', '-ResX=1280', '-ResY=720', '-RenderOffscreen', '-d3d12', '-NoLiveCoding', f'-SlashPermit={permit.as_posix()}']
        if fallback:
            # 표의 에셋 경로를 같은 길이의 없는 폴더로 바꾼 게임 데이터 묶음을 읽힌다.
            data = out/'GameData'
            shutil.copytree(ROOT/'Client/MMO_Client/Content/GameData', data)
            for table in ('Skill/Skill.cdat', 'Effect/Effect.cdat'):
                path = data/table
                raw = path.read_bytes()
                assert b'/Game/Fab/' in raw, table
                path.write_bytes(raw.replace(b'/Game/Fab/', b'/Game/Fxx/'))
            args.append(f'-MMOGameData={data}')
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as peer:
                peer.settimeout(20)
                assert frame(peer) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                send(peer,'HBQI',2,0,23,1)
                assert frame(peer) == struct.pack('<HIQ',3,1,0)
                send(peer,'HBIQ',4,0,1,111)
                assert frame(peer) == struct.pack('<H',5)
                send(peer,'HBQii',6,0,23,0,0)
                wait_log(log,'event=self_spawned id=23')
                # 진입 때 스킬 연출 에셋을 미리 읽는다. --fallback은 표의 Fab 경로를 없는 폴더로 바꿨다.
                wait_log(log,r'event=skill_assets_preloaded loaded=\d+ missing=[1-9]' if fallback else r'event=skill_assets_preloaded loaded=[1-9]\d* missing=0')
                step = 0
                def observe(cmd):
                    nonlocal step
                    step += 1
                    tmp = out/'pending'; tmp.write_text(cmd); tmp.rename(out/f'input{step}')
                    wait_log(log,rf'event=slash_command step={step} cmd={cmd}')
                    return step
                def photo(label):
                    n = observe('observe'); file = out/f'input-view-{n:02}.png'
                    deadline = time.monotonic()+5
                    while time.monotonic() < deadline:
                        if file.exists() and file.stat().st_size > 1000:
                            try:
                                with file.open('rb') as image:
                                    image.seek(-12, 2)
                                    if image.read() == bytes.fromhex('0000000049454e44ae426082'):
                                        break
                            except PermissionError:
                                pass  # UE가 PNG를 쓰는 동안 파일을 잠글 수 있다.
                        time.sleep(.02)
                    else:
                        raise AssertionError(f'Incomplete screenshot: {file}')
                    file.rename(out/(label+'.png'))
                def spawned(role, entity):
                    layer = 'ground' if role == 'R' else 'niagara'
                    expected = int(not fallback)
                    core = f' core={expected}' if role == 'S' else ''
                    wait_log(log,rf'event=actor_fire_spawn role={role} id={entity} {layer}={expected}{core}')
                send(peer,'HBQiiBiiQIii',7,3,710,200,-280,0,0,0,57,4,200,-280)
                spawned('R',710); time.sleep(5.5)
                n=observe('areas'); wait_log(log,rf'event=area_view step={n} x=200 y=-280 radius=250 visible=1 transient=1 decals=0'); photo('R'); time.sleep(.18); photo('R-motion'); time.sleep(.25); photo('R-motion2')
                send(peer,'HQ',8,710); wait_log(log,'event=actor_fire_despawn role=R id=710'); n=observe('areas'); wait_log(log,rf'event=area_count step={n} count=0')
                # 정지 상태로 첫 렌더 비용을 치른 뒤 실제 Actor 위치를 프레임마다 읽는다.
                start_x = -260
                send(peer,'HBQiiBiiQI',7,4,701,start_x,220,0,0,0,57,6)
                spawned('S',701)
                n = observe('projectiles')
                wait_log(log,rf'event=projectile_view step={n} x={start_x}\.0 y=220\.0 radius=60\.0')
                photo('S-start')
                first = step + 1
                # 드라이버는 tick당 명령 하나를 소비한다. 첫 파일을 마지막에 공개한다.
                step += 100
                for index in range(step, first, -1):
                    command_name = 'observe' if index - first in (4, 9, 14) else 'projectiles'
                    (out/f'input{index}').write_text(command_name)
                tmp = out/'pending'
                tmp.write_text('projectiles')
                tmp.rename(out/f'input{first}')
                send(peer,'HHQiiii',23,1,701,start_x,220,180,220)
                wait_log(log,rf'event=slash_command step={step} cmd=projectiles')
                samples = [float(x) for n,x in re.findall(
                    r'event=projectile_view step=(\d+) x=([-\d.]+) y=220\.0 radius=60\.0',
                    log.read_text(encoding='utf-8-sig',errors='replace')) if first <= int(n) <= step]
                assert samples and samples[-1] == 180 and any(start_x < x < 180 for x in samples[:-1]), samples
                photo('S')
                for x, y, dest_x, dest_y, yaw, fx, fy in [(180, 220, -180, 220, 180, -1., 0.),
                                                          (-180, 220, 20, 420, 45, .707, .707)]:
                    send(peer, 'HHQiiii', 23, 1, 701, x, y, dest_x, dest_y)
                    deadline = time.monotonic() + 5
                    while time.monotonic() < deadline:
                        n = observe('projectiles')
                        match = wait_log(log, rf'event=projectile_view step={n} x=([-\d.]+) y=([-\d.]+) radius=[\d.]+ transient=1 actor_yaw=([-\d.]+) flame_x=([-\d.]+) flame_y=([-\d.]+)')
                        px, py, actor, flame_x, flame_y = map(float, match.groups())
                        if (px, py) == (dest_x, dest_y):
                            assert abs(abs(actor) - yaw) < .1 and (yaw == 180 or actor > 0), match.group()
                            assert (flame_x, flame_y) == ((0., 0.) if fallback else (-fx, -fy)), match.group()
                            break
                    else:
                        raise AssertionError(('destination not reached', dest_x, dest_y))
                send(peer,'HQ',8,701); wait_log(log,'event=actor_fire_despawn role=S id=701'); n=observe('projectiles'); wait_log(log,rf'event=projectile_count step={n} count=0'); photo('cleared')
            assert not re.search(r'M_S_Fireball\.uasset: Failed to compile', log.read_text(encoding='utf-8-sig', errors='replace'))
            print('PASS', out, flush=True)
        finally:
            if proc.poll() is None: proc.terminate()
            proc.wait(timeout=20)


if __name__=='__main__':
    run('--fallback' in sys.argv)
