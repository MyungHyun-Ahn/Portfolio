"""시험을 장면(테스트 케이스)으로 나눠 이름으로 돌린다.

시험 파일은 SCENES에 이름 → 장면(서버 실행 파일, 작업 폴더)을 둔다. 장면은 게임 데이터와 서버를 저마다 따로 만들므로 동시에 돌려도 된다.
Tests/Runner/run.py가 SCENES를 읽어 필요한 장면만 돌린다. 시험 파일을 직접 실행하면 장면을 차례로 돌린다.

사용법: python test_monster_ai.py [Debug] [Release] [장면 이름...]     구성이나 이름을 적지 않으면 모두 돌린다.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CONFIGURATIONS = ('Debug', 'Release')
GENERATOR_PROJECT = ROOT / 'Tools/GameDataGenerator'
GENERATOR = GENERATOR_PROJECT / 'bin/Release/net10.0/GameDataGenerator.exe'


def with_data(run, create, *arguments):
    """create(폴더)가 만든 게임 데이터로 run(서버 실행 파일, 폴더, *arguments, 데이터)을 부르는 장면을 만든다."""
    def scene(executable, workspace):
        source = workspace / 'data'
        source.mkdir()
        run(executable, workspace / 'run', *arguments, create(source))
    scene.__doc__ = run.__doc__
    scene.tested = run      # 시험 목록이 코드의 위치를 보여 줄 때 쓴다.
    return scene


def build_generator():
    subprocess.run(['dotnet', 'build', str(GENERATOR_PROJECT), '-c', 'Release', '-v', 'q', '-nologo'], check=True)


def run_scenes(scenes):
    build_generator()
    names = [argument for argument in sys.argv[1:] if argument not in CONFIGURATIONS] or list(scenes)
    for configuration in [name for name in CONFIGURATIONS if name in sys.argv[1:]] or CONFIGURATIONS:
        executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
        for name in names:
            with tempfile.TemporaryDirectory(prefix='game-server-') as workspace:
                scenes[name](executable, Path(workspace))
