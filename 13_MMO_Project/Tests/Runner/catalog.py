"""회귀 시험 목록. 무엇이 있는지는 시험 코드에서 읽고, 이름과 폴더는 Tests/tests.json에서 읽는다.

- 새 장면(Tests/GameServer/test_*.py의 SCENES)과 새 명령(commands.py)은 바로 목록에 나온다. tests.json에 아직 없으면 맨 위 단계에 ID 그대로 나온다.
- 화면에서 목록에서 뺀 시험은 tests.json에 "isExcluded"로 남는다. 코드는 그대로 있어 언제든 다시 넣을 수 있다.

직접 실행하면 목록을 JSON으로 낸다. serve.py가 화면에 보낼 때 쓴다.
"""
import ast
from collections import defaultdict
import hashlib
import inspect
import json
from pathlib import Path
import threading

from choose import HERE, ROOT, load_scenes, read_json
from commands import COMMANDS

CATALOG = ROOT / 'Tests/tests.json'
# 시험마다 마지막으로 돌린 결과. run.py가 쓴다.
RESULTS = HERE / 'results.json'
change_lock = threading.Lock()


def save_catalog(folders, tests):
    """폴더와 시험을 한 줄에 하나씩 쓴다. 화면에서 하나를 바꾸면 git에서도 한 줄만 바뀐다."""
    def lines(entries):
        return ',\n'.join('    ' + json.dumps(entry, ensure_ascii=False) for entry in entries)
    text = f'{{\n  "folders": [\n{lines(folders)}\n  ],\n  "tests": [\n{lines(tests)}\n  ]\n}}\n'
    CATALOG.write_text(text, encoding='utf-8', newline='\r\n')


def version_of_catalog():
    """목록 파일의 내용이 바뀌면 달라지는 값"""
    return hashlib.sha1(CATALOG.read_bytes()).hexdigest()[:12]


def change_catalog(changed):
    """화면에서 바꾼 폴더, 이름, 뺀 시험을 저장하고 새 버전을 돌려준다.

    화면은 목록 전체를 보낸다. 화면이 읽은 뒤에 다른 탭이나 편집기에서 바꿨으면, 덮어쓰지 않고 None을 돌려준다.
    """
    with change_lock:
        if changed['version'] != version_of_catalog():
            return None
        save_catalog([{key: folder[key] for key in ('id', 'name', 'parentId')} for folder in changed['folders']],
                     [{key: test[key] for key in ('id', 'name', 'folder')} | ({'isExcluded': True} if test.get('isExcluded') else {})
                      for test in changed['tests']])
        return version_of_catalog()


def excluded_tests():
    """목록에서 뺀 시험. run.py는 이름을 적어 주지 않으면 돌리지 않는다."""
    return {test['id'] for test in read_json(CATALOG)['tests'] if test.get('isExcluded')}


def describe_scene(scene):
    code = getattr(scene, 'tested', scene).__code__
    return {'file': Path(code.co_filename).resolve().relative_to(ROOT).as_posix(), 'line': code.co_firstlineno, 'about': inspect.getdoc(scene) or '', 'isSlow': False}


def describe_command(command):
    source = (ROOT / command.file).read_text(encoding='utf-8-sig') if command.file.endswith('.py') else ''
    return {'file': command.file, 'line': None, 'about': ast.get_docstring(ast.parse(source)) or '', 'isSlow': command.is_slow}


def all_tests():
    """폴더와 시험 전부. 시험은 코드에 있는 순서대로다."""
    version, catalog, results = version_of_catalog(), read_json(CATALOG), read_json(RESULTS)
    written = {test['id']: test for test in catalog['tests']}
    found = {name: describe_scene(scene) for name, scene in load_scenes().items()} | {name: describe_command(command) for name, command in COMMANDS.items()}
    tests = [{'id': name, 'name': name, 'folder': None, 'isExcluded': False, **written.get(name, {}), **described, 'last': results.get(name)}
             for name, described in found.items()]
    return {'version': version, 'folders': catalog['folders'], 'tests': tests}


def print_list():
    """폴더마다 시험의 ID와 한글 이름을 낸다."""
    listed = all_tests()
    folders, groups = {folder['id']: folder for folder in listed['folders']}, defaultdict(list)

    def path_of(folder_id):
        folder = folders.get(folder_id)
        return [*path_of(folder['parentId']), folder['name']] if folder else []

    for test in listed['tests']:
        groups[' / '.join(path_of(test['folder'])) or '폴더 없음'].append(test)
    for path, tests in groups.items():
        print(f'[{path}]')
        for test in tests:
            print(f"  {test['id']}  {test['name']}{'  (목록에서 뺌)' if test['isExcluded'] else ''}")
    print(f"모두 {len(listed['tests'])}개, 목록에서 뺀 것 {sum(test['isExcluded'] for test in listed['tests'])}개")


if __name__ == '__main__':
    print(json.dumps(all_tests()))
