"""Debug 빌드의 .obj에서 함수마다 지문을 뽑는다. 두 빌드의 지문을 비교하면 코드가 달라진 함수를 알 수 있다.

exe가 아니라 .obj를 읽는 까닭: exe는 함수 하나가 길어지면 뒤에 있는 함수의 주소가 모두 밀려 비교할 수 없다.
.obj에는 다른 함수나 자료를 가리키는 자리(relocation)에 주소 대신 이름이 남아 있다.

지문 = 함수의 기계어 + 가리키는 것. 함수는 이름으로, 상수 같은 자료는 내용으로 넣는다.
그래서 주석이나 줄 위치만 바뀌면 지문이 같고, 헤더의 상수나 멤버가 바뀌면 그것을 쓰는 함수의 지문이 모두 달라진다.

같은 소스가 언제나 같은 기계어가 되려면 코드 생성 스레드가 1개여야 한다. 그래서 프로젝트의 Debug 설정에 /cgthreads1이 있다.
"""
import bisect
from collections import defaultdict
import hashlib
from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parents[2]
# 실행 파일 → 그 안에 들어가는 .obj가 있는 폴더
OBJECTS = {
    'gameserver.exe': ('Server/Debug/GameServer', 'Server/Debug/ContentsRuntimeLib', 'Server/Debug/MetricsLib',
                       'Server/Debug/ServerNetworkLib', 'Common/Debug/*'),
    'dummyclient.exe': ('Client/Debug/DummyClient', 'Client/Debug/GameClientLib', 'Client/Debug/ClientNetworkLib', 'Common/Debug/*'),
}
# 구역(section)의 성질과 심볼의 종류. PE/COFF 형식의 값이다.
IS_CODE, IS_ZERO_FILLED, FUNCTION = 0x20, 0x80, 0x20


def owner_of(name):
    """따로 잘려 나온 조각이면 원래 함수의 이름을 돌려준다."""
    # 가상 함수 표는 delete에 쓰는 소멸자를 ??_E로 가리키지만, 실제로 만들어지는 함수의 이름은 ??_G다.
    if name.startswith('??_E'):
        return '??_G' + name[4:]
    # 예외 처리 조각은 세 가지 모양이다. ?dtor$0@?0??Start@...@4HA, __catch$?Start@...$0, main$dtor$0
    match = re.match(r'^\?(?:dtor|catch|filt|fin)\$\d+@\?0\?(.+)@4HA$|^__catch\$(.+)\$\d+$|^(\w+)\$(?:dtor|catch|filt|fin)\$\d+$', name)
    return next(filter(None, match.groups())) if match else name


def drop_line_numbers(code, first, last):
    """std::source_location은 줄 번호와 칸 번호를 코드에 박는다. 위에 한 줄만 넣어도 달라지므로 함수 첫 줄부터의 거리로 바꾼다.

    줄과 칸을 나란한 두 자리에 쓰는 명령 두 개만 바꾼다. 우연히 줄 번호와 같은 상수는 그대로 둔다.
    """
    def store(at):
        """mov dword ptr [레지스터 + 거리], 상수 → (끝, 레지스터, 거리, 상수가 있는 자리)"""
        if at + 2 > len(code) or code[at] != 0xC7 or code[at + 1] >> 6 not in (1, 2):
            return None
        head = at + (3 if code[at + 1] & 7 == 4 else 2)
        value = head + (1 if code[at + 1] >> 6 == 1 else 4)
        if value + 4 > len(code):
            return None
        return value + 4, (code[at + 1] & 7, bytes(code[at + 2:head])), int.from_bytes(code[head:value], 'little', signed=True), value

    at = code.find(0xC7)
    while at >= 0:
        line = store(at)
        column = line and store(line[0])
        if column and column[1] == line[1] and column[2] == line[2] + 4:
            value, = struct.unpack_from('<I', code, line[3])
            if first <= value <= last:
                struct.pack_into('<I', code, line[3], value - first)
        at = code.find(0xC7, at + 1)


class ObjectFile:
    """.obj 하나. 구역, 심볼, relocation과 디버그 정보의 줄 번호를 읽는다."""

    def __init__(self, path):
        data = self.data = path.read_bytes()
        # 구역이 많은 파일(/bigobj)은 머리와 심볼의 크기가 다르다.
        is_big = data[:4] == b'\0\0\xff\xff'
        if is_big:
            section_count, table, symbol_count = struct.unpack_from('<III', data, 44)
            start, width = 56, 20
        else:
            _, section_count, _, table, symbol_count, optional, _ = struct.unpack_from('<HHIIIHH', data, 0)
            start, width = 20 + optional, 18
        self.sections = [None] + [struct.unpack_from('<8sIIIIIIHHI', data, start + 40 * i) for i in range(section_count)]
        self.symbols, self.pieces, self.sorted_links = {}, {}, {}
        starts = defaultdict(set)
        strings, index = table + symbol_count * width, 0
        while index < symbol_count:
            at = table + index * width
            if data[at:at + 4] == b'\0\0\0\0':
                begin = strings + struct.unpack_from('<I', data, at + 4)[0]
                name = data[begin:data.index(b'\0', begin)]
            else:
                name = data[at:at + 8].rstrip(b'\0')
            value, = struct.unpack_from('<I', data, at + 8)
            section, kind, _, extra = struct.unpack_from('<iHBB' if is_big else '<hHBB', data, at + 12)
            # 람다와 이름 없는 namespace의 이름에는 파일 경로나 위치에서 나온 값이, PROFILE_SCOPE가 만드는 변수의 이름에는 줄 번호가 들어 있어 뺀다.
            name = re.sub(r'\?A0x[0-9a-f]+', '?A0x', re.sub(r'<lambda_[0-9a-f]+>', '<lambda>', re.sub(r'(?<=s_profilePoint)\d+', '', name.decode('latin1'))))
            self.symbols[index] = (name, value, section, kind)
            if section > 0 and (kind == FUNCTION or not self.sections[section][9] & IS_CODE):
                starts[section].add(value)
            index += 1 + extra
        self.starts = {section: sorted(values) for section, values in starts.items()}
        self.functions = [symbol for symbol in self.symbols.values() if symbol[3] == FUNCTION and symbol[2] > 0]
        self.lines = self.read_lines()

    def read_lines(self):
        """(구역, 자리) → (소스 파일, 코드가 있는 줄들). 디버그 정보(.debug$S)의 줄 표에서 읽는다. 여러 줄에 걸친 문장은 첫 줄만 들어 있다."""
        found, names, files = {}, b'', b''
        for number, section in enumerate(self.sections):
            if not section or section[0] != b'.debug$S':
                continue
            targets, at, end = None, section[4] + 4, section[4] + section[3]
            while at + 8 <= end:
                kind, size = struct.unpack_from('<II', self.data, at)
                at += 8
                if kind == 0xF3:
                    names = self.data[at:at + size]
                elif kind == 0xF4:
                    files = self.data[at:at + size]
                elif kind == 0xF2:
                    if targets is None:
                        targets = {offset: symbol for offset, symbol, _ in self.relocations(number)}
                    _, value, where, _ = self.symbols[targets[at - section[4]]]
                    value += struct.unpack_from('<I', self.data, at)[0]
                    cursor = at + 12
                    while cursor + 12 <= at + size:
                        file, count, block = struct.unpack_from('<III', self.data, cursor)
                        lines = [struct.unpack_from('<I', self.data, cursor + 16 + 8 * i)[0] & 0xffffff for i in range(count)]
                        lines = [line for line in lines if line < 0xf00000]
                        if lines:
                            known = found.setdefault((where, value), (file, set()))
                            if known[0] == file:
                                known[1].update(lines)
                        cursor += max(block, 12)
                at += (size + 3) & ~3
        result = {}
        for key, (file, lines) in found.items():
            offset, = struct.unpack_from('<I', files, file)
            result[key] = (names[offset:names.index(b'\0', offset)].decode('utf-8', 'replace').lower(), sorted(lines))
        return result

    def relocations(self, number):
        section = self.sections[number]
        at, count, skip = section[5], section[7], 0
        if section[9] & 0x01000000 and count == 0xffff:
            count, skip = struct.unpack_from('<I', self.data, at)[0], 1
        return [struct.unpack_from('<IIH', self.data, at + 10 * i) for i in range(skip, count)]

    def span(self, number, begin):
        """begin에서 시작하는 함수나 자료의 끝과, 그 안의 relocation."""
        starts = self.starts.get(number, [0])
        after = bisect.bisect_right(starts, begin)
        end = starts[after] if after < len(starts) else self.sections[number][3]
        if number not in self.sorted_links:
            self.sorted_links[number] = sorted(self.relocations(number))
        links = self.sorted_links[number]
        return end, links[bisect.bisect_left(links, (begin,)):bisect.bisect_left(links, (end,))]

    def is_data(self, where, name):
        """내용을 들여다볼 자료인지. RTTI(??_R)는 형식 이름뿐이라 이름으로 충분하다."""
        return where > 0 and not self.sections[where][9] & IS_CODE and not name.startswith('??_R')

    def piece(self, number, begin, lines=None, above=()):
        """함수나 자료 하나의 지문. 가리키는 자료는 내용까지 따라가고, 자기를 다시 가리키면(above) 이름만 쓴다."""
        key = (number, begin)
        if lines is None and key in self.pieces:
            return self.pieces[key]
        section = self.sections[number]
        end, links = self.span(number, begin)
        content = bytearray() if section[9] & IS_ZERO_FILLED else bytearray(self.data[section[4] + begin:section[4] + end])
        if lines:
            drop_line_numbers(content, *lines)
        digest = hashlib.sha1(bytes(content) or str(end - begin).encode())
        for offset, symbol, kind in links:
            name, value, where, symbol_kind = self.symbols[symbol]
            if '__LINE__Var' in name:
                target = 'line'
            elif symbol_kind == FUNCTION:
                target = name
            elif where == number:
                target = f'here{value - begin}'
            elif self.is_data(where, name) and (where, value) not in above:
                target = self.piece(where, value, above=(*above, (where, value)))
            else:
                target = name
            digest.update(f'{offset - begin}:{kind}:{target};'.encode())
        result = digest.hexdigest()
        if lines is None:
            self.pieces[key] = result
        return result

    def called_by(self, number, begin, seen):
        """함수 하나가 부르거나, 가상 함수 표 같은 자료를 거쳐 닿는 함수의 이름."""
        for _, symbol, _ in self.span(number, begin)[1]:
            name, value, where, kind = self.symbols[symbol]
            if kind == FUNCTION:
                yield owner_of(name)
            elif where != number and self.is_data(where, name) and (where, value) not in seen:
                seen.add((where, value))
                yield from self.called_by(where, value, seen)


def linked_objects(folder):
    """마지막 링크에 들어간 .obj. 프로젝트에서 뺀 소스의 .obj도 폴더에 남으므로, 링커가 읽은 파일을 적은 기록(tlog)에서 찾는다."""
    for log in (ROOT / 'Build').glob(f'{folder}/obj/*.tlog/li*.read.1.tlog'):
        yield from (Path(line) for line in log.read_text(encoding='utf-16').splitlines() if line.endswith('.OBJ') and line[0] != '^')


def read_build():
    """실행 파일 → 그 안의 함수

    - marks: 함수 이름 → 지문
    - callers: 함수 이름 → 그것을 부르는 함수
    - places: (소스 파일, 첫 줄) → 거기서 시작하는 함수의 이름. 템플릿은 여럿이다.
    - lines: (소스 파일, 첫 줄) → 그 함수에서 코드가 있는 줄
    """
    objects, build = {}, {}
    for executable, folders in OBJECTS.items():
        parts, callers, places, lines = defaultdict(set), defaultdict(set), defaultdict(set), defaultdict(set)
        for path in sorted({path for folder in folders for path in linked_objects(folder)}):
            if path not in objects:
                objects[path] = read_object(path)
            for name, marks, called, bodies in objects[path]:
                parts[name] |= marks
                for other in called:
                    callers[other].add(name)
                for source, body in bodies:
                    places[source, body[0]].add(name)
                    lines[source, body[0]].update(body)
        build[executable] = {'marks': {name: hashlib.sha1(''.join(sorted(marks)).encode()).hexdigest()[:16] for name, marks in parts.items()},
                             'callers': {name: sorted(found) for name, found in callers.items()},
                             'places': places, 'lines': lines}
    return build


def read_object(path):
    """.obj 하나의 함수마다 (이름, 지문들, 부르는 함수들, [(소스 파일, 코드가 있는 줄들)]). 한 함수 안의 람다는 이름이 같아져 자리가 여럿이다."""
    file, result = ObjectFile(path), {}
    bodies = {name: file.lines[section, value] for name, value, section, _ in file.functions if (section, value) in file.lines}
    for name, value, section, _ in file.functions:
        owner = owner_of(name)
        _, marks, called, places = result.setdefault(owner, (owner, set(), set(), []))
        body = file.lines.get((section, value)) if name == owner else bodies.get(owner)
        if body and name == owner:
            places.append(body)
        marks.add(file.piece(section, value, body and (body[1][0], body[1][-1])))
        called.update(file.called_by(section, value, set()))
    return list(result.values())
