"""Loopback test for the game DummyClient.

1. Failure paths: a fake server answers login/world entry normally and then sends one wrong
   response. The dummy must report the expected failure reason and exit with code 1.
2. Real server: a few bots move, reconnect and observe each other on GameServer for a few
   seconds. Counts differ per run, so only the outcome (no failures, everyone ready) is checked.
3. Hunt: bots enter the field, walk to the monsters in view and use the configured skills, both on monsters at the
   entry point and on monsters out of skill range. A fake server moves the target to check how a bot follows it.
4. Death: a bot that died does not act, and a move refused because of that is not a failure. It lives again after a reconnect.
5. Revival: a bot revives in the town and goes back to the field, or revives where it fell. A refused or unanswered revival is a failure.
   Bots that see another one revive at the spawn position of the same map do not take it for a walk that went wrong.

Build MMO_Server.sln and MMO_Dummy.sln first.
"""
import json
import math
import re
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time

from net_frame import encode_frame, read_frame
from scenes import ROOT, run_scenes
from test_monster_spawner import COMPOSITION, FAR, NEAR, create_fixture, write_ground

SELF_ENTITY = 9000000055
BOT_ENTITY = 0x100000007
HUMAN_ENTITY = 0x100000008
UNKNOWN_ENTITY = 0x100000009
MONSTER_ENTITY = 0x10000000a
FIELD_SELF_ENTITY = 9000000056
FIELD_MAP_ID = 2
# 사냥 봇은 시험이 끝날 때까지 죽지 않을 체력을, 사망 시험의 봇은 한 번 물리면 죽는 체력을 준다.
STURDY_HP, FRAIL_HP = 1000000, 3
# 입장 좌표에서 보이지만 봇이 걸어가야 만나는 스포너다. 봇은 입장 좌표에서 화면 오차 한도(300 cm)보다 멀리 떨어진 곳에서 죽는다.
AHEAD = (200003, 0, 1500, 0)
# 베기(1번 스킬)의 사거리(cm)다. 베기만 쓰는 사냥 봇은 대상이 이보다 멀어지면 따라간다.
SLASH_REACH_CM = 250
# 가짜 서버를 쓰는 시험의 실행 시간(ms). 더미가 켜진 때부터 세며, 빌드 직후에 여럿이 함께 켜지면 게임 데이터를 읽는 데만 1.8초가 걸린다.
# 죽은 봇이 마을 부활을 요청하는 5초보다는 짧아야 한다.
RUN_MS = 4000
# 따라가기 시험: 봇과 같은 자리의 몬스터가 사거리 안에서 한 번, 사거리 밖으로 한 번 움직인다.
FOLLOW_PATH = ((1000, 1000), (1100, 1000), (1800, 1000))
# 마주 오기 시험: 봇이 (0, 0)에서 출발하면 몬스터가 봇이 있던 자리로 달려온다.
MEET_FROM = (0, -1400)


def free_port():
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        return probe.getsockname()[1]


def read_body(peer):
    return read_frame(peer)


def send(peer, fmt, *values):
    body = struct.pack('<' + fmt, *values)
    peer.sendall(encode_frame(body))


def spawn(peer, entity, nickname):
    text = nickname.encode('utf-16le')
    send(peer, f'HBQiiBiiI{len(text)}sII', 7, 1, entity, 1000, 1000, 0, 1000, 1000, len(nickname), text, 100, 100)


def spawn_monster(peer, entity, monster_id, x=1000, y=1000):
    send(peer, 'HBQiiBiiIII', 7, 2, entity, x, y, 0, 0, 0, monster_id, 50, 50)


def walk_monster(peer, start, destination):
    send(peer, 'HHQiiii', 23, 1, MONSTER_ENTITY, *start, *destination)


class FakeServer:
    """Serves one bot: normal login and world entry, then the wrong response chosen by `mode`."""

    def __init__(self, mode, connections=1):
        self.mode = mode
        self.connections = connections
        # 사냥 시험에서 받은 요청: (종류, 이동의 목적지나 스킬 ID, 받은 시각)
        self.requests = []
        self.listener = socket.create_server(('127.0.0.1', 0))
        self.listener.settimeout(15)
        self.port = self.listener.getsockname()[1]
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            for _ in range(self.connections):
                self.serve_connection()
        finally:
            self.listener.close()

    def serve_connection(self):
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
                    elif opcode == 5 and map_id == FIELD_MAP_ID and self.mode.startswith('corner'):
                        # 숲의 나무를 돌아가야 닿는 몬스터다. 첫 꺾이는 점까지 약 15 m(3.3초)다.
                        send(peer, 'HBQii', 6, 0, FIELD_SELF_ENTITY, 0, 0)
                        spawn_monster(peer, MONSTER_ENTITY, 2, 731, -4200)
                    elif opcode == 5 and map_id == FIELD_MAP_ID and self.mode == 'hunt_meet':
                        send(peer, 'HBQii', 6, 0, FIELD_SELF_ENTITY, 0, 0)
                        spawn_monster(peer, MONSTER_ENTITY, 2, *MEET_FROM)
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
                        self.requests.append(('move', struct.unpack_from('<ii', body, 2), time.monotonic()))
                        self.answer_move(peer)
                        if self.mode == 'hunt_meet' and len(self.requests) == 1:
                            walk_monster(peer, MEET_FROM, (0, 0))
                    elif opcode == 12:
                        send(peer, 'HB', 13, 0)
                    elif opcode == 26:
                        self.requests.append(('revive', body[2], time.monotonic()))
                        if self.mode == 'revive_rejected':
                            send(peer, 'HBIQii', 27, 1, 0, 0, 0, 0)
                        elif self.mode == 'revive_in_place':
                            send(peer, 'HQI', 24, SELF_ENTITY, 100)
                            send(peer, 'HBIQii', 27, 0, map_id, 9000000000 + map_id, 1000, 1000)
                    elif opcode == 16 and self.mode.startswith('hunt_'):
                        request_id, skill_id = struct.unpack_from('<II', body, 2)
                        send(peer, 'HBIIii', 17, 5, request_id, skill_id, 0, 0)
                        self.requests.append(('skill', skill_id, time.monotonic()))
                        used = [kind for kind, *_ in self.requests].count('skill')
                        if self.mode == 'hunt_follow' and used < len(FOLLOW_PATH):
                            walk_monster(peer, *FOLLOW_PATH[used - 1:used + 1])
                    elif opcode == 16 and self.mode == 'skill_response_mismatch':
                        # ResSkill(SkillCooldown)을 보낸 것과 다른 스킬 ID로 돌려준다.
                        request_id, skill_id = struct.unpack_from('<II', body, 2)
                        send(peer, 'HBIIii', 17, 5, request_id, skill_id % 6 + 1, 0, 0)
                    elif opcode == 16 and self.mode == 'skill_response_request_mismatch':
                        # 스킬은 같고 요청 번호만 다른 응답이다(이전 응답의 중복 + 이번 응답 누락과 같다).
                        request_id, skill_id = struct.unpack_from('<II', body, 2)
                        send(peer, 'HBIIii', 17, 5, request_id + 1, skill_id, 0, 0)
        except (EOFError, OSError):
            pass

    def after_entry(self, peer):
        if self.mode == 'view_duplicate_spawn':
            spawn(peer, HUMAN_ENTITY, 'Human')
        elif self.mode == 'view_unknown_despawn':
            send(peer, 'HQ', 8, UNKNOWN_ENTITY)
        elif self.mode == 'view_unknown_move':
            send(peer, 'HHQiiii', 23, 1, UNKNOWN_ENTITY, 0, 0, 5, 5)
        elif self.mode == 'skill_response_unexpected':
            # 사냥을 끈 봇이 보내지 않은 스킬 응답이다.
            send(peer, 'HBIIii', 17, 0, 1, 1, 0, 0)
        elif self.mode == 'observer_drift':
            # 보이는 봇이 입장 좌표에서 멀리 떨어진 곳에서 이동을 시작했다고 알린다(화면 오차 약 1414 cm).
            send(peer, 'HHQiiii', 23, 1, BOT_ENTITY, 2000, 2000, 3000, 3000)
        elif self.mode == 'unexpected_disconnect':
            time.sleep(0.5)
            peer.shutdown(socket.SHUT_RDWR)
            raise EOFError

    def answer_move(self, peer):
        if self.mode == 'move_start_rejected':
            send(peer, 'HB', 10, 1)
        elif self.mode == 'death' or (self.mode.startswith('revive_') and len(self.requests) == 1):
            # 이동 요청이 도착하기 전에 죽었다. 체력 0, 거절 순서로 온다.
            send(peer, 'HQIIHQII', 20, MONSTER_ENTITY, 0, 100001, 1, SELF_ENTITY, 100, 0)
            send(peer, 'HB', 10, 1)
        elif self.mode == 'move_response_unexpected':
            send(peer, 'HB', 10, 0)
            send(peer, 'HB', 10, 0)
        elif self.mode not in ('move_response_missing', 'corner_missing'):
            send(peer, 'HB', 10, 0)


def set_key(config, key, value):
    """key is KEY, or Section.KEY for keys that several sections share (e.g. Hunt.ENABLED)."""
    section, _, name = key.rpartition('.')
    start, end = 0, len(config)
    if section:
        header = re.search(rf'(?m)^{section}:', config)
        assert header, key
        start = header.end()
        following = re.compile(r'(?m)^\w+:').search(config, start)
        end = following.start() if following else len(config)
    block, replaced = re.subn(rf'(?m)^(\s*- {name}\s*=\s*)[^;]*(;)', lambda m: f'{m[1]}{value}{m[2]}', config[start:end])
    assert replaced == 1, key
    return config[:start] + block + config[end:]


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


# 가짜 서버가 잘못 답하는 경우: 모드(기대 실패 사유와 같다) → detail에 남아야 할 객체 ID
FAILURES = {
    'move_start_rejected': 0,
    'move_response_unexpected': 0,
    'move_response_missing': 0,
    'view_duplicate_spawn': HUMAN_ENTITY,
    'view_unknown_despawn': UNKNOWN_ENTITY,
    'view_unknown_move': UNKNOWN_ENTITY,
    'unexpected_disconnect': 0,
    'skill_response_unexpected': 0,
}


def check_failure(workspace, base_config, mode):
    server = FakeServer(mode)
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                   IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                   DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=0)
    server.thread.join(10)
    failures = [(failure['reason'], failure['detail']) for failure in summary['failures']]
    assert exit_code == 1 and (mode, FAILURES[mode]) in failures, (mode, exit_code, failures)
    print(f'PASS failure path {mode}', flush=True)


def check_normal(workspace, base_config):
    # 기준이 되는 정상 응답: 같은 가짜 서버가 잘못된 응답 없이 답하면 실패 없이 끝나야 한다.
    server = FakeServer('normal')
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                   IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                   DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=0)
    server.thread.join(10)
    assert exit_code == 0 and summary['failure_count'] == 0, summary['failures']
    assert summary['view']['spawns'] == {'bot': 1, 'human': 1, 'monster': 0}, summary['view']['spawns']
    print('PASS fake server normal', flush=True)


def check_death(workspace, base_config):
    # 죽은 뒤에 온 거절은 실패가 아니다. 살아 있을 때의 거절은 위의 move_start_rejected처럼 실패다. 죽은 봇은 부활할 때까지 움직이지 않는다.
    server = FakeServer('death')
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                   IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                   DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=0)
    server.thread.join(10)
    move = summary['move']
    assert exit_code == 0 and summary['failure_count'] == 0 and summary['deaths'] == 1, summary['failures']
    assert (move['requested'], move['responded'], move['rejected'], move['rejected_by_death']) == (1, 1, 0, 1), move
    print('PASS fake server death', flush=True)


def check_revive_answers(workspace, base_config):
    # 부활 거절은 실패다. 부활 대기 시간은 더미가 지키므로 서버가 거절할 까닭이 없다.
    # 제자리 부활이면 그 자리에서 하던 행동을 다시 시작한다.
    for mode, expected_exit in (('revive_rejected', 1), ('revive_in_place', 0)):
        server = FakeServer(mode)
        exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                       IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                       DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=0, REVIVE_IN_PLACE=1)
        server.thread.join(10)
        failures = [failure['reason'] for failure in summary['failures']]
        kinds = [(kind, value) if kind == 'revive' else kind for kind, value, _ in server.requests]
        assert exit_code == expected_exit and failures[:1] == (['revive_rejected'] if expected_exit else []), (mode, exit_code, failures)
        assert kinds[:2] == ['move', ('revive', 1)] and summary['settings']['revive_in_place'], (mode, kinds)
        assert summary['deaths'] == 1 and summary['revives'] == 1 - expected_exit, (mode, summary['deaths'], summary['revives'])
        assert ('move' in kinds[2:]) == (mode == 'revive_in_place') and kinds.count(('revive', 1)) == 1, (mode, kinds)
        print(f'PASS fake server {mode}', flush=True)


def check_revive_missing(workspace, base_config):
    # 부활 응답이 오지 않아도 실패다. 실행을 끝낼 때와 재접속하려고 끊을 때 모두 응답을 기다린다.
    graceful = {'DISCONNECT_COUNT_PER_INTERVAL': 1, 'DISCONNECT_INTERVAL_MS': 1000, 'DISCONNECT_MODE': 'Graceful'}
    # 재접속을 켜면 봇은 처음 들어오자마자 한 번 끊는다. 부활은 다시 접속한 뒤에 요청한다.
    for settings, connections, reason in (({'DISCONNECT_COUNT_PER_INTERVAL': 0}, 1, 'drain_timeout'),
                                          (graceful, 2, 'graceful_disconnect_timeout')):
        server = FakeServer('revive_missing', connections)
        exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                       IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000, FIELD_MAP_ID=0,
                                       REVIVE_IN_PLACE=1, **settings)
        server.thread.join(10)
        failures = [failure['reason'] for failure in summary['failures']]
        assert [kind for kind, *_ in server.requests] == ['move', 'revive'], (reason, server.requests)
        assert exit_code == 1 and failures[:1] == [reason], (reason, exit_code, failures)
        print(f'PASS failure path revive response missing: {reason}', flush=True)


def check_test_mode(workspace, base_config):
    # TEST_MODE: 화면 오차 초과는 품질 실패다. Consistency는 실패로 끝내고, Load는 세기만 하고 계속한다.
    for test_mode, expected_exit in (('Consistency', 1), ('Load', 0)):
        server = FakeServer('observer_drift')
        exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                       IDLE_MIN_MS=100, IDLE_MAX_MS=200, DRAIN_TIMEOUT_MS=1000,
                                       DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=0, TEST_MODE=test_mode)
        server.thread.join(10)
        failures = [failure['reason'] for failure in summary['failures']]
        assert summary['settings']['test_mode'] == test_mode, summary['settings']
        assert summary['view']['observer_drift_cm']['exceeded'] == 1, summary['view']['observer_drift_cm']
        # Consistency는 실패한 봇이 끝나므로 뒤따르는 ready_count_short도 남는다. 첫 실패가 원인이다.
        assert exit_code == expected_exit and failures[:1] == (['observer_drift_exceeded'] if expected_exit else []), \
            (test_mode, exit_code, failures)
        print(f'PASS test mode {test_mode}', flush=True)

    # 설정에 없는 모드는 접속 전에 거절한다.
    exit_code, summary = run_dummy(workspace, base_config, TEST_MODE='Strict')
    assert exit_code == 2 and [failure['reason'] for failure in summary['failures']] == ['config_test_mode_invalid'], summary['failures']
    print('PASS test mode rejection', flush=True)


def check_field_move(workspace, base_config):
    # FIELD_MAP_ID: 마을 입장 뒤 필드로 옮긴다. 마을에서 본 객체는 옮기면서 비워지고, 필드의 몬스터를 따로 센다.
    server = FakeServer('field')
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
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
    exit_code, summary = run_dummy(workspace, base_config, PORT=server.port, CLIENT_COUNT=1, RUN_DURATION_MS=RUN_MS,
                                   DRAIN_TIMEOUT_MS=1000, DISCONNECT_COUNT_PER_INTERVAL=0, FIELD_MAP_ID=FIELD_MAP_ID)
    server.thread.join(10)
    assert exit_code == 1 and 'field_move_rejected' in [failure['reason'] for failure in summary['failures']], summary['failures']
    print('PASS failure path field_move_rejected', flush=True)


def check_corner(workspace, base_config):
    # 꺾이는 점에서는 본체가 다음 구간을 요청한다. 종료 정리 중에는 응답만 기다려야 하므로 걷던 봇도 새 요청을 내지 않는다.
    # 첫 실행은 그 길에 꺾이는 점이 있음을 확인하고, 둘째 실행은 첫 꺾이는 점에 닿기 전에 정리를 시작해 응답 없이 4초를 기다린다.
    for mode, run_ms, drain_ms in (('corner', 6000, 1000), ('corner_missing', 2000, 4000)):
        server = FakeServer(mode)
        exit_code, summary = run_dummy(workspace, base_config, **{
            'PORT': server.port, 'CLIENT_COUNT': 1, 'RUN_DURATION_MS': run_ms, 'DRAIN_TIMEOUT_MS': drain_ms,
            'DISCONNECT_COUNT_PER_INTERVAL': 0, 'FIELD_MAP_ID': FIELD_MAP_ID, 'Move.ENABLED': 0, 'Hunt.ENABLED': 1})
        server.thread.join(10)
        requested = summary['move']['requested']
        if mode == 'corner':
            assert exit_code == 0 and requested >= 2, (exit_code, requested, summary['failures'])
        else:
            assert exit_code == 1 and requested == 1, ('requested a segment while draining', requested, summary['failures'])
        print(f'PASS {mode} requested={requested}', flush=True)


def check_hunt_config(workspace, base_config):
    # Hunt 설정 거절: 이동 행동과 같이 켜기, 마을에 머물기, 잘못된 목록, 표에 없는 스킬. 접속 전에 끝난다.
    cases = (
        ({'Move.ENABLED': 1}, 'config_hunt_invalid'),
        ({'FIELD_MAP_ID': 0}, 'config_hunt_invalid'),
        ({'SKILL_IDS': '1,,2'}, 'config_hunt_invalid'),
        ({'SKILL_IDS': '1,2,1'}, 'config_hunt_invalid'),
        ({'SKILL_IDS': '1,999'}, 'config_hunt_skill_unknown'),
    )
    for settings, reason in cases:
        exit_code, summary = run_dummy(workspace, base_config, **{'Move.ENABLED': 0, 'Hunt.ENABLED': 1, **settings})
        failures = [failure['reason'] for failure in summary['failures']]
        assert exit_code == 2 and failures == [reason], (settings, exit_code, failures)
    print('PASS hunt config rejections', flush=True)


def check_skill_answers(workspace, base_config):
    # 사냥 봇이 보낸 스킬에 응답이 없으면, 거절과 달리 실패로 남는다. 필드의 몬스터는 봇과 같은 자리에 있고,
    # 가짜 서버는 ReqSkill에 답하지 않는다(모르는 요청은 무시한다).
    server = FakeServer('skill_response_missing')
    exit_code, summary = run_dummy(workspace, base_config, **{
        'PORT': server.port, 'CLIENT_COUNT': 1, 'RUN_DURATION_MS': RUN_MS, 'DRAIN_TIMEOUT_MS': 1000,
        'DISCONNECT_COUNT_PER_INTERVAL': 0, 'FIELD_MAP_ID': FIELD_MAP_ID, 'Move.ENABLED': 0, 'Hunt.ENABLED': 1})
    server.thread.join(10)
    failures = [failure['reason'] for failure in summary['failures']]
    assert exit_code == 1 and 'skill_response_missing' in failures, failures
    assert summary['hunt']['skill_requested'] > 0 and summary['hunt']['unanswered'] == summary['hunt']['skill_requested'], summary['hunt']
    print('PASS failure path skill_response_missing', flush=True)

    # 응답의 요청 번호나 스킬이 보낸 요청과 다르면 실패다. 거절 응답이라도 짝이 틀린 것은 서버 결함으로 본다.
    for mode in ('skill_response_mismatch', 'skill_response_request_mismatch'):
        server = FakeServer(mode)
        exit_code, summary = run_dummy(workspace, base_config, **{
            'PORT': server.port, 'CLIENT_COUNT': 1, 'RUN_DURATION_MS': RUN_MS, 'DRAIN_TIMEOUT_MS': 1000,
            'DISCONNECT_COUNT_PER_INTERVAL': 0, 'FIELD_MAP_ID': FIELD_MAP_ID, 'Move.ENABLED': 0, 'Hunt.ENABLED': 1})
        server.thread.join(10)
        failures = [failure['reason'] for failure in summary['failures']]
        assert exit_code == 1 and mode in failures, (mode, failures)
        print(f'PASS failure path {mode}', flush=True)


def run_fake_hunt(workspace, base_config, mode):
    """Run one bot that hunts with the slash only. Return the requests the fake server received and the RunSummary."""
    server = FakeServer(mode)
    exit_code, summary = run_dummy(workspace, base_config, **{
        'PORT': server.port, 'CLIENT_COUNT': 1, 'RUN_DURATION_MS': 7000, 'DRAIN_TIMEOUT_MS': 1000, 'SKILL_IDS': 1,
        'DISCONNECT_COUNT_PER_INTERVAL': 0, 'FIELD_MAP_ID': FIELD_MAP_ID, 'Move.ENABLED': 0, 'Hunt.ENABLED': 1})
    server.thread.join(10)
    assert exit_code == 0 and summary['failure_count'] == 0, summary['failures']
    return server.requests, summary


def check_hunt_chase(workspace, base_config):
    # 요청의 수와 좌표를 보므로 숲의 나무에 걸리지 않게 평지에서 한다. 모서리를 도는 걸음은 앞의 corner 시험이 숲에서 본다.
    flat = workspace / 'flat'
    flat.mkdir()
    shutil.copy2(workspace / 'DummyClient.exe', flat)
    shutil.copytree(workspace / 'Data', flat / 'Data')
    write_ground(flat / 'Data/Client', -5000, 5000)

    # 대상이 사거리 안에서 움직이면 그대로 서서 쓰고, 벗어나면 따라가서 다시 쓴다.
    requests, summary = run_fake_hunt(flat, base_config, 'hunt_follow')
    kinds = [kind for kind, *_ in requests]
    assert kinds[:3] == ['move', 'skill', 'skill'], ('a target that stays in reach is not followed', requests)
    moves = [destination for kind, destination, _ in requests[3:] if kind == 'move']
    assert moves and kinds[-1] == 'skill', ('a target that leaves is followed and attacked again', requests)
    assert math.dist(moves[-1], FOLLOW_PATH[-1]) <= SLASH_REACH_CM, requests
    # 봇의 첫 목적지에서 800 cm를 달아나므로, 사거리(250 cm)를 벗어날 때마다 한 번씩 세 번은 목적지를 다시 잡는다.
    # 걷다가 스킬을 쓰면 그 자리에 서서 한 번 더 잡을 수 있다. 쫓는 1.4초 동안 쓰는 스킬은 많아야 두 번이다.
    assert summary['hunt']['follows'] == len(moves) and 3 <= len(moves) <= 5, (summary['hunt'], requests)
    print(f'PASS hunt follows a target that leaves: moves={moves}', flush=True)

    # 대상이 마주 오면 처음 있던 자리까지 가지 않고, 사거리에 드는 대로 쓴다.
    requests, summary = run_fake_hunt(flat, base_config, 'hunt_meet')
    started = requests[0][2]
    used = [at - started for kind, _, at in requests if kind == 'skill']
    # 둘이 초속 450, 350 cm로 다가와 1.4초 뒤에 사거리에 든다. 바로 쓰지 않으면 0.6초 만에 서로 지나쳐 사거리를 벗어난다. 처음 자리까지는 3.1초다.
    assert used and used[0] < 1.8, (used[:1], requests)
    print(f'PASS hunt meets a target on its way: first skill after {used[0]:.1f} s', flush=True)


def check_moved_again(log):
    """A bot that died moves again in its next connection. The bot runs alone, so the players of the log are its connections in order."""
    connections = re.findall(r'event=player_admitted player_id=(\d+) ', log)
    died = set(re.findall(r'event=character_died player_id=(\d+) ', log))
    arrived = set(re.findall(r'event=move_arrived player_id=(\d+) ', log))
    moved_again = [after for before, after in zip(connections, connections[1:]) if before in died and after in arrived]
    assert moved_again, (connections, died, arrived)


def check_revive(summary, log, in_place):
    """A bot that died lives again, goes back to the monsters and dies there again."""
    entered = log.count('event=world_entered ')
    died = log.count('event=character_died ')
    assert summary['revives'] == log.count('event=character_revived ') and summary['deaths'] >= 2, (summary['revives'], summary['deaths'])
    # 부활해야 다시 죽을 수 있다. 마지막에 죽은 채로 끝나면 사망이 하나 많고, 끝나는 순간에 죽으면 더미는 그 사망을 받지 못한다.
    assert summary['revives'] <= summary['deaths'] <= died <= summary['revives'] + 1, (summary['revives'], summary['deaths'], died)
    # 처음 들어올 때 마을과 필드에 한 번씩 들어간다. 마을에서 부활하면 그때마다 두 번 더 들어간다.
    assert entered == 2 if in_place else entered > 2 and entered == 2 + 2 * summary['revives'], (entered, summary['revives'])
    arrived = [at for at in range(len(log)) if log.startswith('event=move_arrived ', at)]
    assert arrived and arrived[-1] > log.index('event=character_revived '), 'the bot walks again after it revived'
    print(f"PASS real server revive {'in place' if in_place else 'in town'} deaths={summary['deaths']} revives={summary['revives']} "
          f'entries={entered}', flush=True)


def check_revive_in_same_town(summary, log, bots):
    """Bots that died in the town they live again in stay on the map, and the others see them there without an error."""
    # 하나만 살아나도 나머지 둘이 본다.
    assert summary['revives'] == log.count('event=character_revived ') > 0, summary['revives']
    entered = log.count('event=world_entered ')
    assert entered == 2 * bots, (entered, bots)
    drift = summary['view']['observer_drift_cm']
    assert drift['count'] > 0 and drift['exceeded'] == 0, drift
    print(f"PASS real server revive in same town bots={bots} deaths={summary['deaths']} revives={summary['revives']} "
          f"drift_max={drift['max']}", flush=True)


def check_real_server(executable, workspace, base_config, hunt=None, player_hp=STURDY_HP, revive=None):
    """revive is None (the bot reconnects before it could revive), 'town', 'place' or 'same_town' (the field is the town it revives in)."""
    port = free_port()
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    config, replaced = re.subn(r'(?m)^(\s*- PORT = )\d+(;)', lambda m: f'{m[1]}{port}{m[2]}', config)
    assert replaced == 1
    dies = player_hp == FRAIL_HP
    name = f'server_hunt_{hunt}' if hunt else 'server_death' if dies else 'server_field'
    if revive:
        name = f'server_revive_{revive}'
    server_dir = workspace / name
    server_dir.mkdir()
    settings = {'FIELD_MAP_ID': FIELD_MAP_ID}
    # 필드 입장 좌표에 반경 0인 스포너를 둔 데이터로 서버 사본을 띄운다. 봇은 필드에 들어서자마자 몬스터 넷을 본다.
    # 먼 사냥(far)은 입장 좌표에서 850 cm(반경 100) 떨어진 스포너를 쓴다. 어느 스킬의 사거리보다 멀어 걸어가야 맞는다.
    # 기본 섹터(300 cm)로는 시야 밖이므로 섹터를 1000 cm로 키워 입장 자리에서 보이게 한다.
    if hunt == 'far':
        data = create_fixture(workspace / f'{name}_fixture', (FAR,), sector_size_cm=1000, monsters_act=True, player_hp=player_hp)
    elif revive == 'same_town':
        data = create_fixture(workspace / f'{name}_fixture', (AHEAD,), sector_size_cm=1000, monsters_act=True, player_hp=player_hp,
                              is_field_town=True)
    else:
        data = create_fixture(workspace / f'{name}_fixture', (NEAR,), monsters_act=True, player_hp=player_hp)
    shutil.copy2(executable, server_dir / executable.name)
    shutil.copytree(data, server_dir / 'Data/Server')
    executable = server_dir / executable.name
    if dies:
        # 몬스터 옆에서 쉬지 않고 걸어서, 걷다가 죽거나 죽기 직전에 이동을 요청하게 한다. 멀리 걸으면 물기를 피해 죽지 않는다.
        settings.update({'IDLE_MIN_MS': 0, 'IDLE_MAX_MS': 100, 'AREA_RADIUS_CM': 100, 'DISCONNECT_INTERVAL_MS': 2000,
                         'RUN_DURATION_MS': 10000})
    if revive:
        # 재접속하지 않고 부활로만 살아난다. 마을 부활은 5초를 기다리고 필드까지 다시 가므로 두 번 죽을 시간을 준다.
        settings.update({'DISCONNECT_COUNT_PER_INTERVAL': 0, 'REVIVE_IN_PLACE': int(revive == 'place'),
                         'RUN_DURATION_MS': 20000 if revive == 'town' else 8000})
    if revive == 'same_town':
        # 봇 셋이 몬스터에게 걸어가서 베다가 죽고, 5초 뒤 입장 좌표에서 살아나는 서로를 본다.
        settings.update({'Move.ENABLED': 0, 'Hunt.ENABLED': 1, 'SKILL_IDS': 1, 'RUN_DURATION_MS': 14000})
    if hunt:
        # 사냥 봇은 재접속 없이 필드의 몬스터 넷(체력 합 300)을 잡는다. 이동은 사냥이 대상에게 걸어갈 때만 보낸다.
        # 가까운 사냥(near)은 꿰뚫기(4타, 하이에나에게 타당 10)만 쓴다. 체력 50인 하이에나는 두 번째 시전의 첫 타에 죽으므로
        # 남은 타가 체력 0으로 반드시 와서, 처치를 대상마다 한 번만 세는지 확인할 수 있다.
        # 먼 사냥(far)은 배포 목록(1,2,3,4,5,6)을 그대로 쓰는 부하 성격이다. 무작위로 고르므로 스킬별 사용은 요구하지 않는다.
        # 지속 범위(불기둥 4)와 투사체(화염구 6)는 가까운 자리에서 그 둘만 쓰는 실행(effects)으로 따로 본다.
        # 꿰뚫기 쿨타임(5초) 간격으로만 쓰는 경우에도 Debug에서 첫 넷을 다 잡도록 실행 시간을 넉넉히 둔다(리스폰분도 잡는다).
        settings.update({'Move.ENABLED': 0, 'Hunt.ENABLED': 1, 'DISCONNECT_COUNT_PER_INTERVAL': 0, 'RUN_DURATION_MS': 20000})
        if hunt in CHOSEN_SKILL_HUNTS:
            settings['SKILL_IDS'] = ','.join(map(str, CHOSEN_SKILL_HUNTS[hunt]))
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
            client_count = 1 if dies and revive != 'same_town' else 3
            exit_code, summary = run_dummy(workspace, base_config, **{
                'PORT': port, 'CLIENT_COUNT': client_count, 'APP_WORKER_COUNT': 2, 'RUN_DURATION_MS': 8000,
                'DISCONNECT_INTERVAL_MS': 1000, 'DISCONNECT_COUNT_PER_INTERVAL': 1, 'DISCONNECT_MODE': 'Mixed', **settings})
        finally:
            if server.poll() is None:
                server.communicate(b'/exit\n', timeout=10)
    assert server.returncode == 0, server.returncode
    assert exit_code == 0 and summary['failure_count'] == 0, summary['failures']
    reconnect = summary['reconnect']
    assert reconnect['first_ready'] == client_count, reconnect
    log = log_path.read_text(encoding='utf-8', errors='replace')
    if revive == 'same_town':
        check_revive_in_same_town(summary, log, client_count)
        return
    if revive:
        check_revive(summary, log, revive == 'place')
        return
    server_deaths = log.count('event=character_died')
    if dies:
        # 강제로 끊긴 봇은 자기가 죽은 것을 받지 못할 수 있다.
        assert 0 < summary['deaths'] <= server_deaths, (summary['deaths'], server_deaths)
        check_moved_again(log)
    else:
        assert summary['deaths'] == server_deaths == 0, (summary['deaths'], server_deaths)
    if hunt:
        check_hunt(hunt, summary, log_path)
        return
    assert reconnect['started'] > 0 and reconnect['ready'] == reconnect['started'], reconnect
    move = summary['move']
    assert move['requested'] > 0 and move['responded'] + move['abandoned'] == move['requested'], move
    view = summary['view']
    # 봇이 여럿이면 같은 지점에 입장하므로 서로 보인다.
    assert client_count == 1 or view['spawns']['bot'] > 0, view
    assert all(count == 0 for count in view['inconsistencies'].values()), view['inconsistencies']
    # 재접속할 때마다 마을을 거쳐 다시 필드로 온다. 몬스터는 넷뿐이고 리스폰이 없으므로 동시에 넷까지만 보인다.
    assert view['visible_max']['monster'] == len(COMPOSITION) and view['spawns']['monster'] >= len(COMPOSITION), view
    assert log.count('event=monster_spawned') == len(COMPOSITION)
    print(f"PASS real server{' death' if dies else ' field'} bots={client_count} reconnects={reconnect['ready']} "
          f"moves={move['requested']} monster_spawns={view['spawns']['monster']} deaths={summary['deaths']} "
          f"rejected_by_death={move['rejected_by_death']}", flush=True)


# 정한 스킬만 쓰는 가까운 사냥: 사냥 이름 → 스킬 ID. near(꿰뚫기)는 처치 중복 계산을, effects(불기둥, 화염구)는 스킬 효과의 타격 집계를 본다.
CHOSEN_SKILL_HUNTS = {'near': (3,), 'effects': (4, 6)}


def check_hunt(hunt_case, summary, log_path):
    hunt = summary['hunt']
    move = summary['move']
    log = log_path.read_text(encoding='utf-8', errors='replace')
    # 처음 나온 몬스터 넷은 모두 잡히고, 리스폰한 몬스터도 잡을 수 있다. 처치는 서버 사망 로그 수와 같아야 한다.
    deaths = log.count('event=monster_died')
    assert hunt['targets'] > 0 and move['requested'] > 0 and move['responded'] == move['requested'], (hunt, move)
    assert hunt['skill_requested'] > 0 and hunt['skill_approved'] > 0 and hunt['hits'] > 0 and hunt['damage'] > 0, hunt
    # 불기둥(틱당 피해가 작다)과 화염구만으로는 실행 시간 안에 다 잡는다고 보장할 수 없어, 처치 수는 사망 로그와 같은지만 본다.
    assert hunt['kills'] == deaths, (hunt, deaths)
    if hunt_case in ('near', 'far'):
        assert deaths >= len(COMPOSITION), (hunt, deaths)
    assert hunt['unanswered'] == 0 and hunt['abandoned'] == 0 and hunt['unexpected'] == 0, hunt
    assert 0 < hunt['response_time_us']['avg'] <= hunt['response_time_us']['max'], hunt
    # 정한 스킬만 쓰는 실행은 스킬마다 승인받고 맞았는지 본다. 지속 범위는 틱마다, 투사체는 명중마다 타격이 온다.
    skills = hunt['skills']
    for skill_id in CHOSEN_SKILL_HUNTS.get(hunt_case, ()):
        skill = skills[str(skill_id)]
        assert skill['approved'] > 0 and skill['hits'] > 0 and skill['damage'] > 0, skills
    print(f"PASS real server hunt {hunt_case} targets={hunt['targets']} skills={hunt['skill_approved']}/{hunt['skill_requested']} "
          f"hits={hunt['hits']} kills={hunt['kills']} rejections={summary['skill_rejections']} "
          f"per_skill={ {k: (s['approved'], s['hits']) for k, s in skills.items()} }", flush=True)


def prepare(executable, workspace):
    """Copy the dummy of the same configuration into the workspace and return the shipped settings."""
    build = ROOT / 'Build/Client' / executable.parents[1].name / 'DummyClient'
    shutil.copy2(build / 'DummyClient.exe', workspace)
    shutil.copytree(build / 'Data', workspace / 'Data')
    # 빌드 폴더의 설정은 사람이 직접 돌리려고 고칠 수 있으므로 원본 설정을 기준으로 쓴다.
    with (ROOT / 'Client/DummyClient/DummyClientConfig.conf').open(encoding='utf-16', newline='') as file:
        return file.read()


def fake(check, *arguments):
    def scene(executable, workspace):
        check(workspace, prepare(executable, workspace), *arguments)
    scene.tested = check
    return scene


def real(**case):
    def scene(executable, workspace):
        try:
            check_real_server(executable, workspace, prepare(executable, workspace), **case)
        except Exception:
            for log in workspace.glob('server_*/server.log'):
                print(log.read_text(encoding='utf-8', errors='replace')[-4000:], file=sys.stderr)
            raise
    scene.tested = check_real_server
    return scene


SCENES = {
    **{f'failure_{mode}': fake(check_failure, mode) for mode in FAILURES},
    'fake_normal': fake(check_normal),
    'fake_death': fake(check_death),
    'fake_revive_answers': fake(check_revive_answers),
    'fake_revive_missing': fake(check_revive_missing),
    'fake_test_mode': fake(check_test_mode),
    'fake_field_move': fake(check_field_move),
    'fake_corner': fake(check_corner),
    'fake_hunt_config': fake(check_hunt_config),
    'fake_skill_answers': fake(check_skill_answers),
    'fake_hunt_chase': fake(check_hunt_chase),
    'field': real(),
    'death': real(player_hp=FRAIL_HP),
    **{f'revive_{revive}': real(player_hp=FRAIL_HP, revive=revive) for revive in ('town', 'place', 'same_town')},
    **{f'hunt_{hunt}': real(hunt=hunt) for hunt in (*CHOSEN_SKILL_HUNTS, 'far')},
}

if __name__ == '__main__':
    run_scenes(SCENES)
