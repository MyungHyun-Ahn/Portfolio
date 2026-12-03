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


def command(listener, log):
    # A staged Development game can exercise updated code while Live Coding locks the Editor target.
    launch = [os.environ['UE_GAME']] if os.environ.get('UE_GAME') else [EDITOR, str(ROOT / 'Client/MMO_Client/MMO_Client.uproject'), '-game']
    return [*launch, '-nullrhi', '-nosound', '-unattended', '-nop4', '-nosplash', '-seconds=8', '-forcelogflush', '-ExecCmds=MMO.Test.WorldEntry', f'-abslog={log}', f'-MMOGamePort={listener.getsockname()[1]}']


def run(case):
    log = OUT / (case + '.log')
    result = {'case': case, 'frames': []}
    after = None
    sample = r'accepted=1 controller=1 pawn=1 moveBlocked=0 lookBlocked=0 object=(\d+) x=-121\.00 y=212\.00'
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = command(listener, log)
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



def nearby(case, directory):
    log = directory / (case + '.log')
    result = {'case': case, 'wire': [], 'observations': []}
    sequence = 0
    owner = world = None

    def observe(rows, *, failed=0, self_spawn=False, new_world=False):
        nonlocal sequence, owner, world
        # Only consume new observations. The UE ticker logs changes, not expected values.
        pattern = r'event=nearby_wire owner=(\d+) world=([0-9A-Fa-f]{32}) failed=(\d) pawns=(\d+) self=(\d+) xy=([^ ]+) rows=\[([^\]]*)\]'
        deadline = time.monotonic() + 6
        while time.monotonic() < deadline:
            matches = list(re.finditer(pattern, log.read_text(encoding='utf-8-sig', errors='replace')))
            while sequence < len(matches):
                m = matches[sequence]
                sequence += 1
                o, w, f, count, pawn, xy, actors = m.groups()
                result['observations'].append(m.group())
                assert owner in (None, o), m.group()
                owner = o
                if new_world and w == world:
                    assert not actors and count == '0', m.group()
                    continue
                assert new_world or world in (None, w), m.group()
                world = w
                assert int(f) == failed and int(count) == int(self_spawn), m.group()
                assert bool(int(pawn)) == self_spawn and xy == ('-121:212' if self_spawn else '0:0'), m.group()
                parsed = [a.split(':', 1) for a in actors.split(',') if a]
                assert sorted(v for _, v in parsed) == sorted(rows), m.group()
                return {v: obj for obj, v in parsed}
            time.sleep(.02)
        raise AssertionError(('missing observation', case, rows, sequence))

    def transmit(conn, fmt, *args):
        result['wire'].append({'tx': struct.pack('<' + fmt, *args).hex()})
        send(conn, fmt, *args)

    def expect(conn, data):
        actual = frame(conn)
        result['wire'].append({'rx': actual.hex()})
        assert actual == data, (actual.hex(), data.hex())

    def entry(conn, account):
        conn.settimeout(12)
        expect(conn, struct.pack('<HI', 1, len(account)) + account.encode('utf-16le'))
        transmit(conn, 'HBQI', 2, 0, 23, 7)
        expect(conn, struct.pack('<HIQ', 3, 7, 0))
        transmit(conn, 'HBIQ', 4, 0, 7, 9000000001)
        expect(conn, b'\x05\x00')

    def spawn(conn, entity, x, y, name):
        raw = name.encode('utf-16le')
        transmit(conn, f'HBQiiBiiI{len(raw)}s', 7, 1, entity, x, y, 0, 0, 0, len(raw)//2, raw)

    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(60)
        cmd = command(listener, log) + ['-NearbyWire']
        if case == 'Reconnect':
            cmd.append('-NearbyRetry')
        p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        result.update(pid=p.pid, command=cmd)
        try:
            conn, _ = listener.accept()
            with conn:
                entry(conn, '407')
                observe([])
                remaining = {}
                a, b = 0x100000007, 0x200000007
                first, updated, other = '-12:31:Alpha', '43:-52:Bravo', '-61:72:Beta'
                if case != 'Empty':
                    spawn(conn, a, -12, 31, 'Alpha')
                    actor = observe([first])[first]
                if case == 'Ordered':
                    spawn(conn, a, 43, -52, 'Bravo')
                    assert observe([updated])[updated] == actor
                    spawn(conn, b, -61, 72, 'Beta')
                    both = observe([updated, other])
                    assert both[updated] == actor != both[other]
                    transmit(conn, 'HQ', 8, a)
                    assert observe([other])[other] == both[other]
                    transmit(conn, 'HQ', 8, a)
                    # Ordered TCP fence: a changed label on B proves the no-op was passed.
                    spawn(conn, b, -61, 72, 'Fence')
                    remaining = observe(['-61:72:Fence'])
                    assert list(remaining.values()) == [both[other]]
                if case == 'Reconnect':
                    conn.close()
                    observe([], failed=1)
                    listener.settimeout(10)
                    conn, _ = listener.accept()
                with conn:
                    if case == 'Reconnect':
                        entry(conn, '408')
                        observe([], new_world=True)
                    if case == 'CompletionRejected':
                        transmit(conn, 'HBQii', 6, 1, 0, 0, 0)
                        observe([])  # Same world, still connected; rejection itself clears Alpha.
                        spawn(conn, b, -61, 72, 'Late')
                        transmit(conn, 'HQ', 8, a)
                    else:
                        transmit(conn, 'HBQii', 6, 0, 9000000055, -121, 212)
                        assert observe(remaining, self_spawn=True) == remaining
                        if case == 'Ordered':
                            transmit(conn, 'HQ', 8, b)
                            observe([], self_spawn=True)
                            spawn(conn, b, -61, 72, 'After')
                            observe(['-61:72:After'], self_spawn=True)
                    try:
                        unexpected = frame(conn)
                    except (EOFError, ConnectionResetError):
                        pass
                    else:
                        raise AssertionError(('extra client frame', unexpected.hex()))
            result['exit'] = p.wait(timeout=30)
            text = log.read_text(encoding='utf-8-sig', errors='replace')
            if case == 'CompletionRejected':
                assert text.count('event=nearby_wire ') == sequence, 'late notification changed rejected world'
            expected_self = int(case != 'CompletionRejected')
            assert result['exit'] == 0 and text.count('event=self_spawned') == expected_self
            assert text.count('event=self_spawned id=9000000055 x=-121 y=212') == expected_self
            assert text.count('event=world_ready') == (2 if case == 'Reconnect' else 1)
            result['pass'] = True
        except Exception as error:
            result.update({'pass': False, 'error': repr(error)})
            raise
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            (directory / (case + '.json')).write_text(json.dumps(result, indent=2), encoding='utf8')
    return {'case': case, 'pid': p.pid, 'exit': result['exit'], 'observations': sequence, 'pass': True}


if __name__ == '__main__':
    if sys.argv[1:] == ['Nearby']:
        if not __debug__:
            sys.exit('assertions required')
        directory = ROOT / 'Build/Tests/NearbyWire'
        directory.mkdir(parents=True, exist_ok=True)
        summary = []
        for case in ('Ordered', 'Empty', 'Reconnect', 'CompletionRejected'):
            summary.append(nearby(case, directory))
        (directory / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf8')
        print(summary)
        sys.exit(0)
    OUT.mkdir(parents=True, exist_ok=True)
    for scenario in sys.argv[1:] or ['Success', 'WrongTicket', 'MissingLevel', 'Disconnect', 'Rejected']:
        run(scenario)
