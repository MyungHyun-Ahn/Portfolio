"""Loopback test for the game DummyClient.

1. Failure paths: a fake server answers login/world entry normally and then sends one wrong
   response. The dummy must report the expected failure reason and exit with code 1.
2. Real server: a few bots move, reconnect and observe each other on GameServer for a few
   seconds. Counts differ per run, so only the outcome (no failures, everyone ready) is checked.

Usage: python test_dummy_client.py Debug|Release (build MMO_Server.sln and MMO_Dummy.sln first)
"""
import json
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

from test_monster_spawner import COMPOSITION, NEAR, create_fixture

ROOT = Path(__file__).resolve().parents[2]
SELF_ENTITY = 9000000055
BOT_ENTITY = 0x100000007
HUMAN_ENTITY = 0x100000008
UNKNOWN_ENTITY = 0x100000009
MONSTER_ENTITY = 0x10000000a
FIELD_SELF_ENTITY = 9000000056
FIELD_MAP_ID = 2


def free_port():
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        return probe.getsockname()[1]


def read_exact(peer, size):
    data = bytearray()
    while len(data) < size:
        block = peer.recv(size - len(data))
        if not block:
            raise EOFError
        data.extend(block)
    return bytes(data)


def read_body(peer):
    code, size, _, _ = struct.unpack('<BHBB', read_exact(peer, 5))
    assert code == 0x77
    return read_exact(peer, size)


def send(peer, fmt, *values):
    body = struct.pack('<' + fmt, *values)
    peer.sendall(struct.pack('<BHBB', 0x77, len(body), 0, 0) + body)


def spawn(peer, entity, nickname):
    text = nickname.encode('utf-16le')
    send(peer, f'HBQiiBiiI{len(text)}s', 7, 1, entity, 1000, 1000, 0, 1000, 1000, len(nickname), text)


def spawn_monster(peer, entity, monster_id):
    send(peer, 'HBQiiBiiIII', 7, 2, entity, 1000, 1000, 0, 0, 0, monster_id, 50, 50)


class FakeServer:
    """Serves one bot: normal login and world entry, then the wrong response chosen by `mode`."""

    def __init__(self, mode):
        self.mode = mode
        self.listener = socket.create_server(('127.0.0.1', 0))
        self.listener.settimeout(15)
        self.port = self.listener.getsockname()[1]
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            peer, _ = self.listener.accept()
            with peer:
                peer.settimeout(15)
                while True:
                    body = read_body(peer)
                    opcode = struct.unpack_from('<H', body)[0]
                    if opcode == 1:
                        send(peer, 'HBQI', 2, 0, 23, 1)
                    elif opcode == 3:
                        map_id = struct.unpack_from('<I', body, 2)[0]
                        if map_id == FIELD_MAP_ID and self.mode == 'field_move_rejected':
                            send(peer, 'HBIQ', 4, 1, 0, 0)
                        else:
                            send(peer, 'HBIQ', 4, 0, map_id, 9000000000 + map_id)
                    elif opcode == 5 and map_id == FIELD_MAP_ID:
                        # 필드: 몬스터 하나와 봇 하나가 보인다.
                        send(peer, 'HBQii', 6, 0, FIELD_SELF_ENTITY, 1000, 1000)
                        spawn_monster(peer, MONSTER_ENTITY, 2)
                        spawn(peer, BOT_ENTITY, 'BOT_77777')
                    elif opcode == 5:
                        send(peer, 'HBQii', 6, 0, SELF_ENTITY, 1000, 1000)
                        spawn(peer, BOT_ENTITY, 'BOT_77777')
                        spawn(peer, HUMAN_ENTITY, 'Human')
                        self.after_entry(peer)
                    elif opcode == 9:
                        self.answer_move(peer)
                    elif opcode == 12:
                        send(peer, 'HB', 13, 0)
        except (EOFError, OSError):
            pass
        finally:
            self.listener.close()

    def after_entry(self, peer):
        if self.mode == 'view_duplicate_spawn':
            spawn(peer, HUMAN_ENTITY, 'Human')
        elif self.mode == 'view_unknown_despawn':
            send(peer, 'HQ', 8, UNKNOWN_ENTITY)
        elif self.mode == 'view_unknown_move':
            send(peer, 'HQiiii', 11, UNKNOWN_ENTITY, 0, 0, 5, 5)
        elif self.mode == 'unexpected_disconnect':
            time.sleep(0.5)
            peer.shutdown(socket.SHUT_RDWR)
            raise EOFError

    def answer_move(self, peer):
        if self.mode == 'move_start_rejected':
            send(peer, 'HB', 10, 1)
        elif self.mode == 'move_response_unexpected':
            send(peer, 'HB', 10, 0)
            send(peer, 'HB', 10, 0)
        elif self.mode != 'move_response_missing':
            send(peer, 'HB', 10, 0)


def set_key(config, key, value):
    config, replaced = re.subn(rf'(?m)^(\s*- {key}\s*=\s*)[^;]*(;)', lambda m: f'{m[1]}{value}{m[2]}', config)
    assert replaced == 1, key
    return config


def run_dummy(workspace, base_config, **settings):
    """Run the dummy copy in `workspace` with the given settings and return (exit code, RunSummary)."""
    config = base_config
    for key, value in settings.items():
        config = set_key(config, key, value)
    (workspace / 'DummyClientConfig.conf').write_text(config, encoding='utf-16', newline='')
    reports = workspace / 'DummyReports'
    before = set(reports.iterdir()) if reports.is_dir() else set()
    result = subprocess.run([str(workspace / 'DummyClient.exe')], cwd=workspace, capture_output=True, timeout=120)
    created = sorted(set(reports.iterdir()) - before)
    assert len(created) == 1, ('RunSummary not written', result.stdout[-2000:])
    summary = json.loads((created[0] / 'RunSummary.json').read_text(encoding='utf-8'))
    assert summary['exit_code'] == result.returncode
    return result.returncode, summary


def check_failure_paths(workspace, base_config):
    # (모드, 기대 실패 사유, detail에 남아야 할 객체 ID)
    cases = (
        ('move_start_rejected', 'move_start_rejected', 0),
        ('move_response_unexpected', 'move_response_unexpected', 0),
        ('move_response_missing', 'move_response_missing', 0),
        ('view_duplicate_spawn', 'view_duplicate_spawn', HUMAN_ENTITY),
        ('view_unknown_despawn', 'view_unknown_despawn', UNKNOWN_ENTITY),
        ('view_unknown_move', 'view_unknown_move', UNKNOWN_ENTITY),
        ('unexpected_disconnect', 'unexpected_disconnect', 0),
    )
    for mode, reason, detail in cases:
        server = FakeServer(mode)
        exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=3000,
                                       IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                       DISCONNECT_COUNT_PER_INTERVAL=0)
        server.thread.join(10)
        failures = [(failure['reason'], failure['detail']) for failure in summary['failures']]
        assert exit_code == 1 and (reason, detail) in failures, (mode, exit_code, failures)
        print(f'PASS failure path {mode}', flush=True)

    # 기준이 되는 정상 응답: 같은 가짜 서버가 잘못된 응답 없이 답하면 실패 없이 끝나야 한다.
    server = FakeServer('normal')
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=2000,
                                   IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                   DISCONNECT_COUNT_PER_INTERVAL=0)
    server.thread.join(10)
    assert exit_code == 0 and summary['failure_count'] == 0, summary['failures']
    assert summary['view']['spawns'] == {'bot': 1, 'human': 1, 'monster': 0}, summary['view']['spawns']
    print('PASS fake server normal', flush=True)

    # FIELD_MAP_ID: 마을 입장 뒤 필드로 옮긴다. 마을에서 본 객체는 옮기면서 비워지고, 필드의 몬스터를 따로 센다.
    server = FakeServer('field')
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=2000,
                                   IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                   DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=FIELD_MAP_ID)
    server.thread.join(10)
    assert exit_code == 0 and summary['failure_count'] == 0, summary['failures']
    view = summary['view']
    assert view['spawns'] == {'bot': 2, 'human': 1, 'monster': 1}, view['spawns']
    assert view['visible_max'] == {'bot': 1, 'human': 0, 'monster': 1}, view['visible_max']
    assert summary['move']['requested'] > 0, 'the bot acts only after it reached the field'
    print('PASS fake server field move', flush=True)

    server = FakeServer('field_move_rejected')
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=2000,
                                   DRAIN_TIMEOUT_MS=1000, DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=FIELD_MAP_ID)
    server.thread.join(10)
    assert exit_code == 1 and 'field_move_rejected' in [failure['reason'] for failure in summary['failures']], summary['failures']
    print('PASS failure path field_move_rejected', flush=True)


def check_real_server(configuration, workspace, base_config, field=False):
    executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
    port = free_port()
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    config, replaced = re.subn(r'(?m)^(\s*- PORT = )\d+(;)', lambda m: f'{m[1]}{port}{m[2]}', config)
    assert replaced == 1
    server_dir = workspace / ('server_field' if field else 'server')
    server_dir.mkdir()
    settings = {}
    if field:
        # 필드 입장 좌표에 반경 0인 스포너를 둔 데이터로 서버 사본을 띄운다. 봇은 필드에 들어서자마자 몬스터 넷을 본다.
        data = create_fixture(workspace / 'field_fixture', (NEAR,))
        shutil.copy2(executable, server_dir / executable.name)
        shutil.copytree(data, server_dir / 'Data/Server')
        executable = server_dir / executable.name
        settings['FIELD_MAP_ID'] = FIELD_MAP_ID
    (server_dir / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    log_path = server_dir / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(executable)], cwd=server_dir, stdin=subprocess.PIPE, stdout=log,
                                  stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 10
            while f'event=game_server_ready port={port} |' not in log_path.read_text(encoding='utf-8', errors='replace'):
                assert server.poll() is None and time.monotonic() < deadline, 'GameServer did not start'
                time.sleep(0.05)
            client_count = 3
            exit_code, summary = run_dummy(workspace, base_config, PORT=port, CLIENT_COUNT=client_count,
                                           APP_WORKER_COUNT=2, RUN_DURATION_MS=8000, DISCONNECT_INTERVAL_MS=1000,
                                           DISCONNECT_COUNT_PER_INTERVAL=1, DISCONNECT_MODE='Mixed', **settings)
        finally:
            if server.poll() is None:
                server.communicate(b'/exit\n', timeout=10)
    assert exit_code == 0 and summary['failure_count'] == 0, summary['failures']
    reconnect = summary['reconnect']
    assert reconnect['first_ready'] == client_count, reconnect
    assert reconnect['started'] > 0 and reconnect['ready'] == reconnect['started'], reconnect
    move = summary['move']
    assert move['requested'] > 0 and move['responded'] + move['abandoned'] == move['requested'], move
    view = summary['view']
    # 봇은 같은 지점에 입장하므로 서로 보인다.
    assert view['spawns']['bot'] > 0, view
    assert all(count == 0 for count in view['inconsistencies'].values()), view['inconsistencies']
    if field:
        # 재접속할 때마다 마을을 거쳐 다시 필드로 온다. 몬스터는 넷뿐이고 리스폰이 없으므로 동시에 넷까지만 보인다.
        assert view['visible_max']['monster'] == len(COMPOSITION) and view['spawns']['monster'] >= len(COMPOSITION), view
        assert log_path.read_text(encoding='utf-8', errors='replace').count('event=monster_spawned') == len(COMPOSITION)
    else:
        assert view['spawns']['monster'] == 0, view
    print(f"PASS real server{' field' if field else ''} bots={client_count} reconnects={reconnect['ready']} "
          f"moves={move['requested']} monster_spawns={view['spawns']['monster']}", flush=True)


def main():
    configuration = sys.argv[1]
    assert configuration in ('Debug', 'Release')
    build = ROOT / f'Build/Client/{configuration}/DummyClient'
    with tempfile.TemporaryDirectory(prefix='game-dummy-client-') as temp:
        workspace = Path(temp)
        shutil.copy2(build / 'DummyClient.exe', workspace)
        shutil.copytree(build / 'Data', workspace / 'Data')
        base_config = (build / 'DummyClientConfig.conf').read_text(encoding='utf-16', newline='')
        try:
            check_failure_paths(workspace, base_config)
            check_real_server(configuration, workspace, base_config)
            check_real_server(configuration, workspace, base_config, field=True)
        except Exception:
            for name in ('server', 'server_field'):
                log = workspace / name / 'server.log'
                if log.is_file():
                    print(log.read_text(encoding='utf-8', errors='replace')[-4000:], file=sys.stderr)
            raise
    print('PASS dummy client loopback')


if __name__ == '__main__':
    main()
