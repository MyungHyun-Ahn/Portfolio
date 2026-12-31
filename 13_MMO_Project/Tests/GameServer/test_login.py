import csv
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

from net_frame import encode_frame, read_frame

ROOT = Path(__file__).resolve().parents[2]
STARTUP_STAGES = ('config_loaded', 'logger_started', 'profiler_started', 'contents_started')


def source_file(source, name):
    """GameServer 소스는 역할별 하위 디렉터리에 있으므로 파일 이름으로 찾는다."""
    return next(source.rglob(name))


def check_login_packet_boundary():
    source = ROOT / 'Server/GameServer'
    adapter = source_file(source, 'CGameServer.cpp').read_text(encoding='utf-8')
    header = source_file(source, 'CGameServer.h').read_text(encoding='utf-8')
    leave = re.search(r'void CGameServer::OnClientLeave\([^)]*\)\s*noexcept\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert leave, 'check the network disconnect callback'
    direct, found, fallback = leave[1].partition('m_runtime.PostCompletion(')
    assert found and re.search(r'if \(releaseSession\(sessionId\)\)\s*\{\s*return;\s*\}', direct), (
        'a registered disconnect must bypass the hub retry')
    assert fallback.startswith('m_pHub->GetContentsHandle(),') and 'releaseSession(sessionId);' in fallback, (
        'only a missing registration is retried behind the pending hub admission')
    release = re.search(r'bool CGameServer::releaseSession\([^)]*\)\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert release, 'disconnect must retire the connection mapping'
    before_cleanup, found, _ = release[1].partition('PostCompletion(')
    assert found and re.search(r'if \(!m_playerSessions\.RemoveSession\(sessionId, playerId, ownerInstanceId\)\)'
                               r'\s*\{\s*return false;\s*\}', before_cleanup), (
        'only a missing mapping may request a hub retry')
    assert re.findall(r'\breturn\s+(\w+)\s*;', release[1]) == ['false', 'true'] and release[1].rstrip().endswith('return true;'), (
        'successful removal must not retry even if the cleanup mailbox is closed')
    assert 'PostCompletion(m_runtime.GetContentsHandle(ownerInstanceId),' in release[1], 'route to the captured owner'
    assert 'findPlayerContentsOnOwnerWorker(ownerInstanceId)' in release[1], 'resolve cleanup only on the owner worker'
    for name in ('CWorldHubContents.h', 'CWorldHubContents.cpp', 'CCharacter.h', 'CCharacter.cpp'):
        text = source_file(source, name).read_text(encoding='utf-8')
        assert not re.search(r'\b(?:HandleReqLogin|SReqLogin|SendResLogin)\b', text), name
    handler = re.search(r'\bbool CGameServer::HandleReqLogin\([^)]*\)\s*noexcept\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert handler, 'CGameServer must own the login handler'
    body = handler[1]
    assert 'm_playerSessions.GetPlayerId(sessionId)' in body, 'resolve the PlayerId of the current connection'
    assert 'hub.HasCharacter(*playerId)' in body, 'check duplicate login by PlayerId'
    assert not re.search(r'\bSendResLogin\s*\(', header), 'do not wrap the generated login sender in CGameServer'
    assert 'private Game::CServerPacketSender' in header, 'implement the generated sender in CGameServer'
    assert 'CLoginPacketSender' not in adapter and 'WasQueued' not in adapter, 'do not retain a login adapter'
    assert 'CGameServer::sendPacket(' not in adapter and not re.search(r'\bbool sendPacket\(', header), (
        'the generated sender must call the network server without a GameServer hook')
    send_check = re.search(r'if\s*\(!SendResLogin\(sessionId,[^\n]*\)\)\s*\{\s*return false;\s*\}', body)
    assert send_check, 'check the generated send result in the handler'
    assert 'AttachCharacter(' not in body[:send_check.end()], 'attach only after queue admission'
    for condition, code in ((r'hub\.HasCharacter\(\*playerId\)', 'DuplicateLogin'),
                            (r'id\.empty\(\) \|\| [^\n]+', 'InvalidLoginId')):
        assert re.search(rf'if \({condition}\)\s*\{{\s*'
                         rf'\(void\)SendResLogin\(sessionId, GameData::EResultCode::{code}, \{{\}}\);\s*'
                         r'return false;', body), f'wrong response in the {code} branch'


def check_contents_receive_boundary():
    source = ROOT / 'Server/GameServer'
    player_contents = source_file(source, 'CPlayerContents.cpp').read_text(encoding='utf-8')
    frame = re.search(r'void CPlayerContents::OnUpdate\([^)]*\)\s*\{(.*?)^\t\}', player_contents, re.M | re.S)
    assert frame and 'm_players.begin()' in frame[1], 'drain from the owning roster'
    assert re.search(r'const auto playerId = \(player\+\+\)->first;\s*m_server\.DrainPlayerPackets\(playerId\);', frame[1]), (
        'advance the owner roster before dispatch can remove the current player')
    adapter = source_file(source, 'CGameServer.cpp').read_text(encoding='utf-8')
    drain = re.search(r'void CGameServer::DrainPlayerPackets\([^)]*\)\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert drain and 'm_playerBySession' not in drain[1], 'no global session scan'
    body = drain[1]
    before_loop, found, loop = body.partition('for (')
    route = re.search(r'const auto (\w+) = m_playerSessions\.GetSessionId\(playerId\);\s*'
                      r'if \(!\1\)\s*\{\s*return;\s*\}', before_loop)
    assert found and route, 'skip unmapped players before acquiring the receive scope'
    scope = re.search(rf'const auto (\w+) = AcquireRecvSession\(\*{route[1]}\);', before_loop[route.end():])
    assert scope and body.count('AcquireRecvSession(') == 1, 'acquire one session reference outside the loop'
    assert re.search(rf'{scope[1]}\.PopRecvPacket\(\);\s*if \(!\w+\)\s*\{{\s*return;\s*\}}\s*'
                     r'uint16 opcode = 0;\s*'
                     r'std::chrono::steady_clock::duration elapsed\{\};\s*'
                     r'if \(!Game::DispatchServerPacket\(', loop), 'pop and dispatch one packet at a time'
    assert 'TryPopRecvPacket(' not in body, 'do not acquire a new session reference for each packet'
    assert re.search(r'if \(!Game::DispatchServerPacket\([^\n]+\)\)\s*\{\s*(?://[^\n]*\n\s*)?'
                     rf'(?:\(void\))?releaseSession\(\*{route[1]}\);\s*Disconnect\(\*{route[1]}\);\s*return;', drain[1]), (
        'retire the receive route before requesting asynchronous disconnect')
    assert re.search(r'if \(opcode == static_cast<uint16>\(Game::EPacketType::ReqWorldMove\) \|\|\s*'
                     r'opcode == static_cast<uint16>\(Game::EPacketType::ReqRevive\)\)\s*'
                     r'\{[^{}]*\breturn;', drain[1]), 'the old worker cannot pop any more packets after the move or revive handler'
    assert 'ownerInstanceId' not in drain[1], 'the owning worker decides who can consume'


def check_player_session_mapping_boundary():
    source = ROOT / 'Server/GameServer'
    adapter = source_file(source, 'CGameServer.cpp').read_text(encoding='utf-8')
    header = source_file(source, 'CGameServer.h').read_text(encoding='utf-8')
    assert re.search(r'\bCPlayerSessionRegistry\s+m_playerSessions;', header), 'CGameServer owns the registry by value'
    assert not re.search(r'\b(?:m_playerBySession|m_sessionByPlayer|m_ownerByPlayer|m_playerSessionsRWLock)\b', adapter + header), (
        'keep the indexes and their lock inside the registry')
    assert 'm_playerSessions.RegisterSession(sessionId, Contents::CWorldHubContents::kInstanceId)' in adapter
    hub = source_file(source, 'CWorldHubContents.h').read_text(encoding='utf-8')
    assert 'void RegisterPlayer(PlayerId playerId);' in hub and 'm_lastPlayerId' not in hub, 'the Hub receives only the issued ID'


def check_world_move_routing_boundary():
    source = ROOT / 'Server/GameServer'
    adapter = source_file(source, 'CGameServer.cpp').read_text(encoding='utf-8')
    header = source_file(source, 'CGameServer.h').read_text(encoding='utf-8')
    handler = re.search(r'bool CGameServer::HandleReqWorldMove\([^)]*\)\s*noexcept\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert 'thread_local' not in adapter + header, 'do not relay the decoded packet through hidden thread-local state'
    assert handler and 'movePlayerToMap(*playerId, *pSource, packet.m_mapId, packet.m_instanceId' in handler[1], (
        'the move handler passes the requested map to the function it shares with the revival')
    assert 'm_defaultTownMapId' not in handler[1], 'the move handler does not choose a first-entry map'
    revive = re.search(r'bool CGameServer::HandleReqRevive\([^)]*\)\s*noexcept\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert revive and 'movePlayerToMap(*playerId, *pSource, mapData.GetRespawnMapId(), 0' in revive[1], (
        'a revival in the town goes through the same function as a map move')
    shared = re.search(r'bool CGameServer::movePlayerToMap\([^)]*\)\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert shared and 'PostCompletion' not in shared[1] and 'source.MovePlayerTo(playerId,' in shared[1], (
        'call the current content directly')
    assert 'FindOrCreateMap(mapId, instanceId,' in shared[1] and adapter.count('FindOrCreateMap(') == 1, (
        'one function validates the target map and finds its instance')
    owner = source_file(source, 'CPlayerContents.cpp').read_text(encoding='utf-8')
    transfer = re.search(r'bool CPlayerContents::MovePlayerTo\([^)]*\)\s*\{(.*?)^\t\}', owner, re.M | re.S)
    assert transfer and re.search(r'if \(!target\.QueueWorldMove\([^\n]+\)\)\s*\{\s*target\.CancelWorldMoveReservation\(\);'
                                  r'\s*return false;\s*\}'
                                  r'\s*m_players\.erase\(player\);', transfer[1]), (
        'failed enqueue leaves the source entry untouched; successful enqueue removes it without reinsertion')
    destination = source_file(source, 'CMap.cpp').read_text(encoding='utf-8')
    map_transfer = re.search(r'bool CMap::MovePlayerTo\([^)]*\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert map_transfer and re.fullmatch(
        r'\s*Object::Character::CCharacter &character = \*m_players\.find\(playerId\)->second;\s*'
        r'const auto netEntityId = character\.GetNetEntityId\(\);\s*'
        r'character\.OnLeaveMap\(\);\s*character\.SetMap\(nullptr\);\s*'
        r'if \(!Contents::CPlayerContents::MovePlayerTo\([^\n]+\)\)\s*\{\s*'
        r'character\.SetMap\(this\);\s*return false;\s*\}\s*'
        r'LeaveObject\(netEntityId\);\s*'
        r'm_occupancy\.fetch_sub\(1\);\s*return true;\s*',
        re.sub(r'//[^\n]*', '', map_transfer[1])), (
        'capture the entity ID, end the work in this map (OnLeaveMap) and clear the map pointer before the handoff, '
        'restore the pointer when it fails; '
        'leave the sector, notify the departure and release one slot only after it succeeds')
    leave = re.search(r'void CMap::LeaveObject\([^)]*\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert leave and re.fullmatch(
        r'\s*const auto cell = m_sectorGrid\.LeaveObject\(netEntityId\);\s*'
        r'if \(cell\)\s*\{\s*notifyDespawn\(netEntityId, \*cell\);\s*\}\s*',
        leave[1]), 'leaving uses only the entity ID, so it is safe after the character was handed to another map'
    update = re.search(r'void CMap::updateFrame\([^)]*\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert update and re.match(r'\s*removeDisconnectedPlayers\(\);\s*acceptIncomingPlayers\(\);\s*disconnectExpiredPendingPlayers\(\);\s*'
                               r'Contents::CPlayerContents::OnUpdate\(frameInterval\);',
                               re.sub(r'//[^\n]*', '', update[1])), (
        'remove disconnected players and adopt the captured batch before reading player packets')
    disconnect = re.search(r'void CMap::OnPlayerDisconnected\([^)]*\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    disconnect_code = re.sub(r'//[^\n]*', '', disconnect[1]) if disconnect else ''
    assert 'm_disconnectedPlayerIds.push_back(playerId);' in disconnect_code and 'LeaveObject(' not in disconnect_code, (
        'the disconnect callback runs outside the frame, where every despawn would call WSASend on the map worker')
    remove = re.search(r'void CMap::removeDisconnectedPlayers\(\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert remove and 'LeaveObject(' in re.sub(r'//[^\n]*', '', remove[1]), 'the frame removes disconnected players and notifies the departure'
    batch = re.search(r'void CMap::acceptIncomingPlayers\(\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert batch and re.search(r'\{\s*std::lock_guard worldMoveQueueLock\(m_worldMoveQueueLock\);\s*'
                                r'incoming\.swap\(m_worldMoveQueue\);\s*\}[^;]*'
                                r'acceptWorldMove\(playerId, std::move\(spCharacter\), approve\);', batch[1]), (
        'the target frame releases the queue lock before adoption and approval')
    assert 'm_worldMoveQueue.emplace_back(playerId, std::move(spCharacter), std::move(approve));' in destination, (
        'the existing queue owns both the character and the callback')
    assert 'm_worldMoveApprovalLock' not in adapter + header and 'm_isWorldMoveApprovalClosed' not in adapter + header, (
        'closing move queues must not prevent already-dequeued work from finishing')
    stop = re.search(r'void CGameServer::StopContents\(\)\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert stop and re.search(r'CloseWorldMoveQueues\(\);\s*m_runtime\.Stop\(\);\s*'
                              r'm_playerSessions\.Clear\(\);', stop[1]), (
        'discard queued moves, join in-flight workers, then clear the registry')
    close = re.search(r'void CMap::CloseWorldMoveQueue\(\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert close and re.search(r'WorldMoveVec discarded;\s*\{\s*std::lock_guard worldMoveQueueLock\(m_worldMoveQueueLock\);'
                               r'\s*m_isWorldMoveQueueClosed = true;\s*discarded\.swap\(m_worldMoveQueue\);', close[1]), (
        'close and detach only submissions that remain in the shared queue')
    assert 'ApproveWorldMove' not in adapter + header + destination, 'the map must not call a GameServer approval method'
    adopt = re.search(r'void CMap::acceptWorldMove\([^)]*\)\s*\{(.*?)^\t\}', destination, re.M | re.S)
    assert adopt and re.search(r'm_pendingPlayers\.emplace\(playerId, [^\n]+\);\s*if \(!approve\(m_mapId, GetInstanceId\(\)\)\)\s*'
                               r'\{\s*m_pendingPlayers\.erase\(playerId\);\s*m_players\.erase\(playerId\);', adopt[1]), (
        'approve after adoption and roll back the destination entries if approval fails')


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
        (player_id, 100, 100, 10, 5, 450) for player_id in range(first_id, first_id + 5)
    ], initialized
    print('PASS: game data startup, login, world move, world entry, loading disconnect, exclusive receive handoff, cleanup, reconnect, /exit')


if __name__ == '__main__':
    configuration = sys.argv[1]
    assert configuration in ('Debug', 'Release')
    worker_count = int(sys.argv[2]) if len(sys.argv) > 2 else 2
    assert worker_count in (1, 2)
    check_player_session_mapping_boundary()
    check_login_packet_boundary()
    check_contents_receive_boundary()
    check_world_move_routing_boundary()
    executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
    with tempfile.TemporaryDirectory(prefix='game-server-login-') as temp:
        workspace = Path(temp)
        try:
            run(executable, workspace, worker_count)
        except Exception:
            log = workspace / 'server.log'
            if log.is_file():
                print(log.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
