"""어떤 파일이 서버와 더미의 장면에 입력인지 적은 표. 명령으로 돌리는 시험의 입력은 commands.py에 있다.

경로는 13_MMO_Project 기준이고, /로 끝나면 그 폴더 아래 전부다. *는 아무 글자나 된다.
"""
from fnmatch import fnmatchcase

# 문서와 Visual Studio 탐색기의 폴더 구성. 어디에 있어도 시험과 상관없다.
NOT_INPUT = ('.md', '.filters')

# 서버와 더미의 C++. 파일로 고르지 않고, 빌드한 뒤 코드가 달라진 함수로 장면을 고른다.
CODE = ('Server/', 'Common/', 'Client/DummyClient/', 'Client/GameClientLib/', 'Client/ClientNetworkLib/', 'Client/MMO_Dummy.sln',
        'GameData/Tables/', 'GameData/Generated/', 'Database/Generated/', 'third-party/')
CODE_FILES = ('.cpp', '.h', '.inl', '.hpp', '.c', '.inc')
# 링크 설정과 복사할 게임 데이터도 정한다. 함수 비교에 나타나지 않으므로, 바뀌면 그 프로그램을 쓰는 장면을 모두 돌린다.
PROJECT_FILES = ('.vcxproj', '.sln')

# 함수 비교에 나타나지 않는 입력 → 이 이름으로 시작하는 장면을 모두 돌린다. ''는 모든 장면이다. 위에서부터 처음 맞는 줄을 쓴다.
SCENE_INPUTS = {
    'Server/GameServer/Config.conf': '',
    'Client/DummyClient/DummyClientConfig.conf': 'dummy_client',
    'GameData/Generated/Data/Client/': 'dummy_client',
    'GameData/template/': None,
    'GameData/Excel/': None,        # 서버 시험은 CSV를 읽는다. Excel을 CSV로 바꾸는 것은 게임 데이터 생성기 시험이 본다.
    'GameData/': '',
    'Tools/GameDataGenerator/': '',
}

# 장면이 쓰지 않는 곳. 명령으로 돌리는 시험의 입력일 수는 있다(commands.py).
NO_SCENE = ('Docs/', 'TestResults/', 'Infra/', 'Tools/Art/', 'Tools/TestManager/', 'Tools/Tools.sln', 'Tests/Runner/', 'Tests/tests.json',
            'Client/MMO_Client/Content/', '.vscode/')


def is_under(path, places):
    return any(path.startswith(place) if place.endswith('/') else fnmatchcase(path, place) for place in places)


def classify(path):
    """장면에 어떤 입력인지. 'code'(함수로 고른다), 'scene'(시험 파일), 장면 이름의 앞부분('scenes:...'), 'none'(장면이 쓰지 않는다), 표에 없으면 None"""
    if path.endswith(NOT_INPUT) or is_under(path, NO_SCENE):
        return 'none'
    if path.startswith('Tests/GameServer/'):
        return 'scene'
    if is_under(path, CODE):
        if path.endswith(CODE_FILES):
            return 'code'
        if path.endswith(PROJECT_FILES):
            return 'scenes:dummy_client' if path.startswith('Client/') else 'scenes:'
    for place, scenes in SCENE_INPUTS.items():
        if is_under(path, (place,)):
            return 'none' if scenes is None else 'scenes:' + scenes
    return 'code' if is_under(path, CODE) else None
