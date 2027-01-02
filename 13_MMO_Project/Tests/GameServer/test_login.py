import csv
import re
import shutil
import socket
import struct
import subprocess
import sys
import time

from net_frame import encode_frame, read_frame
from scenes import GENERATOR, ROOT, run_scenes

STARTUP_STAGES = ('config_loaded', 'logger_started', 'profiler_started', 'contents_started')


def login_frame(login_id):
    encoded = login_id.encode('utf-16-le')
    body = struct.pack('<HI', 1, len(encoded) // 2) + encoded
    return encode_frame(body)


def send_login(peer, login_id):
    peer.sendall(login_frame(login_id))


def read_login(peer):
    opcode, result, character_id, last_map = struct.unpack('<HBQI', read_frame(peer))
    assert opcode == 2
    return result, character_id, last_map


def world_move_frame(map_id, instance_id=0):
    body = struct.pack('<HIQ', 3, map_id, instance_id)
    return encode_frame(body)


def read_world_move(peer):
    opcode, result, map_id, instance_id = struct.unpack('<HBIQ', read_frame(peer))
    assert opcode == 4
    return result, map_id, instance_id


def completion_frame():
    body = struct.pack('<H', 5)
    return encode_frame(body)


def read_completion(peer):
    opcode, result, net_entity_id, spawn_x_cm, spawn_y_cm = struct.unpack('<HBQii', read_frame(peer))
    assert opcode == 6
    return result, net_entity_id, spawn_x_cm, spawn_y_cm


def assert_rejected_and_closed(peer, result):
    expected = encode_frame(struct.pack('<HBQI', 2, result, 0, 0))
    received = bytearray()
    while True:
        try:
            chunk = peer.recv(len(expected) + 1 - len(received))
        except ConnectionResetError:
            break
        except TimeoutError as error:
            raise AssertionError(f'rejected login stayed connected (result={result})') from error
        if not chunk:
            break
        received.extend(chunk)
        # 송신 중 연결 종료를 허용하되, 도착한 바이트에는 올바른 실패 응답만 있어야 한다.
        assert expected.startswith(received), (result, received.hex())


# 서버가 요구하는 게임 데이터 표 전체다. 시험용 묶음을 만들 때 --emit에 넘긴다.
GAME_DATA_TABLES = ('Enum', 'Map', 'CharacterBaseStats', 'GlobalKey', 'GameCheckKey', 'Monster', 'MonsterSkill', 'Spawner', 'SpawnGroup',
                    'SpawnGroupMonster', 'MapPlacement', 'MapSpawnerPlacement', 'String', 'Skill', 'Effect')


def copy_town_csv(source):
    """Copy GameData/Csv keeping only the town (MapId 1) and no placements, so a test owns every other map it adds."""
    shutil.copytree(ROOT / 'GameData/Csv', source)
    for name, keep in (('Map.csv', lambda row, fields: row[fields.index('MapId')] == '1'),
                       ('MapPlacement.csv', lambda row, fields: False), ('MapSpawnerPlacement.csv', lambda row, fields: False)):
        path = source / name
        with path.open(encoding='utf-8-sig', newline='') as file:
            rows = list(csv.reader(file))
        fields = next(row for row in rows if row[0] == '#Field')
        with path.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows(row for row in rows if row[0] != '' or keep(row, fields))


def add_flat_navmesh(source, data):
    """Write one walkable rectangle per map in source/Map.csv, so every point inside the map bounds is on the navmesh."""
    with (source / 'Map.csv').open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    (data / 'NavMesh').mkdir()
    for row in rows:
        if row[0] == '' and any(row):
            map_id, min_x, min_y, max_x, max_y = (int(row[fields.index(name)]) for name in ('MapId', 'MinXCm', 'MinYCm', 'MaxXCm', 'MaxYCm'))
            # Layout: MMOExportNavMeshCommandlet.h. Header, 4 vertices, then one polygon of 4 vertex indices and no links.
            values = (0x56414E4D, 1, map_id, 4, 1, 0, min_x, min_y, max_x, min_y, max_x, max_y, min_x, max_y, 4, 0, 1, 2, 3, 0)
            (data / 'NavMesh' / f'{map_id}.navmesh').write_bytes(struct.pack(f'<{len(values)}i', *values))
    return data


def generate_data(source, workspace):
    """Make the server data from the changed CSV files. Tests run at the same time, so they start the built generator and never build it."""
    generated = workspace / 'Generated'
    subprocess.run([str(GENERATOR), '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT, stdout=subprocess.DEVNULL)
    return add_flat_navmesh(source, generated / 'Data/Server')


def connect(port, server):
    deadline = time.monotonic() + 6
    while time.monotonic() < deadline and server.poll() is None:
        try:
            return socket.create_connection(('127.0.0.1', port), timeout=1)
        except (ConnectionRefusedError, TimeoutError):
            time.sleep(0.025)
    raise AssertionError('GameServer did not listen on the configured loopback port')


def read_disconnects(log_path):
    text = log_path.read_text(encoding='utf-8', errors='replace')
    return [(int(player), int(had_character)) for player, had_character in
            re.findall(r'event=player_disconnected player_id=(\d+) had_character=([01])(?: owner=map)? \|', text)]


def wait_player_disconnected(server, log_path, player_id, had_character):
    deadline = time.monotonic() + 5
    while server.poll() is None and time.monotonic() < deadline:
        if (player_id, had_character) in read_disconnects(log_path):
            return
        time.sleep(0.025)
    raise AssertionError(f'owner did not remove player {player_id} (had_character={had_character})')


def wait_world_move_rejections(server, log_path, player_id, expected_sources):
    deadline = time.monotonic() + 5
    sources = []
    while server.poll() is None and time.monotonic() < deadline:
        text = log_path.read_text(encoding='utf-8', errors='replace')
        sources = [int(source) for source in re.findall(
            rf'event=world_move_rejected player_id={player_id} source_instance_id=(\d+) \|', text)]
        assert sources == expected_sources[:len(sources)], ('wrong world move owner', sources, expected_sources)
        if sources == expected_sources:
            return
        time.sleep(0.025)
    raise AssertionError(f'missing world move rejection: {sources}, expected {expected_sources}')


def check_startup_info(log_path, port):
    text = log_path.read_text(encoding='utf-8', errors='replace')
    stages = tuple(event for event in re.findall(r'\bevent=(\w+)', text) if event in STARTUP_STAGES)
    assert stages == STARTUP_STAGES, ('main startup stages', stages)
    for event in (*STARTUP_STAGES[1:], 'game_server_ready'):
        assert len(re.findall(r'(?m)^.*\[Info\]\[GameServer\].*\bevent=' + event + r'\b', text)) == 1, event
    assert text.count(f'event=game_server_ready port={port} |') == 1


def run(executable, workspace, worker_count=2):
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    config, replaced = re.subn(r'(?m)^(\s*- PORT = )\d+(;)', lambda m: f'{m[1]}{port}{m[2]}', config)
    assert replaced == 1
    config, replaced = re.subn(r'(?m)^(\s*- CONSOLE_LOG_LEVEL = )\w+(;)', r'\g<1>Debug\g<2>', config)
    assert replaced == 1
    config, replaced = re.subn(r'(?m)^(\s*- CONTENTS_WORKER_COUNT = )\d+(;)', lambda m: f'{m[1]}{worker_count}{m[2]}', config)
    assert replaced == 1
    for invalid_config in (config.replace('IP = 127.0.0.1;', 'IP = 0.0.0.0;'),
                           config.replace('PACKET_MODE = Net;', 'PACKET_MODE = Lan;')):
        assert invalid_config != config
        (workspace / 'Config.conf').write_text(invalid_config, encoding='utf-16', newline='\r\n')
        result = subprocess.run([str(executable)], cwd=workspace, input=b'/exit\n', capture_output=True, timeout=10)
        assert result.returncode == 2 and b'event=login_endpoint_rejected' in result.stdout, result
        assert all(f'event={event}'.encode() not in result.stdout for event in (*STARTUP_STAGES[1:], 'game_server_ready'))
    (workspace / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    runtime = workspace / 'runtime'
    runtime.mkdir()
    isolated_executable = runtime / executable.name
    shutil.copy2(executable, isolated_executable)
    result = subprocess.run([str(isolated_executable)], cwd=workspace, input=b'/exit\n', capture_output=True, timeout=10)
    assert result.returncode == 1 and b'event=game_data_start_failed' in result.stdout, result
    assert b'event=contents_started' not in result.stdout and b'event=game_server_ready' not in result.stdout

    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(executable)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            invalid_ids = ('', 'BOT-1', ' 123', '１２３', 'ＢＯＴ_1', 'é1', 'A' * 21)
            for player_id, invalid in enumerate(invalid_ids, start=1):
                with connect(port, server) as peer:
                    peer.sendall(login_frame(invalid) + login_frame('123'))
                    assert_rejected_and_closed(peer, 2)
                wait_player_disconnected(server, log_path, player_id, 0)
            first_id = len(invalid_ids) + 1
            expected_town_map_id = 1
            with connect(port, server) as peer:
                send_login(peer, '00123')
                assert read_login(peer) == (0, first_id, expected_town_map_id)
                with connect(port, server) as other:
                    send_login(other, '00123')
                    assert read_login(other) == (0, first_id + 1, expected_town_map_id)
                    send_login(other, '42')
                    assert_rejected_and_closed(other, 3)
                wait_player_disconnected(server, log_path, first_id + 1, 1)
                send_login(peer, '00123')
                assert_rejected_and_closed(peer, 3)
            wait_player_disconnected(server, log_path, first_id, 1)
            with connect(port, server) as reconnected:
                send_login(reconnected, 'BOT_00001')
                assert read_login(reconnected) == (0, first_id + 2, expected_town_map_id), 'reconnect must get a fresh PlayerId'
            wait_player_disconnected(server, log_path, first_id + 2, 1)
            assert read_disconnects(log_path) == (
                [(player_id, 0) for player_id in range(1, first_id)] +
                [(first_id + 1, 1), (first_id, 1), (first_id + 2, 1)])
            moving_id = first_id + 3
            hub_instance_id = 1
            with connect(port, server) as moving:
                moving.sendall(world_move_frame(expected_town_map_id))
                assert read_world_move(moving) == (1, 0, 0), 'login is required'
                wait_world_move_rejections(server, log_path, moving_id, [hub_instance_id])
                send_login(moving, '123')
                result, character_id, entry_map_id = read_login(moving)
                assert (result, character_id, entry_map_id) == (0, moving_id, expected_town_map_id), 'login supplies the first map'
                moving.sendall(completion_frame())
                assert read_completion(moving) == (1, 0, 0, 0), 'the hub has no pending entry to complete'
                hub_rejections = [hub_instance_id]
                for invalid_move in (world_move_frame(0), world_move_frame(0xFFFFFFFF), world_move_frame(entry_map_id, hub_instance_id)):
                    moving.sendall(invalid_move)
                    assert read_world_move(moving) == (1, 0, 0), 'do not substitute a destination for an invalid map or instance'
                    hub_rejections.append(hub_instance_id)
                    wait_world_move_rejections(server, log_path, moving_id, hub_rejections)
                # 이어서 보낸 요청은 인수 후 맵에서 거절되어야 한다.
                moving.sendall(world_move_frame(entry_map_id) + world_move_frame(entry_map_id) + login_frame('123'))
                result, map_id, instance_id = read_world_move(moving)
                assert result == 0 and map_id == entry_map_id and instance_id not in (0, hub_instance_id)
                assert read_world_move(moving) == (1, 0, 0), 'a loading player cannot start another move'
                wait_world_move_rejections(server, log_path, moving_id, hub_rejections + [instance_id])
                assert read_login(moving) == (1, 0, 0), 'the map rejects login without touching the hub'
                moving.sendall(world_move_frame(map_id, instance_id))
                assert read_world_move(moving) == (1, 0, 0), 'the current map is not a new destination'
                wait_world_move_rejections(server, log_path, moving_id, hub_rejections + [instance_id, instance_id])
                # 완료 요청은 대기 중인 플레이어를 Map 데이터의 스폰 좌표(0, 0)에 한 번만 입장시킨다.
                moving.sendall(completion_frame() + completion_frame() + world_move_frame(map_id, instance_id))
                result, net_entity_id, spawn_x_cm, spawn_y_cm = read_completion(moving)
                assert result == 0 and net_entity_id != 0 and (spawn_x_cm, spawn_y_cm) == (0, 0)
                assert read_completion(moving) == (1, 0, 0, 0), 'an entered player has nothing left to complete'
                assert read_world_move(moving) == (1, 0, 0), 'the current map is still not a new destination after entry'
                wait_world_move_rejections(server, log_path, moving_id, hub_rejections + [instance_id] * 3)
                moving.settimeout(0.25)
                try:
                    unexpected = moving.recv(1)
                except TimeoutError:
                    pass
                else:
                    raise AssertionError(f'loading connection closed or emitted an unexpected packet: {unexpected!r}')
            wait_player_disconnected(server, log_path, moving_id, 1)
            # 이동 승인만 받고 완료 요청 없이 끊긴 연결은 맵이 입장 대기 상태에서 정리한다.
            loading_id = moving_id + 1
            with connect(port, server) as loading:
                send_login(loading, '456')
                assert read_login(loading) == (0, loading_id, expected_town_map_id)
                loading.sendall(world_move_frame(expected_town_map_id))
                result, map_id, loading_instance_id = read_world_move(loading)
                assert result == 0 and map_id == expected_town_map_id and loading_instance_id not in (0, hub_instance_id)
            wait_player_disconnected(server, log_path, loading_id, 1)
            # 로그인 요청 없이 바로 끊긴 연결도 허브 명단에서 정리한다.
            unlogged_id = loading_id + 1
            with connect(port, server):
                pass
            wait_player_disconnected(server, log_path, unlogged_id, 0)
            # 체크섬이 맞지 않는 패킷은 처리하지 않고 연결을 끊는다. 이동 요청에서 한 비트만 바꾼다.
            broken_id = unlogged_id + 1
            with connect(port, server) as broken:
                send_login(broken, '789')
                assert read_login(broken) == (0, broken_id, expected_town_map_id)
                frame = bytearray(world_move_frame(expected_town_map_id))
                frame[-1] ^= 1
                broken.sendall(frame)
                try:
                    received = broken.recv(1)
                except ConnectionResetError:
                    received = b''
                assert received == b'', 'a packet with a wrong checksum gets no answer'
            wait_player_disconnected(server, log_path, broken_id, 1)
            server.stdin.write(b'/exit\n')
            server.stdin.flush()
            assert server.wait(timeout=10) == 0
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    check_startup_info(log_path, port)
    text = log_path.read_text(encoding='utf-8', errors='replace')
    assert re.findall(rf'event=player_disconnected player_id={moving_id} had_character=([01])([^|]*) \|', text) == [
        ('1', ' owner=map')], 'only the map may clean up after handoff, exactly once'
    assert re.findall(rf'event=player_disconnected player_id={loading_id} had_character=([01])([^|]*) \|', text) == [
        ('1', ' owner=map')], 'the map cleans up a player that disconnects while loading, exactly once'
    assert [entry for entry in read_disconnects(log_path) if entry[0] == unlogged_id] == [(unlogged_id, 0)]

    assert re.findall(r'event=world_entered player_id=(\d+) instance_id=(\d+) net_entity_id=(\d+) '
                      r'spawn_x_cm=(-?\d+) spawn_y_cm=(-?\d+) \|', text) == [
        (str(moving_id), str(instance_id), str(net_entity_id), '0', '0')], (
        'exactly one confirmed entry with the replied values; a player that never completed must not enter')

    initialized = re.findall(r'event=character_attached player_id=(\d+) current_hp=(\d+) max_hp=(\d+) '
                             r'attack=(\d+) defense=(\d+) move_speed_cm_per_second=(\d+) \|', text)
    assert [tuple(map(int, fields)) for fields in initialized] == [
        (player_id, 100, 100, 10, 5, 450) for player_id in (*range(first_id, first_id + 5), broken_id)
    ], initialized
    print('PASS: game data startup, login, world move, world entry, loading disconnect, wrong checksum, exclusive receive handoff, cleanup, reconnect, /exit')


def run_showing_log(executable, workspace):
    try:
        run(executable, workspace)
    except Exception:
        log = workspace / 'server.log'
        if log.is_file():
            print(log.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
        raise


SCENES = {'main': run_showing_log}

if __name__ == '__main__':
    run_scenes(SCENES)
