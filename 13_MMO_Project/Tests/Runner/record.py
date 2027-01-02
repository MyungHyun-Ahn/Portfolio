"""장면마다 실행한 함수를 남긴다. 재는 도구는 Visual Studio에 들어 있는 Microsoft.CodeCoverage.Console이다."""
from collections import defaultdict
import json
import xml.etree.ElementTree as ElementTree

# 스레드가 겹치는 때에만 실행되는 함수가 있어(장면마다 약 0.2 %) 최근 세 번을 합쳐 본다.
KEPT_RUNS = 3

# exe를 고치지 않고 실행 중에 잰다. 장면이 띄운 서버와 더미만 본다. Functions가 없으면 기본값이 람다를 빼고 잰다.
SETTINGS = r"""<?xml version="1.0" encoding="utf-8"?>
<Configuration>
  <CodeCoverage>
    <ModulePaths><Include><ModulePath>.*\\GameServer\.exe$</ModulePath><ModulePath>.*\\DummyClient\.exe$</ModulePath></Include></ModulePaths>
    <Functions mergeDefaults="False"><Exclude><Function>^std::.*</Function></Exclude></Functions>
    <EnableStaticManagedInstrumentation>False</EnableStaticManagedInstrumentation>
    <EnableDynamicManagedInstrumentation>False</EnableDynamicManagedInstrumentation>
    <EnableStaticNativeInstrumentation>False</EnableStaticNativeInstrumentation>
    <EnableDynamicNativeInstrumentation>True</EnableDynamicNativeInstrumentation>
    <CollectFromChildProcesses>True</CollectFromChildProcesses>
  </CodeCoverage>
</Configuration>
"""


def read_coverage(path):
    """재는 도구가 낸 파일을 읽는다. 프로그램 → 함수마다 [(소스 파일, 첫 줄, 마지막 줄, 실행했는지)]"""
    programs = {}
    for module in ElementTree.parse(path).getroot().iter('module'):
        files = {source.get('id'): source.get('path').lower() for source in module.iter('source_file')}
        programs[module.get('name')] = [
            [(files[line.get('source_id')], int(line.get('start_line')), int(line.get('end_line')), line.get('covered') != 'no') for line in lines]
            for function in module.iter('function') if (lines := list(function.iter('range')))]
    return programs


class Record:
    """실행 파일 → {'names': 함수 이름들, 'scenes': 장면 → {'ran': 최근 실행마다 실행한 함수들, 'unmeasured': 마지막 실행에서 재지 못한 함수들}}

    함수는 names의 번호로 적는다. 모든 장면이 같은 번호를 쓰므로 이름은 지우거나 옮기지 않는다.
    """

    def __init__(self, path):
        stored = json.loads(path.read_text(encoding='utf-8')) if path.is_file() else {}
        # 재는 방법이 바뀌었으면 전의 기록은 쓰지 않는다. 그때 재지 않던 함수가 실행되지 않은 것으로 보인다.
        self.data = stored['programs'] if stored.get('settings') == SETTINGS else {}

    def to_store(self):
        return {'settings': SETTINGS, 'programs': self.data}

    def keep(self, scenes):
        """코드에서 지운 장면의 기록을 버린다. 남겨 두면 그 장면만 실행하던 함수가 아직 시험되는 것으로 보인다."""
        for entry in self.data.values():
            entry['scenes'] = {scene: kept for scene, kept in entry['scenes'].items() if scene in scenes}

    def has(self, scene, programs):
        """장면이 띄운 프로그램마다 기록이 남아 있는지. 무엇을 띄웠는지 모르면(None) 기록이 없는 것으로 본다."""
        return programs is not None and all(scene in self.data.get(program, {'scenes': {}})['scenes'] for program in programs)

    def scenes_of(self, executable):
        """(기록이 있는 장면들, 함수 → (실행한 장면들, 재지 못한 장면들)). 어느 쪽에도 없는 장면은 그 함수를 실행하지 않았다."""
        entry = self.data.get(executable, {'names': [], 'scenes': {}})
        functions = {name: (set(), set()) for name in entry['names']}
        for scene, kept in entry['scenes'].items():
            for place, numbers in enumerate((set().union(*kept['ran']), kept['unmeasured'])):
                for number in numbers:
                    functions[entry['names'][number]][place].add(scene)
        return set(entry['scenes']), functions

    def add(self, scene, functions, build, programs):
        """장면이 실행한 함수를 더한다. 띄운 프로그램 가운데 기록이 없는 것이 있으면 아무것도 더하지 않고 그 이름을 돌려준다.

        빠진 채로 남기면 실행하지 않은 것으로 보여, 다음에 그 프로그램을 고쳐도 이 장면을 고르지 않는다.
        """
        measured, ran = {}, {}
        for program in functions.keys() & build.keys():
            # 소스의 자리 → 실행했는지. 템플릿은 소스 한 곳에서 함수가 여러 개 나온다. 하나라도 실행했으면 모두 실행한 것으로 본다.
            reached = defaultdict(bool)
            for lines in functions[program]:
                reached[lines[0][0], min(first for _, first, _, _ in lines)] |= any(is_reached for *_, is_reached in lines)
            found = {True: set(), False: set(), None: set()}
            for place, names in build[program]['places'].items():
                found[reached.get(place)] |= names
            # 이름 하나가 여러 곳에 있기도 하다(한 함수 안의 람다들). 한 곳이라도 실행했으면 실행한 것이고, 나머지에 재지 못한 곳이 있으면 모르는 것이다.
            ran[program], measured[program] = found[True], found[True] | found[False] - found[None]
        missing = [program for program in programs if not ran.get(program)]
        if missing:
            return missing
        for program, names in measured.items():
            entry = self.data.setdefault(program, {'names': [], 'scenes': {}})
            known = len(entry['names'])
            entry['names'] += sorted(names.difference(entry['names']))
            for other in entry['scenes'].values():
                other['unmeasured'] += range(known, len(entry['names']))        # 여기서 처음 잰 함수를 다른 장면은 잰 적이 없다.
            numbers = {name: number for number, name in enumerate(entry['names'])}
            last = entry['scenes'].get(scene, {'ran': []})['ran'][:KEPT_RUNS - 1]
            entry['scenes'][scene] = {'ran': [sorted(numbers[name] for name in ran[program]), *last],
                                      'unmeasured': [number for name, number in numbers.items() if name not in names]}
        return []
