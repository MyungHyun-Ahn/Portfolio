"""Jenkins의 Run_GameServer가 실행 폴더를 준비하는 부분을 이 PC에서 돌려 본다. 서버는 켜지 않는다.

Run_GameServer는 필드 정원과 맵당 몬스터 수를 .sdat 표에 직접 써넣는다. 표의 서버 열이나 설정의 이름을 바꾸면 이 부분도 고쳐야 하는데,
Jenkins에서만 돌아 부하 시험을 시작할 때에야 알게 된다. 여기서는 같은 값으로 고친 CSV를 생성기에 넣어 나온 표와 바이트까지 같은지 본다.
"""
from collections import Counter
import csv
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'Tests/GameServer'))
from scenes import GENERATOR
from test_login import GAME_DATA_TABLES

JENKINSFILE = ROOT / 'Infra/Jenkins/GameServer/Run_GameServer.Jenkinsfile'
CSV, DATA = ROOT / 'GameData/Csv', ROOT / 'GameData/Generated/Data/Server'
RELEASE_ROOT, RELEASE = "'C:/MMO/GameServer'", '260101-000000-GameServer'
# 준비를 마치고 서버를 켜기 시작하는 줄
START_OF_SERVER = "$supervisor = Join-Path $run 'run-server.ps1'"
SCALE = 11


def read_jenkinsfile(release_root):
    """(서버를 켜기 전까지의 PowerShell, 파라미터의 기본값)"""
    text = JENKINSFILE.read_text(encoding='utf-8')
    script = re.search(r"powershell '''\n(.*?)\n'''", text, re.S)[1]
    # Groovy가 먼저 푸는 역슬래시를 똑같이 푼다.
    script = re.sub(r'\\(.)', lambda match: {'t': '\t', 'n': '\n', 'r': '\r'}.get(match[1], match[1]), script)
    assert script.count(RELEASE_ROOT) == 1 and script.count(START_OF_SERVER) == 1
    defaults = dict(re.findall(r"string\(name: '(\w+)', defaultValue: '([^']*)'", text))
    defaults |= dict(re.findall(r"choice\(name: '(\w+)', choices: \['(\w+)'", text))
    return script.replace(RELEASE_ROOT, f"'{release_root.as_posix()}'").split(START_OF_SERVER)[0], defaults


def read_rows(table, folder=CSV):
    with (folder / f'{table}.csv').open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    return rows, [dict(zip(fields, row)) for row in rows if row[0] == '' and any(row)]


def change_rows(table, folder, change):
    """표의 행마다 change(열 이름 → 값)를 부르고 다시 쓴다."""
    rows, values = read_rows(table, folder)
    for row in values:
        change(row)
    with (folder / f'{table}.csv').open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows([row for row in rows if row[0] != ''] + [list(row.values()) for row in values])


def monsters_on_each_map():
    """맵마다 배치된 몬스터 수. 모든 맵이 같아야 Run_GameServer가 배수로 늘릴 수 있다."""
    in_group, on_map = Counter(), Counter()
    for row in read_rows('SpawnGroupMonster')[1]:
        in_group[row['SpawnGroupId']] += int(row['Count'])
    group_of = {row['SpawnerId']: row['SpawnGroupId'] for row in read_rows('Spawner')[1]}
    map_of = {row['PlacementId']: row['MapId'] for row in read_rows('MapPlacement')[1]}
    for row in read_rows('MapSpawnerPlacement')[1]:
        on_map[map_of[row['PlacementId']]] += in_group[group_of[row['SpawnerId']]]
    return set(on_map.values())


def differences(folder, other):
    """내용이 다르거나 한쪽에만 있는 파일"""
    files = {path.relative_to(root).as_posix() for root in (folder, other) for path in root.rglob('*') if path.is_file()}
    return {name for name in files if not (folder / name).is_file() or not (other / name).is_file() or (folder / name).read_bytes() != (other / name).read_bytes()}


class RunFolderTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(prefix='run-game-server-')
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        release = self.folder / 'releases' / RELEASE
        shutil.copytree(DATA, release / 'Data/Server')
        shutil.copy2(ROOT / 'Server/GameServer/Config.conf', release)
        for name in ('GameServer.exe', 'GameServer.pdb', 'version.txt'):
            (release / name).touch()

    def prepare(self, **parameters):
        """Jenkins처럼 파라미터를 환경 변수로 주고 돌린다."""
        script, defaults = read_jenkinsfile(self.folder / 'releases')
        (self.folder / 'run.ps1').write_text(script, encoding='utf-8-sig')
        with socket.socket() as probe:
            probe.bind(('127.0.0.1', 0))
            self.port = probe.getsockname()[1]
        environment = {**os.environ, **defaults, 'IP': '127.0.0.1', 'PORT': str(self.port), 'WORKSPACE': str(self.folder), 'BUILD_NUMBER': '1',
                       **{name: str(value) for name, value in parameters.items()}}
        result = subprocess.run(['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(self.folder / 'run.ps1')],
                                env=environment, capture_output=True, text=True, errors='replace', timeout=60)
        return result, self.folder / 'server-1'

    def test_changed_tables_equal_generated_ones(self):
        deployed, = monsters_on_each_map()
        result, run = self.prepare(FIELD_MAX_USER_COUNT=5000, MONSTERS_PER_MAP=deployed * SCALE)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(differences(run / 'Data/Server', DATA), {'World/Map.sdat', 'Spawner/SpawnGroupMonster.sdat'})

        source = self.folder / 'Csv'
        shutil.copytree(CSV, source)
        change_rows('Map', source, lambda row: row['MapType'] == 'Field' and row.update(MaxUserCount=5000))
        change_rows('SpawnGroupMonster', source, lambda row: row.update(Count=int(row['Count']) * SCALE))
        subprocess.run([str(GENERATOR), '--emit', str(source), str(self.folder / 'Generated'), *GAME_DATA_TABLES], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        self.assertEqual(differences(run / 'Data/Server', self.folder / 'Generated/Data/Server'), set())

    def test_zero_keeps_the_release_and_settings_reach_the_config(self):
        result, run = self.prepare(CONTENTS_WORKER_COUNT=7)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(differences(run / 'Data/Server', DATA), set())
        config = (run / 'Config.conf').read_text(encoding='utf-16')
        self.assertRegex(config, rf'- PORT = {self.port};')
        self.assertRegex(config, r'- CONTENTS_WORKER_COUNT = 7;')

    def test_count_that_is_no_multiple_is_refused(self):
        deployed, = monsters_on_each_map()
        result, _ = self.prepare(MONSTERS_PER_MAP=deployed + 1)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('must be a multiple', result.stderr)


if __name__ == '__main__':
    unittest.main()
