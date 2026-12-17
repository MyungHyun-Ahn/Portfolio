"""좌클릭 선택과 Q 접근을 별도 UE 게임 프로세스의 TCP 요청으로 검증한다."""
import argparse
import json
import select
import socket
import struct
import subprocess
import tempfile
import time
import uuid
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log


def run(label):
    directory = ROOT / 'Build/Tests/Stage4' / f'{label}-{uuid.uuid4().hex[:8]}'
    directory.mkdir(parents=True)
    log = directory / 'UE.log'
    packets = []
    print(directory, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        args = command(listener, log)
        args.remove('-nullrhi')
        args.remove('-forcelogflush')
        args[args.index('-seconds=8')] = '-seconds=120'
        args[args.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 60,MMO.Test.Combat'
        args += ['-ddc=InstalledNoZenLocalFallback',
                 f'-LocalDataCachePath={Path(tempfile.gettempdir()) / "MonsterOutlineDDC"}',
                 '-NoZenAutoLaunch', '-NoAsyncShaderCompile', f'-ShaderWorkingDir={directory / "Shaders"}',
                 '-logflushinterval=0.1', '-RenderOffScreen', '-windowed', '-ForceRes', '-ResX=1280', '-ResY=720',
                 '-d3d12', '-AllowSoftwareRendering', '-MMOLanguage=en', f'-SlashPermit={directory / "input"}']
        proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            with listener.accept()[0] as conn:
                conn.settimeout(6)
                step = 0

                def key(cmd):
                    nonlocal step
                    step += 1
                    path = directory / f'input{step}'
                    tmp = path.with_suffix('.pending')
                    tmp.write_text(cmd, encoding='ascii')
                    tmp.rename(path)
                    wait_log(log, f'event=slash_command step={step} cmd={cmd}')
                    time.sleep(.06)

                def receive():
                    data = frame(conn)
                    packets.append({'step': step, 'op': int.from_bytes(data[:2], 'little'), 'hex': data.hex()})
                    (directory / 'packets.json').write_text(json.dumps(packets, indent=2))
                    return data

                def quiet(delay=.3):
                    if select.select([conn], [], [], delay)[0]:
                        raise AssertionError(('unexpected frame', step, receive().hex()))

                def click():
                    key('click')
                    hit = wait_log(log, rf'event=selection_ground step={step} x=(-?\d+) y=(-?\d+)')
                    move = struct.unpack('<Hiiii', receive())
                    assert move[:3] == (9, *map(int, hit.groups())), move
                    send(conn, 'HB', 10, 0)
                    quiet(.05)

                assert receive() == struct.pack('<HI', 1, 3) + '407'.encode('utf-16le')
                send(conn, 'HBQI', 2, 0, 23, 1)
                assert receive() == struct.pack('<HIQ', 3, 1, 0)
                send(conn, 'HBIQ', 4, 0, 1, 111)
                assert receive() == struct.pack('<H', 5)
                send(conn, 'HBQii', 6, 0, 23, 0, 0)
                for entity, x, y in [(99, 100, -120), (88, 600, 120)]:
                    send(conn, 'HBQiiBiiIII', 7, 2, entity, x, y, 0, 0, 0, 1, 100, 100)
                wait_log(log, 'event=nearby_monster_spawned id=88')
                key('near')
                time.sleep(.4)
                key('q')
                quiet()
                click()
                key('far')
                key('q')
                assert receive() == struct.pack('<HIIQiiH', 16, 1, 1, 99, 100, -120, 0)
                send(conn, 'HBIIii', 17, 0, 1, 1, 0, 0)
                quiet(1.2)
                key('far')
                click()
                key('corner')
                key('q')
                move = struct.unpack('<Hiiii', receive())
                assert move[:3] == (9, 600, 120), move
                key('overlay')
                key('r')
                key('s')
                key('uncover')
                quiet(.05)
                send(conn, 'HB', 10, 0)
                stop = struct.unpack('<Hii', receive())
                assert stop[0] == 12, stop
                send(conn, 'HB', 13, 0)
                assert receive() == struct.pack('<HIIQiiH', 16, 2, 1, 88, 600, 120, 0)
                send(conn, 'HBIIii', 17, 0, 2, 1, 0, 0)
                quiet(1.2)
                # 스킬 응답이 본인 위치를 원점으로 보정해도 패널은 88을 유지한다.
                key('q')
                move = struct.unpack('<Hiiii', receive())
                assert move[:3] == (9, 600, 120), move
                send(conn, 'HB', 10, 0)
                key('stop')
                assert struct.unpack('<Hii', receive())[0] == 12
                send(conn, 'HB', 13, 0)
                quiet(2)
                key('near')
                send(conn, 'HQ', 8, 88)
                wait_log(log, 'event=nearby_monster_despawned id=88')
                key('q')
                quiet()
                key('finish')
                conn.settimeout(20)
                try:
                    assert conn.recv(1) == b'', 'unexpected trailing frame'
                except ConnectionResetError:
                    pass
                assert [p['op'] for p in packets] == [1, 3, 5, 9, 16, 9, 9, 12, 16, 9, 12]
            assert proc.wait(timeout=20) == 0
            print('PASS', flush=True)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    parser = argparse.ArgumentParser()
    parser.add_argument('label', choices=('red', 'green'), nargs='?', default='green')
    run(parser.parse_args().label)
