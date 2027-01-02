"""시험에 필요한 것을 빌드한다. 바뀐 것만 다시 빌드하므로, 바뀐 것이 없으면 몇 초면 끝난다."""
from concurrent.futures import ThreadPoolExecutor
import functools
import os
from pathlib import Path
import re
import subprocess

from choose import HERE, ROOT, Stop

# 시험이 필요하다고 적는 이름이다(commands.py의 needs). 프로젝트 파일의 경로를 그대로 적어도 된다.
SERVER, DUMMY = 'Server/MMO_Server.sln', 'Client/MMO_Dummy.sln'
GENERATOR = 'Tools/GameDataGenerator'
# 언리얼이 쓰는 네이티브 라이브러리와, 그것을 쓰는 시험이 읽을 게임 데이터. 언리얼 에디터 모듈은 UNREAL이다.
NATIVE_CLIENT, UNREAL = 'native client', 'unreal'
# 경로 뒤에 붙이면 언제나 Release로 빌드한다.
RELEASE = ':Release'

UE_PROJECT = ROOT / 'Client/MMO_Client/MMO_Client.uproject'
UE_BUILD = Path(os.environ.get('UE_ROOT', 'C:/Program Files/Epic Games/UE_5.8')) / 'Engine/Build/BatchFiles/Build.bat'
# 시험이 cl.exe를 바로 부를 때 쓸 컴파일러. 링크할 라이브러리를 만든 것과 같아야 한다.
# 기본은 MSBuild가 쓰는 것이고, 언리얼 쪽은 Client/MMO_Client/Source/MMOClientNetwork/BuildNative.cmd의 VCVER다.
DEFAULT_COMPILER, UNREAL_COMPILER = 'default', '14.50.35717'


@functools.cache
def visual_studio():
    finder = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    found = subprocess.run([str(finder), '-latest', '-version', '[18.0,', '-property', 'installationPath'], capture_output=True, text=True).stdout
    if not found.strip():
        raise Stop('Visual Studio 2026을 찾지 못했다.')
    return Path(found.strip())


@functools.cache
def compiler_environment(version):
    """cl.exe를 바로 부르는 시험에 줄 환경 변수"""
    script = visual_studio() / 'VC/Auxiliary/Build/vcvars64.bat'
    option = '' if version == DEFAULT_COMPILER else f'-vcvars_ver={version}'
    result = subprocess.run(f'"{script}" {option} >nul && set', shell=True, capture_output=True, text=True, errors='replace')
    if result.returncode:
        raise Stop(f'컴파일러({version})를 찾지 못했다.')
    return {**dict(line.split('=', 1) for line in result.stdout.splitlines() if '=' in line), 'VSLANG': '1033'}


def run_all(commands):
    """명령을 차례로 돌린다. 하나라도 실패하면 오류만 추려 알린다."""
    for command in commands:
        # 오류를 영어로 내게 한다. 한국어로 나오면 인코딩이 섞인다.
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace',
                                env={**os.environ, 'VSLANG': '1033', 'DOTNET_CLI_UI_LANGUAGE': 'en'})
        if result.returncode:
            lines = (result.stdout + result.stderr).splitlines()
            errors = list(dict.fromkeys(line.strip() for line in lines if re.search(r'\berror\b', line, re.IGNORECASE))) or lines[-5:]
            raise Stop('빌드 실패\n' + '\n'.join(errors[:10]))


def in_one(projects, configuration):
    """프로젝트 여럿을 MSBuild 하나에 맡길 파일. 따로 부르면 함께 쓰는 라이브러리를 동시에 빌드하다 부딪힌다."""
    path = HERE / f'projects.{configuration}.proj'
    path.write_text('<Project><ItemGroup>' + ''.join(f'<Each Include="{ROOT / project}" />' for project in projects) + '</ItemGroup>'
                    '<Target Name="Build"><MSBuild Projects="@(Each)" BuildInParallel="true" /></Target></Project>', encoding='utf-8')
    return str(path)


def build(needs, configuration):
    """needs에 있는 것을 빌드한다. 서버와 더미는 함수를 비교하는 데 쓰므로 Debug도 언제나 빌드한다.

    시험 프로젝트는 서버와 더미의 라이브러리를 쓴다. 그래서 두 솔루션을 먼저 빌드한 뒤에 빌드한다.
    """
    compiler = str(visual_studio() / 'MSBuild/Current/Bin/MSBuild.exe')
    needed = sorted(need for need in needs if need.removesuffix(RELEASE).endswith(('.vcxproj', '.sln')))
    projects = {each: [SERVER, DUMMY] for each in ('Debug', configuration)} if needed else {}
    for need in needed:
        names = projects.setdefault('Release' if need.endswith(RELEASE) else configuration, [])
        if need.removesuffix(RELEASE) not in names:
            names.append(need.removesuffix(RELEASE))

    def msbuild(project, configuration):
        return [compiler, project, f'-p:Configuration={configuration}', '-p:Platform=x64', '-m', '-v:m', '-nologo']

    # 묶음끼리는 동시에, 묶음 안에서는 차례로 빌드한다. 구성이 같으면 같은 파일을 쓰므로 한 묶음에 둔다.
    groups = []
    for each, names in projects.items():
        solutions, others = [name for name in names if name.endswith('.sln')], [name for name in names if name.endswith('.vcxproj')]
        groups.append([msbuild(solution, each) for solution in solutions] + ([msbuild(in_one(others, each), each)] if others else []))
    if GENERATOR in needs:
        # 장면들이 동시에 쓰므로 여기서 한 번만 빌드한다.
        groups.append([['dotnet', 'build', GENERATOR, '-c', 'Release', '-v', 'q', '-nologo']])
    unreal = []
    if NATIVE_CLIENT in needs:
        unreal += [[str(ROOT / 'Client/MMO_Client/Source/MMOClientNetwork/BuildNative.cmd')], [str(ROOT / 'Tests/GameClient/PrepareClientData.cmd')]]
    if UNREAL in needs:
        unreal.append([str(UE_BUILD), 'MMO_ClientEditor', 'Win64', 'Development', f'-Project={UE_PROJECT}', '-WaitMutex', '-NoHotReloadFromIDE'])
    groups.append(unreal)
    with ThreadPoolExecutor() as pool:
        list(pool.map(run_all, groups))
