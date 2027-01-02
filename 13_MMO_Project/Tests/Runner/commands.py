"""명령 하나로 돌리는 시험. 서버와 더미의 장면(Tests/GameServer/test_*.py)을 뺀 나머지 전부다.

실행한 함수를 기록하지 않으므로 파일로 고른다. 마지막으로 통과한 뒤 입력이나 여기 적은 명령이 바뀌었으면 다시 돌린다. 종료 코드가 0이면 통과다.
새 시험은 COMMANDS에 한 줄을 더한다. 화면에 보일 이름과 폴더는 TestManager에서 정한다(Tests/tests.json).
"""
import ast
import functools
import sys
from typing import NamedTuple

from build import DEFAULT_COMPILER, DUMMY, GENERATOR, NATIVE_CLIENT, RELEASE, SERVER, UNREAL, UNREAL_COMPILER
from choose import ROOT
from inputs import NOT_INPUT, is_under


@functools.cache
def imported_by(places):
    """적어 둔 Python 파일이 import하는 시험 파일. 그 파일이 import하는 것도 따라간다."""
    found, todo = set(), [ROOT / place for place in places if place.endswith('.py') and (ROOT / place).is_file()]
    while todo:
        file = todo.pop()
        for node in ast.walk(ast.parse(file.read_text(encoding='utf-8-sig'))):
            names = [node.module] if isinstance(node, ast.ImportFrom) else [name.name for name in node.names] if isinstance(node, ast.Import) else []
            # 다른 폴더의 시험도 Tests/GameServer의 것을 가져다 쓴다.
            new = {folder / f'{name}.py' for folder in (file.parent, ROOT / 'Tests/GameServer') for name in names} - found
            todo += (existing := [path for path in new if path.is_file()])
            found.update(existing)
    return {path.relative_to(ROOT).as_posix() for path in found}


class Command(NamedTuple):
    file: str                       # 시험 코드
    run: tuple                      # 명령. 이 시험의 작업 폴더에서 돈다. {configuration}은 Debug나 Release가 된다.
    inputs: tuple                   # 바뀌면 다시 돌릴 파일. 시험 코드(file)와 그것이 import하는 파일은 적지 않아도 들어간다.
    needs: tuple = ()               # 먼저 빌드할 것(build.py)
    lane: str = ''                  # 함께 도는 수를 줄일 시험끼리 같은 이름을 쓴다(run.py의 LANES).
    limit_seconds: int = 180
    compiler: str = ''              # cl.exe를 직접 부르면 어느 것을 쓸지(build.py)
    environment: dict = {}          # 더 넣을 환경 변수
    is_slow: bool = False           # 오래 걸린다. 고칠 때마다 돌리지 않고 커밋하기 전에(--all), 입력이 바뀌었을 때만 돌린다.

    def reads(self, path):
        places, is_built = (self.file, *self.inputs), bool(self.needs or self.compiler)
        return (is_under(path, places) or path in imported_by(places) or is_built and path == BUILD_METHOD) and not path.endswith(NOT_INPUT)

    def parts(self):
        """돌리는 방법. 입력이 그대로여도 이것이 바뀌면 다시 돌린다. 입력을 더 적은 것은 reads가 보고, 함께 도는 수는 결과와 상관없다."""
        # 화면과 명령줄은 다른 Python으로 돌 수 있다.
        return {'명령': ' '.join(self.run).replace(sys.executable, 'python'), '환경 변수': repr(self.environment),
                '컴파일러': self.compiler, '빌드': ' '.join(self.needs), '제한 시간': self.limit_seconds}

    def sets_base(self, configuration):
        """이 구성으로 통과하면 다음에 비교할 기준으로 삼는지. 고칠 때마다 도는 시험은 Debug로, 커밋하기 전에만 도는 시험은 Release로 돈다."""
        return configuration == ('Release' if self.is_slow else 'Debug') or not any('{configuration}' in part for part in self.run)


# ── 입력 ─────────────────────────────────────────────────────────
# 빌드하는 방법. 먼저 빌드하거나 컴파일하는 시험이면 적지 않아도 들어간다.
BUILD_METHOD = 'Tests/Runner/build.py'
MHLIB, NETWORK_COMMON = 'Server/MHLib/', 'Common/NetworkCommon/'
SERVER_NETWORK = (MHLIB, NETWORK_COMMON, 'Server/NetworkLib/')
CLIENT_NETWORK = (MHLIB, NETWORK_COMMON, 'Client/ClientNetworkLib/')
# 프로그램이 읽는 게임 데이터. Excel과 CSV는 생성기의 입력이다.
GAME_DATA = ('Common/GameData/', 'GameData/Tables/', 'GameData/Generated/', 'GameData/NavMesh/')
GAME_CORE = ('Common/GameCoreLib/', *GAME_DATA)
GAME_SERVER = ('Server/', 'Common/', 'Database/Generated/', 'third-party/', *GAME_DATA)
GAME_CLIENT = (*CLIENT_NETWORK, 'Client/GameClientLib/', 'Common/Packet/Game/', *GAME_CORE, 'Tests/GameClient/PrepareClientData.cmd',
               'Client/MMO_Client/Source/MMOClientNetwork/')
UE_CLIENT = (*GAME_CLIENT, 'Client/MMO_Client/', 'GameData/Csv/')
CHAT_SERVER = (*SERVER_NETWORK, *CLIENT_NETWORK, 'Tests/Chatting/', 'Server/ContentsRuntimeLib/', 'Server/MetricsLib/', 'Server/ServerMetrics/',
               'Common/Packet/Chatting/', 'third-party/')

# ── 명령 ─────────────────────────────────────────────────────────
PYTHON = (sys.executable, '-B')
CHATTING = 'Tests/Chatting/Chatting.sln'


def python(file, *arguments):
    return *PYTHON, str(ROOT / file), *arguments


def python_with(requirement, file, *arguments):
    """이 PC의 Python에 없는 패키지를 쓰는 시험. uv가 패키지를 갖춘 환경을 만들어 준다."""
    return 'uv', 'run', '-q', '--no-project', '--python', sys.executable, *requirement, 'python', '-B', str(ROOT / file), *arguments


def built(project):
    """시험 프로젝트가 만든 exe"""
    return str(ROOT / 'Build/Tests/{configuration}' / project / f'{project}.exe')


def native(project_file, inputs, file=None):
    """시험 프로젝트를 빌드해 그 exe를 돌린다."""
    folder, _, name = project_file.removesuffix('.vcxproj').rpartition('/')
    return Command(file or f'{folder}/{name}.cpp', (built(name),), (project_file, *inputs), (project_file,))


def script(name, inputs, needs=(), compiler=DEFAULT_COMPILER):
    """cl.exe로 시험을 컴파일해 돌리는 Run<이름>.cmd"""
    folder, _, test = name.rpartition('/')
    return Command(f'{folder}/{test}Tests.cpp', (str(ROOT / folder / f'Run{test}.cmd'),), (f'{folder}/Run{test}.cmd', f'{folder}/{test}Wire.py', *inputs),
                   needs, compiler=compiler)


def client(name, *inputs):
    return script(f'Tests/GameClient/{name}', (*GAME_CLIENT, 'Tests/GameClient/*.h', *inputs), (NATIVE_CLIENT,), UNREAL_COMPILER)


def recv_view(option, name):
    return Command(f'Tests/ServerRecvView/{name}.cpp', python('Tests/ServerRecvView/run_server_recv_view.py', option),
                   ('Tests/ServerRecvView/run_server_recv_view.py', *SERVER_NETWORK), ('Server/NetworkLib/ServerNetworkLib.vcxproj' + RELEASE,), lane='recv view')


def chat(case):
    return Command('Tests/Chatting/test_server_event_input.py', python('Tests/Chatting/test_server_event_input.py', case, '{configuration}'), CHAT_SERVER, (CHATTING,))


def ue(name, *arguments):
    """가짜 서버에 언리얼 클라이언트를 붙여 본다."""
    return Command(f'Tests/GameClient/{name}Wire.py', python(f'Tests/GameClient/{name}Wire.py', *arguments), (f'Tests/GameClient/{name}.ps1', *UE_CLIENT),
                   (NATIVE_CLIENT, UNREAL), lane='unreal', limit_seconds=300, is_slow=True)


PACKET_REQUIREMENTS = ('--with-requirements', str(ROOT / 'Tools/PacketGenerator/requirements.txt'))
DB_REQUIREMENTS = ('--with-requirements', str(ROOT / 'Tools/DBGenerator/requirements.txt'))

COMMANDS = {
    'server.forest_crowd': Command('Tests/GameServer/forest_crowd.py',
                                   python('Tests/GameServer/forest_crowd.py', str(ROOT / 'Build/Server/{configuration}/GameServer/GameServer.exe')),
                                   (*GAME_SERVER, *GAME_CLIENT, DUMMY, 'Client/DummyClient/', 'GameData/Csv/', 'Tools/GameDataGenerator/'),
                                   (SERVER, DUMMY, GENERATOR), is_slow=True),

    'native.sector_grid': native('Tests/GameServer/SectorGridTests.vcxproj', GAME_SERVER),
    'native.player_session_registry': native('Tests/GameServer/PlayerSessionRegistryTests.vcxproj', GAME_SERVER),
    'native.movement_step': native('Tests/GameServer/MovementStepTests.vcxproj', GAME_CORE),

    'client.login_state': client('LoginState'),
    'client.self_movement': client('SelfMovement', 'Tests/GameClient/SkillClientWire.py'),
    'client.world_movement_lifecycle': client('WorldMovementLifecycle', 'Tests/GameClient/SkillClientWire.py'),
    'client.approach': client('Approach', 'Tests/GameClient/SkillClientWire.py'),
    'client.skill_state': client('SkillState'),
    'client.skill_client': client('SkillClient'),

    'ue.world_entry': ue('WorldEntry', 'Success'),
    'ue.world_entry.wrong_ticket': ue('WorldEntry', 'WrongTicket'),
    'ue.world_entry.missing_level': ue('WorldEntry', 'MissingLevel'),
    'ue.world_entry.disconnect': ue('WorldEntry', 'Disconnect'),
    'ue.world_entry.rejected': ue('WorldEntry', 'Rejected'),
    'ue.nearby.ordered': ue('WorldEntry', 'Nearby', 'Ordered'),
    'ue.nearby.empty': ue('WorldEntry', 'Nearby', 'Empty'),
    'ue.nearby.reconnect': ue('WorldEntry', 'Nearby', 'Reconnect'),
    'ue.nearby.completion_rejected': ue('WorldEntry', 'Nearby', 'CompletionRejected'),
    # 창을 찍은 화면을 사람이 보아야 해서 목록에서 뺐다(Tests/tests.json). FFmpeg이 있어야 한다.
    'ue.world_entry_loading': Command('Tests/GameClient/WorldEntryLoadingWire.py', python_with(('--with', 'pillow'), 'Tests/GameClient/WorldEntryLoadingWire.py'),
                                      UE_CLIENT, (NATIVE_CLIENT, UNREAL), lane='unreal', limit_seconds=300, is_slow=True),
    'ue.map_move': ue('MapMove'),
    'ue.click_movement': ue('ClickMovement', 'press'),
    'ue.click_movement.retarget': ue('ClickMovement', 'retarget'),
    'ue.click_movement.loading_focus': ue('ClickMovement', 'loading_focus'),
    'ue.nearby_movement': ue('NearbyMovement'),
    'ue.monster_movement': ue('MonsterMovement'),
    'ue.monster_motion': ue('MonsterMotion'),
    'ue.monster_motion.low_fps': ue('MonsterMotion', '--low-fps'),
    'ue.monster_attack': ue('MonsterAttack'),
    'ue.selection_outline': ue('SelectionOutline', 'outline'),
    'ue.selection_outline.ui': ue('SelectionOutline', 'ui'),
    'ue.slash': ue('Slash'),
    'ue.actor_fire': ue('ActorFire'),
    'ue.actor_fire.fallback': ue('ActorFire', '--fallback'),
    'ue.gameplay_debug': ue('GameplayDebug', 'shapes'),
    'ue.gameplay_debug.path': ue('GameplayDebug', 'path'),
    'ue.revive': ue('Revive'),
    'ue.automation': Command('Tests/GameClient/EditorAutomation.py', python('Tests/GameClient/EditorAutomation.py'), UE_CLIENT, (NATIVE_CLIENT, UNREAL),
                             lane='unreal', limit_seconds=300, is_slow=True),

    'core.nav_mesh': script('Tests/GameCore/NavMesh', GAME_CORE),
    'core.shape': script('Tests/GameCore/Shape', GAME_CORE),
    'core.damage': script('Tests/GameCore/Damage', GAME_CORE),
    'core.random_selector': script('Tests/GameCore/RandomSelector', GAME_CORE),
    'core.skill_row_rules': script('Tests/GameData/SkillRowRules', GAME_DATA),

    'net.recv_scope': recv_view('--scope', 'ServerRecvScopeTests'),
    'net.recv_direct': recv_view('--direct', 'ServerRecvDirectTests'),
    'net.send_queue_full': recv_view('--send-queue-full', 'ServerSendQueueFullTests'),
    'net.client_lifecycle': native('Tests/ClientLifecycle/ClientLifecycle.vcxproj', ('Tests/ClientLifecycle/', *CLIENT_NETWORK),
                                   'Tests/ClientLifecycle/ClientLifecycleTests.cpp'),
    'net.spsc_queue': native('Tests/SpscQueue/SpscQueueTests.vcxproj', (MHLIB,)),
    'net.serializable_buffer': script('Tests/PacketGenerator/SerializableBuffer',
                                      ('Common/Packet/Chatting/', 'Tests/Chatting/Common/CommonProtocol.h', *SERVER_NETWORK),
                                      ('Server/NetworkLib/ServerNetworkLib.vcxproj' + RELEASE,)),

    'runtime.world_server': native('Tests/WorldServer/WorldServer.vcxproj', ('Tests/WorldServer/pch.*', 'Server/ContentsRuntimeLib/', *SERVER_NETWORK),
                                   'Tests/WorldServer/Main.cpp'),
    'runtime.fixed_maps': Command('Tests/WorldServer/test_fixed_maps.py', python('Tests/WorldServer/test_fixed_maps.py', built('FixedMaps')),
                                  ('Tests/WorldServer/', 'Server/ContentsRuntimeLib/', 'Common/Packet/World/', *SERVER_NETWORK, *CLIENT_NETWORK),
                                  ('Tests/WorldServer/FixedMaps.vcxproj',)),

    'util.async_logger': native('Tests/AsyncLogger/AsyncLoggerTests.vcxproj', (MHLIB,)),
    'util.async_logger_console': Command('Tests/AsyncLogger/test_console.py',
                                         python_with(('--with', 'pywinpty==3.0.3'), 'Tests/AsyncLogger/test_console.py', built('AsyncLoggerTests'), 'console'),
                                         ('Tests/AsyncLogger/', MHLIB), ('Tests/AsyncLogger/AsyncLoggerTests.vcxproj',)),
    'util.profiler': native('Tests/Profiler/ProfilerTests.vcxproj', (MHLIB,)),
    'util.metrics': native('Tests/Metrics/MetricsTests.vcxproj', (MHLIB, 'Server/MetricsLib/', 'third-party/')),

    'chat.bind': chat('bind'),
    'chat.chat': chat('chat'),
    'chat.chat_lan': chat('chat-lan'),
    'chat.log_interval': chat('log-interval'),
    'chat.session_limit': chat('session-limit'),
    'chat.server_options': chat('server-options'),
    'chat.client_network': chat('client-network'),
    'chat.metrics': chat('metrics'),
    'chat.dummy_runner': Command('Tests/Chatting/test_dummy_runner.py', python('Tests/Chatting/test_dummy_runner.py', '{configuration}'), CHAT_SERVER, (CHATTING,)),
    'chat.dummy_runner.heartbeat': Command('Tests/Chatting/test_dummy_runner.py',
                                           python('Tests/Chatting/test_dummy_runner.py', '{configuration}', '--long-heartbeat'), CHAT_SERVER, (CHATTING,), is_slow=True),

    'tool.packet_generator': Command('Tests/PacketGenerator/test_generator.py', python_with(PACKET_REQUIREMENTS, 'Tests/PacketGenerator/test_generator.py'),
                                     ('Tests/PacketGenerator/', 'Tools/PacketGenerator/', 'Common/Packet/', 'GameData/Generated/Common/', *SERVER_NETWORK),
                                     ('Server/NetworkLib/ServerNetworkLib.vcxproj' + RELEASE,), compiler=DEFAULT_COMPILER,
                                     environment={'PACKET_GENERATOR_NATIVE_TESTS': '1'}),
    'tool.excel_to_csv': Command('Tests/GameDataGenerator/test_excel_to_csv.py', python('Tests/GameDataGenerator/test_excel_to_csv.py'),
                                 ('Tests/GameDataGenerator/Fixtures/', 'Tools/GameDataGenerator/'), (GENERATOR,), limit_seconds=300, is_slow=True),
    'tool.csv_to_artifacts': Command('Tests/GameDataGenerator/test_csv_to_artifacts.py', python('Tests/GameDataGenerator/test_csv_to_artifacts.py'),
                                     ('Tests/GameDataGenerator/', 'Tools/GameDataGenerator/', 'GameData/', 'Common/GameData/', 'Common/GameCoreLib/', MHLIB),
                                     (GENERATOR,), compiler=DEFAULT_COMPILER, environment={'GAME_DATA_TEST_MSVC': '1'}),
    'tool.db_generator': Command('Tests/DBGenerator/test_generator.py', python_with(DB_REQUIREMENTS, 'Tests/DBGenerator/test_generator.py'),
                                 ('Tests/DBGenerator/', 'Tools/DBGenerator/', 'Tools/PacketGenerator/', 'Database/', 'Common/Packet/Game/Schema/')),
    'tool.character_projection': script('Tests/DBGenerator/CharacterProjection', ('Tests/DBGenerator/CompileDbCharacter.cpp', 'Database/Generated/', 'Common/Packet/Game/Generated/', *SERVER_NETWORK),
                                        ('Common/NetworkCommon/NetworkCommonLib.vcxproj' + RELEASE,)),
    'tool.run_game_server': Command('Tests/Jenkins/test_run_game_server.py', python('Tests/Jenkins/test_run_game_server.py'),
                                    ('Infra/Jenkins/GameServer/Run_GameServer.Jenkinsfile', 'GameData/Csv/', 'GameData/Generated/Data/Server/', 'Tools/GameDataGenerator/',
                                     'Server/GameServer/Config.conf'), (GENERATOR,)),
    'tool.log_splitter': Command('Tests/LogSplitter/test_split_logs.py', python('Tests/LogSplitter/test_split_logs.py'), ('Tools/LogSplitter/',)),
    'tool.test_runner': Command('Tests/Runner/test_runner.py', python('Tests/Runner/test_runner.py'), ('Tests/Runner/', 'Tests/tests.json')),
}
