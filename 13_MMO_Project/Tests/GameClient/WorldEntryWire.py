"""Run from the checkout after building MMO_ClientEditor (UE_EDITOR may override the exe)."""
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import re
import time

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Build/Tests/GameClientStep3'
EDITOR = os.environ.get('UE_EDITOR', 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe')


def exact(sock, size):
    data = bytearray()
    while len(data) < size:
        block = sock.recv(size - len(data))
        if not block:
            if data:
                raise ValueError('partial frame')
            raise EOFError
        data.extend(block)
    return bytes(data)


def frame(sock):
    code, length, key, checksum = struct.unpack('<BHBB', exact(sock, 5))
    assert (code, key, checksum) == (0x77, 0, 0)
    return exact(sock, length)


def send(sock, fmt, *values):
    data = struct.pack('<' + fmt, *values)
    sock.sendall(struct.pack('<BHBB', 0x77, len(data), 0, 0) + data)


def wait_log(log, pattern):
    deadline = time.monotonic() + 6
    while time.monotonic() < deadline:
        m = re.search(pattern, log.read_text(encoding='utf-8-sig', errors='replace'))
        if m:
            return m
        time.sleep(0.02)
    raise AssertionError(pattern)


def run(case):
    log = OUT / (case + '.log')
    result = {'case': case, 'frames': []}
    after = None
    sample = r'accepted=1 controller=1 pawn=1 moveBlocked=0 lookBlocked=0 object=(\d+) x=-121\.00 y=212\.00'
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = [EDITOR, str(ROOT / 'Client/MMO_Client/MMO_Client.uproject'), '-game', '-nullrhi', '-nosound', '-unattended', '-nop4', '-nosplash', '-seconds=8', '-forcelogflush', '-ExecCmds=MMO.Test.WorldEntry', f'-abslog={log}', f'-MMOGamePort={listener.getsockname()[1]}']
        if case in ('WrongTicket', 'MissingLevel'):
            cmd.append('-Test' + case)
        p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(45)
                login = frame(conn)
                assert login[:2] == b'\x01\x00' and login.endswith('407'.encode('utf-16le')), login.hex()
                result['frames'].append(login.hex())
                send(conn, 'HBQI', 2, 0, 23, 7)
                move = frame(conn)
                assert move == struct.pack('<HIQ', 3, 7, 0), move.hex()
                result['frames'].append(move.hex())
                if case == 'Rejected':
                    send(conn, 'HBIQ', 4, 1, 0, 0)
                else:
                    send(conn, 'HBIQ', 4, 0, 7, 9000000001)
                if case != 'Disconnect':
                    while True:
                        try:
                            data = frame(conn)
                        except (EOFError, ConnectionResetError):
                            break
                        result['frames'].append(data.hex())
                        assert data == b'\x05\x00' and case == 'Success' and len(result['frames']) == 3, result
                        wait_log(log, r'accepted=1 controller=1 pawn=0 moveBlocked=1 lookBlocked=1')
                        send(conn, 'HBQii', 6, 0, 9000000055, -121, 212)
                        obj = wait_log(log, sample).group(1)
                        send(conn, 'HBQii', 6, 0, 9000000055, -121, 212)
                        after = log.stat().st_size
                        result['object'] = obj
            result['exit'] = p.wait(timeout=45)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    result['events'] = [s for s in text.splitlines() if 'event=world_' in s or 'event=entry_test_observation' in s]
    (OUT / (case + '.json')).write_text(json.dumps(result, indent=2), encoding='utf8')
    assert result['exit'] == 0 and len(result['frames']) == (3 if case == 'Success' else 2), result
    assert text.count('event=world_ready') == int(case == 'Success'), result
    if case == 'Success':
        assert text.count('event=self_spawned id=9000000055 x=-121 y=212') == 1
        assert after is not None
        later = log.read_bytes()[after:].decode('utf8', errors='replace')
        assert set(re.findall(sample, later)) == {result['object']}, result
    if case == 'WrongTicket':
        assert ('ticks=100 accepted=1 controller=1 pawn=' + str(int(case == 'Success'))) in text, result
    if case == 'MissingLevel':
        assert 'TravelFailure' in text and 'NonexistentStep2Test' in text, result
    print(case, 'PASS', result['frames'], flush=True)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    for scenario in sys.argv[1:] or ['Success', 'WrongTicket', 'MissingLevel', 'Disconnect', 'Rejected']:
        run(scenario)
