"""배포하는 숲에서 더미 200명을 45초 동안 돌린다. 사냥하다 죽으면 마을에서 부활해 돌아오고, 그동안 차례로 재접속한다.

장면(test_*.py)은 상황을 정해 놓고 본다. 여기서는 배포하는 맵과 몬스터에서 여럿이 한꺼번에 움직여, 드물게 나는 거절과 응답 누락을 찾는다.

사용법: python forest_crowd.py <GameServer.exe>     서버와 더미의 사본을 지금 폴더에 만든다.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys

from scenes import GENERATOR, ROOT
from test_dummy_client import FIELD_MAP_ID, free_port, prepare, run_dummy, set_key
from test_login import GAME_DATA_TABLES, connect

PLAYERS = 200
# 배포하는 체력(100)으로는 45초 안에 거의 죽지 않는다.
MAX_HP = 20
STATS = 'CharacterBaseStats'


def copy_server(executable, folder, port):
    """배포하는 데이터에서 캐릭터의 최대 체력만 낮춘 서버의 사본을 만든다."""
    shutil.copytree(executable.parent / 'Data', folder / 'Data')
    shutil.copytree(ROOT / 'GameData/Csv', folder / 'Csv')
    table = folder / f'Csv/{STATS}.csv'
    text, replaced = re.subn(r'(?m)^(,1,)100,', rf'\g<1>{MAX_HP},', table.read_bytes().decode('utf-8-sig'))
    assert replaced == 1, text
    table.write_bytes(text.encode('utf-8'))
    subprocess.run([str(GENERATOR), '--emit', str(folder / 'Csv'), str(folder / 'Generated'), *GAME_DATA_TABLES], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    made, = (folder / 'Generated').rglob(f'{STATS}.sdat')
    used, = (folder / 'Data').rglob(f'{STATS}.sdat')
    assert made.read_bytes() != used.read_bytes()
    shutil.copyfile(made, used)
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in {'PORT': port, 'IOCP_WORKER_COUNT': 2, 'CONTENTS_WORKER_COUNT': 2, 'CONSOLE_LOG_LEVEL': 'Info'}.items():
        config = set_key(config, key, value)
    (folder / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    return shutil.copy2(executable, folder)


def check(summary):
    assert summary['exit_code'] == 0 and summary['failure_count'] == 0, summary['failures'][:5]
    reconnect, move, hunt, view = (summary[name] for name in ('reconnect', 'move', 'hunt', 'view'))
    assert reconnect['first_ready'] == PLAYERS and reconnect['started'] > 0 and reconnect['ready'] == reconnect['started'], reconnect
    assert move['requested'] > PLAYERS and move['responded'] + move['abandoned'] == move['requested'], move
    assert hunt['kills'] > 0 and hunt['unanswered'] == 0 and hunt['unexpected'] == 0, hunt
    assert not any(view['inconsistencies'].values()), view['inconsistencies']
    assert summary['deaths'] > 0 and summary['revives'] > 0, (summary['deaths'], summary['revives'])
    print(f"PASS players={PLAYERS} reconnects={reconnect['ready']} moves={move['requested']} kills={hunt['kills']} deaths={summary['deaths']} "
          f"revives={summary['revives']} drift_max_cm={view['observer_drift_cm']['max']}")


def run(executable, workspace):
    server_folder, port = workspace / 'server', free_port()
    server_folder.mkdir()
    program = copy_server(executable, server_folder, port)
    dummy_config = prepare(executable, workspace)
    with (workspace / 'server.log').open('wb') as log:
        server = subprocess.Popen([str(program)], cwd=server_folder, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT)
        try:
            connect(port, server).close()
            _, summary = run_dummy(workspace, dummy_config, **{
                'PORT': port, 'CLIENT_COUNT': PLAYERS, 'RUN_DURATION_MS': 45000, 'APP_WORKER_COUNT': 2, 'WORKER_COUNT': 2, 'FIELD_MAP_ID': FIELD_MAP_ID,
                'Move.ENABLED': 0, 'Hunt.ENABLED': 1, 'DISCONNECT_COUNT_PER_INTERVAL': 2, 'DISCONNECT_MODE': 'Mixed'})
        finally:
            if server.poll() is None:
                server.communicate(b'/exit\n', timeout=20)
    assert server.returncode == 0, server.returncode
    errors = [line for line in (workspace / 'server.log').read_text(encoding='utf-8', errors='replace').splitlines() if '[Error]' in line]
    assert not errors, errors[:5]
    check(summary)


if __name__ == '__main__':
    run(Path(sys.argv[1]), Path.cwd())
