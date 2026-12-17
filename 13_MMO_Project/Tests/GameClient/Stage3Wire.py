"""계획 005 3단계. 별도 UE 게임과 로컬 wire fixture를 실행한다."""
from pathlib import Path
import argparse
import json
import re
import select
import socket
import struct
import subprocess
import tempfile
import time

from WorldEntryWire import ROOT, command, frame, send, wait_log


def exercise(conn, directory, red, ui):
    log = directory / 'UE.log'
    assert frame(conn) == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
    send(conn, 'HBQI', 2, 0, 23, 1)
    assert frame(conn) == struct.pack('<HIQ', 3, 1, 0)
    send(conn, 'HBIQ', 4, 0, 1, 111)
    assert frame(conn) == struct.pack('<H', 5)
    send(conn, 'HBQii', 6, 0, 23, 0, 0)
    for entity, y, kind, hp in [(99, -110, 1, 80), (88, 110, 2, 145)]:
        send(conn, 'HBQiiBiiIII', 7, 2, entity, 100, y, 0, 0, 0, kind, hp, 150)
    wait_log(log, 'event=nearby_monster_spawned id=88')
    step = 0

    def key(cmd):
        nonlocal step
        step += 1
        path = directory / f'input{step}'
        temp = path.with_suffix('.pending')
        temp.write_text(cmd, encoding='ascii')
        temp.rename(path)
        wait_log(log, f'event=slash_command step={step} cmd={cmd}')
        return step

    if red:
        key('near')
        key('hold')
        move = struct.unpack('<Hiiii', frame(conn))
        assert move[0] == 9, move
        key('release')
        print('left click move', move, flush=True)
        wait_log(log, r'event=slash_view[^\n]*target=\[Hyena +80/150\]')
        raise RuntimeError('baseline unexpectedly supports click selection')

    report = {'frames': {}, 'moves': [], 'skill': None}

    def quiet():
        assert not select.select([conn], [], [], .2)[0], 'unexpected wire request'

    def observe(name, sword, target, depths):
        time.sleep(.2)
        n = key('observe')
        view = wait_log(log, rf'event=selection_view step={n} sword=(\d) target=\[([^\]]*)\]')
        assert (int(view[1]), ' '.join(view[2].split())) == (sword, target), (name, view.group())
        rows = re.findall(rf'event=selection_actor step={n} id=(\d+) hp=(\d+) depth=(\d+) rect=([-\d:]+)',
                          log.read_text(encoding='utf-8-sig', errors='replace'))
        assert {int(i): int(d) for i, _, d, _ in rows} == depths, (name, rows)
        if name in ('outline-a', 'outline-b', 'clicked-a', 'dead'):
            proxy = wait_log(log, rf'event=near_proxy step={n} count=(\d+) same=(\d) visible=(\d)')
            assert tuple(map(int, proxy.groups())) == (1, 1, depths[99]), (name, proxy.group())
        image = directory / f'input-view-{n:02}.png'
        deadline = time.monotonic() + 10
        while not image.exists() or image.stat().st_size < 12 or image.read_bytes()[-8:-4] != b'IEND':
            assert time.monotonic() < deadline, image
            time.sleep(.03)
        report['frames'][name] = {'image': image.name, 'target': target, 'sword': sword,
                                  'actors': {i: {'hp': int(h), 'depth': int(d), 'rect': list(map(int, r.split(':')))}
                                             for i, h, d, r in rows}}
        (directory / 'observations.json').write_text(json.dumps(report, indent=2), encoding='utf8')

    def click():
        n = key('click')
        hit = wait_log(log, rf'event=selection_ground step={n} x=(-?\d+) y=(-?\d+)')
        move = struct.unpack('<Hiiii', frame(conn))
        assert move[:3] == (9, *map(int, hit.groups())), move
        send(conn, 'HB', 10, 0)
        report['moves'].append(move)
        quiet()

    neither = {99: 0, 88: 0}
    a = {99: 1, 88: 0}
    b = {99: 0, 88: 1}
    hyena = 'Hyena 80/150'
    # 첫 장면의 메시 스트리밍과 자동 노출이 끝난 뒤 기준 프레임을 잡는다.
    time.sleep(4)
    if ui:
        key('near')
        time.sleep(.15)
        click()
        time.sleep(.55)
        key('far')
        observe('behind-ui', 1, hyena, b)
        key('overlay')
        time.sleep(.2)
        key('ui_click')
        wait_log(log, 'event=selection_ui_clicked')
        observe('ui', 0, hyena, neither)
        quiet()
        key('finish')
        return
    key('corner')
    observe('baseline', 0, '', neither)
    key('near')
    observe('outline-a', 1, '', a)
    key('far')
    observe('outline-b', 1, '', b)
    key('near')
    time.sleep(.15)
    click()
    time.sleep(.55)
    key('near')
    observe('clicked-a', 1, hyena, a)
    key('capture')
    (directory / 'input-ui.png').rename(directory / 'clicked-hp.png')
    key('far')
    observe('handoff', 1, hyena, b)
    key('q')
    skill = struct.unpack('<HIIQiiH', frame(conn))
    assert skill == (16, 1, 1, 99, 100, -110, 0), skill
    report['skill'] = skill
    send(conn, 'HBIIii', 17, 0, 1, 1, 0, 0)
    observe('q', 1, hyena, b)
    key('capture')
    (directory / 'input-ui.png').rename(directory / 'q-hp.png')
    key('ahead')
    click()
    observe('ground', 0, hyena, neither)
    time.sleep(2)
    key('far')
    observe('before-remove', 1, hyena, b)
    send(conn, 'HQ', 8, 88)
    wait_log(log, 'event=nearby_monster_despawned id=88')
    observe('removed', 0, hyena, {99: 0})
    key('near')
    time.sleep(.15)
    click()
    time.sleep(3)
    key('near')
    observe('before-death', 1, hyena, {99: 1})
    send(conn, 'HQIIHQII', 20, 23, 1, 1, 1, 99, 80, 0)
    observe('dead', 0, '', {99: 0})
    assert report['frames']['dead']['actors']['99']['hp'] == 0
    key('q')
    quiet()
    key('finish')


def run(red, ui=False):
    out = ROOT / 'Build/Tests/Stage3'
    out.mkdir(parents=True, exist_ok=True)
    directory = Path(tempfile.mkdtemp(prefix='red-' if red else ('ui-' if ui else 'run-'), dir=out))
    log = directory / 'UE.log'
    print(directory, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(360)
        args = command(listener, log)
        args.remove('-nullrhi')
        args.remove('-forcelogflush')
        args.append('-logflushinterval=0.1')
        args[args.index('-seconds=8')] = '-seconds=160'
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.Combat'
        args += ['-ddc=InstalledNoZenLocalFallback', f'-LocalDataCachePath={Path(tempfile.gettempdir()) / "MonsterOutlineDDC"}',
                 f'-ShaderWorkingDir={directory / "Shaders"}', '-NoAsyncShaderCompile',
                 '-NoZenAutoLaunch', '-windowed', '-ForceRes', '-ResX=1280', '-ResY=720', '-RenderOffScreen',
                 '-d3d12', '-AllowSoftwareRendering', '-MMOLanguage=en', f'-SlashPermit={(directory / "input").as_posix()}']
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(10)
                exercise(conn, directory, red, ui)
            assert proc.wait(timeout=20) == 0
            if not ui:
                subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                                str(Path(__file__).with_name('Stage3Outline.ps1')), str(directory)], check=True)
            print('PASS', directory, flush=True)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    parser = argparse.ArgumentParser()
    parser.add_argument('--red', action='store_true')
    red = parser.parse_args().red
    if not red:
        run(False, ui=True)
    run(red)
