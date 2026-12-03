import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / 'Tools/DBGenerator'
SCHEMA = 'GameDB/Player/Character.yaml'
HEADER = 'Server/GameDB/Player/SDbCharacter.h'
CONVERSIONS = 'Server/DbPacketConversions.h'
PACKET_SCHEMA = 'Common/Packet/Game/Schema/Player/CharacterData.yaml'


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix='db generator ')
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.tool = self.root / 'Tools/DBGenerator'
        self.tool.mkdir(parents=True)
        self.cli = self.tool / 'GenerateDb.py'
        self.database = self.root / 'Database'
        self.source = self.database / 'YamlSchema' / SCHEMA
        self.source.parent.mkdir(parents=True)
        self.schema = (ROOT / 'Database/YamlSchema' / SCHEMA).read_bytes()
        self.source.write_bytes(self.schema)
        self.output = self.database / 'Generated' / HEADER
        shutil.copyfile(TOOL / self.cli.name, self.cli)

    def generate(self, schema=SCHEMA, *options):
        args = [] if schema is None else [schema]
        return subprocess.run([sys.executable, '-B', str(self.cli), *args, *options], cwd=self.root,
                              capture_output=True, text=True, encoding='utf-8')

    def verify_success(self):
        result = self.generate()
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.output.read_bytes()

    def test_default_generates_one_storage_include_header_without_packet_schemas(self):
        self.assertEqual(self.generate(None).returncode, 0)
        root = self.database / 'Generated/Server'
        header = root / 'IncludeDbAll.h'
        expected = ROOT / 'Database/Generated/Server/IncludeDbAll.h'
        self.assertEqual(header.read_bytes(), expected.read_bytes())
        self.assertIn(b'#include <memory>\n', header.read_bytes())
        other = self.database / 'YamlSchema/AccountDB/Player/Account.yaml'
        other.parent.mkdir(parents=True)
        other.write_bytes(self.schema.split(b'\nprojection:', 1)[0].replace(b'SDbCharacter', b'SDbAccount') + b'\n')
        result = self.generate(None)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual([line for line in header.read_bytes().splitlines() if line.startswith(b'#include "')], [
            b'#include "AccountDB/Player/SDbAccount.h"', b'#include "GameDB/Player/SDbCharacter.h"'])
        self.assertEqual({p.relative_to(root).as_posix() for p in root.rglob('*.h')},
                         {'IncludeDbAll.h', 'AccountDB/Player/SDbAccount.h', 'GameDB/Player/SDbCharacter.h'})
        original = header.read_bytes()
        self.assertEqual(self.generate(None).returncode, 0)
        self.assertEqual(header.read_bytes(), original)

    def test_closed_stdout_does_not_turn_published_headers_into_failure(self):
        self.assertEqual(self.generate(None).returncode, 0)
        self.source.write_bytes(self.schema.replace(b'm_accountId', b'm_ownerId'))
        reader, writer = os.pipe()
        os.close(reader)
        with os.fdopen(writer, 'wb') as closed_pipe:
            result = subprocess.run([sys.executable, '-B', str(self.cli)], cwd=self.root,
                                    stdout=closed_pipe, stderr=subprocess.PIPE, text=True, encoding='utf-8')
        self.assertIn(b'm_ownerId', self.output.read_bytes())
        self.assertEqual(result.returncode, 0, result.stderr)

    @unittest.skipUnless(os.name == 'nt', 'Windows file replacement semantics')
    def test_default_restores_earlier_headers_when_include_all_cannot_be_replaced(self):
        self.assertEqual(self.generate(None).returncode, 0)
        root = self.database / 'Generated/Server'
        include_all = root / 'IncludeDbAll.h'
        before = {p: p.read_bytes() for p in root.rglob('*') if p.is_file()}
        self.source.write_bytes(self.schema.replace(b'm_accountId', b'm_ownerId'))
        other = self.database / 'YamlSchema/AccountDB/Player/Account.yaml'
        other.parent.mkdir(parents=True)
        other.write_bytes(self.schema.replace(b'SDbCharacter', b'SDbAccount'))
        include_all.chmod(stat.S_IREAD)
        try:
            result = self.generate(None)
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn('IncludeDbAll.h', result.stderr)
            self.assertNotIn('rollback failed', result.stderr)
            self.assertFalse((root / 'AccountDB').exists())
            self.assertEqual({p: p.read_bytes() for p in root.rglob('*') if p.is_file()}, before)
        finally:
            include_all.chmod(stat.S_IWRITE)
        self.assertEqual(self.generate(None).returncode, 0)
        self.assertIn(b'm_ownerId', self.output.read_bytes())
        self.assertIn(b'SDbAccount.h', include_all.read_bytes())

    def test_multiple_projections_share_one_header_and_invalid_mapping_preserves_it(self):
        _, storage, packet = self.prepare_projection()
        other = self.source.with_name('Pet.yaml')
        other_schema = storage.replace(b'SDbCharacter', b'SDbPet').replace(b'CharacterData.yaml', b'PetData.yaml')
        other.write_bytes(other_schema)
        packet.with_name('PetData.yaml').write_bytes(packet.read_bytes().replace(b'CharacterData', b'PetData'))
        result = self.generate(None, '--projection')
        self.assertEqual(result.returncode, 0, result.stderr)
        root = self.database / 'Generated/Server'
        header = root / 'DbPacketConversions.h'
        before = header.read_bytes()
        self.assertIn(b'ToCharacterData(', before)
        self.assertIn(b'ToPetData(', before)
        self.assertEqual(list(root.rglob('*.h')), [header])
        other.write_bytes(other_schema.replace(b'null_to: 0', b'null_to: false'))
        result = self.generate(None, '--projection')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Pet.yaml', result.stderr)
        self.assertEqual(header.read_bytes(), before)

    def test_schema_produces_server_header_and_regenerates_identical_bytes(self):
        original = self.verify_success()
        self.assertEqual(original, (ROOT / 'Database/Generated' / HEADER).read_bytes())
        self.assertIn(b'namespace Database::GameDB::Player\n', original)
        self.assertIn(b'struct SDbCharacter\n', original)
        self.assertIn(b'using SDbCharacterUPtr = std::unique_ptr<SDbCharacter>;', original)
        self.assertIn(b'using SDbCharacterPtr = std::shared_ptr<SDbCharacter>;', original)
        self.assertIn(b'using SDbCharacterWPtr = std::weak_ptr<SDbCharacter>;', original)
        self.assertNotIn(b'#include', original)
        self.assertEqual(self.verify_success(), original)
        self.assertEqual(self.source.read_bytes(), self.schema)
        self.assertEqual([p.relative_to(self.database / 'Generated').as_posix()
                          for p in (self.database / 'Generated').rglob('*') if p.is_file()], [HEADER])

    def prepare_projection(self):
        packet = self.root / PACKET_SCHEMA
        packet.parent.mkdir(parents=True)
        shutil.copyfile(ROOT / PACKET_SCHEMA, packet)
        module = self.root / 'Tools/PacketGenerator/PacketStructSchema.py'
        module.parent.mkdir(parents=True)
        shutil.copyfile(ROOT / 'Tools/PacketGenerator/PacketStructSchema.py', module)
        return self.database / 'Generated' / CONVERSIONS, self.schema, packet

    def test_projection_uses_only_declared_fields_and_leaves_storage_header_alone(self):
        original = self.verify_success()
        header, storage, packet = self.prepare_projection()
        public = packet.read_bytes()
        last = None
        for _ in range(2):
            result = self.generate(None, '--projection')
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(self.output.read_bytes(), original)
            self.assertEqual(self.source.read_bytes(), storage)
            self.assertEqual(packet.read_bytes(), public)
            current = (header.read_bytes(), header.stat().st_mtime_ns)
            if last is not None:
                self.assertEqual(current, last)
            last = current
        result = header.read_bytes()
        expected = ROOT / 'Database/Generated' / CONVERSIONS
        self.assertEqual(result, expected.read_bytes())
        self.assertIn(b'::Game::SCharacterData ToCharacterData(const SDbCharacter &record) noexcept', result)
        self.assertIn(b'data.m_characterId = record.m_characterId;', result)
        self.assertIn(b'data.m_lastLogoutMap = record.m_lastLogoutMap.value_or(0);', result)
        self.assertNotIn(b'm_accountId', result)

    def test_projection_rejects_invalid_inputs_without_touching_existing_outputs(self):
        original = self.verify_success()
        header, storage, packet = self.prepare_projection()
        public = packet.read_bytes()
        self.assertEqual(self.generate(None, '--projection').returncode, 0)
        previous = (header.read_bytes(), header.stat().st_mtime_ns)
        cases = (
            ('unknown storage column', storage.replace(b'column: character_id', b'column: absent'), public),
            ('unknown public field', storage.replace(b'field: character_id}', b'field: absent}'), public),
            ('duplicate column or public field', storage + b'    - {column: account_id, field: character_id}\n', public),
            ('missing public field', storage[:storage.rindex(b'    - ')], public),
            ('type mismatch', storage, public.replace(b'type: uint64', b'type: int64')),
            ('requires null_to: 0', storage.replace(b', null_to: 0', b''), public),
            ('requires null_to: 0', storage.replace(b'null_to: 0', b'null_to: false'), public),
            ('requires a nullable column', storage.replace(b'field: character_id}', b'field: character_id, null_to: 0}'), public),
            ('expected struct CharacterData', storage, public.replace(b'CharacterData', b'OtherData')),
            ('struct namespace', storage, public.replace(b'namespace: Game', b'namespace: Other')),
            ('expected <Protocol>', storage.replace(b'Game/Player/', b'../Player/'), public),
            ('duplicate YAML key', storage, public.replace(b'  fields:', b'  name: CharacterData\n  fields:')),
        )
        for diagnostic, modified_storage, modified_public in cases:
            with self.subTest(diagnostic=diagnostic):
                self.source.write_bytes(modified_storage)
                packet.write_bytes(modified_public)
                result = self.generate(None, '--projection')
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual((header.read_bytes(), header.stat().st_mtime_ns), previous)
                self.assertEqual(self.output.read_bytes(), original)
                self.assertEqual({p for p in header.parent.rglob('*') if p.is_file()}, {header, self.output})

    def test_projection_does_not_change_for_unmapped_storage_field(self):
        header, storage, _ = self.prepare_projection()
        self.assertEqual(self.generate(None, '--projection').returncode, 0)
        previous = header.read_bytes()
        self.source.write_bytes(storage.replace(b'primary_key:',
            b'  - {name: internal_rank, field: m_internalRank, cpp_type: uint32, mysql_type: INT UNSIGNED, nullable: false}\n'
            b'primary_key:'))
        self.assertEqual(self.generate(None, '--projection').returncode, 0)
        self.assertEqual(header.read_bytes(), previous)
        self.assertFalse(self.output.exists())

    def test_name_comes_from_record_and_account_db_stays_separate(self):
        account = self.database / 'YamlSchema/AccountDB/Player/Character.yaml'
        account.parent.mkdir(parents=True)
        account.write_bytes(self.schema.replace(b'SDbCharacter', b'SDbAccountFixture'))
        before = self.verify_success()
        result = self.generate('AccountDB/Player/Character.yaml')
        self.assertEqual(result.returncode, 0, result.stderr)
        header = self.database / 'Generated/Server/AccountDB/Player/SDbAccountFixture.h'
        self.assertIn(b'namespace Database::AccountDB::Player', header.read_bytes())
        self.assertIn(b'struct SDbAccountFixture', header.read_bytes())
        self.assertIn(b'using SDbAccountFixtureUPtr = std::unique_ptr<SDbAccountFixture>;', header.read_bytes())
        self.assertIn(b'using SDbAccountFixturePtr = std::shared_ptr<SDbAccountFixture>;', header.read_bytes())
        self.assertIn(b'using SDbAccountFixtureWPtr = std::weak_ptr<SDbAccountFixture>;', header.read_bytes())
        self.assertEqual(self.output.read_bytes(), before)

    def test_valid_edit_replaces_owned_header(self):
        before = self.verify_success()
        self.source.write_bytes(self.schema.replace(b'm_accountId', b'm_ownerId'))
        after = self.verify_success()
        self.assertNotEqual(before, after)
        self.assertIn(b'm_ownerId', after)
        self.assertNotIn(b'm_accountId', after)

    def test_signed_int64_column_requires_signed_bigint(self):
        prefix = b'  - {name: signed_value, field: m_signedValue, cpp_type: int64, mysql_type: '
        valid = self.schema.replace(b'primary_key:', prefix + b'BIGINT, nullable: false}\nprimary_key:')
        self.source.write_bytes(valid)
        header = self.verify_success()
        self.assertIn(b'std::int64_t m_signedValue{};', header)
        self.source.write_bytes(valid.replace(prefix + b'BIGINT', prefix + b'BIGINT UNSIGNED'))
        result = self.generate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('(signed_value).mysql_type: range mismatch; expected BIGINT', result.stderr)
        self.assertEqual(self.output.read_bytes(), header)

    def test_extended_types_generate_matching_cpp_types(self):
        columns = (
            (b'int8', b'TINYINT', b'std::int8_t'), (b'uint8', b'TINYINT UNSIGNED', b'std::uint8_t'),
            (b'int16', b'SMALLINT', b'std::int16_t'), (b'uint16', b'SMALLINT UNSIGNED', b'std::uint16_t'),
            (b'int32', b'INT', b'std::int32_t'), (b'bool', b'TINYINT(1)', b'bool'),
            (b'float', b'FLOAT', b'float'), (b'double', b'DOUBLE', b'double'),
            (b'wstring', b'VARCHAR(1)', b'std::wstring'), (b'wstring', b'VARCHAR(16383)', b'std::wstring'),
            (b'datetime', b'DATETIME(0)', b'std::chrono::sys_time<std::chrono::seconds>'),
            (b'datetime', b'DATETIME(3)', b'std::chrono::sys_time<std::chrono::milliseconds>'),
            (b'datetime', b'DATETIME(6)', b'std::chrono::sys_time<std::chrono::microseconds>'),
        )
        lines, expected = b'', []
        for index, (cpp_type, mysql_type, generated) in enumerate(columns):
            lines += (b'  - {name: extra_%d, field: m_extra%d, cpp_type: %s, mysql_type: "%s", nullable: false}\n'
                      % (index, index, cpp_type, mysql_type))
            lines += (b'  - {name: optional_%d, field: m_optional%d, cpp_type: %s, mysql_type: "%s", nullable: true, '
                      b'default: null}\n' % (index, index, cpp_type, mysql_type))
            expected += [b'\t%s m_extra%d{};' % (generated, index), b'\tstd::optional<%s> m_optional%d{};' % (generated, index)]
        self.source.write_bytes(self.schema.replace(b'primary_key:', lines + b'primary_key:'))
        header = self.verify_success().splitlines()
        for line in expected:
            self.assertIn(line, header)
        self.assertNotIn(b'#include', b'\n'.join(header))

    def test_datetime_columns_accept_current_timestamp_defaults(self):
        header = self.verify_success()
        self.assertIn(b'\tstd::chrono::sys_time<std::chrono::milliseconds> m_createDt{};', header)
        self.assertIn(b'\tstd::chrono::sys_time<std::chrono::milliseconds> m_updateDt{};', header)
        self.assertIn(b'\tstd::wstring m_nickname{};', header)

    def test_unique_keys_do_not_change_the_storage_header(self):
        with_keys = self.verify_success()
        start = self.schema.index(b'unique_keys:')
        end = self.schema.index(b'projection:')
        self.source.write_bytes(self.schema[:start] + self.schema[end:])
        self.assertEqual(self.verify_success(), with_keys)
        composite = self.schema.replace(b'columns: [nickname] }',
                                        b'columns: [nickname] }\n  - { name: uk_account_nickname, columns: [account_id, nickname] }')
        self.source.write_bytes(composite)
        self.assertEqual(self.verify_success(), with_keys)

    def test_invalid_extended_columns_and_unique_keys_preserve_previous_output(self):
        before = self.verify_success()
        mtime = self.output.stat().st_mtime_ns
        extra = b'  - {name: extra, field: m_extra, cpp_type: %s, mysql_type: "%s", nullable: false%s}\nprimary_key:'
        unique = b'unique_keys:\n  - { name: uk_characters_nickname, columns: [nickname] }'
        cases = (
            (b'primary_key:', extra % (b'int32', b'INT UNSIGNED', b''), 'range mismatch; expected INT'),
            (b'primary_key:', extra % (b'bool', b'TINYINT', b''), 'type mismatch; expected TINYINT(1)'),
            (b'primary_key:', extra % (b'float', b'DOUBLE', b''), 'type mismatch; expected FLOAT'),
            (b'primary_key:', extra % (b'float', b'FLOAT(7,2)', b''), 'type mismatch; expected FLOAT'),
            (b'primary_key:', extra % (b'wstring', b'VARCHAR(0)', b''), 'VARCHAR(n)'),
            (b'primary_key:', extra % (b'wstring', b'VARCHAR(16384)', b''), 'VARCHAR(n)'),
            (b'primary_key:', extra % (b'wstring', b'VARCHAR(020)', b''), 'VARCHAR(n)'),
            (b'primary_key:', extra % (b'wstring', b'BIGINT', b''), 'VARCHAR(n)'),
            (b'primary_key:', extra % (b'datetime', b'DATETIME(2)', b''), 'DATETIME(0), DATETIME(3) or DATETIME(6)'),
            (b'primary_key:', extra % (b'datetime', b'DATETIME(7)', b''), 'DATETIME(0), DATETIME(3) or DATETIME(6)'),
            (b'primary_key:', extra % (b'datetime', b'DATETIME', b''), 'DATETIME(0), DATETIME(3) or DATETIME(6)'),
            (b'primary_key:', extra % (b'int64', b'BIGINT', b', default: current_timestamp'), 'requires a datetime column'),
            (b'primary_key:', extra % (b'datetime', b'DATETIME(3)', b', default: now'), 'use current_timestamp'),
            (b'primary_key:', extra % (b'datetime', b'DATETIME(3)', b', on_update: current_timestamp'), 'on_update: requires'),
            (b'primary_key:', extra % (b'datetime', b'DATETIME(3)', b', default: current_timestamp, on_update: now'),
             'on_update: expected current_timestamp'),
            (b'[character_id]', b'[nickname]', 'primary_key'),
            (b'[character_id]', b'[create_dt]', 'primary_key'),
            (unique, b'unique_keys: []', 'unique_keys: expected a nonempty list'),
            (b'columns: [nickname]', b'columns: []', 'expected a nonempty list'),
            (b'columns: [nickname]', b'columns: [absent]', 'unknown column'),
            (b'columns: [nickname]', b'columns: [nickname, nickname]', 'duplicate column'),
            (b'columns: [nickname]', b'columns: [character_id]', 'same columns as the primary key'),
            (b'columns: [nickname]', b'columns: [create_dt]', 'cannot be part of a unique key'),
            (b'name: uk_characters_nickname', b'name: Bad-Name', 'name: invalid name'),
            (unique, unique + b'\n  - { name: uk_characters_nickname, columns: [account_id] }', 'duplicate unique key name'),
            (unique, unique + b'\n  - { name: uk_other, columns: [nickname] }', 'same columns as the primary key or another'),
            (unique, unique.replace(b'columns:', b'extra: 1, columns:'), 'unknown key'),
        )
        for old, new, diagnostic in cases:
            with self.subTest(diagnostic=diagnostic, replacement=new):
                self.assertEqual(self.schema.count(old), 1)
                self.source.write_bytes(self.schema.replace(old, new).replace(b'm_lastLogoutMap', b'm_changedMap'))
                result = self.generate()
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual((self.output.read_bytes(), self.output.stat().st_mtime_ns), (before, mtime))

    def test_crlf_header_remains_owned_and_regenerates_as_lf(self):
        before = self.verify_success()
        self.output.write_bytes(before.replace(b'\n', b'\r\n'))
        self.assertEqual(self.verify_success(), before)

    @unittest.skipUnless(os.name == 'nt', 'Windows file replacement semantics')
    def test_read_only_output_is_preserved_when_replace_fails(self):
        before = self.verify_success()
        self.source.write_bytes(self.schema.replace(b'm_accountId', b'm_ownerId'))
        self.output.chmod(stat.S_IREAD)
        try:
            result = self.generate()
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertEqual(self.output.read_bytes(), before)
            self.assertEqual(list(self.output.parent.iterdir()), [self.output])
        finally:
            self.output.chmod(stat.S_IWRITE)
        self.assertIn(b'm_ownerId', self.verify_success())

    def test_invalid_schema_preserves_previous_output(self):
        before = self.verify_success()
        stat = self.output.stat().st_mtime_ns
        cases = (
            (b'record: SDbCharacter', b'record: SDbCharacter\nrecord: SDbOther', 'duplicate YAML key'),
            (b'table: characters', b'table: characters\nextra: invalid', 'unknown key'),
            (b'record: SDbCharacter', b'record: SDb../Bad', 'record'),
            (b'record: SDbCharacter', b'record: SDbCharacterPtr', 'reserved pointer suffix'),
            (b'record: SDbCharacter', b'record: SDbCharacterUPtr', 'reserved pointer suffix'),
            (b'record: SDbCharacter', b'record: SDbCharacterWPtr', 'reserved pointer suffix'),
            (b'field: m_accountId', b'field: m_characterId', 'duplicate field'),
            (b'name: account_id', b'name: character_id', 'duplicate column'),
            (b'cpp_type: uint32', b'cpp_type: string', 'cpp_type'),
            (b'mysql_type: "INT UNSIGNED"', b'mysql_type: "BIGINT UNSIGNED"', 'range mismatch'),
            (b'nullable: true', b'nullable: 1', 'nullable'),
            (b', nullable: true', b'', 'nullable'),
            (b'[character_id]', b'[missing_id]', 'primary_key'),
            (b'[character_id]', b'[last_logout_map]', 'primary_key'),
            (b'default: null', b'default: 0', 'default'),
            (b'engine: InnoDB', b'engine: bogus', 'options'),
            (b'table: characters', b'table: &table characters', 'YAML anchors'),
        )
        for old, new, diagnostic in cases:
            with self.subTest(diagnostic=diagnostic, replacement=new):
                # 잘못된 입력의 다른 필드도 바꿔 부분 반영 여부를 확인한다.
                self.source.write_bytes(self.schema.replace(old, new).replace(b'm_lastLogoutMap', b'm_changedMap'))
                result = self.generate()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)
                self.assertIn('Character.yaml', result.stderr)
                self.assertEqual((self.output.read_bytes(), self.output.stat().st_mtime_ns), (before, stat))
                self.assertEqual(list(self.output.parent.iterdir()), [self.output])

    def test_invalid_input_creates_no_output(self):
        self.source.write_bytes(b'record: [unterminated\n')
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Character.yaml', result.stderr)
        self.assertFalse((self.database / 'Generated').exists())

    def test_selector_cannot_escape_or_use_invalid_directory_names(self):
        before = self.verify_success()
        for selector in ('../GameDB/Player/Character.yaml', 'GameDB/Con/Character.yaml',
                         'C:/GameDB/Player/Character.yaml', 'GameDB/Player/Character.h'):
            with self.subTest(selector=selector):
                result = self.generate(selector)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('schema path', result.stderr)
                self.assertEqual(self.output.read_bytes(), before)

    @unittest.skipUnless(os.name == 'nt', 'Windows normally resolves case aliases')
    def test_case_alias_cannot_generate_different_namespace(self):
        for selector in ('Gamedb/Player/Character.yaml', 'GameDB/Player/character.yaml'):
            with self.subTest(selector=selector):
                result = self.generate(selector)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('schema path', result.stderr)
                self.assertFalse((self.database / 'Generated').exists())
        self.verify_success()

    def test_output_cannot_be_overwritten_by_another_schema(self):
        before = self.verify_success()
        other = self.source.with_name('Other.yaml')
        for record in (b'SDbCharacter', b'SDbCHARACTER'):
            with self.subTest(record=record):
                other.write_bytes(self.schema.replace(b'SDbCharacter', record).replace(b'm_accountId', b'm_ownerId'))
                result = self.generate('GameDB/Player/Other.yaml')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('output collision', result.stderr)
                self.assertEqual(self.output.read_bytes(), before)
                self.assertEqual(list(self.output.parent.iterdir()), [self.output])

    def test_unowned_header_is_not_overwritten(self):
        self.output.parent.mkdir(parents=True)
        handwritten = b'// handwritten header\n'
        self.output.write_bytes(handwritten)
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('output collision', result.stderr)
        self.assertEqual(self.output.read_bytes(), handwritten)

    @unittest.skipUnless(os.name == 'nt', 'BAT requires Windows')
    def test_batch_uses_default_schema_and_reports_failure(self):
        batch = self.tool / 'GenerateDb.bat'
        shutil.copyfile(TOOL / batch.name, batch)
        env = dict(os.environ, DB_GENERATOR_PYTHON=sys.executable)
        for args, code in ((' "" "" extra', 2), (' ""', 1), ('', 0),
                           (' GameDB/Player/Missing.yaml', 1), (' a b', 2)):
            with self.subTest(args=args):
                result = subprocess.run(f'cmd.exe /d /c ""{batch}"{args}"', cwd=self.root, env=env,
                                        capture_output=True, text=True, encoding='utf-8')
                self.assertEqual(result.returncode, code, result.stdout + result.stderr)
                self.assertEqual(self.output.is_file(), args in ('', ' GameDB/Player/Missing.yaml', ' a b'))


if __name__ == '__main__':
    unittest.main()
