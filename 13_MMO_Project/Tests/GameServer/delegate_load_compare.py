"""Compare GameServer DELEGATE_POLICY None and PersistentOverload when maps of different cost share workers.

Worker assignment counts registered entries and ignores their cost. Town (MapId 1, capacity lowered to 100 in a copied
table) is filled by moving dummies and Field (MapId 2, capacity 200) by hunting dummies, so a Field map costs several
times a Town map. Waves enter in the order of WAVES: a player joins the fullest map with room, so each wave fills one
map, and a new map goes to the worker with the fewest entries (ties to the lowest index). The order F, F, T, T, F, F,
T, T is meant to leave some workers with two Field maps and others with two Town maps. No artificial load is added,
but with deferred send on, maps this size use about 2 % of a worker: for the 2026-12-15 comparison (Docs/Plan/Server/011)
BeginDeferredSend()/FlushDeferredSend() in CMap::OnUpdate were commented out and the Release server rebuilt first.
Hunting dummies pass through Town on entry; they connect slowly so they do not fill a Town instance on the way.

The layout actually made is read from the server log and printed; check it before trusting a comparison.
Results go to Build/Tests/Evidence/DelegateLoad/<policy>/result.json next to the server log and profile CSVs.
A run is valid only if every dummy exits 0 with a RunSummary and no failure and profile CSVs exist; otherwise
result.json still gets written with valid=false and the reasons, and the script exits 1.
With --churn (stability check, run it with PersistentOverload) every dummy also reconnects RECONNECT_PER_S bots a
second (Mixed), and after the layout is read the Field waves are cycled: one is killed, its map empties and is retired,
and CHURN_KILL_S later it comes back under a new bot prefix as a new Field map placed by entry count. The result lists
every delegation, map creation and retirement in time order and flags an instance moved more than once.
Reconnecting bots rejoin the fullest Field with room, so a wave's bots spread over all Field maps and a killed wave
does not empty a map. --cycle runs the wave cycling without reconnects, so a killed wave's map does empty and the
layout changes.
usage: python delegate_load_compare.py [--churn|--cycle] [None|PersistentOverload ...]
"""
import csv
from datetime import datetime, timezone
import json
import re
import shutil
import socket
import subprocess
import sys
import time

from test_dummy_client import set_key
from test_login import GAME_DATA_TABLES, ROOT

SERVER_EXE = ROOT / 'Build/Server/Release/GameServer/GameServer.exe'
DUMMY_DIR = ROOT / 'Build/Client/Release/DummyClient'
EVIDENCE = ROOT / 'Build/Tests/Evidence/DelegateLoad'

WORKERS = 4
# F: hunting wave that fills one Field map, T: moving wave that fills one Town map.
WAVES = 'FFTTFFTT'
WAVE_SIZE = {'F': 400, 'T': 200}
CAPACITY = {'1': 200, '2': 400}
CONNECTS_PER_100_MS = 2   # 20 connects per second: a 400 wave takes 20 s
WAVE_GAP_S = 40           # one wave is in before the next starts
SETTLE_S = 20             # after the last wave, before reading the layout
WINDOW_S = 180            # measurement
PROFILE_INTERVAL_S = 10
# --churn
RECONNECT_PER_S = 2       # per dummy process
CHURN_FIELD_WAVES = [wave for wave, kind in enumerate(WAVES) if kind == 'F']
CHURN_KILL_S = 60         # the killed wave's map is retired after 30 s empty
CHURN_REFILL_S = 120      # after the wave is back


def free_port():
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        return probe.getsockname()[1]


def build_data():
    """Generate server data with the Town and Field capacities of CAPACITY."""
    out = EVIDENCE / 'data'
    shutil.rmtree(out, ignore_errors=True)
    source = out / 'Csv'
    shutil.copytree(ROOT / 'GameData/Csv', source)
    path = source / 'Map.csv'
    with path.open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    for row in rows:
        if row[0] == '' and row[fields.index('MapId')] in CAPACITY:
            row[fields.index('MaxUserCount')] = str(CAPACITY[row[fields.index('MapId')]])
    with path.open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows(rows)
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release', '--', '--emit',
                    str(source), str(out / 'Generated'), *GAME_DATA_TABLES], check=True, timeout=180, cwd=ROOT,
                   stdout=subprocess.DEVNULL)
    shutil.copytree(ROOT / 'GameData/NavMesh', out / 'Generated/Data/Server/NavMesh')
    return out / 'Generated/Data/Server'


def log_time(line):
    """Log lines start with a UTC timestamp: [2026-12-14T10:18:47.375Z]."""
    match = re.match(r'\[(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d+)Z\]', line)
    return datetime.fromisoformat(match[1]).replace(tzinfo=timezone.utc).timestamp() if match else None


def start_server(work, data, policy):
    server_dir = work / 'server'
    server_dir.mkdir(parents=True)
    shutil.copy2(SERVER_EXE, server_dir)
    shutil.copytree(data, server_dir / 'Data/Server')
    port = free_port()
    config = SERVER_EXE.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in (('PORT', port), ('CONTENTS_WORKER_COUNT', WORKERS), ('DELEGATE_POLICY', policy),
                       ('CONSOLE_LOG_LEVEL', 'Info'), ('PROFILE_INTERVAL_SEC', PROFILE_INTERVAL_S)):
        config = set_key(config, key, value)
    (server_dir / 'Config.conf').write_text(config, encoding='utf-16', newline='')
    log = (work / 'server.log').open('wb')
    server = subprocess.Popen([str(server_dir / SERVER_EXE.name)], cwd=server_dir, stdin=subprocess.PIPE, stdout=log,
                              stderr=subprocess.STDOUT)
    time.sleep(3)
    assert server.poll() is None, (work / 'server.log').read_text(encoding='utf-8', errors='replace')[-3000:]
    return server, log, port, server_dir


def start_wave(work, wave, port, run_duration_s, churn=False, round_=0):
    kind = WAVES[wave]
    name = f'{kind}{wave + 1}' + (f'r{round_}' if round_ else '')
    dummy_dir = work / f'dummy_{name}'
    dummy_dir.mkdir()
    shutil.copy2(DUMMY_DIR / 'DummyClient.exe', dummy_dir)
    shutil.copytree(DUMMY_DIR / 'Data', dummy_dir / 'Data')
    config = (DUMMY_DIR / 'DummyClientConfig.conf').read_text(encoding='utf-16')
    hunts = kind == 'F'
    # Overload makes observers drift and the dummy stops at its first failure, so the drift check stays off.
    for key, value in (('PORT', port), ('CLIENT_COUNT', WAVE_SIZE[kind]), ('BOT_PREFIX', f'{name}_'),
                       ('RUN_DURATION_MS', int(run_duration_s * 1000)), ('FIELD_MAP_ID', 2 if hunts else 0),
                       ('CONNECT_ATTEMPTS_PER_INTERVAL', CONNECTS_PER_100_MS), ('Move.ENABLED', 0 if hunts else 1),
                       ('Hunt.ENABLED', 1 if hunts else 0), ('APP_WORKER_COUNT', 4 if hunts else 2),
                       ('ClientNetwork.WORKER_COUNT', 4 if hunts else 2),
                       ('OBSERVER_DRIFT_CHECK', 0), ('DISCONNECT_COUNT_PER_INTERVAL', RECONNECT_PER_S if churn else 0),
                       ('DISCONNECT_MODE', 'Mixed')):
        config = set_key(config, key, value)
    (dummy_dir / 'DummyClientConfig.conf').write_text(config, encoding='utf-16', newline='')
    return subprocess.Popen([str(dummy_dir / 'DummyClient.exe')], cwd=dummy_dir, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)


def read_layout(log_path):
    """Return the maps created so far by worker: {'w0': ['Field#12', ...]}."""
    text = log_path.read_text(encoding='utf-8', errors='replace')
    worker_of = {int(i): int(w) for i, w in re.findall(r'event=contents_registered instance_id=(\d+) worker=(\d+)', text)}
    created = re.findall(r'event=map_instance_created map_id=(\d+) instance_id=(\d+)', text)
    layout = {}
    for map_id, instance in created:
        name = {'1': 'Town', '2': 'Field'}.get(map_id, f'Map{map_id}')
        layout.setdefault(f'w{worker_of[int(instance)]}', []).append(f'{name}#{instance}')
    return dict(sorted(layout.items()))


def collect(work, server_dir, policy, layout, window, exit_codes):
    problems = [f'{name} exit code {code}' for name, code in sorted(exit_codes.items()) if code != 0]
    slow, submits, events = {}, [], []
    for line in (work / 'server.log').read_text(encoding='utf-8', errors='replace').splitlines():
        stamp = log_time(line)
        if stamp is None:
            continue
        match = re.search(r'event=slow_map_frame map_id=(\d+) instance_id=(\d+) players=\d+ elapsed_us=(\d+)', line)
        if match and window[0] <= stamp < window[1]:
            slow.setdefault(f'{match[1]}#{match[2]}', []).append(int(match[3]))
        match = re.search(r'event=delegate_submit instance_id=(\d+) to=(\d+) result=(\w+)', line)
        if match:
            submits.append({'after_window_start_s': round(stamp - window[0], 1), 'instance_id': int(match[1]),
                            'to': int(match[2]), 'result': match[3]})
        match = re.search(r'event=(delegate_submit|map_instance_created|map_instance_retire_requested|contents_unregistered|contents_registered) ([^|]*)', line)
        if match:
            events.append(f'{stamp - window[0]:+.1f}s {match[1]} {match[2].strip()}')
    moved = {}
    for submit in submits:
        moved.setdefault(submit['instance_id'], []).append(submit['after_window_start_s'])

    # Map.Update per worker thread and profile interval: busy share of the interval and frame count.
    # Each map needs 1000 / frame interval(50 ms) * 10 s = 200 frames per interval.
    workers = {}
    profiles = sorted((server_dir / 'LogFile/Profile').glob('*.csv'))
    if not profiles:
        problems.append('no profile CSV')
    for index, path in enumerate(profiles):
        with path.open(encoding='utf-8-sig', newline='') as file:
            for row in csv.DictReader(file):
                if row['section'] == 'Map.Update' and row['thread_id'] != 'all':
                    busy = float(row['total_us']) / (PROFILE_INTERVAL_S * 10_000)
                    workers.setdefault(row['thread_id'], []).append(
                        f"{index * PROFILE_INTERVAL_S}s:{busy:.0f}%/{row['count']}")

    dummies = {}
    # A killed wave leaves no RunSummary; only the dummies that ran to the end are checked.
    for name in exit_codes:
        reports = list((work / f'dummy_{name}' / 'DummyReports').glob('*/RunSummary.json'))
        if len(reports) != 1:
            problems.append(f'{name} RunSummary.json count {len(reports)}')
            continue
        summary = json.loads(reports[0].read_text(encoding='utf-8'))
        if summary['failure_count'] != 0:
            problems.append(f'{name} failures {summary["failure_count"]}')
        entry = {'exit_code': summary['exit_code'], 'failures': summary['failure_count'],
                 'ready': summary['stages']['ready'], 'move_response_ms': summary['move']['response_time_ms'],
                 'reconnects': summary['reconnect']}
        if name.startswith('F'):
            entry['skill_response_us'] = summary['hunt']['response_time_us']
        dummies[name] = entry
    return {
        'valid': not problems, 'problems': problems, 'policy': policy, 'layout_before_window': layout,
        'delegate_submits': submits, 'moved_more_than_once': {i: t for i, t in moved.items() if len(t) > 1},
        'events': events,
        'slow_map_frames_in_window': {k: {'count': len(v), 'max_ms': round(max(v) / 1000, 1)} for k, v in sorted(slow.items())},
        'map_update_busy%/frames_per_interval_by_thread': workers,
        'dummies(whole run)': dummies,
    }


def run(policy, data, mode):
    churn, cycle = mode == '--churn', mode in ('--churn', '--cycle')
    work = EVIDENCE / (policy + mode[1:])
    shutil.rmtree(work, ignore_errors=True)
    server, log, port, server_dir = start_server(work, data, policy)
    window_s = len(CHURN_FIELD_WAVES) * (CHURN_KILL_S + CHURN_REFILL_S) if cycle else WINDOW_S
    total_s = len(WAVES) * WAVE_GAP_S + SETTLE_S + window_s
    dummies = {}
    start = time.monotonic()
    try:
        for wave, kind in enumerate(WAVES):
            dummies[f'{kind}{wave + 1}'] = start_wave(work, wave, port, total_s - (time.monotonic() - start), churn)
            time.sleep(WAVE_GAP_S)
        time.sleep(SETTLE_S)

        layout = read_layout(work / 'server.log')
        print(policy, 'layout', layout, flush=True)
        window = (time.time(), time.time() + window_s)
        if cycle:
            for round_, wave in enumerate(CHURN_FIELD_WAVES, 1):
                victim = next(name for name in dummies if name.startswith(f'F{wave + 1}') and dummies[name].poll() is None)
                dummies.pop(victim).kill()
                print(f'{time.time() - window[0]:.0f}s killed {victim}', flush=True)
                time.sleep(CHURN_KILL_S)
                name = f'F{wave + 1}r{round_}'
                dummies[name] = start_wave(work, wave, port, total_s - (time.monotonic() - start), churn, round_)
                print(f'{time.time() - window[0]:.0f}s started {name}', flush=True)
                time.sleep(CHURN_REFILL_S)
        else:
            time.sleep(WINDOW_S)

        exit_codes = {name: dummy.wait(timeout=60) for name, dummy in dummies.items()}
    finally:
        for dummy in dummies.values():
            if dummy.poll() is None:
                dummy.kill()
        server.communicate(b'/exit\n', timeout=60)
        log.close()

    result = collect(work, server_dir, policy, layout, window, exit_codes)
    (work / 'result.json').write_text(json.dumps(result, indent=1, ensure_ascii=False), encoding='utf-8')
    print(json.dumps(result, indent=1, ensure_ascii=False), flush=True)
    return result['valid']


if __name__ == '__main__':
    POLICIES = ('None', 'PersistentOverload')
    args = sys.argv[1:]
    modes = [arg for arg in args if arg in ('--churn', '--cycle')]
    mode = modes[0] if len(modes) == 1 else ''
    policies = [arg for arg in args if arg not in ('--churn', '--cycle')] or list(POLICIES)
    # Each policy name is a result directory under EVIDENCE that is deleted before the run.
    if any(policy not in POLICIES for policy in policies):
        sys.exit(f'usage: python delegate_load_compare.py [--churn|--cycle] [{"|".join(POLICIES)} ...]')
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    data = build_data()
    # Keep every run's result; fail at the end if any run was not a clean comparison.
    valid = [run(policy, data, mode) for policy in policies]
    sys.exit(0 if all(valid) else 1)
