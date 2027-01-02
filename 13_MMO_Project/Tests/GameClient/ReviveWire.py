"""UE automatic revival over one TCP connection: a player that died in the field asks once, then opens the town level and enters it alive.

--buttons: 제자리 부활·거절·같은 마을 부활. --en은 영어, --shots는 버튼 시험 촬영.
"""
import csv
import socket
import struct
import subprocess
import sys
import tempfile
import time
from itertools import groupby
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log

SELF = 9000000055
PEER = SELF + (1 << 32)
MONSTER = 9100000001
# GlobalKey의 자동 부활 시간(초)이다.
AUTO_REVIVE_SECONDS = 15


def enter(conn, log, map_id, x_cm, y_cm):
    """승인받은 맵의 레벨이 준비되면 UE가 완료 요청을 보낸다. 본인은 가득 찬 체력으로 들어온다."""
    assert frame(conn) == struct.pack('<H', 5)
    send(conn, 'HII', 25, 100, 100)
    send(conn, 'HBQii', 6, 0, SELF, x_cm, y_cm)
    wait_log(log, rf'event=self_spawned id={SELF} x={x_cm} y={y_cm}')


def fallen(pose):
    # 원본 사망 동작의 끝은 선 자세다. 메시의 머리와 골반이 실제로 바닥에 내려왔는지 본다.
    return pose[0].startswith('MM_Death_') and all(0 < float(z) < 42 for z in pose[2:4])


def buttons(conn, log, lang):
    with (ROOT / 'GameData/Csv/String.csv').open(encoding='utf-8-sig', newline='') as source:
        text = {int(row[1]): row[2 if lang == 'ko' else 3] for row in csv.reader(source) if row[1].isdigit()}
    samples = Path(f'{log}.health')
    next_line = 0

    def wait_sample(label, accept):
        nonlocal next_line
        deadline = time.monotonic() + 9
        row = []
        while time.monotonic() < deadline:
            if samples.exists():
                # 첫 일치까지만 소비하고, 개행 전인 마지막 행은 완성된 뒤 디코딩한다.
                for line in samples.read_bytes().split(b'\n')[next_line:-1]:
                    row = line.decode('utf-8').split('|')
                    next_line += 1
                    if accept(row):
                        print(label, row, flush=True)
                        return row
            time.sleep(.02)
        raise AssertionError((label, row))

    # 시간과 체력 다음에는 본인·주변의 동작, 재생 시각, 머리와 골반 높이가 온다.
    ready = wait_sample('alive', lambda row: row[4] == row[8] == 'BS_Idle_Walk_Run' and float(row[0]) > .6)
    assert ready[14:] == ['0', '0', '0', '', '', ''], ready
    send(conn, 'HQIiiii', 19, PEER, 1, 100, -500, 200, -100)
    wait_sample('swing', lambda row: row[8] == 'MM_Attack_01')
    send(conn, 'HQIIHQII', 20, MONSTER, 0, 100001, 1, PEER, 100, 0)
    peer = wait_sample('peer dead', lambda row: fallen(row[8:12]))
    assert peer[4] == ready[4] and peer[14:] == ready[14:], peer
    send(conn, 'HQIIHQII', 20, MONSTER, 0, 100001, 1, SELF, 100, 0)
    first = wait_sample('first death', lambda row: row[15:17] == ['1', '0'])
    assert first[14:] == ['1', '1', '0', text[1031].format(15), text[1028], text[1030].format(5)], first
    # 같은 대상의 후속 타격이 이미 끝난 사망 동작과 부활 시간을 다시 시작하지 않는다.
    down = wait_sample('both down', lambda row: fallen(row[4:8]) and row[-1] == text[1030].format(4))
    assert fallen(down[8:12]), down
    send(conn, 'HQIIHQII', 20, MONSTER, 0, 100001, 1, SELF, 1, 0)
    repeat = wait_sample('repeat', lambda row: '1' in row[1].split(':')[1:])
    assert repeat[4:12] == down[4:12] and repeat[-1] in (down[-1], text[1030].format(3)), repeat
    Path(f'{log}.ReviveHere').touch()
    assert frame(conn) == struct.pack('<HB', 26, 1)
    pending = wait_sample('pending', lambda row: row[17] == text[1032])
    assert pending[14:17] == ['1', '0', '0'], pending
    send(conn, 'HBIQii', 27, 1, 0, 0, 0, 0)
    retry = wait_sample('rejected', lambda row: row[15] == '1')
    assert retry[14:] == first[14:] and fallen(retry[4:8]), retry
    Path(f'{log}.ReviveHere').touch()
    assert frame(conn) == struct.pack('<HB', 26, 1)
    # 본인은 HP만 먼저 와도 승인 전에는 일어나지 않는다. 주변 캐릭터는 HP로 일어난다.
    send(conn, 'HQI', 24, SELF, 100)
    send(conn, 'HQI', 24, PEER, 100)
    restored = wait_sample('HP before approval', lambda row: row[1].startswith('100') and row[8] == ready[8])
    assert restored[14:18] == pending[14:18] and fallen(restored[4:8]), restored
    send(conn, 'HBIQii', 27, 0, 1, 9000000001, 100, -100)
    here = wait_sample('revived here', lambda row: row[4] == ready[4] and float(row[6]) > 110)
    assert here[12:] == ready[12:] and float(here[10]) > 110, here
    # 이미 쓰러진 사람이 시야에 들어오면 선 자세에서 넘어지는 과정을 다시 시작하지 않는다.
    send(conn, 'HQ', 8, PEER)
    wait_sample('out of view', lambda row: row[8] == 'none')
    send(conn, 'HBQiiBiiIHII', 7, 1, PEER, 100, -500, 0, 0, 0, 1, ord('A'), 0, 100)
    reentry = wait_sample('dead on entry', lambda row: row[8] != 'none')
    assert reentry[8:10] == down[8:10] and reentry[14:] == ready[14:], reentry
    wait_sample('still down', lambda row: fallen(row[8:12]))
    send(conn, 'HQI', 24, PEER, 100)
    wait_sample('peer revived', lambda row: row[8] == ready[8] and float(row[10]) > 110)
    start = time.monotonic()
    send(conn, 'HQIIHQII', 20, MONSTER, 0, 100001, 1, SELF, 100, 0)
    second = wait_sample('second death', lambda row: row[14:] != ready[14:])
    assert second[14:] == first[14:], second
    locked_start = next_line - 1
    town = wait_sample('town unlocked', lambda row: row[16] == '1')
    assert town[14:17] == ['1', '1', '1'], town
    assert time.monotonic() - start >= 5 and town[-1] == text[1029] and fallen(town[4:8]), town
    locked = [line.decode('utf-8').split('|') for line in samples.read_bytes().split(b'\n')[locked_start:next_line - 1]]
    assert all(row[14:17] == ['1', '1', '0'] for row in locked)
    assert [value for value, _ in groupby(row[-1] for row in locked)] == [text[1030].format(i) for i in range(5, 0, -1)]
    assert [value for value, _ in groupby(row[17] for row in locked)] == [text[1031].format(i) for i in range(15, 10, -1)]
    Path(f'{log}.ReviveTown').touch()
    assert frame(conn) == struct.pack('<HB', 26, 0)
    send(conn, 'HQI', 24, SELF, 100)
    send(conn, 'HBIQii', 27, 0, 1, 9000000001, 0, 0)
    town_spawn = wait_sample('town spawn', lambda row: row[12:14] == ['0.0', '0.0'] and float(row[6]) > 110)
    assert town_spawn[4] == ready[4] and town_spawn[14:] == ready[14:], town_spawn


def run():
    assert __debug__
    use_buttons = '--buttons' in sys.argv or '--shots' in sys.argv
    lang = 'en' if '--en' in sys.argv else 'ko'
    out = ROOT / 'Build/Tests/ReviveWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=out)) / 'UE.log'
    print('UE evidence:', log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = command(listener, log)
        cmd[cmd.index('-seconds=8')] = '-seconds=30'
        cmd[cmd.index('-ExecCmds=MMO.Test.WorldEntry')] += ',t.MaxFPS 30,MMO.Test.Health'
        cmd += [f'-MMOLanguage={lang}', '-ReviveWire']
        if '--shots' in sys.argv:
            cmd.remove('-nullrhi')
            cmd += ['-HealthShots', '-RenderOffScreen', '-windowed', '-ForceRes', '-ResX=1600', '-ResY=900',
                    '-d3d11', '-ddc=(InstalledEnginePak,Local)', '-NoZenAutoLaunch',
                    f'-LocalDataCachePath={ROOT / "Build/Tests/SlashWire/DDC"}']
        else:
            # NullRHI에서도 기존 월드 입장 시험처럼 애니메이션 시각뿐 아니라 본의 위치를 갱신한다.
            cmd.append('-PoseWire')
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(45)
                login = frame(conn)
                assert login[:2] == b'\x01\x00', login.hex()
                map_id = 1 if use_buttons else 2
                send(conn, 'HBQI', 2, 0, 23, map_id)
                assert frame(conn) == struct.pack('<HIQ', 3, map_id, 0)
                send(conn, 'HBIQ', 4, 0, map_id, 9000000000 + map_id)
                enter(conn, log, map_id, 100, -100)
                send(conn, 'HBQiiBiiIII', 7, 2, MONSTER, 200, -100, 0, 0, 0, 1, 50, 50)
                if use_buttons:
                    send(conn, 'HBQiiBiiIHII', 7, 1, PEER, 100, -500, 0, 0, 0, 1, ord('A'), 100, 100)
                    buttons(conn, log, lang)
                else:
                    # 필드에서 몬스터에게 물려 죽는다.
                    died = time.monotonic()
                    send(conn, 'HQIIHQII', 20, MONSTER, 0, 100001, 1, SELF, 100, 0)
                    # 버튼을 누르지 않아도 시간이 되면 마을 부활을 요청한다.
                    assert frame(conn) == struct.pack('<HB', 26, 0)
                    assert time.monotonic() - died >= AUTO_REVIVE_SECONDS, time.monotonic() - died
                    send(conn, 'HBIQii', 27, 0, 1, 9000000001, 0, 0)
                    enter(conn, log, 1, 0, 0)
                # 살아난 뒤에는 더 요청하지 않고, UE가 시험 시간을 채우고 끝낸다.
                try:
                    extra = frame(conn)
                except (EOFError, ConnectionResetError):
                    extra = None
                assert extra is None, extra.hex()
            assert proc.wait(timeout=60) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    if use_buttons:
        assert text.count('event=world_ready') == 1 and text.count('event=self_spawned') == 1
        assert 'event=world_move_requested' not in text
        print('PASS: death, retry, revive here and same-map town', lang)
        return
    rows = [line.split('|') for line in Path(f'{log}.health').read_text('utf8').splitlines()]
    assert any(row[15:17] == ['1', '1'] and fallen(row[4:8]) for row in rows), 'missing town button or death pose'
    assert rows[-1][4] == 'BS_Idle_Walk_Run' and rows[-1][14:18] == ['0', '0', '0', ''], rows[-1]
    assert 'event=world_travel_requested map=2 instance=9000000002 package=/Game/Maps/Lvl_HyenaForest' in text
    assert 'event=world_travel_requested map=1 instance=9000000001 package=/Game/Maps/Lvl_FlatTest' in text
    assert text.count('event=world_ready') == 2 and text.count('event=self_spawned') == 2, text[-3000:]
    # 맵 이동을 따로 요청하지 않는다. 떠난 필드의 몬스터는 지운다.
    assert 'event=world_move_requested' not in text
    assert text.count('event=nearby_monster_spawned') == 1
    print('PASS: a dead player asks for a revival once after the automatic delay and enters the town level alive')


if __name__ == '__main__':
    run()
