"""계획 004: 테스트 소유 UE 창의 합성 프레임과 같은 연결의 입장 패킷을 기록한다.
Windows, FFmpeg (gfxcapture), Pillow. Python -B로 실행. PNG는 게임 창 클라이언트 영역만 담는다.
샘플 사이의 한 프레임 깜박임은 배제하지 못한다. 자동 검사 후 전환 구간 PNG도 검토한다.
"""
import argparse
import ctypes
from ctypes import wintypes as w
import json
from pathlib import Path
import select
import socket
import struct
import subprocess
import tempfile
import threading
import time

from PIL import Image, ImageChops
from MapMoveWire import FIELD, TOWN
from WorldEntryWire import ROOT, command, frame, send, wait_log


def game_window(pid):
    user = ctypes.windll.user32
    windows = []

    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def visit(hwnd, unused):
        owner = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        name = ctypes.create_unicode_buffer(100)
        user.GetClassNameW(hwnd, name, len(name))
        if owner.value == pid and name.value == 'UnrealWindow' and user.IsWindowVisible(hwnd):
            windows.append(hwnd)
        return True

    user.EnumWindows(visit, 0)
    if len(windows) != 1:
        raise RuntimeError(f'expected one visible game window for PID {pid}: {windows}')
    return windows[0]


class Capture:
    def __init__(self, directory, hwnd):
        self.directory = directory
        self.hwnd = hwnd
        self.frames = []
        self.stop = threading.Event()
        self.error = None
        # HWND 전용 Windows Graphics Capture: 가려진 창의 데스크톱 좌표를 읽지 않는다.
        self.ffmpeg = subprocess.Popen([
            'ffmpeg', '-hide_banner', '-loglevel', 'error', '-nostdin', '-filter_complex',
            f'gfxcapture=hwnd={hwnd}:capture_border=0:capture_cursor=0:max_framerate=40:width=640:height=360,'
            'hwdownload,format=bgra,format=rgb24,setpts=N/(40*TB)', '-fps_mode', 'passthrough',
            '-c:v', 'rawvideo', '-threads', '1', '-f', 'rawvideo', 'pipe:1'], stdout=subprocess.PIPE)
        self.thread = threading.Thread(target=self.record)

    def record(self):
        try:
            while not self.stop.is_set():
                start = time.monotonic()
                assert self.ffmpeg.stdout is not None
                data = self.ffmpeg.stdout.read(640 * 360 * 3)
                if len(data) != 640 * 360 * 3:
                    raise RuntimeError('Windows Graphics Capture ended early')
                image = Image.frombytes('RGB', (640, 360), data)
                path = f'{len(self.frames):05d}.png'
                image.save(self.directory / path, compress_level=1)
                # 둥근 창 모서리와 엔진 진단 문구는 로딩 문구의 증거가 아니다.
                gray = image.convert('L').crop((6, 6, 634, 354))
                histogram = gray.histogram()
                dark = sum(histogram[:81]) / (gray.width * gray.height)
                self.frames.append(dict(file=path, start=start, end=time.monotonic(), dark=dark,
                                        contrast=max(i for i, n in enumerate(histogram) if n) -
                                        min(i for i, n in enumerate(histogram) if n)))
        except Exception as error:
            self.error = error

    def sample(self, seconds):
        start = time.monotonic()
        time.sleep(seconds)
        if self.error:
            raise self.error
        rows = [r for r in self.frames if r['start'] >= start]
        if len(rows) < 3:
            raise RuntimeError(f'insufficient game-window samples: {len(rows)}')
        return rows


def run(case, directory, fixed_ev=None, steady_seconds=0):
    directory.mkdir()
    log = directory / 'UE.log'
    report = {'case': case, 'events': [], 'failures': []}

    def mark(name):
        report['events'].append((time.monotonic(), name))

    def expect(conn, payload):
        actual = frame(conn)
        mark('rx ' + actual.hex())
        if actual != payload:
            raise AssertionError(f'expected {payload.hex()}, received {actual.hex()}')

    def phase(label, expected_cover, previous=None):
        mark(label)
        assert capture is not None
        rows = capture.sample(.85)
        # 어두운 배경 + 밝은 로딩 문구. 검은 창/빈 readback만으로는 통과하지 않는다.
        def covered(r):
            return r['dark'] >= .96 and r['contrast'] >= 40
        def matches(r):
            if r['contrast'] < 40:
                return False
            if previous is None:
                return covered(r) == expected_cover
            # 오류 UI도 어두울 수 있다. 불투명 대기 화면 그대로인 상태만은 통과시키지 않는다.
            with Image.open(directory / previous) as old, Image.open(directory / r['file']) as new:
                difference = ImageChops.difference(old, new).convert('L').histogram()
                return sum(difference[30:]) > 100
        if any(not matches(r) for r in rows):
            report['failures'].append(f'{label}: {rows[0]["file"]}..{rows[-1]["file"]} expected cover={expected_cover}')
        return rows[-1]['file']

    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = command(listener, log)
        cmd.remove('-nullrhi')
        cmd.remove('-seconds=8')
        cmd.extend([f'-seconds={24 + int(2 * steady_seconds)}', '-windowed', '-ForceRes', '-ResX=640', '-ResY=360', '-d3d11', '-AllowSoftwareRendering'])
        cmd[cmd.index('-ExecCmds=MMO.Test.WorldEntry')] += ',DisableAllScreenMessages,t.MaxFPS 20,MMO.Test.MapMove'
        if fixed_ev is not None:
            index = next(i for i, arg in enumerate(cmd) if arg.startswith('-ExecCmds='))
            cmd[index] += f',r.EyeAdaptation.MethodOverride 3,r.ExposureOffset {fixed_ev}'
        cmd.append('-MapMoveWire')
        report['command'] = cmd
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        capture = None
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(40)
                expect(conn, struct.pack('<HI', 1, 3) + '407'.encode('utf-16le'))
                capture = Capture(directory, game_window(proc.pid))
                capture.thread.start()
                capture.sample(.6)
                mark('login approved')
                send(conn, 'HBQI', 2, 0, 23, 1)
                for map_id, instance, entity, x, y in (TOWN, FIELD):
                    expect(conn, struct.pack('<HIQ', 3, map_id, 0))
                    mark(f'map {map_id} approved')
                    send(conn, 'HBIQ', 4, 0, map_id, instance)
                    expect(conn, b'\x05\x00')
                    held = phase(f'map {map_id} completion withheld', True)
                    if select.select([conn], [], [], 0)[0]:
                        raise AssertionError('extra packet or EOF before completion')
                    if map_id == FIELD[0] and case != 'success':
                        mark(case)
                        if case == 'disconnect':
                            conn.close()
                        else:
                            send(conn, 'HBQii', 6, 1, 0, 0, 0)
                        time.sleep(.8)
                        phase('recovery visible (review content)', False, previous=held)
                        break
                    mark(f'map {map_id} completion approved')
                    send(conn, 'HBQii', 6, 0, entity, x, y)
                    wait_log(log, rf'event=self_spawned id={entity} x={x} y={y}')
                    time.sleep(.8)
                    phase(f'map {map_id} gameplay visible', False)
                    if steady_seconds:
                        capture.sample(steady_seconds)
                        mark(f'map {map_id} settled end')
                    if map_id == TOWN[0]:
                        expect(conn, struct.pack('<HIQ', 3, 9, 0))
                        send(conn, 'HBIQ', 4, 1, 0, 0)
                        wait_log(log, r'event=world_move_rejected map=9 ')
                capture.stop.set()
                if case != 'disconnect':
                    try:
                        extra = frame(conn)
                    except (EOFError, ConnectionResetError):
                        pass
                    else:
                        raise AssertionError(f'extra packet: {extra.hex()}')
                if proc.wait(timeout=40) != 0:
                    raise RuntimeError('UE failed; inspect UE.log')
                text = log.read_text(encoding='utf-8-sig', errors='replace')
                if text.count('event=self_spawned') != (2 if case == 'success' else 1):
                    raise AssertionError('unexpected self spawn count')
        finally:
            if capture:
                capture.stop.set()
                capture.ffmpeg.kill()
                capture.ffmpeg.wait()
                capture.thread.join()
                report['frames'] = capture.frames
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            (directory / 'timeline.json').write_text(json.dumps(report, indent=1), encoding='utf8')
    return report['failures']


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    cases = ('success', 'rejected', 'disconnect')
    parser.add_argument('--case', choices=cases)
    parser.add_argument('--fixed-ev', type=float)
    parser.add_argument('--steady-seconds', type=float, default=0)
    args = parser.parse_args()
    ctypes.windll.user32.SetProcessDPIAware()
    root = ROOT / 'Build/Tests/WorldEntryLoadingWire'
    root.mkdir(parents=True, exist_ok=True)
    output = Path(tempfile.mkdtemp(prefix='run-', dir=root))
    print('Evidence:', output, flush=True)
    failures = []
    for case in ([args.case] if args.case else cases):
        failures.extend(run(case, output / case, args.fixed_ev, args.steady_seconds))
    if failures:
        raise SystemExit('\n'.join(failures))
    print('Wire and sampled pixel gates passed. Review timeline.json and ordered PNGs for text, camera, fade and error UI.')
