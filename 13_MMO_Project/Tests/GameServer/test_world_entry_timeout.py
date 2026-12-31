"""Exercise the world entry deadline with a one-second GlobalKey value."""
import csv
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from test_dynamic_maps import wait_retired
from test_login import (GAME_DATA_TABLES, ROOT, add_flat_navmesh, completion_frame, connect, copy_town_csv, read_completion, read_login,
                        read_world_move, send_login, wait_player_disconnected, world_move_frame)

ENTRY_TIMEOUT_SECONDS = 1


def create_fixture(workspace):
    source = workspace / 'Csv'
    copy_town_csv(source)

    def rewrite(name, key_field, key, changes):
        path = source / name
        with path.open(encoding='utf-8-sig', newline='') as file:
            rows = list(csv.reader(file))
        fields = next(row for row in rows if row[0] == '#Field')
        target = next(row for row in rows if row[0] == '' and row[fields.index(key_field)] == key)
        for field, value in changes.items():
            target[fields.index(field)] = value
        with path.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows(rows)

    # KeyId 2는 입장 대기 기한(초)이다. 맵은 비면 바로 회수되게 한다.
    rewrite('GlobalKey.csv', 'KeyId', '2', {'ServerValue': str(ENTRY_TIMEOUT_SECONDS)})
    rewrite('Map.csv', 'MapId', '1', {'IdleTimeoutSeconds': '1'})
    generated = workspace / 'Generated'
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release',
                    '--', '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT)
    return add_flat_navmesh(source, generated / 'Data/Server')


def wait_closed_by_server(peer, limit_seconds):
    """Return the seconds until the server closes a silent connection."""
    started = time.monotonic()
    peer.settimeout(limit_seconds)
    try:
        data = peer.recv(1)
    except ConnectionResetError:
        data = b''
    except TimeoutError as error:
        raise AssertionError(f'the server kept a loading connection for {limit_seconds} seconds') from error
    assert data == b'', f'unexpected packet before the entry deadline: {data!r}'
    return time.monotonic() - started


def run(executable, workspace, worker_count, data):
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in (('PORT', port), ('CONTENTS_WORKER_COUNT', worker_count), ('CONSOLE_LOG_LEVEL', 'Debug')):
        config, count = re.subn(rf'(?m)^(\s*- {key} = )\w+(;)', lambda match: f'{match[1]}{value}{match[2]}', config)
        assert count == 1, key
    (workspace / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            def enter_loading(login_id):
                peer = connect(port, server)
                send_login(peer, str(login_id))
                result, player_id, map_id = read_login(peer)
                assert result == 0 and player_id > 0 and map_id == 1
                peer.sendall(world_move_frame(1))
                result, map_id, instance_id = read_world_move(peer)
                assert result == 0 and map_id == 1 and instance_id > 1
                return peer, player_id, instance_id

            entered, entered_id, instance_id = enter_loading(202)
            silent, silent_id, silent_instance_id = enter_loading(203)
            with entered, silent:
                assert silent_instance_id == instance_id, 'both players share the first channel'
                # 기한 안에 완료한 플레이어는 입장하고, 완료하지 않은 플레이어만 기한 뒤에 끊긴다.
                entered.sendall(completion_frame())
                result, net_entity_id, _, _ = read_completion(entered)
                assert result == 0 and net_entity_id != 0

                elapsed = wait_closed_by_server(silent, ENTRY_TIMEOUT_SECONDS + 4)
                assert elapsed >= ENTRY_TIMEOUT_SECONDS * 0.8, f'closed before the entry deadline: {elapsed:.3f}s'
                wait_player_disconnected(server, log_path, silent_id, 1)

                # 입장을 마친 플레이어는 기한이 한 번 더 지나도 연결과 자리를 유지한다.
                time.sleep(ENTRY_TIMEOUT_SECONDS + 0.5)
                entered.sendall(completion_frame())
                assert read_completion(entered) == (1, 0, 0, 0), 'an entered player stays connected past the deadline'
            wait_player_disconnected(server, log_path, entered_id, 1)
            # 두 자리가 모두 반환돼야 맵이 유휴 회수된다.
            wait_retired(server, log_path, (instance_id,))
            server.stdin.write(b'/exit\n')
            server.stdin.flush()
            assert server.wait(timeout=10) == 0
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    text = log_path.read_text(encoding='utf-8', errors='replace')
    assert re.findall(r'event=world_entry_timed_out player_id=(\d+) instance_id=(\d+) \|', text) == [
        (str(silent_id), str(instance_id))], 'only the silent player times out, exactly once'
    assert re.findall(rf'event=player_disconnected player_id={silent_id} had_character=([01])([^|]*) \|', text) == [
        ('1', ' owner=map')], 'the map cleans up the timed-out player exactly once'
    assert re.findall(r'event=world_entered player_id=(\d+) ', text) == [str(entered_id)], 'the silent player never enters'
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: '
          'entry deadline disconnects a silent loading player, keeps an entered player, returns the slot')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-entry-timeout-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for worker_count in (1, 2):
                run(executable, workspace / f'{configuration}-{worker_count}', worker_count, data)
