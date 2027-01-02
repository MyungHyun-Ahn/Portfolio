"""고친 서버와 더미의 C++ 가운데 어떤 장면도 지나가지 않은 줄을 찾는다. 마지막 커밋 뒤에 고친 줄을 모두 본다.

장면을 돌릴 때마다 지나간 줄과 지나가지 않은 줄을 남긴다. 그 뒤에 파일을 고치면 남긴 줄 번호를 지금 번호로 옮긴다.
고친 줄의 기록은 버린다. 그 줄을 실행하는 장면은 어차피 다시 돌아 새로 남긴다.

어떤 장면도 실행하지 않는 함수는 고쳐도 돌 장면이 없어 기록이 새로 생기지 않는다. 그래서 어느 줄에 코드가 있는지는 빌드한 것에서 읽는다.
"""
import bisect
from collections import defaultdict
import re

from choose import ROOT, git, own_storage, read_json, scenes_that_ran
from inputs import CODE, classify


def changed_places(before, after):
    """두 시점 사이에 고친 C++의 자리. 파일 → [(전의 첫 줄, 줄 수, 지금의 첫 줄, 줄 수)]"""
    found, path, is_header = defaultdict(list), None, False
    for line in git('diff', '-U0', '--no-renames', '--relative', before, after, '--', *CODE, **own_storage()).split('\n'):
        if line.startswith('diff --git '):
            is_header = True
        elif is_header and line.startswith('+++ '):
            path = line[6:].rstrip('\t')           # 경로 앞에 b/가 붙는다. 지운 파일은 /dev/null이라 아래에서 걸러진다.
        elif place := re.match(r'@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@', line):
            is_header = False
            if classify(path) == 'code':
                found[path].append(tuple(int(number or 1) for number in place.groups()))
    return dict(found)


def moved(line, places):
    """전의 줄 번호를 지금 번호로 바꾼다. 그 줄을 고쳤거나 지웠으면 None이다."""
    shift = 0
    for before, removed, _, added in places:
        # 넣기만 한 자리는 before 줄의 바로 뒤다.
        first = before if removed else before + 1
        if line < first:
            break
        if line < first + removed:
            return None
        shift += added - removed
    return line + shift


def as_text(lines):
    """[3, 4, 5, 9] → '3-5, 9'"""
    groups = []
    for line in lines:
        if groups and groups[-1][1] == line - 1:
            groups[-1][1] = line
        else:
            groups.append([line, line])
    return ', '.join(f'{first}-{last}' if last > first else str(first) for first, last in groups)


class Lines:
    """장면 → {'tree': 마지막으로 잰 때의 파일, 'reached': 파일 → 지나간 줄, 'missed': 파일 → 지나가지 않은 줄}. 줄은 마지막 커밋과 다른 파일의 것만 남긴다."""

    def __init__(self, path, tree, scenes):
        self.tree, self.changed = tree, changed_places('HEAD^{tree}', tree)
        # 고친 파일을 빌드와 기록에서 쓰는 이름 → 우리 경로
        self.files = {str(ROOT / path).lower(): path for path in self.changed}
        self.data = {scene: {'tree': record['tree'], **{kind: {path: lines for path, lines in record[kind].items() if path in self.changed}
                                                       for kind in ('reached', 'missed')}}
                     for scene, record in read_json(path).items() if scene in scenes}

    def add(self, scene, functions):
        found = {'reached': defaultdict(set), 'missed': defaultdict(set)}
        for function in functions:
            for file, first, last, is_reached in function:
                if file in self.files:
                    found['reached' if is_reached else 'missed'][self.files[file]].update(range(first, last + 1))
        self.data[scene] = {'tree': self.tree, **{kind: {path: sorted(lines) for path, lines in paths.items()} for kind, paths in found.items()}}

    def recorded(self):
        """파일 → 장면 → (지나간 줄, 지나가지 않은 줄, 잰 뒤에 고친 줄). 모두 지금 번호다."""
        found, places = defaultdict(dict), {self.tree: {}}
        for scene, record in self.data.items():
            tree = record['tree']
            if tree not in places:
                places[tree] = changed_places(tree, self.tree)
            for path in self.changed:
                since = places[tree].get(path, ())
                reached, missed = ({moved(line, since) for line in record[kind].get(path, ())} for kind in ('reached', 'missed'))
                found[path][scene] = reached, missed, {line for _, _, first, count in since for line in range(first, first + count)}
        return found

    def functions(self, build, record, has_passed):
        """고친 파일의 함수. 파일 → [(코드가 있는 줄들, 실행하는 장면들, 그 장면들이 모두 지금 코드로 통과했는지)]"""
        found = defaultdict(list)
        for program, parts in build.items():
            kept = record.scenes_of(program)
            for (source, first), lines in parts['lines'].items():
                if source in self.files:
                    scenes, is_checked = set(), True
                    for name in parts['places'][source, first]:
                        running = scenes_that_ran(name, kept, parts['callers'])
                        scenes |= running
                        is_checked &= all(has_passed(scene, program, name) for scene in running)
                    found[self.files[source]].append((sorted(lines), scenes, is_checked))
        return found

    def judge(self, build, record, has_passed):
        """고친 줄 가운데 어떤 장면도 지나가지 않은 것과, 지나갔는지 재지 못한 것. 각각 파일 → 줄

        has_passed(장면, 프로그램, 함수)는 그 장면이 그 함수의 지금 코드로 통과했는지다. 통과했으면 그때 지나간 줄도 남겼다.
        """
        unreached, unmeasured, recorded = defaultdict(list), defaultdict(list), self.recorded()
        for path, functions in self.functions(build, record, has_passed).items():
            texts, records = git('show', f'{self.tree}:./{path}', **own_storage()).split('\n'), recorded[path]
            for line in (line for _, _, first, count in self.changed[path] for line in range(first, first + count)):
                # 컴파일러는 문장의 첫 줄만 남긴다. 여러 줄에 걸친 문장의 뒷줄은 그 첫 줄로 판단한다. 겹치면 안쪽의 람다가 더 가깝다.
                around = [(lines[bisect.bisect_right(lines, line) - 1], scenes, is_checked)
                          for lines, scenes, is_checked in functions if lines[0] <= line <= lines[-1]]
                start = max((start for start, _, _ in around), default=None)
                if start is None or start != line and not re.search(r'\w', texts[line - 1].partition('//')[0]):
                    continue        # 함수 밖이거나 주석이나 괄호뿐이다.
                if any(start in reached for reached, _, _ in records.values()):
                    continue
                running = set().union(*(scenes for first, scenes, _ in around if first == start))
                if not running:
                    unreached[path].append(line)
                elif not all(is_checked for first, _, is_checked in around if first == start) or not running <= records.keys():
                    unmeasured[path].append(line)
                elif not any(records[scene][2] & {start, line} for scene in running):
                    # 모두 이 줄을 고친 뒤에 쟀다. 그런데 기록이 없으면 재는 도구가 다루지 못하는 함수이거나 서버와 더미에 들어가지 않는 코드다.
                    (unreached if any(start in records[scene][1] for scene in running) else unmeasured)[path].append(line)
                # 나머지는 글만 고쳐 코드가 그대로라서 장면을 다시 돌리지 않은 줄이다.
        return tuple({path: as_text(lines) for path, lines in sorted(found.items())} for found in (unreached, unmeasured))
