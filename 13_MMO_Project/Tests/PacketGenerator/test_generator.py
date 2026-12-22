import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
CLI = ROOT / 'Tools/PacketGenerator/GeneratePackets.py'
NOTI = '''packets:
  - name: PulseNoti
    kind: noti
    direction: client_to_server
    id: 7
    fields:
      - {name: account_no, type: int64}
'''
NESTED_LOGIN = '''packets:
  - name: ReqLogin
    kind: req
    id: 1
    fields: [{name: login_id, type: utf16}]
  - name: ResLogin
    kind: res
    id: 2
    fields:
      - {name: result, type: uint8}
      - {name: character_data, type: CharacterData}
      - {name: suffix, type: uint16}
'''
SKILL_HIT = '''struct:
  name: SkillHit
  namespace: Game
  fields:
    - {name: target_id, type: uint64}
    - {name: damage, type: uint32}
    - {name: hp, type: uint32}
'''
CONTAINERS = '''packets:
  - name: NotiContainers
    kind: noti
    direction: server_to_client
    id: 3
    fields:
      - {name: prefix, type: uint8}
      - {name: ids, type: 'vector<uint64>', max: 4}
      - {name: hits, type: 'vector<SkillHit>', max: 3}
      - {name: counts, type: 'umap<uint32, uint64>', max: 3}
      - {name: records, type: 'umap<uint16,SkillHit>', max: 2}
      - {name: suffix, type: uint16}
'''
CONTAINER_REQUEST = '''packets:
  - name: ReqTargets
    kind: req
    id: 4
    fields:
      - {name: skill_id, type: uint32}
      - {name: target_ids, type: 'vector<uint64>', max: 16}
  - name: ResTargets
    kind: res
    id: 5
    fields: [{name: result, type: uint8}]
'''
POINTER_CONTAINER = '''packets:
  - name: NotiObjects
    kind: noti
    direction: server_to_client
    id: 6
    fields:
      - {name: result, type: 'enum:EResultCode', wire: uint8}
      - {name: objects, type: 'vector<ptr:ObjectData>', header: '../../Custom/ObjectData.h', max: 3}
      - {name: suffix, type: uint16}
'''
RESULT_ENUM = '''Type,Name,Value
EResultCode,Success,0
EResultCode,Rejected,1
'''



def unbraced_statements(text):
    """Return the if/for/while/else statements whose body does not start with a brace."""
    found = []
    for match in re.finditer(r'\b(?:if|for|while)\s*\(', text):
        depth, index = 0, match.end() - 1
        while index < len(text):
            depth += {'(': 1, ')': -1}.get(text[index], 0)
            index += 1
            if depth == 0:
                break
        body = text[index:].lstrip()
        if not body.startswith('{'):
            found.append(text[match.start():index])
    for match in re.finditer(r'\belse\b', text):
        body = text[match.end():].lstrip()
        if not (body.startswith('{') or re.match(r'if\b', body)):
            found.append(text[match.start():match.end() + 20])
    return found

class GeneratorTests(unittest.TestCase):
    def setUp(self):
        scratch = os.environ.get('PACKET_GENERATOR_TEST_TEMP')
        directory = tempfile.TemporaryDirectory(prefix='packet generator ', dir=scratch)
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.schema = self.root / 'schema'
        self.source = self.schema / 'System/Pulse.yaml'
        self.source.parent.mkdir(parents=True)
        self.source.write_text(NOTI, encoding='utf-8')
        self.common, self.client, self.server = (self.root / name for name in ('common', 'client', 'server'))

    def generate(self, *, schema=None, client=None, namespace='Chatting', client_class='CChatNetClient', extra=()):
        return subprocess.run([
            sys.executable, str(CLI), '--namespace', namespace, '--client-class', client_class, '--schema-dir', str(schema or self.schema),
            '--common-out', str(self.common), '--client-out', str(client or self.client),
            '--server-out', str(self.server), *extra,
        ], cwd=self.root, capture_output=True, text=True, encoding='utf-8')

    def assert_generated(self, result):
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_standalone_struct_has_no_packet_id_or_side_artifacts(self):
        self.source.write_text('''struct:
  name: CharacterData
  namespace: Game
  fields:
    - {name: character_id, type: uint64}
    - {name: last_logout_map, type: uint32}
''', encoding='utf-8')
        self.assert_generated(self.generate(namespace='Game'))
        dto = (self.common / 'System/Pulse.g.h').read_text(encoding='utf-8')
        self.assertIn('struct SCharacterData final : public MHLib::serialization::ISerializable', dto)
        self.assertIn('std::uint64_t m_characterId{};', dto)
        self.assertIn('std::uint32_t m_lastLogoutMap{};', dto)
        self.assertNotIn('EPacketType', dto)
        self.assertFalse((self.common / 'PacketTypes.g.h').exists())
        self.assertFalse(self.client.exists())
        self.assertFalse(self.server.exists())

    def test_standalone_struct_namespace_must_match_cli(self):
        self.source.write_text('''struct:
  name: CharacterData
  namespace: Game
  fields: [{name: character_id, type: uint64}]
''', encoding='utf-8')
        result = self.generate(namespace='Different')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('struct namespace', result.stderr)
        self.assertFalse(self.common.exists())

    def generate_nested_login(self, *, typed_result=False):
        character = self.schema / 'Player/CharacterData.yaml'
        character.parent.mkdir()
        shutil.copyfile(ROOT / 'Common/Packet/Game/Schema/Player/CharacterData.yaml', character)
        login = self.schema / 'Login/Login.yaml'
        login.parent.mkdir()
        login_schema = NESTED_LOGIN
        if typed_result:
            login_schema = login_schema.replace('result, type: uint8', "result, type: 'enum:EResultCode', wire: uint8")
        login.write_text(login_schema, encoding='utf-8')
        self.assert_generated(self.generate(namespace='Game', client_class='GameClient'))

    def test_packet_nests_registered_value_from_another_group(self):
        self.generate_nested_login()
        header = (self.common / 'Login/Login.g.h').read_text(encoding='utf-8')
        self.assertIn('SCharacterData m_characterData{};', header)
        self.assertNotIn('#include', header)
        self.assertRegex(header, r'view >> m_result;\s*if \(!view.IsValid\(\) \|\| !m_characterData.Deserialize\(view\)\)')
        aggregate = (self.common / 'Login/LoginPacketAll.g.h').read_text(encoding='utf-8')
        self.assertLess(aggregate.index('"../Player/CharacterData.g.h"'), aggregate.index('"Login.g.h"'))
        self.assertNotIn('CharacterData', (self.common / 'PacketTypes.g.h').read_text(encoding='utf-8'))
        sender = (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8')
        self.assertIn('struct SCharacterData;', sender)
        self.assertIn('const SCharacterData &characterData', sender)

    def test_pointer_field_delegates_to_handwritten_base_type(self):
        self.source.write_text('''packets:
  - name: SpawnNoti
    kind: noti
    id: 7
    direction: server_to_client
    fields:
      - {name: object, type: 'ptr:ObjectData', header: '../Custom/ObjectData.h'}
''', encoding='utf-8')
        self.assert_generated(self.generate())
        header = (self.common / 'System/Pulse.g.h').read_text(encoding='utf-8')
        self.assertIn('std::unique_ptr<SObjectData> m_upObject{};', header)
        self.assertNotIn('#include', header)
        self.assertRegex(header, r'if \(m_upObject == nullptr\)\s*\{\s*return false;\s*\}\s*buffer\s*<< \*m_upObject;')
        for source in ('buffer', 'view'):
            self.assertRegex(header, rf'm_upObject = SObjectData::ReadFrom\({source}\);\s*if \(m_upObject == nullptr\)')
        aggregate = (self.common / 'System/SystemPacketAll.g.h').read_text(encoding='utf-8')
        self.assertLess(aggregate.index('"../Custom/ObjectData.h"'), aggregate.index('"Pulse.g.h"'))
        sender = (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8')
        self.assertIn('struct SObjectData;', sender)
        self.assertIn('std::unique_ptr<SObjectData> upObject', sender)
        self.assertIn('packet.m_upObject = std::move(upObject);', (self.server / 'ServerPacketSend.g.cpp').read_text(encoding='utf-8'))
        for header_path in ('C:/Custom/ObjectData.h', '../Custom/ObjectData.hpp', 'Custom\\\\ObjectData.h'):
            with self.subTest(header=header_path):
                self.source.write_text(self.source.read_text(encoding='utf-8').replace(
                    "header: '../Custom/ObjectData.h'", f"header: '{header_path}'"), encoding='utf-8')
                result = self.generate()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('header must be a relative .h path', result.stderr)
                self.source.write_text(self.source.read_text(encoding='utf-8').replace(
                    f"header: '{header_path}'", "header: '../Custom/ObjectData.h'"), encoding='utf-8')

    def test_packet_result_is_a_registered_enum(self):
        self.generate_nested_login(typed_result=True)
        header = (self.common / 'Login/Login.g.h').read_text(encoding='utf-8')
        self.assertIn('::GameData::EResultCode m_result{};', header)
        self.assertIn('::GameData::EResultCode::Success', header)
        self.assertIn('::GameData::EResultCode::Rejected', header)
        self.assertNotIn('enum class EResultCode', header)
        self.assertIn('static_cast<std::uint8_t>(m_result)', header)
        self.assertIn('EResultCode result', (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8'))
        aggregate = (self.common / 'Login/LoginPacketAll.g.h').read_text(encoding='utf-8')
        self.assertLess(aggregate.index('"GameDataEnums.h"'), aggregate.index('"Login.g.h"'))

    def test_invalid_enum_values_preserve_outputs(self):
        self.generate_nested_login(typed_result=True)
        before = {p: p.read_bytes() for p in self.common.rglob('*') if p.is_file()}
        for invalid in ('256', '-1', 'true', '0'):
            with self.subTest(value=invalid):
                catalog = self.root / 'Enum.csv'
                catalog.write_text(RESULT_ENUM.replace('Rejected,1', f'Rejected,{invalid}'), encoding='utf-8')
                result = self.generate(namespace='Game', client_class='GameClient', extra=('--enum-csv', str(catalog)))
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('enum value', result.stderr)
                self.assertEqual({p: p.read_bytes() for p in self.common.rglob('*') if p.is_file()}, before)

    def generate_containers(self):
        for path, text in (('Combat/SkillHit.yaml', SKILL_HIT), ('Combat/Containers.yaml', CONTAINERS),
                           ('Combat/Targets.yaml', CONTAINER_REQUEST)):
            target = self.schema / path
            target.parent.mkdir(exist_ok=True)
            target.write_text(text, encoding='utf-8')
        self.assert_generated(self.generate(namespace='Game', client_class='GameClient'))

    def test_container_fields_are_rendered(self):
        self.generate_containers()
        header = (self.common / 'Combat/Containers.g.h').read_text(encoding='utf-8')
        for member in ('std::vector<std::uint64_t> m_ids{};', 'std::vector<SSkillHit> m_hits{};',
                       'std::unordered_map<std::uint32_t, std::uint64_t> m_counts{};',
                       'std::unordered_map<std::uint16_t, SSkillHit> m_records{};'):
            self.assertIn(member, header)
        self.assertNotIn('#include', header)
        # 보낼 때는 쓰기 전에 최대 개수를, 받을 때는 할당 전에 최대 개수와 남은 본문 길이(원소의 전송 폭 기준)를 검사한다.
        for member, limit, count, wire_bytes in (('m_ids', 'kMaxIds', 4, 8), ('m_hits', 'kMaxHits', 3, 16),
                                                 ('m_counts', 'kMaxCounts', 3, 12), ('m_records', 'kMaxRecords', 2, 18)):
            self.assertEqual(header.count(f'static constexpr std::size_t {limit} = {count};'), 1)
            self.assertIn(f'if ({member}.size() > {limit})', header)
            guarded = (rf'count > {limit} \|\| count > (?:buffer|view)\.GetDataSize\(\) / {wire_bytes}\)\s*{{\s*return false;\s*}}\s*'
                       rf'{member}\.clear\(\);\s*{member}\.reserve\(count\);')
            self.assertEqual(len(re.findall(guarded, header)), 2, member)
        self.assertLess(header.index('if (m_records.size() > kMaxRecords)'), header.index('buffer << m_prefix;'))
        self.assertIn('buffer << static_cast<std::uint16_t>(m_ids.size());', header)
        self.assertIn('for (const auto &[key, value] : m_counts)', header)
        # 구조체 원소는 버퍼와 View 모두 구조체의 Deserialize로 읽고, 같은 키가 두 번 오면 거절한다.
        self.assertEqual(header.count('!element.Deserialize(buffer)'), 2)
        self.assertEqual(header.count('!element.Deserialize(view)'), 2)
        self.assertEqual(header.count('if (!m_counts.emplace(key, element).second)'), 2)
        self.assertEqual(unbraced_statements(header), [])
        # 표준 헤더와 원소 구조체의 헤더가 컨테이너를 쓰는 헤더보다 먼저 온다.
        aggregate = (self.common / 'Combat/CombatPacketAll.g.h').read_text(encoding='utf-8')
        self.assertLess(aggregate.index('#include <unordered_map>'), aggregate.index('#include <vector>'))
        self.assertLess(aggregate.index('#include <vector>'), aggregate.index('"SkillHit.g.h"'))
        self.assertLess(aggregate.index('"SkillHit.g.h"'), aggregate.index('"Containers.g.h"'))
        self.assertNotIn('#include <', (self.common / 'IncludePacketAll.g.h').read_text(encoding='utf-8'))
        # 송신 함수는 컨테이너를 참조로 받고 원소 구조체를 전방 선언한다. 클라이언트는 복사 중 할당 실패를 잡는다.
        server = (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8')
        self.assertIn('struct SSkillHit;', server)
        self.assertNotIn('struct std::', server)
        self.assertIn('const std::vector<SSkillHit> &hits,', server)
        self.assertIn('const std::unordered_map<std::uint16_t, SSkillHit> &records,', server)
        client = (self.client / 'GameClient.g.cpp').read_text(encoding='utf-8')
        self.assertIn('#include <new>', client)
        self.assertRegex(client, r'packet\.m_skillId = skillId;\s*try\s*{\s*packet\.m_targetIds = targetIds;\s*}\s*'
                                 r'catch \(const std::bad_alloc &\)\s*{\s*return false;\s*}')
        self.assertIn('const std::vector<std::uint64_t> &targetIds) noexcept',
                      (self.client / 'GameClient.g.h').read_text(encoding='utf-8'))

    def generate_pointer_container(self):
        target = self.schema / 'World/Objects.yaml'
        target.parent.mkdir()
        target.write_text(POINTER_CONTAINER, encoding='utf-8')
        self.assert_generated(self.generate(namespace='Game', client_class='GameClient'))
        return target

    def test_pointer_container_delegates_elements_to_handwritten_base_type(self):
        self.generate_pointer_container()
        header = (self.common / 'World/Objects.g.h').read_text(encoding='utf-8')
        self.assertIn('static constexpr std::size_t kMaxObjects = 3;', header)
        self.assertIn('std::vector<std::unique_ptr<SObjectData>> m_objects{};', header)
        self.assertNotIn('#include', header)
        self.assertRegex(header, r'for \(const auto &upElement : m_objects\)\s*{\s*if \(upElement == nullptr\)\s*{\s*return false;\s*}\s*'
                                 r'buffer << \*upElement;\s*}')
        # 원소의 크기를 모르므로 종류 1바이트로 센다. 원소마다 ReadFrom으로 읽고 실패하면 거절한다.
        for source in ('buffer', 'view'):
            self.assertIn(f'count > kMaxObjects || count > {source}.GetDataSize() / 1)', header)
            self.assertRegex(header, rf'auto upElement = SObjectData::ReadFrom\({source}\);\s*if \(upElement == nullptr\)\s*'
                                     r'{\s*return false;\s*}\s*m_objects\.push_back\(std::move\(upElement\)\);')
        self.assertEqual(unbraced_statements(header), [])
        aggregate = (self.common / 'World/WorldPacketAll.g.h').read_text(encoding='utf-8')
        self.assertLess(aggregate.index('#include <vector>'), aggregate.index('"../../Custom/ObjectData.h"'))
        self.assertLess(aggregate.index('"../../Custom/ObjectData.h"'), aggregate.index('"Objects.g.h"'))
        # 복사할 수 없으므로 송신 함수는 값으로 받아 옮긴다.
        server = (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8')
        self.assertIn('struct SObjectData;', server)
        self.assertNotIn('struct std::', server)
        self.assertIn('std::vector<std::unique_ptr<SObjectData>> objects,', server)
        self.assertNotIn('const std::vector<std::unique_ptr<SObjectData>> &', server)
        server_cpp = (self.server / 'ServerPacketSend.g.cpp').read_text(encoding='utf-8')
        self.assertIn('packet.m_objects = std::move(objects);', server_cpp)
        self.assertIn('MakePacketNotiObjects(result, std::move(objects), suffix);', server_cpp)

    def test_invalid_pointer_container_fields_preserve_outputs(self):
        source = self.generate_pointer_container()
        baseline = self.snapshot()
        objects = "{name: objects, type: 'vector<ptr:ObjectData>', header: '../../Custom/ObjectData.h', max: 3}"
        invalid = {
            'header is required': "{name: objects, type: 'vector<ptr:ObjectData>', max: 3}",
            'max is required': "{name: objects, type: 'vector<ptr:ObjectData>', header: '../../Custom/ObjectData.h'}",
            'objects.header must be a relative .h path':
                "{name: objects, type: 'vector<ptr:ObjectData>', header: 'C:/Custom/ObjectData.h', max: 3}",
            'invalid pointer base type': "{name: objects, type: 'vector<ptr:>', header: '../../Custom/ObjectData.h', max: 3}",
            "unknown key: 'header'": "{name: objects, type: 'vector<uint64>', header: '../../Custom/ObjectData.h', max: 3}",
            "unsupported container element type: 'ptr:ObjectData'": "{name: objects, type: 'umap<uint32, ptr:ObjectData>', max: 3}",
        }
        for diagnostic, field in invalid.items():
            with self.subTest(diagnostic=diagnostic):
                source.write_text(POINTER_CONTAINER.replace(objects, field), encoding='utf-8')
                result = self.generate(namespace='Game', client_class='GameClient')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual(baseline, self.snapshot())

    def test_invalid_container_fields_preserve_outputs(self):
        self.generate_containers()
        baseline = self.snapshot()
        source = self.schema / 'Combat/Containers.yaml'
        ids = "{name: ids, type: 'vector<uint64>', max: 4}"
        invalid = {
            'max is required': "{name: ids, type: 'vector<uint64>'}",
            'ids.max must be an integer from 1 to 65535': "{name: ids, type: 'vector<uint64>', max: 0}",
            'ids.max must be an integer from 1 to 65535 ': "{name: ids, type: 'vector<uint64>', max: 65536}",
            'ids.max must be an integer from 1 to 65535  ': "{name: ids, type: 'vector<uint64>', max: true}",
            "unknown key: 'max'": '{name: ids, type: uint64, max: 4}',
            "unknown key: 'code_units'": "{name: ids, type: 'vector<uint64>', max: 4, code_units: 4}",
            "unsupported container element type: 'vector<uint8>'": "{name: ids, type: 'vector<vector<uint8>>', max: 4}",
            "unsupported type: 'umap<uint32>'": "{name: ids, type: 'umap<uint32>', max: 4}",
            "unsupported type: 'vector<uint8, uint8>'": "{name: ids, type: 'vector<uint8, uint8>', max: 4}",
            "unsupported container element type: ''": "{name: ids, type: 'vector<>', max: 4}",
            "unsupported container element type: 'utf16'": "{name: ids, type: 'vector<utf16>', max: 4}",
            "unsupported container element type: 'Missing'": "{name: ids, type: 'vector<Missing>', max: 4}",
            "unsupported container element type: 'utf16'  ": "{name: ids, type: 'umap<uint8, utf16>', max: 4}",
            'container key must be a fixed-width integer type': "{name: ids, type: 'umap<SkillHit, uint8>', max: 4}",
            'container key must be a fixed-width integer type ': "{name: ids, type: 'umap<utf16, uint8>', max: 4}",
        }
        for diagnostic, field in invalid.items():
            with self.subTest(diagnostic=diagnostic):
                source.write_text(CONTAINERS.replace(ids, field), encoding='utf-8')
                result = self.generate(namespace='Game', client_class='GameClient')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic.strip(), result.stderr)
                source.write_text(CONTAINERS, encoding='utf-8')
                self.assertEqual(baseline, self.snapshot())

    @unittest.skipUnless(os.name == 'nt' and os.environ.get('PACKET_GENERATOR_NATIVE_TESTS') == '1',
                         'requires x64 Native Tools and the Release NetworkCommonLib archive')
    def test_container_native_round_trip(self):
        self.generate_containers()
        self.check_native_round_trip('ContainerRoundTrip')

    @unittest.skipUnless(os.name == 'nt' and os.environ.get('PACKET_GENERATOR_NATIVE_TESTS') == '1',
                         'requires x64 Native Tools and the Release NetworkCommonLib archive')
    def test_pointer_container_native_round_trip(self):
        self.generate_pointer_container()
        self.check_native_round_trip('PointerContainerRoundTrip')

    @unittest.skipUnless(os.name == 'nt' and os.environ.get('PACKET_GENERATOR_NATIVE_TESTS') == '1',
                         'requires x64 Native Tools and the Release NetworkCommonLib archive')
    def test_nested_login_native_round_trip(self):
        self.generate_nested_login()
        self.check_native_round_trip('NestedLoginRoundTrip')

    @unittest.skipUnless(os.name == 'nt' and os.environ.get('PACKET_GENERATOR_NATIVE_TESTS') == '1',
                         'requires x64 Native Tools and the Release NetworkCommonLib archive')
    def test_game_login_packet_native_round_trip(self):
        schema = ROOT / 'Common/Packet/Game/Schema'
        self.assert_generated(self.generate(schema=schema, namespace='Game', client_class='GameClient'))
        self.check_native_round_trip('GameLoginPacketTests')

    @unittest.skipUnless(os.name == 'nt' and os.environ.get('PACKET_GENERATOR_NATIVE_TESTS') == '1',
                         'requires x64 Native Tools and the Release NetworkCommonLib archive')
    def test_server_send_result_native(self):
        schema = ROOT / 'Common/Packet/Game/Schema'
        self.assert_generated(self.generate(schema=schema, namespace='Game', client_class='GameClient'))
        self.check_native_round_trip('ServerSendResultTests', server_send=True)

    def check_native_round_trip(self, name, *, server_send=False):
        library = ROOT / 'Build/Common/Release/NetworkCommonLib/NetworkCommonLib.lib'
        self.assertTrue(library.is_file(), f'build x64 Release NetworkCommonLib first: {library}')
        (self.root / 'pch.h').write_text('#pragma once\n', encoding='utf-8')
        includes = [self.root, ROOT / 'Server/MHLib/includes', ROOT / 'Common/NetworkCommon',
                    ROOT / 'GameData/Generated/Common', ROOT / 'Server/NetworkLib', self.common, self.client, self.server,
                    # 손으로 쓴 패킷 타입은 실제 공용 출력 루트 기준의 상대 경로로 찾는다.
                    ROOT / 'Common/Packet/Game/Generated/Common']
        compiler = ['cl.exe', '/nologo', '/std:c++20', '/permissive-', '/utf-8', '/W3', '/WX', '/EHsc',
                    '/MD', '/DNDEBUG', '/DUNICODE', '/D_UNICODE', *(f'/I{path}' for path in includes)]
        executable = self.root / f'{name}.exe'
        generated = self.server / 'ServerPacketSend.g.cpp' if server_send else self.client / 'ClientPacketDispatch.g.cpp'
        self.assert_generated(subprocess.run([
            *compiler, f'/Fe{executable}', str(ROOT / 'Tests/PacketGenerator' / f'{name}.cpp'),
            str(generated), str(library),
        ], cwd=self.root, capture_output=True, text=True, errors='replace', check=False))
        self.assert_generated(subprocess.run([str(executable)], cwd=self.root, capture_output=True, text=True, timeout=30))
        if not server_send:
            self.assert_generated(subprocess.run([
                *compiler, '/Zs', str(self.server / 'ServerPacketSend.g.cpp'), str(self.server / 'ServerPacketDispatch.g.cpp'),
            ], cwd=self.root, capture_output=True, text=True, errors='replace', check=False))

    def test_unregistered_packet_field_type_preserves_outputs(self):
        self.assert_generated(self.generate(namespace='Game'))
        before = {p: p.read_bytes() for p in self.root.rglob('*') if p.is_file()}
        self.source.write_text(NESTED_LOGIN, encoding='utf-8')
        before[self.source] = self.source.read_bytes()
        result = self.generate(namespace='Game')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("unsupported type: 'CharacterData'", result.stderr)
        self.assertEqual({p: p.read_bytes() for p in self.root.rglob('*') if p.is_file()}, before)

    def test_removed_only_standalone_schema_does_not_publish_empty_protocol(self):
        self.source.write_text('''struct:
  name: CharacterData
  namespace: Game
  fields: [{name: character_id, type: uint64}]
''', encoding='utf-8')
        self.assert_generated(self.generate(namespace='Game'))
        before = {p: p.read_bytes() for p in self.common.rglob('*') if p.is_file()}
        self.source.unlink()
        result = self.generate(namespace='Game')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('no schema files', result.stderr)
        self.assertEqual({p: p.read_bytes() for p in self.common.rglob('*') if p.is_file()}, before)
        self.assertFalse(self.server.exists())
        self.assertFalse(self.client.exists())

    def test_configured_protocol_has_independent_client_and_view_dispatch(self):
        self.assert_generated(self.generate(namespace='World', client_class='WorldClient'))
        client = (self.client / 'WorldClient.g.h').read_text(encoding='utf-8')
        dispatch = (self.server / 'ServerPacketDispatch.g.cpp').read_text(encoding='utf-8')
        self.assertIn('namespace World', client)
        self.assertNotIn('Chatting', client + dispatch)
        self.assertIn('CSerializableBufferView &message', dispatch)
        header = (self.server / 'ServerPacketDispatch.g.h').read_text(encoding='utf-8')
        self.assertIn('DispatchServerPacket', header)
        interface = (self.server / 'IServerPacketHandler.g.h').read_text(encoding='utf-8')
        self.assertIn('virtual bool HandlePulseNoti(UINT64 sessionId, const SPulseNoti &packet) noexcept = 0;', interface)
        self.assertIn('&IServerPacketHandler::HandlePulseNoti', dispatch)
        self.assertIn('isHandled = kFuncTable[opcode](sessionId, message, handler);', dispatch)
        self.assertNotIn('[handler', header + dispatch)
        self.assertNotIn('BindPulseNoti', header + dispatch)
        self.assertNotIn('switch', dispatch)

    def test_dto_deserializes_view_without_dispatch_field_readers(self):
        self.assert_generated(self.generate())
        dto = (self.common / 'System/Pulse.g.h').read_text(encoding='utf-8')
        dispatch = (self.server / 'ServerPacketDispatch.g.cpp').read_text(encoding='utf-8')
        self.assertIn('Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override', dto)
        self.assertIn('Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept', dto)
        self.assertRegex(dto, r'view\s*>> m_accountNo;\s*return view\.IsValid\(\);')
        self.assertNotIn('view.Dequeue', dto)
        self.assertIn('if (!packet.Deserialize(message) || message.GetDataSize() != 0)', dispatch)
        self.assertNotIn('ReadField', dispatch)
        self.assertNotIn('DecodeServerPulseNoti', dispatch)
        self.assertNotIn('m_accountNo', dispatch)

    def test_client_members_created_only_when_missing(self):
        members = self.root / 'manual' / 'CChatNetClientMembers.inc'
        options = ('--client-members-out', str(members))
        self.assert_generated(self.generate(extra=options))
        self.assertIn(b'Handwritten protocol client members', members.read_bytes())
        self.assertNotIn(b'Chatting', members.read_bytes())
        self.assertNotIn(members.name, (self.client / '.packet-generator.json').read_text())

        members.write_bytes(b'// user-owned declaration\r\n')
        before = (members.read_bytes(), members.stat().st_mtime_ns)
        self.assert_generated(self.generate(extra=options))
        self.assertEqual(before, (members.read_bytes(), members.stat().st_mtime_ns))
        members.write_bytes(b'')
        self.assert_generated(self.generate(extra=options))
        self.assertEqual(b'', members.read_bytes())

    @unittest.skipUnless(os.name == 'nt', 'BAT wrapper requires Windows')
    def test_bat_creates_handwritten_client_members_for_both_protocols(self):
        tool = self.root / 'Tools/PacketGenerator'
        shutil.copytree(CLI.parent / 'templates', tool / 'templates')
        for name in ('GeneratePackets.py', 'GeneratePackets.bat', 'PacketStructSchema.py'):
            shutil.copyfile(CLI.parent / name, tool / name)
        env = dict(os.environ, PACKET_GENERATOR_PYTHON=sys.executable)
        for protocol, client_class, client_dir in (
            ('Chatting', 'CChatNetClient', 'Chatting/Client'),
            ('World', 'WorldClient', 'WorldServer'),
        ):
            with self.subTest(protocol=protocol):
                packet = self.root / 'Common/Packet' / protocol
                schema = packet / 'Schema/System/Pulse.yaml'
                schema.parent.mkdir(parents=True)
                schema.write_text(NOTI, encoding='utf-8')
                members = self.root / 'Tests' / client_dir / f'{client_class}Members.inc'
                command = ['cmd.exe', '/d', '/c', r'Tools\PacketGenerator\GeneratePackets.bat', protocol]
                self.assert_generated(subprocess.run(command, cwd=self.root, env=env, capture_output=True, text=True))
                self.assertTrue(members.is_file())
                output = packet / 'Generated/Client'
                self.assertIn(f'#include "{members.name}"', (output / f'{client_class}.g.h').read_text(encoding='utf-8'))
                self.assertNotIn(members.name, (output / '.packet-generator.json').read_text(encoding='utf-8'))
                members.write_bytes(b'// handwritten\r\n')
                before = (members.read_bytes(), members.stat().st_mtime_ns)
                self.assert_generated(subprocess.run(command, cwd=self.root, env=env, capture_output=True, text=True))
                self.assertEqual(before, (members.read_bytes(), members.stat().st_mtime_ns))

    def test_invalid_schema_does_not_create_client_members(self):
        members = self.root / 'manual' / 'CChatNetClientMembers.inc'
        self.source.write_text('not a mapping', encoding='utf-8')
        result = self.generate(extra=('--client-members-out', str(members)))
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(members.exists())

    def snapshot(self):
        return {path: (path.read_bytes(), path.stat().st_mtime_ns)
                for root in (self.common, self.client, self.server) for path in root.rglob('*') if path.is_file()}

    def test_single_noti_projects_by_direction_and_identical_run_keeps_mtimes(self):
        self.assert_generated(self.generate())
        self.assertIn('SPulseNoti', (self.common / 'System/Pulse.g.h').read_text())
        self.assertIn('MakePacketPulseNoti', (self.client / 'CChatNetClient.g.h').read_text(encoding='utf-8'))
        self.assertNotIn('HandlePulseNoti', (self.client / 'IClientPacketHandler.g.h').read_text(encoding='utf-8'))
        self.assertIn('HandlePulseNoti', (self.server / 'IServerPacketHandler.g.h').read_text(encoding='utf-8'))
        self.assertNotIn('MakePacketPulseNoti', (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8'))
        before = self.snapshot()
        self.assert_generated(self.generate())
        self.assertEqual(before, self.snapshot())

    def test_production_packet_contract(self):
        self.assert_generated(self.generate(schema=ROOT / 'Common/Packet/Chatting/Schema'))
        enum = (self.common / 'PacketTypes.g.h').read_text()
        for name, number in zip(('ChatServer', 'ReqLogin', 'ResLogin', 'ReqSectorMove', 'ResSectorMove',
                                 'ReqMessage', 'ResMessage', 'HeartbeatNoti', 'MessageNoti'), range(9)):
            self.assertRegex(enum, rf'\b{name} = {number},')
        self.assertNotIn('ReqHeartbeat', enum)
        login = (self.common / 'Chatting/Login.g.h').read_text()
        self.assertIn('std::array<char, 64> m_sessionKey', login)
        self.assertNotIn('#include', login)
        chatting = (self.common / 'Chatting/Chatting.g.h').read_text()
        self.assertIn('std::wstring m_message', chatting)
        for header in (login, chatting):
            self.assertIn('std::wstring m_id', header)
            self.assertIn('std::wstring m_nickname', header)
        self.assertRegex(chatting, r'buffer\s*<< m_accountNo\s*<< m_message;')
        self.assertRegex(chatting, r'buffer\s*>> m_accountNo\s*>> m_message;')
        for name in ('ResMessage', 'MessageNoti'):
            dto = chatting.split(f'struct S{name}', 1)[1].split('\n\t};', 1)[0]
            self.assertRegex(dto, r'buffer\s*<< m_accountNo\s*<< m_id\s*<< m_nickname\s*<< m_message;')
            self.assertRegex(dto, r'buffer\s*>> m_accountNo\s*>> m_id\s*>> m_nickname\s*>> m_message;')
            self.assertIn(f'&IClientPacketHandler::Handle{name}', (self.client / 'ClientPacketDispatch.g.cpp').read_text(encoding='utf-8'))
            self.assertNotIn(f'&IServerPacketHandler::Handle{name}', (self.server / 'ServerPacketDispatch.g.cpp').read_text(encoding='utf-8'))
        self.assertIn('std::same_as<TPacket, SMessageNoti>', (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8'))
        self.assertIn('MHLib::serialization::ISerializable', login)
        self.assertRegex(login, r'buffer\s*<< m_accountNo\s*<< m_id\s*<< m_nickname\s*<< m_sessionKey')
        self.assertIn('Chatting/ChattingPacketAll.g.h', (self.common / 'IncludePacketAll.g.h').read_text())
        self.assertNotIn('PacketTypes.g.h', (self.common / 'Chatting/ChattingPacketAll.g.h').read_text())

    def test_client_sender_migrates_manifest_without_rewriting_manual_or_server_files(self):
        self.client.mkdir()
        files = {}
        for suffix in ('h', 'cpp'):
            old_name = f'ClientPacketSend.g.{suffix}'
            data = b'// PacketGenerator generated file. Do not edit.\n'
            (self.client / old_name).write_bytes(data)
            files[old_name] = hashlib.sha256(data).hexdigest()
        manifest = self.client / '.packet-generator.json'
        manifest.write_text(json.dumps(dict(version=1, role='Client', files=files)), encoding='utf-8')
        manual = self.root / 'CChatNetClientMembers.inc'
        manual.write_text('// handwritten', encoding='utf-8')
        manual_before = (manual.read_bytes(), manual.stat().st_mtime_ns)

        production_schema = ROOT / 'Common/Packet/Chatting/Schema'
        self.assert_generated(self.generate(schema=production_schema, extra=('--client-members-out', str(manual))))
        current = json.loads(manifest.read_text(encoding='utf-8'))['files']
        for suffix in ('h', 'cpp'):
            self.assertFalse((self.client / f'ClientPacketSend.g.{suffix}').exists())
            self.assertIn(f'CChatNetClient.g.{suffix}', current)
        header = (self.client / 'CChatNetClient.g.h').read_text(encoding='utf-8')
        self.assertIn('#include "CChatNetClientMembers.inc"', header)
        self.assertIn('private IClientPacketHandler', header)
        self.assertIn('HandleResSectorMove(const SResSectorMove &packet) noexcept override final', header)
        interface = (self.client / 'IClientPacketHandler.g.h').read_text(encoding='utf-8')
        self.assertIn('virtual bool HandleResSectorMove(const SResSectorMove &packet) noexcept = 0;', interface)
        dispatch = (self.client / 'ClientPacketDispatch.g.cpp').read_text(encoding='utf-8')
        self.assertIn('&IClientPacketHandler::HandleResSectorMove', dispatch)
        self.assertNotIn('BindResSectorMove', dispatch)
        self.assertNotIn('[handler', dispatch)
        production_server = ROOT / 'Common/Packet/Chatting/Generated/Server'
        for path in production_server.iterdir():
            self.assertEqual(path.read_bytes().replace(b'\r\n', b'\n'), (self.server / path.name).read_bytes())
        before = self.snapshot()
        self.assert_generated(self.generate(schema=production_schema, extra=('--client-members-out', str(manual))))
        self.assertEqual(before, self.snapshot())
        self.assertEqual(manual_before, (manual.read_bytes(), manual.stat().st_mtime_ns))

    def test_all_fixed_width_integer_types_are_rendered(self):
        types = ('int8', 'int16', 'int32', 'int64', 'uint8', 'uint16', 'uint32', 'uint64')
        fields = ''.join(f'      - {{name: value_{suffix}, type: {kind}}}\n'
                         for suffix, kind in zip('abcdefgh', types))
        self.source.write_text(NOTI.split('    fields:\n')[0] + '    fields:\n' + fields, encoding='utf-8')
        self.assert_generated(self.generate())
        header = (self.common / 'System/Pulse.g.h').read_text()
        for suffix, kind in zip('ABCDEFGH', types):
            name = f'm_value{suffix}'
            self.assertIn(f'std::{kind}_t {name}', header)
        for operator in ('<<', '>>'):
            chain = r'\s*'.join(f'{operator} m_value{suffix}' for suffix in 'ABCDEFGH')
            self.assertRegex(header, rf'buffer\s*{chain};')
        self.assertEqual(header.count('return buffer.IsValid();'), 2)

    def test_direct_builder_and_dispatch(self):
        self.assert_generated(self.generate(schema=ROOT / 'Common/Packet/Chatting/Schema'))
        for side, root, packet in (('Client', self.client, 'ReqLogin'), ('Server', self.server, 'ResLogin')):
            with self.subTest(side=side):
                send_stem = 'CChatNetClient' if side == 'Client' else 'ServerPacketSend'
                send = (root / f'{send_stem}.g.cpp').read_text(encoding='utf-8')
                dispatch = (root / f'{side}PacketDispatch.g.cpp').read_text(encoding='utf-8')
                header = (root / f'{send_stem}.g.h').read_text(encoding='utf-8')
                if side == 'Client':
                    self.assertIn('std::shared_ptr<NetworkCommonLib::CSerializableBuffer>', header)
                    self.assertIn('CSerializableBuffer::MakeShared()', send)
                    self.assertIn(f'*spBuffer << static_cast<std::uint16_t>(EPacketType::{packet}) << packet;', send)
                    self.assertRegex(send, r'if \(!spBuffer->IsValid\(\)\)\s*\{\s*return nullptr;')
                    self.assertNotIn('::Free(', send)
                else:
                    login = (self.common / 'Chatting/Login.g.h').read_text(encoding='utf-8')
                    self.assertIn('static constexpr EPacketType kPacketType = EPacketType::ResLogin;', login)
                    self.assertIn('ServerNetworkLib::SendPacketPtr MakePacket(const TPacket &packet) noexcept', header)
                    self.assertIn('ServerNetworkLib::SendPacketPtr::MakeShared()', header)
                    self.assertNotIn('using SendPacketPtr', header)
                    self.assertIn('*spBuffer << static_cast<std::uint16_t>(TPacket::kPacketType) << packet;', header)
                    self.assertRegex(header, r'if \(!spBuffer->IsValid\(\)\)\s*\{\s*return \{\};\s*\}')
                    for manual in ('IncreaseRef(', 'DecreaseRef(', '::Free('):
                        self.assertNotIn(manual, header + send)
                dispatch_header = (root / f'{side}PacketDispatch.g.h').read_text(encoding='utf-8')
                if side == 'Client':
                    self.assertIn('opcode >= kFuncTable.size() || !kFuncTable[opcode]', dispatch)
                    self.assertIn('message.GetDataSize() == 0 && (handler.*Handler)(packet)', dispatch)
                    self.assertIn('message >> packet;', dispatch)
                else:
                    self.assertIn('opcode >= kFuncTable.size() || !kFuncTable[opcode]', dispatch)
                    self.assertRegex(login, r'view\s*>> m_accountNo\s*>> m_id\s*>> m_nickname\s*>> m_sessionKey;')
                    self.assertIn('if (!packet.Deserialize(message) || message.GetDataSize() != 0)', dispatch)
                    self.assertIn('const bool isHandled = (handler.*Handler)(sessionId, packet);', dispatch)
                    self.assertIn('PROFILE_SCOPE_ENUM(s_profilePoints, static_cast<EPacketType>(opcode), elapsed);', dispatch)
                    self.assertIn('inline SPacketCounters *g_pPacketCounters = nullptr;', dispatch_header)
                    self.assertNotIn('CSerializableBuffer::MakeShared', dispatch)
                for obsolete in ('PacketCodec', 'PacketBufferAdapter', 'CPacketBufferWriter', 'CPacketBufferReader'):
                    self.assertNotIn(obsolete, send + dispatch)

    def test_generated_senders_use_field_arguments_and_distinct_ownership(self):
        self.assert_generated(self.generate(schema=ROOT / 'Common/Packet/Chatting/Schema'))
        client = (self.client / 'CChatNetClient.g.h').read_text(encoding='utf-8')
        server = (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8')
        client_cpp = (self.client / 'CChatNetClient.g.cpp').read_text(encoding='utf-8')
        server_cpp = (self.server / 'ServerPacketSend.g.cpp').read_text(encoding='utf-8')
        self.assertIn('class CChatNetClient : public ClientNetworkLib::CClient', client)
        self.assertRegex(client, r'private:\s*bool onRecv\(NetworkCommonLib::CSerializableBuffer &message\) noexcept override final;')
        self.assertRegex(client_cpp, r'bool CChatNetClient::onRecv\(NetworkCommonLib::CSerializableBuffer &message\) noexcept\s*'
                                     r'\{\s*return DispatchClientPacket\(message, \*this\);\s*\}')
        self.assertIn('bool CChatNetClient::SendReqMessage(', client_cpp)
        self.assertNotIn('CClientPacketSender', client + client_cpp)
        self.assertNotIn('virtual bool sendPacket(', client)
        self.assertIn('class CServerPacketSender', server)
        for generated in (client, client_cpp, server, server_cpp):
            self.assertNotRegex(generated, r'\bSend\w*\(\n[ \t]*\n')
        self.assertRegex(client, r'bool SendReqMessage\(\s*std::int64_t accountNo,\s*const std::wstring &message\) noexcept;')
        self.assertRegex(client, r'bool SendNotiHeartbeat\(\s*std::int64_t accountNo\) noexcept;')
        self.assertRegex(client, r'const std::wstring &id,\s*const std::wstring &nickname,\s*'
                                 r'const std::array<char, 64> &sessionKey')
        self.assertRegex(server, r'SendResMessage\([\s\S]*?const std::wstring &id,\s*const std::wstring &nickname,\s*'
                                 r'const std::wstring &message')
        for name in ('Login', 'SectorMove', 'Message'):
            self.assertRegex(server, rf'bool SendRes{name}\(\s*UINT64 sessionId,')
            self.assertNotIn(f'SendRes{name}', client)
        self.assertNotRegex(server, r'SendReq|SendNotiHeartbeat')
        self.assertRegex(server, r'bool SendNotiMessage\(\s*UINT64 sessionId,')
        self.assertNotIn('SendNotiMessage', client)
        self.assertIn('packet.m_message = message;', client_cpp)
        self.assertRegex(client_cpp, r'catch \(const std::bad_alloc &\)\s*\{\s*return false;')
        for name in ('ReqLogin', 'ReqSectorMove', 'ReqMessage', 'HeartbeatNoti'):
            self.assertIn(f'return this->sendPacket(MakePacket{name}(packet));', client_cpp)
        self.assertNotIn('submitChatRequest', client_cpp)
        self.assertNotRegex(server_cpp, r'\b(?:try|catch)\b')
        self.assertNotIn('#include <new>', server_cpp)
        self.assertIn('bool SendPacket(UINT64 sessionId, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept;', server)
        self.assertIn('explicit CServerPacketSender(ServerNetworkLib::CServer &server) noexcept;', server)
        self.assertNotIn('virtual bool sendPacket(', server)
        self.assertIn('if (pPacket == nullptr || !m_server.SendPacket(sessionId, pPacket))', server_cpp)
        # 서버 송신 함수는 필드로 버퍼를 만드는 MakePacket<패킷 이름>을 불러 보내기만 한다. 매개변수는 sessionId를 뺀 필드다.
        self.assertIn('return MakePacket(packet);', server_cpp)
        self.assertNotIn('return SendPacket(sessionId, MakePacket(packet));', server_cpp)
        self.assertRegex(server, r'\[\[nodiscard\]\]\s*ServerNetworkLib::SendPacketPtr MakePacketResSectorMove\(\s*std::int64_t accountNo,')
        self.assertIn('const auto spPacket = MakePacketResMessage(accountNo, id, nickname, message);', server_cpp)
        self.assertIn('return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResMessage));',
                      server_cpp)
        for name in ('ResLogin', 'ResSectorMove', 'ResMessage', 'MessageNoti'):
            self.assertIn(f'ServerNetworkLib::SendPacketPtr MakePacket{name}(', server_cpp)
            self.assertIn(f'const auto spPacket = MakePacket{name}(', server_cpp)
        # 클라이언트가 보내는 패킷은 서버에 패킷 생성 함수가 없다.
        self.assertNotRegex(server, r'\bMakePacket(?:Req\w+|HeartbeatNoti)\(')
        self.assertNotIn('submitPreparedPacket', server + server_cpp)
        self.assertNotIn('EPacketType type', server + server_cpp)

    def test_brace_checker_catches_every_unbraced_form(self):
        for code in ('if (a) return false;', 'if (a)\n\treturn false;', 'else return;', 'else\n\treturn;',
                     'for (int i = 0; i < 3; ++i) f(i);', 'while (a)\n\tf();'):
            with self.subTest(code=code):
                self.assertTrue(unbraced_statements(code))
        self.assertFalse(unbraced_statements('if (a ||\n\tf(b))\n{\n}\nelse if (c)\n{\n}\nelse\n{\n}\n'
                                             'for (auto x : f(y))\n{\n}\nwhile (a)\n{\n}'))

    def test_generated_code_puts_nodiscard_alone_and_braces_every_body(self):
        self.assert_generated(self.generate(schema=ROOT / 'Common/Packet/Game/Schema', namespace='Game', client_class='GameClient'))
        for path in (path for root in (self.common, self.client, self.server) for path in root.rglob('*.g.*')):
            with self.subTest(path=path.name):
                text = path.read_text(encoding='utf-8')
                # 002 C++ 컨벤션: [[nodiscard]]는 한 줄에 따로 쓰고, if·else·for·while 본문은 한 줄이어도 중괄호로 감싼다.
                self.assertNotRegex(text, r'\[\[nodiscard\]\][ \t]+\S')
                self.assertEqual([], unbraced_statements(text))

    def test_server_noti_and_field_parameter_name_conflicts(self):
        schema = NOTI.replace('client_to_server', 'server_to_client').replace('account_no', 'session_id')
        schema += ('      - {name: packet, type: uint8}\n'
                   '      - {name: class, type: uint8}\n'
                   '      - {name: packet_value, type: uint8}\n')
        self.source.write_text(schema, encoding='utf-8')
        empty = schema[:schema.index('    fields:')].replace('PulseNoti', 'NotiReady').replace('id: 7', 'id: 8')
        self.source.with_name('Ready.yaml').write_text(empty + '    fields: []\n', encoding='utf-8')
        self.assert_generated(self.generate())
        server = (self.server / 'ServerPacketSend.g.h').read_text(encoding='utf-8')
        server_cpp = (self.server / 'ServerPacketSend.g.cpp').read_text(encoding='utf-8')
        self.assertRegex(server, r'bool SendNotiPulse\(\s*UINT64 sessionId,\s*std::int64_t sessionIdValue,\s*'
                                 r'std::uint8_t packetValue2,\s*std::uint8_t classValue,\s*std::uint8_t packetValue\) noexcept;')
        self.assertRegex(server, r'bool SendNotiReady\(\s*UINT64 sessionId\) noexcept;')
        self.assertIn('packet.m_sessionId = sessionIdValue;', server_cpp)
        self.assertIn('packet.m_packet = packetValue2;', server_cpp)
        self.assertNotIn('SendNotiPulse', (self.client / 'CChatNetClient.g.h').read_text(encoding='utf-8'))
        self.assertIn('HandlePulseNoti', (self.client / 'IClientPacketHandler.g.h').read_text(encoding='utf-8'))

    def test_generated_send_name_collision_is_rejected_before_writing(self):
        self.assert_generated(self.generate())
        before = self.snapshot()
        other = NOTI.replace('PulseNoti', 'NotiPulse').replace('id: 7', 'id: 8')
        self.source.with_name('Other.yaml').write_text(other, encoding='utf-8')
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('duplicate sender name: SendNotiPulse', result.stderr)
        self.assertEqual(before, self.snapshot())

    def test_validation_preserves_all_outputs(self):
        self.assert_generated(self.generate())
        baseline = self.snapshot()
        invalid = {
            'duplicate key': NOTI.replace('id: 7', 'id: 7\n    id: 8'),
            'direction is required': NOTI.replace('    direction: client_to_server\n', ''),
            'direction': NOTI.replace('client_to_server', 'both'),
            'req and res': NOTI.replace('    direction: client_to_server\n', '').replace('kind: noti', 'kind: req'),
            'unknown key': NOTI.replace('id: 7', 'id: 7\n    policy: 256'),
            'unsupported type': NOTI.replace('int64', 'float'),
            'positive integer': NOTI.replace('type: int64', 'type: utf16_fixed, code_units: true'),
            'packet id': NOTI.replace('id: 7', 'id: true'),
            'YAML anchors': NOTI.replace('packets:', 'packets: &unused'),
            'YAML anchors ': NOTI.replace('    fields:', '    fields: *unused\n    #'),
            'YAML anchors  ': NOTI.replace('int64', '!!str int64'),
            'duplicate field': NOTI + '      - {name: account_no, type: int8}\n',
            'invalid packet name': NOTI.replace('PulseNoti', 'class'),
            'invalid field name': NOTI.replace('account_no', 'account__no'),
            'duplicate kind': NOTI + NOTI[NOTI.index('  - name'):].replace('PulseNoti', 'OtherNoti').replace('id: 7', 'id: 8'),
        }
        for diagnostic, source in invalid.items():
            with self.subTest(diagnostic=diagnostic):
                self.source.write_text(source, encoding='utf-8')
                result = self.generate()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic.strip(), result.stderr)
                self.assertEqual(baseline, self.snapshot())

    def test_duplicates_and_windows_output_name_collisions(self):
        for filename, text, diagnostic in (
            ('Extra.yaml', NOTI.replace('PulseNoti', 'OtherNoti'), 'duplicate packet id'),
            ('Extra.yaml', NOTI.replace('id: 7', 'id: 8'), 'duplicate packet name'),
            ('SystemPacketAll.yaml', NOTI, 'output name collision'),
            ('COM1.yaml', NOTI, 'invalid schema filename'),
            ('Not-Safe.yaml', NOTI, 'invalid schema filename'),
        ):
            with self.subTest(filename=filename, diagnostic=diagnostic):
                other = self.source.with_name(filename)
                other.write_text(text, encoding='utf-8')
                result = self.generate()
                other.unlink()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)
                self.assertFalse(self.common.exists())

    def test_schema_removal_deletes_only_manifest_owned_output(self):
        self.assert_generated(self.generate())
        stale = self.common / 'System/Pulse.g.h'
        manual = stale.with_name('Manual.g.h')
        manual.write_text('handwritten')
        self.source.rename(self.source.with_name('Renamed.yaml'))
        self.assert_generated(self.generate())
        self.assertFalse(stale.exists())
        self.assertEqual(manual.read_text(), 'handwritten')
        (self.common / 'System/Renamed.g.h').unlink()
        self.assert_generated(self.generate())
        self.assertTrue((self.common / 'System/Renamed.g.h').is_file())

    def test_case_only_schema_rename_replaces_manifest_entry(self):
        self.assert_generated(self.generate())
        interim = self.source.with_name('Interim.yaml')
        self.source.rename(interim)
        interim.rename(self.source.with_name('pulse.yaml'))
        self.assert_generated(self.generate())
        self.assertEqual(sorted(p.name for p in (self.common / 'System').glob('*.g.h')),
                         ['SystemPacketAll.g.h', 'pulse.g.h'])

    def test_refuses_output_overlap_and_unmanaged_target(self):
        result = self.generate(client=self.common / 'nested')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('overlap', result.stderr)
        self.assertFalse(self.common.exists())
        target = self.client / 'CChatNetClient.g.h'
        target.parent.mkdir()
        target.write_text('handwritten')
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('unmanaged', result.stderr)
        self.assertFalse(self.common.exists())
        self.assertEqual('handwritten', target.read_text())

    def test_tampered_manifest_cannot_delete_manual_or_escape_root(self):
        self.assert_generated(self.generate())
        manifest, = self.common.glob('*.json')
        outside = self.root / 'Outside.g.h'
        outside.write_text('outside')
        data = json.loads(manifest.read_text())
        data['files']['../Outside.g.h'] = '0' * 64
        manifest.write_text(json.dumps(data))
        before = self.snapshot()
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('manifest', result.stderr)
        self.assertEqual(before, self.snapshot())
        self.assertEqual('outside', outside.read_text())

    def test_managed_file_replaced_with_handwritten_content_is_preserved(self):
        self.assert_generated(self.generate())
        replaced = self.common / 'System/Pulse.g.h'
        replaced.write_text('handwritten')
        self.source.rename(self.source.with_name('Renamed.yaml'))
        before = self.snapshot()
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('modified generated output', result.stderr)
        self.assertEqual(before, self.snapshot())

    def test_client_manifest_does_not_claim_handwritten_files(self):
        self.assert_generated(self.generate())
        manual = self.client / 'Manual.g.h'
        data = b'// handwritten\n'
        manual.write_bytes(data)
        manifest = self.client / '.packet-generator.json'
        record = json.loads(manifest.read_text(encoding='utf-8'))
        record['files'][manual.name] = hashlib.sha256(data).hexdigest()
        manifest.write_text(json.dumps(record), encoding='utf-8')
        before = self.snapshot()
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('modified generated output', result.stderr)
        self.assertEqual(before, self.snapshot())

    def test_git_crlf_checkout_does_not_invalidate_manifest(self):
        self.assert_generated(self.generate())
        output = self.common / 'System/Pulse.g.h'
        output.write_bytes(output.read_bytes().replace(b'\n', b'\r\n'))
        before = self.snapshot()
        self.assert_generated(self.generate())
        self.assertEqual(before, self.snapshot())


if __name__ == '__main__':
    unittest.main()
