"""시험마다 마지막으로 통과한 때와 지금을 비교해 돌릴 시험을 고른다.

서버와 더미의 장면(Tests/GameServer/test_*.py)은 바뀐 것을 세 가지로 나눠 본다.
- 파일: git으로 찾는다. 커밋하지 않은 수정과 새 파일도 들어간다. 게임 데이터와 설정은 그것을 쓰는 장면을 모두 고른다(inputs.py).
- C++: 빌드한 뒤 코드가 달라진 함수를 찾고(fingerprint.py), 그 함수를 실행한 장면을 고른다.
- 시험 코드: 장면이 쓰는 함수와 상수만 본다. 시험 파일에 장면을 더해도 다른 장면은 고르지 않는다.

명령으로 돌리는 나머지 시험(commands.py)은 입력으로 적은 파일이나 돌리는 방법이 바뀌었으면 고른다.
"""
from collections import defaultdict
import ctypes
import dis
import functools
import hashlib
import importlib
import inspect
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import types

from inputs import classify

ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / 'Tests/GameServer'
# 통과 기록은 PC마다 둔다. git에 올리지 않는 폴더다.
HERE = ROOT / 'Build/TestRunner'


class Stop(Exception):
    """더 진행할 수 없는 까닭. 시험 실패가 아니라 실행하지 못한 것이다."""


def read_json(path):
    while True:
        try:
            return json.loads(path.read_text(encoding='utf-8')) if path.is_file() else {}
        except PermissionError:         # write_json이 바꿔 놓는 순간에는 읽을 수 없다.
            time.sleep(0.01)


def write_json(path, value):
    """다 쓴 파일로 바꿔 놓는다. 도중에 중단돼도 앞의 내용이 남는다."""
    draft = path.with_suffix('.tmp')
    draft.write_text(json.dumps(value, ensure_ascii=False), encoding='utf-8')
    while True:
        try:
            return os.replace(draft, path)
        except PermissionError:         # 화면이 읽는 동안은 바꿀 수 없다.
            time.sleep(0.01)


def git(*arguments, **environment):
    result = subprocess.run(['git', '-c', 'core.quotepath=false', *arguments], cwd=ROOT, capture_output=True, text=True,
                            encoding='utf-8', errors='replace', env={**os.environ, **environment})
    if result.returncode:
        raise Stop(f"git {arguments[0]} 실패: {result.stderr.strip()}")
    return result.stdout


@functools.cache
def own_storage():
    """git이 새로 만드는 것을 우리 폴더에 두게 하는 환경 변수. 사용자의 스테이징과 .git은 바뀌지 않는다."""
    objects = HERE / 'git/objects'
    objects.mkdir(parents=True, exist_ok=True)
    shared = ROOT / git('rev-parse', '--git-path', 'objects').strip()
    return {'GIT_INDEX_FILE': str(HERE / 'git/index'), 'GIT_OBJECT_DIRECTORY': str(objects), 'GIT_ALTERNATE_OBJECT_DIRECTORIES': str(shared)}


def save_tree():
    """지금 파일 전체를 git tree로 남기고 그 ID를 돌려준다. 나중에 이 ID와 비교하면 그 사이에 바뀐 파일이 나온다."""
    storage = own_storage()
    # 사용자의 index를 복사해 시작하면 바뀐 파일만 새로 읽는다.
    shutil.copyfile(ROOT / git('rev-parse', '--git-path', 'index').strip(), storage['GIT_INDEX_FILE'])
    git('add', '-A', '--', '.', **storage)
    return git('write-tree', **storage).strip()


def changed_files(before, after):
    return git('diff', '--name-only', '--no-renames', '--relative', before, after, **own_storage()).splitlines()


def load_scenes():
    """장면 이름 → 장면. 시험 파일의 SCENES를 모은다. test_skill.py의 area는 skill.area, main은 skill이 된다."""
    sys.path.insert(0, str(TESTS))
    scenes = {}
    for path in sorted(TESTS.glob('test_*.py')):
        for name, scene in importlib.import_module(path.stem).SCENES.items():
            scenes[path.stem[5:] + ('' if name == 'main' else f'.{name}')] = scene
    return scenes


@functools.cache
def source_of(function_or_class):
    return inspect.getsource(function_or_class)


@functools.cache
def global_names(code):
    """코드가 읽는 전역 이름. co_names에는 subprocess.run의 run 같은 속성 이름도 섞여 있어 쓰지 않는다."""
    return sorted({step.argval for step in dis.get_instructions(code) if step.opname in ('LOAD_GLOBAL', 'LOAD_NAME')})


def parts_of(scene):
    """장면이 쓰는 시험 함수, 클래스, 상수의 이름 → 지문. 장면에서 시작해 실제로 쓰는 이름만 따라간다."""
    parts, seen = defaultdict(set), set()

    def describe(value):
        """값을 글로 적는다. 함수와 클래스는 여기에 이름만 적고, 시험 코드면 내용을 따로 모은다."""
        if isinstance(value, (types.FunctionType, type)):
            follow(value)
            return value.__qualname__
        if isinstance(value, dict):
            return repr([(describe(key), describe(item)) for key, item in value.items()])
        if isinstance(value, (list, tuple)):
            return repr([describe(item) for item in value])
        if isinstance(value, (set, frozenset)):
            return repr(sorted(describe(item) for item in value))
        # repr에 섞이는 메모리 주소는 실행할 때마다 다르다.
        return re.sub(r' at 0x[0-9A-Fa-f]+', '', repr(value))

    def follow(value):
        module = sys.modules.get(value.__module__)
        if value in seen or Path(getattr(module, '__file__', None) or '.').parent != TESTS:
            return
        seen.add(value)
        parts[value.__qualname__].add(source_of(value))
        for member in [value] if isinstance(value, types.FunctionType) else vars(value).values():
            function = getattr(member, '__func__', member)      # staticmethod는 함수를 감싸고 있다.
            if isinstance(function, types.FunctionType):
                follow_code(function.__code__, function.__globals__)
                for name, cell in zip(function.__code__.co_freevars, function.__closure__ or ()):
                    parts[name].add(describe(cell.cell_contents))
                parts[f'{function.__name__}의 기본값'].add(describe((function.__defaults__, function.__kwdefaults__)))

    def follow_code(code, names):
        for name in global_names(code):
            value = names.get(name)
            if isinstance(value, types.ModuleType):
                if Path(getattr(value, '__file__', None) or '.').parent == TESTS:
                    parts[name].add(source_of(value))       # 시험 파일을 통째로 들여왔으면 통째로 본다.
            elif name in names:
                parts[name].add(describe(value))
        for inner in code.co_consts:
            if isinstance(inner, types.CodeType):
                follow_code(inner, names)

    follow(scene)
    return {name: hashlib.sha1(repr(sorted(texts)).encode()).hexdigest()[:12] for name, texts in parts.items()}


@functools.cache
def readable(name):
    """링커가 쓰는 이름(?Update@CMap@Map@GameServer@@...)을 읽을 수 있는 이름(CMap::Update)으로 바꾼다."""
    buffer = ctypes.create_string_buffer(2048)
    only_name = 0x1000
    if not ctypes.windll.dbghelp.UnDecorateSymbolName(name.encode('latin1'), buffer, len(buffer), only_name):
        return name
    text, longer = buffer.value.decode('latin1').replace('<lambda>', 'lambda'), None
    while text != longer:
        # 템플릿 인자는 수백 글자가 되기도 해서 뺀다. 겹쳐 있으므로 안쪽부터 지운다.
        text, longer = re.sub(r'<[^<>]*>', '', text), text
    # 네임스페이스를 떼고 클래스와 함수만 남긴다.
    return re.sub(r'^(?!std::)(?:\w+::)+(?=\w+::~?\w+$)', '', text)


def scenes_that_ran(function, record, callers):
    """함수를 실행했을 수 있는 장면. record는 Record.scenes_of가 돌려준 것이다.

    재지 못한 장면은 그 함수를 부르는 함수를 실행했는지로 판단한다. 부르는 함수도 알 수 없으면 실행한 것으로 본다.
    """
    everyone, functions = record
    found, idle, seen, todo = set(), set(), defaultdict(set), [(function, everyone)]
    while todo:
        name, scenes = todo.pop()
        scenes = scenes - seen[name]
        seen[name] |= scenes
        ran, unmeasured = functions.get(name, (set(), everyone))
        found |= scenes & ran
        idle |= scenes - ran - unmeasured
        unknown = scenes & unmeasured - ran
        above = set(callers.get(name, ())) - {name}
        if not above:
            found |= unknown
        elif unknown:
            todo += [(caller, unknown) for caller in above]
    # 실행하지 않았다는 기록을 하나도 만나지 못한 장면도 모르는 것이다. 재지 못한 함수들이 서로만 부르면 그렇다.
    return found | everyone - idle


class Selection:
    """돌릴 시험과 그 이유."""

    def __init__(self, scenes, commands, tree, passed, records):
        self.tree, self.passed, self.records = tree, passed, records
        self.parts = {name: parts_of(scene) for name, scene in scenes.items()} | {name: command.parts() for name, command in commands.items()}
        self.reasons = defaultdict(list)            # 시험 → 골라진 이유
        self.untested = set()                       # 바뀌었지만 어떤 장면도 실행하지 않는 함수
        self.waiting = []                           # C++이 바뀌어 빌드한 뒤에 판단할 장면
        changes = {}                                # 기준 → 그 뒤에 바뀐 파일과 종류
        for name in (*scenes, *commands):
            base = passed.get(name, {})
            if base.get('has_failed'):
                self.reasons[name].append('지난번에 실패함')
            if 'tree' not in base or (name in scenes and not records.has(name, base.get('programs'))):
                self.reasons[name].append('통과한 기록이 없음')
                continue
            if base['tree'] not in changes:
                changes[base['tree']] = {path: classify(path) for path in changed_files(base['tree'], tree)}
            kinds = changes[base['tree']]
            if name in commands:
                self.reasons[name] += filter(commands[name].reads, kinds)
            else:
                self.reasons[name] += [path for path, kind in kinds.items() if (kind or '').startswith('scenes:') and name.startswith(kind[7:])]
                if 'code' in kinds.values():
                    self.waiting.append(name)
            self.reasons[name] += [f'시험 {part}' for part, mark in self.parts[name].items() if base.get('parts', {}).get(part) != mark]
        # 시험마다 기준이 다르므로 모두 합친다.
        kinds = {path: kind for found in changes.values() for path, kind in found.items()}
        read = {path for path in kinds if any(command.reads(path) for command in commands.values())}
        self.files = sorted(path for path, kind in kinds.items() if path in read or kind not in (None, 'none'))
        unknown = [path for path, kind in kinds.items() if kind is None and path not in read]
        if unknown:
            raise Stop('어느 시험의 입력인지 정하지 않은 파일이 있다. Tests/Runner의 inputs.py나 commands.py에 적는다: ' + ', '.join(unknown[:10]))

    def add_changed_functions(self, build_id, build, load_marks):
        """빌드한 뒤, 코드가 달라진 함수를 실행하는 장면을 더한다. 새로 생긴 함수와 없어진 함수도 달라진 것이다."""
        for base_id in {self.passed[name]['build'] for name in self.waiting} - {build_id}:
            names = [name for name in self.waiting if self.passed[name]['build'] == base_id]
            before = load_marks(base_id)
            for executable, now in build.items():
                old, marks, callers = before[executable], now['marks'], now['callers']
                _, functions = record = self.records.scenes_of(executable)
                for function in sorted(name for name in old.keys() | marks.keys() if old.get(name) != marks.get(name)):
                    is_gone = function not in marks
                    if is_gone and function not in callers and not function.startswith('??__E'):
                        # 재지 못한 장면까지 볼 필요는 없다. 부르던 함수의 코드가 달라져 그쪽이 잡힌다. 전역 변수의 초기화(??__E)만 부르는 함수가 없다.
                        found, _ = functions.get(function, (set(), set()))
                    else:
                        found = scenes_that_ran(function, record, callers)
                    if not found and not is_gone and not readable(function).startswith('std::'):
                        self.untested.add(readable(function))
                    for name in found.intersection(names):
                        self.reasons[name].append(readable(function) + (' 삭제' if is_gone else ''))

    def picked(self):
        """골라진 시험 → 이유. 우리 함수를 std보다 먼저 적는다."""
        return {name: sorted(dict.fromkeys(reasons), key=lambda reason: reason.startswith('std::'))
                for name, reasons in self.reasons.items() if reasons}
