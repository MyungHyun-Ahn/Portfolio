from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
STARTUP_STAGES = ('config_loaded', 'logger_started', 'profile_manager_initialized', 'contents_started')


def check_login_packet_boundary():
    source = ROOT / 'Server/GameServer'
    adapter = (source / 'CGameServer.cpp').read_text(encoding='utf-8')
    header = (source / 'CGameServer.h').read_text(encoding='utf-8')
    release = re.search(r'void CGameServer::releaseSession\([^)]*\)\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert release, 'disconnect must retire the connection mapping'
    before_cleanup, found, _ = release[1].partition('PostCompletion(')
    assert found and 'm_playerSessions.RemoveSession(sessionId, playerId, ownerInstanceId)' in before_cleanup
    assert 'if (ownerInstanceId == CWorldHubContents::kInstanceId)' in before_cleanup, 'route to the captured owner'
    assert 'PostCompletion(m_hubHandle,' in release[1] and 'hub.get().OnPlayerDisconnected(playerId);' in release[1]
    for name in ('CWorldHubContents.h', 'CWorldHubContents.cpp', 'CCharacter.h', 'CCharacter.cpp'):
        text = (source / name).read_text(encoding='utf-8')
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
    lookup = re.search(r'const auto (\w+) = m_playerSessions\.GetSessionId\(\*playerId\);', body)
    assert lookup, 'resolve PlayerId to a network session in the handler'
    send_check = re.search(rf'if\s*\(!SendResLogin\(\*{lookup[1]},[^\n]*\)\)\s*\{{\s*return false;\s*\}}', body)
    assert send_check, 'check the generated send result in the handler'
    assert 'AttachCharacter(' not in body[:send_check.end()], 'attach only after queue admission'
    for condition, code in ((r'hub\.HasCharacter\(\*playerId\)', 'DuplicateLogin'),
                            (r'id\.empty\(\) \|\| [^\n]+', 'InvalidLoginId')):
        assert re.search(rf'if \({condition}\)\s*\{{\s*'
                         rf'\(void\)SendResLogin\(\*{lookup[1]}, GameData::EResultCode::{code}, \{{\}}\);\s*'
                         r'return false;', body), f'wrong response in the {code} branch'


def check_contents_receive_boundary():
    source = ROOT / 'Server/GameServer'
    hub = (source / 'CWorldHubContents.cpp').read_text(encoding='utf-8')
    frame = re.search(r'void CWorldHubContents::OnUpdate\(\)\s*\{(.*?)^\t\}', hub, re.M | re.S)
    assert frame and re.search(r'for \(const auto &\w+ : m_players\)', frame[1]), 'drain from the owning roster'
    assert re.search(r'\.DrainPlayerPackets\(\w+\.first\);', frame[1]), 'pass only PlayerId from the owning worker'
    adapter = (source / 'CGameServer.cpp').read_text(encoding='utf-8')
    drain = re.search(r'void CGameServer::DrainPlayerPackets\([^)]*\)\s*\{(.*?)^\t\}', adapter, re.M | re.S)
    assert drain and 'm_playerBySession' not in drain[1], 'no global session scan'
    body = drain[1]
    before_loop, found, loop = body.partition('for (')
    route = re.search(r'const auto (\w+) = m_playerSessions\.GetSessionId\(playerId\);\s*'
                      r'if \(!\1\)\s*\{\s*return;\s*\}', before_loop)
    assert found and route, 'skip unmapped players before acquiring the receive scope'
    scope = re.search(rf'const auto (\w+) = AcquireRecvSession\(\*{route[1]}\);', before_loop[route.end():])
    assert scope and body.count('AcquireRecvSession(') == 1, 'acquire one session reference outside the loop'
    assert re.search(rf'{scope[1]}\.PopRecvPacket\(\);\s*if \(!\w+\)\s*\{{\s*break;\s*\}}\s*'
                     r'if \(!Game::DispatchServerPacket\(', loop), 'pop and dispatch one packet at a time'
    assert 'TryPopRecvPacket(' not in body, 'do not acquire a new session reference for each packet'
    assert re.search(r'if \(!Game::DispatchServerPacket\([^\n]+\)\)\s*\{\s*(?://[^\n]*\n\s*)?'
                     rf'releaseSession\(\*{route[1]}\);\s*Disconnect\(\*{route[1]}\);\s*break;', drain[1]), (
        'retire the receive route before requesting asynchronous disconnect')
    assert 'ownerInstanceId' not in drain[1], 'the owning worker decides who can consume'


def check_player_session_mapping_boundary():
    source = ROOT / 'Server/GameServer'
    adapter = (source / 'CGameServer.cpp').read_text(encoding='utf-8')
    header = (source / 'CGameServer.h').read_text(encoding='utf-8')
    assert 'CPlayerSessionRegistry m_playerSessions;' in header, 'CGameServer owns the registry by value'
    assert not re.search(r'\b(?:m_playerBySession|m_sessionByPlayer|m_ownerByPlayer|m_playerSessionsRWLock)\b', adapter + header), (
        'keep the indexes and their lock inside the registry')
    assert 'm_playerSessions.RegisterSession(sessionId, CWorldHubContents::kInstanceId)' in adapter
    hub = (source / 'CWorldHubContents.h').read_text(encoding='utf-8')
    assert 'void RegisterPlayer(PlayerId playerId);' in hub and 'm_lastPlayerId' not in hub, 'the Hub receives only the issued ID'


def read_exact(peer, size):
    chunks = bytearray()
    while len(chunks) < size:
        chunk = peer.recv(size - len(chunks))
        if not chunk:
            raise EOFError('GameServer closed the connection')
        chunks.extend(chunk)
    return chunks


def login_frame(login_id):
    encoded = login_id.encode('utf-16-le')
    body = struct.pack('<HI', 1, len(encoded) // 2) + encoded
    return struct.pack('<BHBB', 0x77, len(body), 0, 0) + body


def send_login(peer, login_id):
    peer.sendall(login_frame(login_id))


def read_login(peer):
    code, size, random_key, checksum = struct.unpack('<BHBB', read_exact(peer, 5))
    assert (code, size, random_key, checksum) == (0x77, 15, 0, 0)
    opcode, result, character_id, last_map = struct.unpack('<HBQI', read_exact(peer, size))
    assert opcode == 2 and last_map == 0
    return result, character_id


def assert_rejected_and_closed(peer, result):
    expected = struct.pack('<BHBBHBQI', 0x77, 15, 0, 0, 2, result, 0, 0)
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
            re.findall(r'event=player_disconnected player_id=(\d+) had_character=([01]) \|', text)]


def wait_player_disconnected(server, log_path, player_id, had_character):
    deadline = time.monotonic() + 5
    while server.poll() is None and time.monotonic() < deadline:
        if (player_id, had_character) in read_disconnects(log_path):
            return
        time.sleep(0.025)
    raise AssertionError(f'owner did not remove player {player_id} (had_character={had_character})')


def check_startup_info(log_path, port):
    text = log_path.read_text(encoding='utf-8', errors='replace')
    stages = tuple(event for event in re.findall(r'\bevent=(\w+)', text) if event in STARTUP_STAGES)
    assert stages == STARTUP_STAGES, ('main startup stages', stages)
    for event in (*STARTUP_STAGES[1:], 'game_server_ready'):
        assert len(re.findall(r'(?m)^.*\[Info\]\[GameServer\].*\bevent=' + event + r'\b', text)) == 1, event
    assert text.count(f'event=game_server_ready port={port} |') == 1


def run(executable, workspace):
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    config, replaced = re.subn(r'(?m)^(\s*- PORT = )\d+(;)', lambda m: f'{m[1]}{port}{m[2]}', config)
    assert replaced == 1
    config, replaced = re.subn(r'(?m)^(\s*- CONSOLE_LOG_LEVEL = )\w+(;)', r'\g<1>Debug\g<2>', config)
    assert replaced == 1
    for invalid_config in (config.replace('IP = 127.0.0.1;', 'IP = 0.0.0.0;'),
                           config.replace('PACKET_MODE = Lan;', 'PACKET_MODE = Net;')):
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
            invalid_ids = ('', 'a123', ' 123', '１２３', '1' * 21)
            for player_id, invalid in enumerate(invalid_ids, start=1):
                with connect(port, server) as peer:
                    peer.sendall(login_frame(invalid) + login_frame('123'))
                    assert_rejected_and_closed(peer, 2)
                wait_player_disconnected(server, log_path, player_id, 0)
            first_id = len(invalid_ids) + 1
            with connect(port, server) as peer:
                send_login(peer, '00123')
                assert read_login(peer) == (0, first_id)
                with connect(port, server) as other:
                    send_login(other, '00123')
                    assert read_login(other) == (0, first_id + 1)
                    send_login(other, '42')
                    assert_rejected_and_closed(other, 3)
                wait_player_disconnected(server, log_path, first_id + 1, 1)
                send_login(peer, '00123')
                assert_rejected_and_closed(peer, 3)
            wait_player_disconnected(server, log_path, first_id, 1)
            with connect(port, server) as reconnected:
                send_login(reconnected, '0')
                assert read_login(reconnected) == (0, first_id + 2), 'reconnect must get a fresh PlayerId'
            wait_player_disconnected(server, log_path, first_id + 2, 1)
            assert read_disconnects(log_path) == (
                [(player_id, 0) for player_id in range(1, first_id)] +
                [(first_id + 1, 1), (first_id, 1), (first_id + 2, 1)])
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
    initialized = re.findall(r'event=character_attached player_id=(\d+) current_hp=(\d+) max_hp=(\d+) '
                             r'attack=(\d+) defense=(\d+) move_speed_cm_per_second=(\d+) \|', text)
    assert [tuple(map(int, fields)) for fields in initialized] == [
        (player_id, 100, 100, 10, 5, 450) for player_id in (first_id, first_id + 1, first_id + 2)
    ], initialized
    print('PASS: game data startup, character stats, endpoint restrictions, invalid IDs, routing, duplicates, cleanup, reconnect, /exit')


if __name__ == '__main__':
    configuration, = sys.argv[1:]
    assert configuration in ('Debug', 'Release')
    check_player_session_mapping_boundary()
    check_login_packet_boundary()
    check_contents_receive_boundary()
    executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
    with tempfile.TemporaryDirectory(prefix='game-server-login-') as temp:
        workspace = Path(temp)
        try:
            run(executable, workspace)
        except Exception:
            log = workspace / 'server.log'
            if log.is_file():
                print(log.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
