"""Compare GameServer (Debug) with DELEGATE_POLICY None and PersistentOverload under a churn-made load imbalance.

It needs the Debug-only per-player busy wait in CMap::OnUpdate, which is not in the source by default: put the block
from Docs/Plan/Server/011 (GameServer 부하 불균형 비교) back and build Debug before running. Without it no worker gets
near the policy's overload threshold and both runs look the same.
Field (MapId 2) capacity is lowered to 200 in a copied table. Six dummy waves of 200 enter one after another; a player
joins the fullest map with room, so each wave fills one Field instance. After every wave is in, the waves whose maps
sit outside the two most-loaded workers are killed. Their maps empty and are retired, leaving two workers with two
full maps each while the others idle. With the policy on, those workers should hand a map to an idle worker.

Results go to Build/Tests/Evidence/DelegateLoad/<policy>/result.json next to the server log and profile CSVs.
A run is valid only if every kept dummy exits 0 with a RunSummary and no failure and profile CSVs exist; otherwise
result.json still gets written with valid=false and the reasons, and the script exits 1.
usage: python delegate_load_compare.py [None|PersistentOverload ...]
"""
import csv
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import time

from test_dummy_client import set_key
from test_login import GAME_DATA_TABLES, ROOT

SERVER_EXE = ROOT / 'Build/Server/Debug/GameServer/GameServer.exe'
DUMMY_DIR = ROOT / 'Build/Client/Release/DummyClient'
EVIDENCE = ROOT / 'Build/Tests/Evidence/DelegateLoad'

WORKERS = 4
WAVES = 6
WAVE_SIZE = 200
FIELD_CAPACITY = 200
WAVE_GAP_S = 10        # one wave fills its map before the next starts
SETTLE_S = 10          # after the last wave, before reading the layout
RETIRE_WAIT_S = 45     # empty map idle timeout is 30 s
WINDOW_S = 150         # measurement after the killed waves' maps are retired
PROFILE_INTERVAL_S = 10


def free_port():
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        return probe.getsockname()[1]


def build_data():
    """Generate server data with the Field capacity lowered; reused across runs."""
    out = EVIDENCE / 'data'
    if (out / 'Generated/Data/Server').is_dir():
        return out / 'Generated/Data/Server'
    shutil.rmtree(out, ignore_errors=True)
    source = out / 'Csv'
    shutil.copytree(ROOT / 'GameData/Csv', source)
    path = source / 'Map.csv'
    with path.open(encoding='utf-8-sig', newline='') as file:
        rows = list(csv.reader(file))
    fields = next(row for row in rows if row[0] == '#Field')
    field = next(row for row in rows if row[0] == '' and row[fields.index('MapId')] == '2')
    field[fields.index('MaxUserCount')] = str(FIELD_CAPACITY)
    with path.open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows(rows)
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release', '--', '--emit',
                    str(source), str(out / 'Generated'), *GAME_DATA_TABLES], check=True, timeout=180, cwd=ROOT,
                   stdout=subprocess.DEVNULL)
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


def start_wave(work, wave, port, run_duration_s):
    dummy_dir = work / f'dummy{wave + 1}'
    dummy_dir.mkdir()
    shutil.copy2(DUMMY_DIR / 'DummyClient.exe', dummy_dir)
    shutil.copytree(DUMMY_DIR / 'Data', dummy_dir / 'Data')
    config = (DUMMY_DIR / 'DummyClientConfig.conf').read_text(encoding='utf-16')
    # Overload makes observers drift and the dummy stops at its first failure, so the drift check stays off.
    for key, value in (('PORT', port), ('CLIENT_COUNT', WAVE_SIZE), ('BOT_PREFIX', f'W{wave + 1}_'),
                       ('RUN_DURATION_MS', int(run_duration_s * 1000)), ('FIELD_MAP_ID', 2), ('APP_WORKER_COUNT', 2),
                       ('ClientNetwork.WORKER_COUNT', 2), ('OBSERVER_DRIFT_CHECK', 0)):
        config = set_key(config, key, value)
    (dummy_dir / 'DummyClientConfig.conf').write_text(config, encoding='utf-16', newline='')
    return subprocess.Popen([str(dummy_dir / 'DummyClient.exe')], cwd=dummy_dir, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)


def read_layout(log_path):
    """Return (field instance ids in wave order, worker index by instance id)."""
    text = log_path.read_text(encoding='utf-8', errors='replace')
    worker_of = {int(i): int(w) for i, w in re.findall(r'event=contents_registered instance_id=(\d+) worker=(\d+)', text)}
    created = re.findall(r'event=map_instance_created map_id=(\d+) instance_id=(\d+)', text)
    fields = [int(i) for map_id, i in created if map_id == '2']
    assert len(fields) == WAVES, ('each wave should fill one Field instance', created)
    return fields, worker_of


def collect(work, server_dir, policy, layout, victims, kill_time, kill_offset_s, window, exit_codes):
    problems = [f'W{wave + 1} exit code {code}' for wave, code in sorted(exit_codes.items()) if code != 0]
    slow, submits = {}, []
    for line in (work / 'server.log').read_text(encoding='utf-8', errors='replace').splitlines():
        stamp = log_time(line)
        if stamp is None:
            continue
        match = re.search(r'event=slow_map_frame map_id=\d+ instance_id=(\d+) players=\d+ elapsed_us=(\d+)', line)
        if match and window[0] <= stamp < window[1]:
            slow.setdefault(int(match[1]), []).append(int(match[2]))
        match = re.search(r'event=delegate_submit instance_id=(\d+) to=(\d+) result=(\w+)', line)
        if match:
            submits.append({'after_kill_s': round(stamp - kill_time, 1), 'instance_id': int(match[1]),
                            'to': int(match[2]), 'result': match[3]})

    # Map.Update per worker thread and profile interval: busy share of the interval and frame count.
    # A worker with two maps needs 2 * 1000 / frame interval(50 ms) * 10 s = 400 frames per interval.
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
    for wave in range(WAVES):
        if wave in victims:
            continue
        reports = list((work / f'dummy{wave + 1}' / 'DummyReports').glob('*/RunSummary.json'))
        if len(reports) != 1:
            problems.append(f'W{wave + 1} RunSummary.json count {len(reports)}')
            continue
        summary = json.loads(reports[0].read_text(encoding='utf-8'))
        if summary['failure_count'] != 0:
            problems.append(f'W{wave + 1} failures {summary["failure_count"]}')
        dummies[f'W{wave + 1}'] = {'exit_code': summary['exit_code'], 'failures': summary['failure_count'],
                                   'move_response_ms': summary['move']['response_time_ms']}
    return {
        'valid': not problems, 'problems': problems,
        'policy': policy, 'kill_at_s': round(kill_offset_s), 'killed_waves': [v + 1 for v in victims], 'layout': layout,
        'delegate_submits': submits,
        'slow_map_frames_in_window': {i: {'count': len(v), 'max_ms': round(max(v) / 1000, 1)} for i, v in sorted(slow.items())},
        'map_update_busy%/frames_per_interval_by_thread': workers,
        'dummies(whole run)': dummies,
    }


def run(policy, data):
    work = EVIDENCE / policy
    shutil.rmtree(work, ignore_errors=True)
    server, log, port, server_dir = start_server(work, data, policy)
    total_s = WAVES * WAVE_GAP_S + SETTLE_S + RETIRE_WAIT_S + WINDOW_S
    dummies = []
    start = time.monotonic()
    try:
        for wave in range(WAVES):
            dummies.append(start_wave(work, wave, port, total_s - (time.monotonic() - start)))
            time.sleep(WAVE_GAP_S)
        time.sleep(SETTLE_S)

        fields, worker_of = read_layout(work / 'server.log')
        by_worker = {}
        for wave, instance in enumerate(fields):
            by_worker.setdefault(worker_of[instance], []).append(wave)
        keep = sorted(by_worker, key=lambda worker: (-len(by_worker[worker]), worker))[:2]
        victims = [wave for worker, waves in by_worker.items() if worker not in keep for wave in waves]
        layout = {f'w{worker}': [f'F{wave + 1}(instance {fields[wave]})' for wave in waves]
                  for worker, waves in sorted(by_worker.items())}
        print(policy, 'layout', layout, 'kill waves', [v + 1 for v in victims], flush=True)
        for victim in victims:
            dummies[victim].kill()
        kill_time, kill_offset_s = time.time(), time.monotonic() - start
        time.sleep(RETIRE_WAIT_S)
        window = (time.time(), time.time() + WINDOW_S)
        time.sleep(WINDOW_S)

        exit_codes = {wave: dummy.wait(timeout=60) for wave, dummy in enumerate(dummies) if wave not in victims}
    finally:
        for dummy in dummies:
            if dummy.poll() is None:
                dummy.kill()
        server.communicate(b'/exit\n', timeout=60)
        log.close()

    result = collect(work, server_dir, policy, layout, victims, kill_time, kill_offset_s, window, exit_codes)
    (work / 'result.json').write_text(json.dumps(result, indent=1, ensure_ascii=False), encoding='utf-8')
    print(json.dumps(result, indent=1, ensure_ascii=False), flush=True)
    return result['valid']


if __name__ == '__main__':
    POLICIES = ('None', 'PersistentOverload')
    policies = sys.argv[1:] or list(POLICIES)
    # Each policy name is a result directory under EVIDENCE that is deleted before the run.
    if any(policy not in POLICIES for policy in policies):
        sys.exit(f'usage: python delegate_load_compare.py [{"|".join(POLICIES)} ...]')
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    data = build_data()
    # Keep every run's result; fail at the end if any run was not a clean comparison.
    valid = [run(policy, data) for policy in policies]
    sys.exit(0 if all(valid) else 1)
