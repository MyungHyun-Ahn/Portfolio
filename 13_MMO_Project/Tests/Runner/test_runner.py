"""run.py가 필요한 시험을 빠뜨리지 않고 고르는지, 제대로 끝나지 않은 시험을 통과로 치지 않는지 본다.

서버를 띄우지 않고 임시 폴더에서 돌아 몇 초면 끝난다.
"""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import contextlib
import functools
from http.client import HTTPConnection
import importlib
import io
import json
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest import mock

import build
from build import NATIVE_CLIENT, RELEASE, UNREAL
import catalog
import choose
from commands import COMMANDS, Command
import fingerprint
from inputs import NOT_INPUT, classify
import lines
import record
from record import Record, read_coverage
import run
import serve

SERVER, DUMMY = 'gameserver.exe', 'dummyclient.exe'
SLEEP = [sys.executable, '-c', 'import time; time.sleep(60)']


class SelectionTest(unittest.TestCase):
    """장면 walk는 Move만, fight는 Move와 Die를 실행했다. Helper와 전역 변수의 초기화는 기록에 없다."""
    RECORDS = {SERVER: {'names': ['Move', 'Die'], 'scenes': {'walk': {'ran': [[0]], 'unmeasured': []}, 'fight': {'ran': [[0, 1]], 'unmeasured': []}}}}
    INITIALIZER = '??__Eg_table@@YAXXZ'
    BEFORE = {'Move': 1, 'Die': 1, 'Helper': 1, INITIALIZER: 1}

    def select(self, now, callers=None):
        records = Record(Path('없는 파일'))
        records.data = self.RECORDS
        scenes = {name: lambda executable, workspace: None for name in ('walk', 'fight')}
        passed = {name: {'tree': 'old', 'build': 'old', 'parts': {}, 'programs': [SERVER]} for name in scenes}
        with mock.patch.object(choose, 'changed_files', return_value=['Server/GameServer/A.cpp']):
            selection = choose.Selection(scenes, {}, 'new', passed, records)
        selection.add_changed_functions('new', {SERVER: {'marks': now, 'callers': callers or {}}}, lambda _: {SERVER: self.BEFORE})
        return set(selection.picked())

    def without(self, name):
        return {function: mark for function, mark in self.BEFORE.items() if function != name}

    def test_changed_function_picks_the_scenes_that_ran_it(self):
        self.assertEqual(self.select(self.BEFORE), set())
        self.assertEqual(self.select({**self.BEFORE, 'Die': 2}), {'fight'})

    def test_new_function_is_judged_by_its_callers(self):
        self.assertEqual(self.select({**self.BEFORE, 'New': 1}, {'New': ['Die']}), {'fight'})
        self.assertEqual(self.select({**self.BEFORE, 'New': 1}), {'walk', 'fight'})

    def test_unknown_caller_may_have_run_in_every_scene(self):
        """부르는 함수 하나를 실행하지 않았어도, 다른 하나를 잰 적이 없고 그것을 부르는 함수도 모르면 실행했을 수 있다."""
        self.assertEqual(self.select({**self.BEFORE, 'Helper': 2}, {'Helper': ['Die']}), {'fight'})
        self.assertEqual(self.select({**self.BEFORE, 'Helper': 2}, {'Helper': ['Die', 'Callback']}), {'walk', 'fight'})
        self.assertEqual(self.select({**self.BEFORE, 'Helper': 2}, {'Helper': ['Helper']}), {'walk', 'fight'})
        self.assertEqual(self.select({**self.BEFORE, 'Helper': 2}, {'Helper': ['Other'], 'Other': ['Helper']}), {'walk', 'fight'})

    def test_callers_are_followed_for_each_scene(self):
        """walk는 Left를, fight는 Right를 재지 못했다. 한 장면 때문에 지나간 함수라고 다른 장면에서 건너뛰면 안 된다."""
        record = {'walk', 'fight'}, {'Main': ({'walk', 'fight'}, set()), 'Left': (set(), {'walk'}), 'Right': (set(), {'fight'})}
        callers = {'Helper': ['Left', 'Right'], 'Left': ['Main'], 'Right': ['Main']}
        self.assertEqual(choose.scenes_that_ran('Helper', record, callers), {'walk', 'fight'})

    def test_removed_function_picks_the_scenes_that_ran_it(self):
        self.assertEqual(self.select(self.without('Die')), {'fight'})

    def test_removed_function_without_a_record(self):
        # Helper를 부르던 함수는 코드가 달라져 따로 잡힌다. 초기화는 부르는 함수가 없다.
        self.assertEqual(self.select(self.without('Helper')), set())
        self.assertEqual(self.select(self.without(self.INITIALIZER)), {'walk', 'fight'})


class PartsTest(unittest.TestCase):
    """장면이 쓰는 시험 코드만 따라간다. subprocess.run을 쓴다고 같은 이름의 시험 함수 run까지 보지 않는다."""
    FILES = {'parts_helper': 'LIMIT = 3\n', 'parts_sample': 'import subprocess\nimport parts_helper\nPORT = 1\n\ndef run():\n    pass\n\ndef make():\n'
                                                             '    subprocess.run([PORT])\n\ndef scene(executable, workspace):\n    return [make() for _ in range(2)]\n\n'
                                                             'def other(executable, workspace):\n    return parts_helper.LIMIT\n'}

    def test_only_what_the_scene_uses_counts(self):
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(choose, 'TESTS', Path(folder)), mock.patch.object(sys, 'path', [folder, *sys.path]):
            for name, text in self.FILES.items():
                Path(folder, f'{name}.py').write_text(text)
                self.addCleanup(sys.modules.pop, name, None)
            sample = importlib.import_module('parts_sample')
            self.assertEqual({name for name in choose.parts_of(sample.scene) if '기본값' not in name}, {'scene', 'make', 'PORT'})
            self.assertEqual({name for name in choose.parts_of(sample.other) if '기본값' not in name}, {'other', 'parts_helper'})


class CommandSelectionTest(unittest.TestCase):
    """shape는 계산 라이브러리를, slow는 서버를 읽는다."""
    COMMANDS = {'shape': Command('Tests/Shape.cpp', ('shape.exe',), ('Common/Core/',)),
                'slow': Command('Tests/Slow.cpp', ('slow.exe',), ('Server/',), is_slow=True)}

    def affected(self, *paths, passed=None, commands=COMMANDS):
        passed = passed or {name: {'tree': 'old', 'parts': command.parts()} for name, command in self.COMMANDS.items()}
        with mock.patch.object(choose, 'changed_files', return_value=paths):
            return set(choose.Selection({}, commands, 'new', passed, None).picked())

    def test_changed_input_picks_the_test(self):
        self.assertEqual(self.affected('Common/Core/Shape.cpp'), {'shape'})
        self.assertEqual(self.affected('Tests/Shape.cpp', 'Server/Map.cpp'), {'shape', 'slow'})
        self.assertEqual(self.affected('Common/Core/README.md', 'Docs/a.png'), set())

    def test_changed_way_of_running_picks_the_test(self):
        """시험 코드와 입력이 그대로여도 인자, 환경 변수, 컴파일러, 먼저 빌드할 것이 바뀌면 다시 돌린다."""
        self.assertEqual(self.affected(), set())
        for changed in ({'run': ('slow.exe', '--fallback')}, {'environment': {'STRICT': '1'}}, {'compiler': '14.50'}, {'needs': ('Server/A.sln',)}):
            with self.subTest(changed):
                self.assertEqual(self.affected(commands={**self.COMMANDS, 'slow': self.COMMANDS['slow']._replace(**changed)}), {'slow'})
        self.assertEqual(self.affected(commands={**self.COMMANDS, 'slow': self.COMMANDS['slow']._replace(lane='unreal')}), set())
        self.assertTrue(COMMANDS['ue.slash'].reads('Tests/Runner/build.py'))
        # build.py가 가져다 쓰는 것은 경로뿐이다. 고르는 규칙을 고쳤다고 언리얼 시험을 모두 돌리지는 않는다.
        self.assertFalse(COMMANDS['ue.slash'].reads('Tests/Runner/choose.py'))

    def test_another_python_is_the_same_command(self):
        """화면은 serve.py를 켠 Python으로, 명령줄은 그때의 Python으로 돈다."""
        parts = []
        for python in ('C:/Python311/python.exe', 'C:/Python314/python.exe'):
            with mock.patch.object(sys, 'executable', python):
                parts.append(Command('a.py', (python, '-B', 'a.py'), ()).parts())
        self.assertEqual(*parts)

    def test_test_without_a_passed_run_is_picked(self):
        self.assertEqual(self.affected(passed={'shape': {'tree': 'old', 'has_failed': True}}), {'shape', 'slow'})

    def test_file_that_belongs_to_no_test_stops_the_run(self):
        with self.assertRaises(choose.Stop):
            self.affected('New/Tool.cpp')

    def test_slow_test_waits_for_the_commit_and_needs_a_change(self):
        with mock.patch.object(run, 'COMMANDS', self.COMMANDS):
            self.assertEqual(run.pick(self.COMMANDS, {'shape', 'slow'}, set(), is_all=False), ['shape'])
            self.assertEqual(run.pick(self.COMMANDS, {'slow'}, set(), is_all=True), ['shape', 'slow'])
            self.assertEqual(run.pick(self.COMMANDS, {}, set(), is_all=True), ['shape'])
            self.assertEqual(run.pick(self.COMMANDS, {'shape', 'slow'}, {'shape'}, is_all=True), ['slow'])

    def test_names(self):
        tests = ['skill', 'skill.area', 'skill.cast', 'skillful']
        self.assertEqual(run.match_names(tests, ['skill'], {'skill.cast'}, is_exact=False), {'skill', 'skill.area'})
        self.assertEqual(run.match_names(tests, ['skill', 'skill.cast'], {'skill.cast'}, is_exact=True), {'skill', 'skill.cast'})
        with self.assertRaises(choose.Stop):
            run.match_names(tests, ['skil'], set(), is_exact=False)


class InputTest(unittest.TestCase):
    # 측정 도구다(계획 004의 7.2절).
    NOT_A_TEST = {'Tests/GameServer/delegate_load_compare.py'}

    def test_files_that_the_function_comparison_cannot_see(self):
        self.assertEqual(classify('GameData/NavMesh/1.navmesh'), 'scenes:')
        self.assertEqual(classify('Server/GameServer/GameServer.vcxproj'), 'scenes:')
        self.assertEqual(classify('Client/DummyClient/DummyClient.vcxproj'), 'scenes:dummy_client')
        self.assertEqual(classify('Server/GameServer/Main.cpp'), 'code')

    def test_every_file_belongs_somewhere(self):
        files = choose.git('ls-files', '--cached', '--others', '--exclude-standard').splitlines()
        self.assertEqual([path for path in files if classify(path) is None and not any(command.reads(path) for command in COMMANDS.values())], [])

    def test_imported_file_is_an_input(self):
        """숲 시험은 test_dummy_client.py를 거쳐 test_movement.py도 쓴다."""
        self.assertTrue(COMMANDS['server.forest_crowd'].reads('Tests/GameServer/test_movement.py'))
        self.assertFalse(COMMANDS['ue.slash'].reads('Tests/GameServer/test_movement.py'))

    def test_every_test_file_is_read_by_a_test(self):
        self.assertEqual([name for name, command in COMMANDS.items() if not (choose.ROOT / command.file).is_file()], [])
        files = [path for path in choose.git('ls-files', 'Tests').splitlines() if classify(path) != 'scene' and not path.endswith(NOT_INPUT)]
        self.assertEqual([path for path in files if not any(command.reads(path) for command in COMMANDS.values())], [])

    def test_every_test_source_is_run(self):
        """폴더째 입력으로 적으면 아무도 돌리지 않는 시험도 입력에는 들어 있다. 그래서 명령이 돌리거나 빌드하는 파일에서 시작해, 이름이 나오는 파일을 따라간다."""
        files = choose.git('ls-files', '--cached', '--others', '--exclude-standard', 'Tests').splitlines()
        left = {path for path in files if path.endswith(('.py', '.cpp', '.cmd', '.sln', '.vcxproj'))} - self.NOT_A_TEST
        started = {place.removesuffix(RELEASE) for command in COMMANDS.values() for place in (*command.run, *command.needs)}
        todo = [path for path in left if path in started or str(choose.ROOT / path) in started or re.fullmatch(r'Tests/GameServer/test_\w+\.py', path)]
        left -= set(todo)
        while todo:
            # cmd의 %~dp0은 뒤의 이름과 붙어 있다.
            names = set(re.findall(r'\w+', (choose.ROOT / todo.pop()).read_text(encoding='utf-8-sig').replace('%~dp0', ' ')))
            found = {path for path in left if Path(path).stem in names}
            left -= found
            todo += found
        self.assertEqual(sorted(left), [])

    def test_tests_outside_the_folder_are_unreal(self):
        """위의 검사는 Tests/만 본다. 밖에는 언리얼의 시험만 있고, 그중 에디터 안에서 도는 것은 EditorAutomation.py가 모두 돌았는지 소스와 대조한다."""
        files = choose.git('ls-files', '--cached', '--others', '--exclude-standard', '.', ':!Tests', ':!Client/MMO_Client/Source').splitlines()
        self.assertEqual([path for path in files if re.search(r'\bTests?/|Tests?\.(cpp|cs|py)$|\btest_\w+\.py$', path)], [])


class CompilerInputTest(unittest.TestCase):
    """commands.py의 입력은 손으로 적는다. 컴파일러가 실제로 읽은 파일이 모두 들어 있어야, 그 파일을 고쳤을 때 시험을 고를 수 있다."""
    # 언리얼이 쓰는 네이티브 라이브러리도 같은 프로젝트로 만든다.
    PROJECTS = {NATIVE_CLIENT: 'Client/GameClientLib/GameClientLib.vcxproj'}

    @functools.cache
    def projects_of(self, path):
        """프로젝트와 그것이 참조하는 프로젝트. 솔루션이면 그 안의 프로젝트 전부다."""
        is_solution, text = path.suffix == '.sln', path.read_text(encoding='utf-8-sig')
        others = re.findall(r'"([^"]+\.vcxproj)"' if is_solution else r'<ProjectReference Include="([^"]+)"', text)
        return frozenset([] if is_solution else [path]).union(*(self.projects_of((path.parent / other).resolve()) for other in others))

    @functools.cache
    def files_read_by(self, project):
        """마지막으로 빌드할 때 컴파일러가 읽은 저장소의 파일. 빌드한 적이 없으면 비어 있다."""
        folder, logs = f'^{project.parent}\\'.upper(), []
        for log in (choose.ROOT / 'Build').glob(f'*/*/{project.stem}/obj/*.tlog/CL.read.1.tlog'):
            text = log.read_text(encoding='utf-16').upper()
            if folder in text:      # 이름이 같은 다른 프로젝트가 있다(DummyClient).
                logs.append((log.stat().st_mtime, text))
        return self.in_repository(line.lstrip('^') for line in max(logs, default=(0, ''))[1].splitlines())

    @functools.cache
    def files_read_by_unreal(self):
        logs = (choose.ROOT / 'Client/MMO_Client/Intermediate/Build/Win64').rglob('*.dep.json')
        return self.in_repository(path for log in logs for path in json.loads(log.read_text(encoding='utf-8-sig'))['Data']['Includes'])

    @staticmethod
    def in_repository(paths):
        root = f'{choose.ROOT}\\'.upper()
        return {path[len(root):].replace('\\', '/') for path in map(str.upper, paths) if path.startswith(root)}

    def test_everything_the_compiler_read_is_an_input(self):
        names = {path.upper(): path for path in choose.git('ls-files', '--cached', '--others', '--exclude-standard').splitlines()}
        missing = {}
        for name, command in COMMANDS.items():
            needs = [self.PROJECTS.get(need, need).removesuffix(RELEASE) for need in command.needs]
            projects = set().union(*(self.projects_of(choose.ROOT / need) for need in needs if need.endswith(('.vcxproj', '.sln'))))
            read = set().union(*map(self.files_read_by, projects), self.files_read_by_unreal() if UNREAL in needs else ())
            if unknown := sorted(names[path] for path in read & names.keys() if not command.reads(names[path])):
                missing[name] = unknown
        self.assertEqual(missing, {})


class RecordTest(unittest.TestCase):
    """서버와 더미를 함께 띄운 장면은 둘 다 기록돼야 한다."""
    BUILD = {program: {'places': {('a.cpp', 10): {'Move'}}} for program in (SERVER, DUMMY)}
    RAN = '<function><range source_id="0" start_line="10" end_line="10" covered="yes"/></function><source_file id="0" path="A.cpp"/>'

    def add(self, **functions):
        report = ''.join(f'<module name="{name}.exe">{found}</module>' for name, found in functions.items())
        record = Record(Path('없는 파일'))
        with tempfile.TemporaryDirectory() as folder:
            coverage = Path(folder, 'report.xml')
            coverage.write_text(f'<results>{report}</results>', encoding='utf-8')
            return record.add('death', read_coverage(coverage), self.BUILD, [DUMMY, SERVER]), record.has('death', [DUMMY, SERVER])

    def test_every_started_program_has_to_be_recorded(self):
        self.assertEqual(self.add(gameserver=self.RAN, dummyclient=self.RAN), ([], True))
        self.assertEqual(self.add(dummyclient=self.RAN), ([SERVER], False))
        self.assertEqual(self.add(gameserver='', dummyclient=self.RAN), ([SERVER], False))

    def test_lost_record_of_one_program_is_noticed(self):
        record = Record(Path('없는 파일'))
        record.data = {DUMMY: {'names': ['Move'], 'scenes': {'death': {'ran': [[0]], 'unmeasured': []}}}}
        self.assertTrue(record.has('death', [DUMMY]))
        self.assertFalse(record.has('death', [DUMMY, SERVER]))

    def scenes_that_ran(self, function, *runs):
        """runs는 차례로 돈 (장면, 줄 → 실행했는지). 적지 않은 줄의 함수는 재지 못한 것이다. Main이 Move를 부르고, Move 안의 람다 둘은 이름이 같다."""
        build = {SERVER: {'places': {('a.cpp', 1): {'Main'}, ('a.cpp', 10): {'Move'}, ('a.cpp', 12): {'lambda'}, ('a.cpp', 15): {'lambda'}}}}
        kept = Record(Path('없는 파일'))
        for scene, reached in runs:
            functions = [[('a.cpp', line, line, is_reached)] for line, is_reached in {1: True, **reached}.items()]
            self.assertEqual(kept.add(scene, {SERVER: functions}, build, [SERVER]), [])
        return choose.scenes_that_ran(function, kept.scenes_of(SERVER), {'Move': ['Main'], 'lambda': ['Move']})

    def test_scene_that_could_not_measure_keeps_the_record_of_others(self):
        """한 장면의 사정으로 함수의 기록을 지우면, 다음에 잴 때 아무도 실행하지 않는 함수가 되어 고쳐도 시험을 고르지 않는다."""
        fight, walk, walk_unmeasured = ('fight', {10: True}), ('walk', {10: False}), ('walk', {})
        self.assertEqual(self.scenes_that_ran('Move', fight, walk), {'fight'})
        self.assertEqual(self.scenes_that_ran('Move', fight, walk, walk_unmeasured), {'fight', 'walk'})       # walk는 부르는 함수를 실행했다.
        self.assertEqual(self.scenes_that_ran('Move', fight, walk, walk_unmeasured, walk), {'fight'})

    def test_first_measurement_says_nothing_about_other_scenes(self):
        self.assertEqual(self.scenes_that_ran('Move', ('fight', {}), ('walk', {10: False})), {'fight'})

    def test_lambdas_of_one_function_share_a_name(self):
        for measured, is_picked in (({12: True}, True), ({12: False}, True), ({12: False, 15: True}, True), ({12: False, 15: False}, False)):
            with self.subTest(measured):
                self.assertEqual(self.scenes_that_ran('lambda', ('walk', {10: True, **measured})), {'walk'} if is_picked else set())
        self.assertEqual(self.scenes_that_ran('lambda', ('walk', {10: False, 12: False})), set())       # 재지 못했어도 부르는 함수를 실행하지 않았다.

    def test_every_lambda_of_a_function_keeps_its_place(self):
        name, code = '??R<lambda_1>@?0??Move@@QEBA@XZ', 0x20
        file = mock.Mock(functions=[(name, 0, 1, code), (name, 0, 2, code)], lines={(1, 0): ('a.cpp', [12, 13]), (2, 0): ('a.cpp', [15])},
                         **{'piece.return_value': 'mark', 'called_by.return_value': []})
        with mock.patch.object(fingerprint, 'ObjectFile', return_value=file):
            self.assertEqual(fingerprint.read_object(None), [(name, {'mark'}, set(), [('a.cpp', [12, 13]), ('a.cpp', [15])])])

    def test_what_does_not_count_any_more(self):
        """코드에서 지운 장면의 기록과, 재는 방법이 달랐던 때의 기록은 쓰지 않는다."""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, 'functions.json')
            kept = Record(path)
            kept.data = {SERVER: {'names': ['Move'], 'scenes': {scene: {'ran': [[0]], 'unmeasured': []} for scene in ('walk', 'deleted')}}}
            choose.write_json(path, kept.to_store())
            kept = Record(path)
            kept.keep({'walk'})
            self.assertEqual(kept.scenes_of(SERVER), ({'walk'}, {'Move': ({'walk'}, set())}))
            with mock.patch.object(record, 'SETTINGS', '다른 설정'):
                self.assertEqual(Record(path).data, {})


class LinesTest(unittest.TestCase):
    """A.cpp의 Move(10~20줄)는 walk와 fight가 실행하고, Idle(30~36줄)을 실행하는 장면은 없다. 12~14줄과 31~35줄을 고쳤다."""
    PATH = 'Server/A.cpp'
    SOURCE = str(choose.ROOT / PATH).lower()
    BUILD = {SERVER: {'callers': {}, 'places': {(SOURCE, 10): {'Move'}, (SOURCE, 30): {'Idle'}},
                      'lines': {(SOURCE, 10): {10, 12, 13, 14, 20}, (SOURCE, 30): {30, 31, 34, 36}}}}
    TEXTS = {31: 'if (a &&', 32: '    b)     // 앞 줄에서 이어진다', 33: '// 설명', 34: 'c();', 35: '{'}
    IDLE = '31-32, 34'

    def judge(self, places_since={}, passed=('walk', 'fight'), scenes=('walk', 'fight'), **records):
        """places_since는 장면이 돈 때(tree) → 그 뒤에 고친 자리, passed는 지금 코드로 통과한 장면, records는 장면 → (tree, 지나간 줄, 지나가지 않은 줄)"""
        places_since = {'HEAD^{tree}': {self.PATH: [(12, 1, 12, 3), (29, 1, 31, 5)]}, **places_since}
        text = '\n'.join(self.TEXTS.get(number, 'move();') for number in range(1, 40))
        ran = Record(Path('없는 파일'))
        ran.data = {SERVER: {'names': ['Move', 'Idle'], 'scenes': {scene: {'ran': [[0]], 'unmeasured': []} for scene in ('walk', 'fight')}}}
        with mock.patch.object(lines, 'changed_places', side_effect=lambda before, after: places_since[before]), \
                mock.patch.object(lines, 'git', return_value=text), mock.patch.object(lines, 'own_storage', return_value={}), \
                mock.patch.object(lines, 'read_json', return_value={
                    scene: {'tree': tree, 'reached': {self.PATH: reached}, 'missed': {self.PATH: missed}} for scene, (tree, reached, missed) in records.items()}):
            unreached, unmeasured = lines.Lines(None, 'now', scenes).judge(self.BUILD, ran, lambda scene, program, function: scene in passed)
        return unreached.get(self.PATH), unmeasured.get(self.PATH)

    def test_line_that_one_scene_reached_is_reached(self):
        self.assertEqual(self.judge(walk=('now', [12], [13, 14]), fight=('now', [14], [12, 13])), (f'13, {self.IDLE}', None))
        self.assertEqual(self.judge(walk=('now', [12, 13, 14], []), fight=('now', [], [12, 13, 14])), (self.IDLE, None))

    def test_function_that_no_scene_runs_needs_no_measurement(self):
        """이런 함수만 고치면 돌 장면이 없어 새로 재는 것도 없다. 설명과 괄호뿐인 줄은 알리지 않는다."""
        self.assertEqual(self.judge()[0], self.IDLE)

    def test_line_is_unmeasured_until_its_scenes_pass(self):
        """--all은 Release라서 재지 않는다. 지나간 것이 확인된 줄만 뺀다."""
        self.assertEqual(self.judge(passed=('walk',), walk=('now', [12], [13, 14])), (self.IDLE, '13-14'))

    def test_line_that_the_tool_cannot_measure(self):
        self.assertEqual(self.judge(walk=('now', [], [13]), fight=('now', [], [13])), (f'13, {self.IDLE}', '12, 14'))

        # 공용 클라이언트에서 언리얼만 쓰는 파일은 더미에 들어가지 않는다. 장면을 다시 돌려도 기록이 없다.
        self.assertEqual(self.judge(walk=('now', [], []), fight=('now', [], [])), (self.IDLE, '12-14'))

    def test_line_whose_code_did_not_change_is_left_out(self):
        """글만 고치면 그 함수를 실행하는 장면은 다시 돌지 않는다. 다른 장면이 지나가지 않았다고 해서 지나가지 않은 줄은 아니다."""
        later = {'then': {self.PATH: [(12, 1, 12, 3)]}}
        self.assertEqual(self.judge(later, walk=('now', [], [12, 13, 14]), fight=('then', [10], [])), (self.IDLE, None))

    def test_numbers_follow_later_edits(self):
        # 두 장면이 돈 뒤에 5줄 앞에 두 줄을 넣었다. 그때의 10~12줄이 지금의 12~14줄이다.
        later = {'then': {self.PATH: [(4, 0, 5, 2)]}}
        self.assertEqual(self.judge(later, walk=('then', [10], [11, 12]), fight=('then', [], [10, 11, 12])), (f'13-14, {self.IDLE}', None))

    def test_deleted_scene_does_not_count(self):
        self.assertEqual(self.judge(walk=('now', [], [12, 13, 14]), fight=('now', [], [12, 13, 14]), deleted=('now', [12, 13, 14], [])),
                         (f'12-14, {self.IDLE}', None))

    def test_moved(self):
        self.assertEqual([lines.moved(line, [(4, 0, 5, 2), (13, 2, 15, 1)]) for line in (4, 5, 12, 13, 14, 15)], [4, 7, 14, None, None, 16])

    def test_places_of_a_diff(self):
        diff = ('diff --git a/Server/A.cpp b/Server/A.cpp\n--- a/Server/A.cpp\n+++ b/Server/A.cpp\n@@ -3,0 +4,2 @@ void f()\n++++ i;\n+j;\n@@ -9 +11 @@\n-a\n+b\n'
                'diff --git a/Server/B.cpp b/Server/B.cpp\n--- a/Server/B.cpp\n+++ /dev/null\n@@ -1,2 +0,0 @@\n-a\n-b\n')
        with mock.patch.object(lines, 'git', return_value=diff), mock.patch.object(lines, 'own_storage', return_value={}):
            self.assertEqual(lines.changed_places('a', 'b'), {self.PATH: [(3, 0, 4, 2), (9, 1, 11, 1)]})


class FolderTest(unittest.TestCase):
    """Build/TestRunner의 파일을 모두 임시 폴더로 옮겨 놓고 본다."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory(prefix='test-runner-')
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        for module in (run, serve, catalog):
            for name, value in list(vars(module).items()):
                if isinstance(value, Path) and value.is_relative_to(choose.HERE):
                    self.replace(module, name, self.folder / value.relative_to(choose.HERE))

    def replace(self, module, name, value):
        change = mock.patch.object(module, name, value)
        change.start()
        self.addCleanup(change.stop)


class BuildTest(FolderTest):
    def test_one_configuration_is_built_in_one_group(self):
        """묶음끼리는 동시에 빌드한다. 구성이 같은 빌드가 두 묶음에 있으면 같은 라이브러리를 동시에 쓰다 실패한다."""
        self.replace(build, 'HERE', self.folder)
        needs = {need for command in COMMANDS.values() for need in command.needs}
        for configuration in ('Debug', 'Release'):
            groups = []
            with mock.patch.object(build, 'run_all', groups.append):
                build.build(needs, configuration)
            owners = Counter(option for group in groups for option in {part for command in group for part in command if 'Configuration=' in part})
            self.assertEqual(owners, {'-p:Configuration=Debug': 1, '-p:Configuration=Release': 1})


class JudgeTest(FolderTest):
    def judge(self, name, ending, is_done=True):
        """실행한 함수를 기록하는 도구의 자리에 작은 프로그램을 넣어, 장면이 여러 가지로 끝나게 한다."""
        program = ('import sys, time; from pathlib import Path; report = Path(sys.argv[1]); report.write_text("<results/>"); '
                   f'{is_done} and (report.parent / "work" / report.stem / "passed").write_text("[]"); {ending}')
        entry = {'name': name, 'test': name, 'failure': None}
        run.run_test(entry, 'Debug', [sys.executable, '-c', program])
        return entry

    def judge_command(self, *command, limit_seconds=60):
        entry = {'name': f"command#{len(list(run.LAST.glob('*.log')))}", 'test': 'command', 'failure': None}
        with mock.patch.object(run, 'COMMANDS', {'command': Command('a.py', command, (), limit_seconds=limit_seconds)}):
            run.run_test(entry, 'Debug', None)
        return entry['status'], entry['failure']

    def test_only_a_normal_end_passes(self):
        self.assertEqual(self.judge('good', '')['status'], 'passed')
        self.assertEqual(self.judge('unfinished', '', is_done=False)['status'], 'failed')
        crashed = self.judge('crashed', 'sys.exit(3)')
        self.assertEqual(crashed['status'], 'failed')
        self.assertIn('3', crashed['failure'])

    def test_hanging_after_the_last_check_fails(self):
        self.replace(run, 'SCENE_LIMIT_SECONDS', 1)
        hanging = self.judge('hanging', 'time.sleep(60)')
        self.assertEqual(hanging['status'], 'failed')
        self.assertIn('TimeoutError', hanging['failure'])


    def test_command_is_judged_by_its_exit_code(self):
        self.assertEqual(self.judge_command(sys.executable, '-c', ''), ('passed', None))
        self.assertEqual(self.judge_command(sys.executable, '-c', 'print("FAIL line 3: x == 1"); print("bye"); exit(1)'), ('failed', 'FAIL line 3: x == 1'))
        self.assertEqual(self.judge_command(sys.executable, '-c', 'print("bye"); exit(7)'), ('failed', '종료 코드 7: bye'))
        self.assertEqual(self.judge_command(sys.executable, '-c', 'print("OK (skipped=2)")')[0], 'failed')
        self.assertIn('no-such-program', self.judge_command('no-such-program')[1])
        self.assertIn('TimeoutError', self.judge_command(*SLEEP, limit_seconds=1)[1])


class QueueTest(unittest.TestCase):
    def test_tests_of_one_lane_wait_without_holding_others_back(self):
        """명령 둘(a, a)은 겹치지 않고, 언리얼은 정한 수까지만, 장면은 제한 없이 함께 돈다."""
        commands = {'a': Command('a.py', ('a',), ())} | {f'ue.{number}': Command('u.py', ('u',), (), lane='unreal') for number in range(5)}
        entries = [{'test': name} for name in ('a', 'a', *(f'ue.{number}' for number in range(5)), 'walk', 'walk', 'walk')]
        running, most, lock, ended = run.Counter(), run.Counter(), threading.Lock(), []

        def work(entry):
            lane = entry['test'].split('.')[0]
            with lock:
                running[lane] += 1
                most[lane] = max(most[lane], running[lane])
            time.sleep(0.05)
            with lock:
                running[lane] -= 1
                ended.append(entry['test'])
            return None, []
        with mock.patch.object(run, 'COMMANDS', commands), mock.patch.object(run, 'LANES', {'unreal': 2}), mock.patch.object(run, 'run_test', work):
            queue = run.Queue(entries)
            with ThreadPoolExecutor(len(entries)) as pool:
                list(pool.map(lambda _: queue.run_next(), entries))
        self.assertEqual(sorted(ended), sorted(entry['test'] for entry in entries))
        self.assertEqual(most, {'a': 1, 'ue': 2, 'walk': 3})


class WatchTest(FolderTest):
    """화면은 탭마다 1초에 한 번씩 상태를 묻는다. 묻는 것끼리도, 묻는 것과 실행도 서로 방해하지 않아야 한다."""

    def test_looking_is_not_taken_for_running(self):
        self.assertFalse(serve.is_running())
        with run.only_one_run():
            self.assertTrue(serve.is_running())
        with ThreadPoolExecutor(8) as pool:
            self.assertEqual(set(pool.map(lambda _: serve.is_running(), range(1000))), {False})
            looks = [pool.submit(serve.is_running) for _ in range(1000)]
            while not all(look.done() for look in looks):
                with run.only_one_run():
                    pass

    def test_state_can_be_read_while_it_is_replaced(self):
        state = {'phase': 'run'}
        choose.write_json(run.STATE, state)
        with ThreadPoolExecutor(1) as pool:
            writing = pool.submit(lambda: [choose.write_json(run.STATE, state) for _ in range(200)])
            while not writing.done():
                self.assertEqual(choose.read_json(run.STATE), state)


class StopTest(FolderTest):
    def test_program_with_the_number_of_an_old_run_is_left_alone(self):
        other = subprocess.Popen(SLEEP)
        self.addCleanup(other.wait)
        self.addCleanup(other.kill)
        run.STATE.write_text(f'{{"runId": "old", "phase": "done", "pid": {other.pid}, "tests": []}}', encoding='utf-8')
        self.replace(serve, 'STOP_LIMIT_SECONDS', 0.1)
        # 새 실행이 잠금만 잡고 아직 자기 상태를 쓰지 않은 때다.
        with run.only_one_run():
            serve.stop('old')
        time.sleep(0.5)
        self.assertIsNone(other.poll())

    def test_request_for_an_old_run_does_not_stop_the_new_one(self):
        """화면에 보이던 실행이 끝나고 명령으로 다른 실행이 시작된 뒤에 중단을 누른 경우다."""
        run.STATE.write_text('{"runId": "new", "tests": []}', encoding='utf-8')
        self.replace(serve, 'STOP_LIMIT_SECONDS', 0.1)
        with run.only_one_run():
            serve.stop('old')
            self.assertFalse(run.STOP.exists())
            serve.stop('new')
            self.assertEqual(run.STOP.read_text(), 'new')

    def test_run_ends_itself_and_what_it_started(self):
        program = ('import subprocess, sys, time; from pathlib import Path; sys.path.insert(0, sys.argv[1]); import run; '
                   f'run.STOP = Path(sys.argv[2]); run.state["runId"] = "mine"; print(subprocess.Popen({SLEEP!r}).pid, flush=True); run.end_on_request()')
        running = subprocess.Popen([sys.executable, '-B', '-c', program, str(Path(__file__).parent), str(run.STOP)],
                                   stdout=subprocess.PIPE, text=True)
        self.addCleanup(running.stdout.close)
        child = running.stdout.readline().strip()
        # 확인한 바로 뒤에 실행이 바뀌면, 앞의 실행에 보낸 요청이 여기에 남는다.
        run.STOP.write_text('old')
        time.sleep(0.5)
        self.assertIsNone(running.poll())
        run.STOP.write_text('mine')
        running.wait(10)
        listed = subprocess.run(['tasklist', '/FI', f'PID eq {child}', '/NH'], capture_output=True, text=True, errors='replace').stdout
        self.assertNotIn(child, listed)


class ReportTest(unittest.TestCase):
    def report(self, **changes):
        state = {'mode': 'changed', 'configuration': 'Debug', 'tests': [], 'total': 155, 'later': [], 'excluded': [], 'untested': [], 'unreached': {}, 'unmeasured': {}}
        with mock.patch.object(run, 'state', {**state, **changes}), contextlib.redirect_stdout(io.StringIO()) as output:
            run.report(0)
        return output.getvalue()

    def test_nothing_to_run_now_is_not_nothing_affected(self):
        self.assertIn('영향을 주는 변경이 없다', self.report())
        affected = self.report(later=['ue.click_movement'])
        self.assertNotIn('영향을 주는 변경이 없다', affected)
        self.assertIn('ue.click_movement', affected)


class CatalogTest(FolderTest):
    def test_change_from_an_outdated_page_is_refused(self):
        self.replace(catalog, 'CATALOG', self.folder / 'tests.json')
        tests = [{'id': 'walk', 'name': '걷기', 'folder': None}]
        catalog.save_catalog([], tests)
        opened = catalog.version_of_catalog()
        folder = {'id': 'f1', 'name': '새 폴더', 'parentId': None}
        saved = catalog.change_catalog({'version': opened, 'folders': [folder], 'tests': tests})
        self.assertIsNone(catalog.change_catalog({'version': opened, 'folders': [], 'tests': [{**tests[0], 'name': '달리기'}]}))
        self.assertEqual(choose.read_json(catalog.CATALOG), {'folders': [folder], 'tests': tests})
        saved = catalog.change_catalog({'version': saved, 'folders': [], 'tests': [{**tests[0], 'isExcluded': True}]})
        self.assertEqual(catalog.excluded_tests(), {'walk'})
        self.assertIsNotNone(catalog.change_catalog({'version': saved, 'folders': [], 'tests': [{**tests[0], 'isExcluded': False}]}))
        self.assertEqual(choose.read_json(catalog.CATALOG), {'folders': [], 'tests': tests})


class RequestTest(FolderTest):
    def setUp(self):
        super().setUp()
        self.server = serve.Server(('127.0.0.1', 0), serve.Handler)
        self.addCleanup(self.server.server_close)

    def send(self, method, path, body=b''):
        connection = HTTPConnection('127.0.0.1', self.server.server_port, timeout=10)
        self.addCleanup(connection.close)
        connection.request(method, path, body, {'X-TestManager': '1'})
        return connection.getresponse()

    def start_server(self):
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.shutdown)

    def test_many_tabs_can_ask_at_once(self):
        """받기를 기다리는 연결이 넘치면 거절되어, 화면에는 도구가 꺼진 것으로 보인다. 아직 하나도 받지 않은 때를 본다."""
        for _ in range(50):
            self.addCleanup(socket.create_connection(self.server.server_address, timeout=5).close)

    def test_connection_is_used_again(self):
        """요청마다 새로 연결하면 Docker를 지나는 연결이 가끔 10초씩 멈춰, 화면에는 도구가 꺼진 것으로 보인다."""
        self.start_server()
        connection = HTTPConnection('127.0.0.1', self.server.server_port, timeout=10)
        self.addCleanup(connection.close)
        # 머리글이 없어 거절된다. 그 본문이 연결에 남으면 다음 요청이 깨진다.
        connection.request('POST', '/tests', b'{}')
        refused = connection.getresponse()
        refused.read()
        used = connection.sock
        self.assertIsNotNone(used)
        connection.request('GET', '/state')
        self.assertEqual((refused.status, connection.getresponse().status), (403, 200))
        self.assertIs(connection.sock, used)

    def test_only_test_names_reach_the_command(self):
        """화면이 보낸 이름은 run.py의 인자가 된다. 옵션이나 경로가 섞이면 거절한다."""
        self.start_server()
        with mock.patch.object(serve, 'start', return_value=True) as start:
            def run_named(names, version=catalog.version_of_catalog()):
                return self.send('POST', '/run?mode=named', json.dumps({'version': version, 'names': names}).encode()).status
            for names in ([], ['--release'], ['skill.area', '-h'], ['../a'], ['a b']):
                self.assertEqual(run_named(names), 400, names)
            self.assertEqual(self.send('POST', '/run?mode=format').status, 404)
            # 화면이 목록을 읽은 뒤에 다른 탭에서 시험을 뺐을 수 있다.
            self.assertEqual(run_named(['skill'], version='전의 버전'), 412)
            start.assert_not_called()
            self.assertEqual(run_named(['skill', 'ue.map_move']), 200)
            start.assert_called_once_with('named', ['skill', 'ue.map_move'])


if __name__ == '__main__':
    unittest.main()
