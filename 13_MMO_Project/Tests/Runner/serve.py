"""TestManager의 "회귀 테스트" 화면이 보낸 요청을 받아 이 PC에서 run.py를 돌린다.

  python Tests/Runner/serve.py             요청을 기다린다.
  python Tests/Runner/serve.py --install   Windows에 로그인할 때 창 없이 켜지게 등록하고 바로 켠다. 이 PC에서 한 번만 한다.

  브라우저 → TestManager(Docker) → serve.py → run.py → state.json → serve.py → TestManager → 브라우저

127.0.0.1에만 열어 다른 PC에서는 접속할 수 없다. 컨테이너에서는 host.docker.internal로 닿는다.
받는 요청은 아래뿐이고 임의의 명령은 받지 않는다. 고치는 파일은 시험 목록(Tests/tests.json) 하나다.
  GET  /state            지금 상태와 마지막 결과
  GET  /tests            시험 목록
  POST /tests            목록의 이름과 폴더를 바꾼다.
  GET  /log?test=이름    시험의 마지막 로그
  POST /run?mode=why     대상 선정. changed는 고른 것만, all은 전부, named는 본문에 적은 시험만 실행
  POST /stop?run=runId   그 실행을 중단
다른 실행이 돌고 있으면 409, 화면이 읽은 뒤에 다른 곳에서 목록을 바꿨으면 412로 거절한다.
"""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import subprocess
import sys
import time
from urllib.parse import parse_qs, urlsplit

from catalog import RESULTS, change_catalog, version_of_catalog
from choose import HERE, ROOT, Stop, read_json
from run import LAST, LOCK, LOGS, STATE, STOP, now

PORT = 5090
MODES = {'why': ['--why'], 'changed': [], 'all': ['--all'], 'named': ['--exact']}
# 이 프로그램에는 창이 없다. 여기서 띄우는 프로그램들도 창을 만들지 않게 한다.
WITHOUT_WINDOW = subprocess.CREATE_NO_WINDOW
# 창이 없는 pythonw로 켜졌어도 시험은 python으로 돌린다.
PYTHON = str(Path(sys.executable).with_name('python.exe'))
LOG_LIMIT_BYTES = 200_000
STOP_LIMIT_SECONDS = 5


def is_running():
    """run.py가 잠근 파일은 읽히지 않는다. 여기서도 잠가 보면, 동시에 온 다른 요청이나 막 시작하는 run.py가 그것을 실행 중으로 안다."""
    try:
        if LOCK.is_file():
            LOCK.read_bytes()
        return False
    except PermissionError:
        return True


def read_state():
    """끝내지 못하고 죽은 실행은 '중단됨'으로 보인다."""
    is_busy, state = is_running(), read_json(STATE)
    if state and not is_busy and state['phase'] not in ('done', 'error', 'stopped'):
        state.update(phase='stopped', finishedUtc=state['finishedUtc'] or now())
        for entry in state['tests']:
            if entry['status'] in ('waiting', 'running'):
                entry['status'] = 'stopped'
    return {'isRunning': is_busy, 'last': state or None}


def start(mode, names):
    if is_running():
        return False
    before = read_json(STATE).get('startedUtc')
    with (HERE / 'output.txt').open('wb') as output:
        process = subprocess.Popen([PYTHON, '-B', str(ROOT / 'Tests/Runner/run.py'), *MODES[mode], *names], cwd=ROOT, stdin=subprocess.DEVNULL,
                                   stdout=output, stderr=subprocess.STDOUT, creationflags=WITHOUT_WINDOW)
    # 화면이 바로 다음에 읽는 상태가 이번 실행의 것이 되게, 시작할 때까지 기다린다.
    while process.poll() is None and read_json(STATE).get('startedUtc') == before:
        time.sleep(0.05)
    return True


def stop(run_id):
    """run_id의 실행에 끝내라고 알리고 끝날 때까지 기다린다. run.py가 자기와 자기가 띄운 서버, 더미를 끝낸다.

    그 실행이 이미 끝났으면 아무것도 하지 않는다. 확인한 바로 뒤에 다른 실행이 시작돼도 run.py가 남의 요청은 따르지 않는다.
    """
    def is_going():
        return is_running() and read_json(STATE).get('runId') == run_id

    if is_going():
        STOP.write_text(run_id)
        limit = time.monotonic() + STOP_LIMIT_SECONDS
        while is_going() and time.monotonic() < limit:
            time.sleep(0.05)


def read_tests():
    """시험 목록. 오래 켜 두는 이 프로그램이 시험 코드를 직접 읽으면 그 뒤에 고친 것이 보이지 않아, 매번 따로 띄워 읽는다."""
    result = subprocess.run([PYTHON, '-B', str(ROOT / 'Tests/Runner/catalog.py')], cwd=ROOT, capture_output=True,
                            creationflags=WITHOUT_WINDOW)
    if result.returncode:
        raise Stop(result.stderr.decode('utf-8', errors='replace').strip().splitlines()[-1])
    return json.loads(result.stdout)


class Handler(BaseHTTPRequestHandler):
    # 연결 하나로 여러 요청을 받는다. 기본값(1.0)은 요청마다 새로 연결하게 되는데, Docker를 지나는 연결은 만들 때 가끔 10초씩 멈춘다.
    # 그러면 화면에는 도구가 꺼진 것으로 보이고, 이름을 바꾸거나 목록에서 뺀 것이 저장되지 않는다.
    protocol_version = 'HTTP/1.1'

    def do_GET(self):
        address = urlsplit(self.path)
        if address.path == '/tests':
            try:
                return self.answer(200, read_tests())
            except Stop as reason:
                return self.answer(500, {'error': str(reason)})
        if address.path == '/state':
            return self.answer(200, read_state())
        if address.path == '/log':
            # 돌린 적이 있는 시험의 로그만 내준다. 모르는 이름으로는 경로를 만들지 않는다.
            wanted = parse_qs(address.query).get('test', [''])[0]
            known = {entry['name'] for entry in read_json(STATE).get('tests', [])} | read_json(RESULTS).keys()
            logs = [folder / f'{wanted}.log' for folder in (LAST, LOGS)] if wanted in known else []
            log = next((path for path in logs if path.is_file()), None)
            if log:
                text = log.read_bytes()[-LOG_LIMIT_BYTES:].decode('utf-8', errors='replace')
                return self.answer(200, {'text': text.replace('\r\n', '\n')})
        self.answer(404, {'error': 'not found'})

    def do_POST(self):
        address = urlsplit(self.path)
        # 거절할 때도 본문은 읽는다. 남겨 두면 같은 연결로 오는 다음 요청과 섞인다.
        query, body = parse_qs(address.query), self.rfile.read(int(self.headers.get('Content-Length', 0)))
        # 다른 웹 페이지가 사용자의 브라우저로 부르지 못하게 한다. 이 머리글은 다른 사이트의 요청에 붙일 수 없다.
        if self.headers.get('X-TestManager') != '1':
            return self.answer(403, {'error': 'forbidden'})
        mode = query.get('mode', [''])[0]
        if address.path == '/run' and mode in MODES:
            wanted = json.loads(body) if mode == 'named' else {'names': []}
            names = wanted['names']
            # 이름은 run.py의 인자가 된다. 옵션(--)으로 읽힐 수 있는 것은 받지 않는다. 없는 이름은 run.py가 거절한다.
            if mode == 'named' and not names or not all(re.fullmatch(r'\w[\w.]*', name) for name in names):
                return self.answer(400, {'error': '시험의 이름이 아니다.'})
            # 이름을 적으면 목록에서 뺀 시험도 돈다. 화면이 모르는 사이에 뺀 시험이 섞여 있을 수 있다.
            if mode == 'named' and wanted['version'] != version_of_catalog():
                return self.answer(412, {'error': '다른 곳에서 목록을 바꿨다.'})
            return self.answer(200, read_state()) if start(mode, names) else self.answer(409, {'error': '다른 실행이 돌고 있다.'})
        if address.path == '/tests':
            version = change_catalog(json.loads(body))
            return self.answer(200, {'version': version}) if version else self.answer(412, {'error': '다른 곳에서 목록을 바꿨다.'})
        if address.path == '/stop':
            stop(query.get('run', [''])[0])
            return self.answer(200, read_state())
        self.answer(404, {'error': 'not found'})

    def answer(self, code, value):
        body = json.dumps(value, ensure_ascii=False).encode('utf-8')
        self.send_response(code)
        self.send_header('Content-Type', 'application/json; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        """요청마다 콘솔에 한 줄씩 쓰지 않는다. 창 없이 켜지면 쓸 곳도 없다."""


class Server(ThreadingHTTPServer):
    # 탭이 여럿이면 한꺼번에 연결해 온다. 받기를 기다리는 연결이 기본값 5개를 넘으면 Windows가 거절한다.
    request_queue_size = 100


def install():
    import winreg
    command = [str(Path(sys.executable).with_name('pythonw.exe')), '-B', str(Path(__file__).resolve())]
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, r'Software\Microsoft\Windows\CurrentVersion\Run') as key:
        winreg.SetValueEx(key, 'MMO Test Runner', 0, winreg.REG_SZ, subprocess.list2cmdline(command))
    subprocess.Popen(command, cwd=ROOT, creationflags=subprocess.DETACHED_PROCESS, close_fds=True)
    print('등록했다: ' + subprocess.list2cmdline(command))


if __name__ == '__main__':
    HERE.mkdir(parents=True, exist_ok=True)
    if sys.argv[1:] == ['--install']:
        sys.stdout.reconfigure(encoding='utf-8')
        install()
    else:
        Server(('127.0.0.1', PORT), Handler).serve_forever()
