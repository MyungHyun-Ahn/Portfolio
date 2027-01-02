"""고친 코드에 영향받는 시험만 골라 동시에 돌리고 판정한다.

  python Tests/Runner/run.py                         영향받는 시험만 Debug로 돌린다. 고칠 때마다 쓴다.
  python Tests/Runner/run.py --why                   고른 시험과 이유만 보여 준다.
  python Tests/Runner/run.py --all                   전부 Release로 돌린다. 커밋하기 전에 한 번 쓴다.
  python Tests/Runner/run.py skill.area --repeat 30  이름으로 고른 시험을 30번 돌린다. 새로 만든 장면에 쓴다.
  python Tests/Runner/run.py --list                  어떤 시험이 있는지 폴더마다 보여 준다.

이름은 앞부분만 써도 된다. skill은 skill, skill.area, skill.cast, ...이고 ue는 언리얼 시험 전부다.
오래 걸리는 시험(언리얼, 생성기)은 고칠 때마다 돌리지 않고 이름만 알려 준다. --all에서, 입력이 바뀌었을 때만 돌린다.
종료 코드: 0 통과, 1 실패, 2 돌리지 못함(빌드 실패, 분류되지 않은 파일, 이미 실행 중)
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import contextlib
import datetime
import functools
import hashlib
import json
import msvcrt
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import threading
import time
import uuid

from build import DUMMY, GENERATOR, SERVER, build, compiler_environment, visual_studio
from catalog import RESULTS, excluded_tests, print_list
from choose import HERE, ROOT, Selection, Stop, load_scenes, read_json, save_tree, write_json
from commands import COMMANDS
from fingerprint import OBJECTS, read_build
from lines import Lines
from record import SETTINGS, Record, read_coverage

# 실행기의 수. 시험은 대부분 기다리는 시간이라 CPU 스레드 수만큼 함께 돌려도 된다.
AT_ONCE = os.cpu_count()
# 함께 도는 수를 줄일 시험(commands.py의 lane). 언리얼은 12개를 함께 돌리니 기다리던 화면이 제때 나오지 않아 4개가 실패했다. 8개까지는 모두 통과했다.
LANES = {'unreal': 6}
# 가장 긴 장면이 33초다. 멈춘 장면을 이 시간이 지나면 끊고 실패로 친다.
SCENE_LIMIT_SECONDS = 180
LAST, BUILDS, PASSED, STATE = HERE / 'last', HERE / 'builds', HERE / 'passed.json', HERE / 'state.json'
# 장면마다 실행한 함수(record.py)와 지나간 줄(lines.py)
FUNCTIONS, LINES = HERE / 'functions.json', HERE / 'lines.json'
# 화면의 중단 단추가 만든다. 끝낼 실행의 runId가 들어 있다.
STOP = HERE / 'stop'
# 도는 동안 잠가 두는 파일. serve.py는 읽어 보기만 해서 도는 중인지 안다.
LOCK = HERE / 'lock'
# 시험마다 마지막으로 돌린 로그. last는 실행할 때마다 비우지만 이 폴더는 남는다.
LOGS = HERE / 'logs'

# 지금 하는 일과 시험별 결과. 바뀔 때마다 state.json에 쓴다. TestManager는 이 파일만 읽으므로 명령으로 돌린 것도 화면에 나온다.
state = {}
state_lock = threading.Lock()


def publish(**changes):
    with state_lock:
        state.update(changes)
        write_json(STATE, state)


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


@contextlib.contextmanager
def only_one_run():
    """실행은 한 번에 하나다. 잠금은 프로세스가 끝나면 저절로 풀린다."""
    with LOCK.open('a') as file:
        file.seek(0)
        try:
            msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise Stop('다른 실행이 돌고 있다.') from None
        yield


def end_on_request():
    """자기에게 온 중단 요청을 기다렸다가 자기와 자기가 띄운 프로그램을 모두 끝낸다.

    요청하는 쪽이 PID로 끝내면, 그사이 그 PID를 쓰게 된 다른 프로그램을 끝낼 수 있다.
    화면에 보이던 실행이 이미 끝났으면 요청은 그 실행의 것이므로 따르지 않는다.
    """
    while not (STOP.exists() and STOP.read_text() == state.get('runId')):
        time.sleep(0.2)
    subprocess.run(['taskkill', '/T', '/F', '/PID', str(os.getpid())], capture_output=True)


def to_utf8(line):
    """컴파일러나 기록 도구는 한글을 Windows의 기본 문자 집합으로 쓴다. 그런 줄만 UTF-8로 바꾼다."""
    try:
        line.decode('utf-8')
    except UnicodeDecodeError:
        return line.decode('mbcs', errors='replace').encode('utf-8')
    return line


def play(scene, configuration, workspace):
    """장면 하나를 이 프로세스에서 돌린다. 끝까지 확인했으면 passed 파일을 만들고, 그동안 띄운 서버와 더미의 이름을 적는다."""
    started = set()

    def note(event, arguments):
        if event == 'subprocess.Popen':
            # 명령이 한 줄로 온다. 맨 앞이 프로그램이다.
            started.add(Path(shlex.split(arguments[1], posix=False)[0].strip('"')).name.lower())
    sys.addaudithook(note)
    load_scenes()[scene](ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe', workspace)
    (workspace / 'passed').write_text(json.dumps(sorted(started & OBJECTS.keys())))


def run_test(entry, configuration, recorder):
    """시험 하나를 따로 띄워 돌린다. 장면이면 실행한 함수의 기록 파일과, 장면이 띄운 프로그램을 돌려준다."""
    name, command = entry['name'], COMMANDS.get(entry['test'])
    workspace, log_path, coverage = LAST / 'work' / name, LAST / f'{name}.log', LAST / f'{name}.xml'
    workspace.mkdir(parents=True)
    environment, folder, limit_seconds = {**os.environ, 'PYTHONIOENCODING': 'utf-8', 'TEST_PYTHON': sys.executable}, ROOT, SCENE_LIMIT_SECONDS
    if command:
        arguments, folder, limit_seconds = [part.replace('{configuration}', configuration) for part in command.run], workspace, command.limit_seconds
        environment |= (compiler_environment(command.compiler) if command.compiler else {}) | command.environment
    else:
        arguments = [sys.executable, '-B', str(Path(__file__).resolve()), '--scene', entry['test'], configuration, str(workspace)]
        if recorder:
            arguments = [*recorder, str(coverage), subprocess.list2cmdline(arguments)]
    entry['status'] = 'running'
    publish()
    started, exit_code = time.monotonic(), None
    with log_path.open('wb') as log:
        try:
            process = subprocess.Popen(arguments, cwd=folder, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, env=environment)
            exit_code = process.wait(limit_seconds)
        except subprocess.TimeoutExpired:
            subprocess.run(['taskkill', '/T', '/F', '/PID', str(process.pid)], capture_output=True)
            process.wait()
            log.write(f'\nTimeoutError: {limit_seconds}초 안에 끝나지 않았다.\n'.encode())
        except OSError as error:            # 프로그램이 없다.
            log.write(f'{type(error).__name__}: {arguments[0]}: {error}\n'.encode())
    entry['seconds'] = round(time.monotonic() - started, 1)
    log_path.write_bytes(b''.join(map(to_utf8, log_path.read_bytes().splitlines(keepends=True))))
    lines = [line.strip() for line in log_path.read_text(encoding='utf-8', errors='replace').splitlines() if line.strip()]
    # unittest는 조건이 맞지 않아 건너뛴 검사가 있어도 0으로 끝난다.
    skipped = [f'건너뛴 검사가 있다: {line}' for line in lines if re.match(r'OK \(.*skipped=', line)]
    programs = []
    # 확인을 다 마쳤어도(passed) 그 뒤에 멈추거나 비정상으로 끝났으면 통과가 아니다.
    if exit_code == 0 and not skipped and (command or (workspace / 'passed').is_file() and (coverage.is_file() or not recorder)):
        entry['status'] = 'passed'
        if not command:
            programs = json.loads((workspace / 'passed').read_text())
        shutil.rmtree(workspace, ignore_errors=True)
    else:
        # 작업 폴더는 남겨 둔다. 서버 로그와 게임 데이터가 들어 있다.
        entry['status'] = 'failed'
        errors = skipped or [line for line in lines if re.match(r'[\w.]*(Error|Expired|Exception)\b|FAIL\b|Assertion failed|.*\berror [A-Z]+\d+:', line)]
        last = lines[-1] if lines else '로그가 비어 있다.'
        entry['failure'] = (errors[-1] if errors else f'종료 코드 {exit_code}: {last}' if exit_code else last)[:300]
    publish()
    return coverage, programs


class Queue:
    """돌릴 시험의 대기열. 실행기가 앞에서부터 하나씩 꺼내되, 함께 도는 수가 찬 시험은 자리가 날 때까지 건너뛴다."""

    def __init__(self, entries):
        self.waiting, self.running, self.changed = list(entries), Counter(), threading.Condition()

    @staticmethod
    def lane_of(entry):
        """함께 도는 수를 세는 이름과 그 한도. 명령은 따로 정하지 않았으면 자기 자신과만 겹치지 않게 한다. 쓰는 폴더가 같기 때문이다."""
        command = COMMANDS.get(entry['test'])
        lane = command and (command.lane or entry['test'])
        return lane, LANES.get(lane, 1) if command else AT_ONCE

    def run_next(self, *arguments):
        """돌릴 수 있는 시험을 하나 꺼내 run_test로 돌린다."""
        with self.changed:
            while not (entry := next((entry for entry in self.waiting if self.running[self.lane_of(entry)[0]] < self.lane_of(entry)[1]), None)):
                self.changed.wait()
            self.waiting.remove(entry)
            self.running[self.lane_of(entry)[0]] += 1
        try:
            return entry, *run_test(entry, *arguments)
        finally:
            with self.changed:
                self.running[self.lane_of(entry)[0]] -= 1
                self.changed.notify_all()


def match_names(tests, names, excluded, is_exact):
    """이름이나 이름의 앞부분이 맞는 시험. 목록에서 뺀 시험은 이름을 다 적었을 때만 고른다."""
    found = {name: [test for test in tests if test == name or not is_exact and test.startswith(name + '.') and test not in excluded] for name in names}
    unknown = [name for name, matched in found.items() if not matched]
    if unknown:
        raise Stop('그런 시험이 없다: ' + ', '.join(unknown))
    return set().union(*found.values())


def pick(names, affected, excluded, is_all):
    """이름을 적지 않았을 때 돌릴 시험. 오래 걸리는 시험은 커밋하기 전에(is_all), 영향받았을 때만 돌린다."""
    slow = {name for name, command in COMMANDS.items() if command.is_slow}
    return [name for name in names if name not in excluded and ((name in affected and is_all) if name in slow else (name in affected or is_all))]


def execute(options):
    shutil.rmtree(LAST, ignore_errors=True)
    for folder in (LAST, BUILDS, LOGS):
        folder.mkdir(parents=True, exist_ok=True)
    began = time.monotonic()
    mode = 'why' if options.why else 'all' if options.all else 'named' if options.names else 'changed'
    configuration = 'Release' if options.all or options.release else 'Debug'
    state.clear()
    publish(runId=uuid.uuid4().hex, mode=mode, configuration=configuration, phase='choose', startedUtc=now(), finishedUtc=None, error=None,
            files=[], tests=[], total=0, untested=[], unreached={}, unmeasured={}, later=[], excluded=[])

    scenes, excluded, passed, record = load_scenes(), excluded_tests(), read_json(PASSED), Record(FUNCTIONS)
    record.keep(scenes)
    tests = {**scenes, **COMMANDS}
    named = match_names(tests, options.names, excluded, options.exact)
    selection = Selection(scenes, COMMANDS, save_tree(), passed, record)
    lines = Lines(LINES, selection.tree, scenes)
    # 이름으로 고른 실행은 같은 줄을 지나가는 다른 장면을 돌리지 않았을 수 있고, --why는 아직 돌리기 전이라 알 수 없다.
    is_judging_lines = mode in ('changed', 'all') and bool(lines.changed)
    publish(total=len(tests.keys() - excluded), files=selection.files)

    def picked_from(names):
        return [name for name in names if name in named] if named else pick(names, selection.picked(), excluded, options.all)

    needs = set() if options.why else {need for name in picked_from(COMMANDS) for need in COMMANDS[name].needs}
    is_comparing = bool(picked_from(scenes)) or is_judging_lines or not named and any(name not in excluded for name in selection.waiting)
    build_id = build_now = None
    marks_of = functools.cache(lambda base: read_json(BUILDS / f'{base}.json'))

    def has_passed(scene, program, function):
        """장면이 이 함수의 지금 코드로 통과한 적이 있는지"""
        base = passed.get(scene, {}).get('build')
        return base is not None and marks_of(base)[program].get(function) == build_now[program]['marks'][function]

    def finish():
        unreached, unmeasured = lines.judge(build_now, record, has_passed) if is_judging_lines else ({}, {})
        publish(phase='done', finishedUtc=now(), unreached=unreached, unmeasured=unmeasured)
        report(began)
    if is_comparing:
        needs |= {SERVER, DUMMY, GENERATOR}
    if needs:
        publish(phase='build')
        build(needs, configuration)
    if is_comparing:
        build_now = read_build()
        marks = {executable: functions['marks'] for executable, functions in build_now.items()}
        build_id = hashlib.sha1(json.dumps(marks, sort_keys=True).encode()).hexdigest()[:12]
        write_json(BUILDS / f'{build_id}.json', marks)
        selection.add_changed_functions(build_id, build_now, marks_of)
    picked, reasons = picked_from(tests), selection.picked()
    left = [] if named else [name for name in reasons if name not in picked]
    publish(untested=sorted(selection.untested), later=[name for name in left if name not in excluded],
            excluded=[name for name in left if name in excluded and 'tree' in passed.get(name, {})], tests=[
        {'name': name + (f'#{turn + 1}' if options.repeat > 1 else ''), 'test': name,
         'reasons': reasons.get(name, [])[:3] + ([f'외 {len(reasons[name]) - 3}개'] if len(reasons.get(name, [])) > 3 else []),
         'status': 'waiting', 'seconds': None, 'failure': None} for name in picked for turn in range(options.repeat)])
    if options.why or not picked:
        finish()
        return 0

    publish(phase='run')
    recorder = None
    if configuration == 'Debug':
        (LAST / 'coverage.xml').write_text(SETTINGS, encoding='utf-8')
        recorder = [str(visual_studio() / 'Common7/IDE/Extensions/Microsoft/CodeCoverage.Console/Microsoft.CodeCoverage.Console.exe'),
                    'collect', '-s', str(LAST / 'coverage.xml'), '-f', 'xml', '-o']
    for version in {COMMANDS[name].compiler for name in picked if name in COMMANDS} - {''}:
        compiler_environment(version)       # 오래 걸리므로 시작하기 전에 한 번만 만든다.
    started = {}        # 장면 → 그 장면이 띄운 프로그램
    # 긴 시험부터 시작해야 마지막에 하나만 남아 기다리는 시간이 줄어든다.
    queue = Queue(sorted(state['tests'], key=lambda entry: -passed.get(entry['test'], {}).get('seconds', 20)))
    with ThreadPoolExecutor(AT_ONCE) as pool:
        for done in as_completed([pool.submit(queue.run_next, configuration, recorder) for _ in state['tests']]):
            entry, coverage, programs = done.result()
            if coverage.is_file():
                if entry['status'] == 'passed':
                    started[entry['test']], functions = programs, read_coverage(coverage)
                    if missing := record.add(entry['test'], functions, build_now, programs):
                        entry.update(status='failed', failure=f"확인은 통과했지만 실행한 함수를 기록하지 못했다: {', '.join(missing)}")
                        publish()
                    else:
                        lines.add(entry['test'], [function for program in functions.values() for function in program])
                coverage.unlink()
    results = read_json(RESULTS)
    for name in picked:
        runs = [entry for entry in state['tests'] if entry['test'] == name]
        failed = [entry for entry in runs if entry['status'] == 'failed']
        base = {'tree': selection.tree, 'seconds': runs[0]['seconds'], 'parts': selection.parts[name]}
        if failed:
            passed.setdefault(name, {})['has_failed'] = True
        elif name in scenes and recorder:
            passed[name] = {**base, 'build': build_id, 'programs': started[name]}
        elif name in COMMANDS and COMMANDS[name].sets_base(configuration):
            passed[name] = base
        else:
            # 장면의 기준은 실행한 함수를 함께 기록할 때만 옮긴다. Release만 통과한 것은 다음에 Debug로 한 번 더 돈다.
            passed.setdefault(name, {}).pop('has_failed', None)
        # 여러 번 돌렸으면 처음 실패한 것을 남긴다. 화면도 그것을 보여 준다.
        last = (failed or runs)[0]
        shutil.copyfile(LAST / f"{last['name']}.log", LOGS / f'{name}.log')
        results[name] = {'status': last['status'], 'seconds': last['seconds'], 'failure': last['failure'],
                         'configuration': configuration, 'finishedUtc': now()}
    # 기준(PASSED)은 기록을 남긴 뒤에 옮긴다. 그사이에 중단되면 전의 기준으로 다시 고른다.
    write_json(FUNCTIONS, record.to_store())
    write_json(LINES, lines.data)
    write_json(PASSED, passed)
    write_json(RESULTS, results)
    for path in BUILDS.glob('*.json'):
        if path.stem not in {base.get('build') for base in passed.values()}:
            path.unlink()
    finish()
    return 1 if any(entry['status'] == 'failed' for entry in state['tests']) else 0


def in_short(names):
    """이름의 앞부분이 같은 시험이 여럿이면 묶어서 센다. ue.revive, ue.slash, ... → ue(26개)"""
    groups = Counter(name.split('.')[0] for name in names)
    return ', '.join(dict.fromkeys(f'{group}({groups[group]}개)' if groups[group := name.split('.')[0]] > 3 else name for name in names))


def report(began):
    """성공은 한 줄, 실패는 시험 이름과 마지막 오류만 낸다."""
    seconds = time.monotonic() - began
    entries, failed = state['tests'], [entry for entry in state['tests'] if entry['status'] == 'failed']
    skipped = state['total'] - len({entry['test'] for entry in entries})
    if state['mode'] == 'why':
        for entry in entries:
            print(f"{entry['name']}  ← {', '.join(entry['reasons'])}")
        print(f'돌릴 시험 {len(entries)}/{state["total"]}  (고르는 데 {seconds:.0f}초)')
    elif not entries and state['later']:
        print('지금 돌릴 시험은 없다. 영향받은 시험은 모두 오래 걸려서 커밋하기 전에 돌린다.')
    elif not entries:
        print(f'돌릴 시험이 없다. 마지막으로 통과한 뒤 {state["total"]}개 시험에 영향을 주는 변경이 없다.')
    else:
        for entry in failed:
            print(f"FAIL {entry['name']}  {entry['seconds']:.0f}초  {(LAST / (entry['name'] + '.log')).relative_to(ROOT).as_posix()}\n     {entry['failure']}")
        print(f"{'FAIL' if failed else 'PASS'} {len(entries) - len(failed)}/{len(entries)}  {seconds:.0f}초  {state['configuration']}  (건너뜀 {skipped})")
    if state['later']:
        print('커밋하기 전에 --all로 돌릴 시험: ' + in_short(state['later']))
    if state['excluded']:
        print('목록에서 뺐지만 영향받는 시험: ' + in_short(state['excluded']))
    if state['untested']:
        print('어떤 장면도 실행하지 않는 함수가 바뀌었다: ' + ', '.join(state['untested'][:10]))
    for title, places in (('고친 줄 가운데 어떤 장면도 지나가지 않은 것:', state['unreached']),
                          ('고친 줄 가운데 지나갔는지 재지 못한 것' + (' (Debug로 돌려야 잰다):' if state['configuration'] == 'Release' else ':'), state['unmeasured'])):
        if places:
            print(title)
            for path, numbers in places.items():
                print(f'  {path} {numbers}')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('names', nargs='*', help='시험의 이름이나 이름의 앞부분')
    parser.add_argument('--exact', action='store_true', help='이름이 똑같은 시험만 고른다. 화면이 쓴다')
    parser.add_argument('--why', action='store_true', help='고르기만 한다')
    parser.add_argument('--all', action='store_true', help='전부 Release로 돌린다')
    parser.add_argument('--release', action='store_true', help='고른 시험을 Release로 돌린다')
    parser.add_argument('--list', action='store_true', help='어떤 시험이 있는지 보여 준다')
    parser.add_argument('--repeat', type=int, default=1, help='시험마다 돌릴 횟수')
    options = parser.parse_args()
    if options.list:
        print_list()
        return 0
    HERE.mkdir(parents=True, exist_ok=True)
    try:
        with only_one_run():
            STOP.unlink(missing_ok=True)
            threading.Thread(target=end_on_request, daemon=True).start()
            try:
                return execute(options)
            except Stop as reason:
                publish(phase='error', error=str(reason), finishedUtc=now())
                raise
    except Stop as reason:
        print(reason, file=sys.stderr)
        return 2


if __name__ == '__main__':
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding='utf-8')
    if sys.argv[1:2] == ['--scene']:
        play(sys.argv[2], sys.argv[3], Path(sys.argv[4]))
    else:
        sys.exit(main())
