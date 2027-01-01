"""Exercise instant Target and AutoTarget skills.

Range with the body radius, cooldown, damage, death and respawn, the area check, and who receives which notification.
"""
import contextlib
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

from net_frame import read_frame
from test_login import ROOT, completion_frame, connect, read_login, send_login, world_move_frame
from test_monster_spawner import check_start_rejected, create_fixture, wait_spawn_logs, write_config, write_ground
from test_movement import arrivals, assert_closed, move_start_frame, move_stop_frame, skill_frame, wait_arrival

CHARACTER = 1
MONSTER = 2
AREA_EFFECT = 3
PROJECTILE = 4
TOWN_MAP_ID = 1
FIELD_MAP_ID = 2
# EResultCode
SUCCESS = 0
REJECTED = 1
UNKNOWN_SKILL = 4
SKILL_COOLDOWN = 5
SKILL_OUT_OF_RANGE = 6
SPAWN = (0, 0)
# 실제 Map 표와 같은 섹터 크기다. 입장 좌표에서 아래 스포너가 모두 시야 안이다.
SECTOR_SIZE_CM = 2000
HYENA = 1
ALPHA = 2
# Monster 표: 최대 체력, 방어력, 몸 반지름
MAX_HP = {HYENA: 50, ALPHA: 150}
# 베기(스킬 1): Target, 사거리 250, 배율 100 %, 재사용 대기 800 ms, 시전 시간 0. 캐릭터 공격력 10.
SLASH = 1
SLASH_DAMAGE = {HYENA: 10 - 2, ALPHA: 10 - 4}
SLASH_COOLDOWN_SECONDS = 0.8
# 시험 데이터의 리스폰 시간이다(실제 Spawner 표는 10초). 죽은 뒤의 확인(빗나감, 조용함)이 끝나기 전에 다시 나오지 않을 만큼 둔다.
RESPAWN_SECONDS = 2
# 닿는 거리 = 사거리 250 + 몸 반지름 + 판정 허용 오차 150. 하이에나(반지름 40)는 440, 우두머리(반지름 60)는 460이다.
# 스포너의 반경이 0이라 구성 넷(하이에나 3 + 우두머리 1)이 모두 그 좌표에 선다.
# - NEAR: 사거리 안
# - EDGE: 하이에나가 딱 닿는 거리
# - OVER: 하이에나는 1 cm 모자라고 우두머리는 몸이 커서 닿는 거리
NEAR = (200101, 200, 0, 0)
EDGE = (200102, 0, -440, 0)
OVER = (200103, 0, 441, 0)
SPAWNERS = (NEAR, EDGE, OVER)
MONSTER_COUNT = 4 * len(SPAWNERS)
# 보이지 않는 대상의 시험: 섹터 500 cm, 조회 반경 0이면 입장 좌표 (0, 0)은 섹터 [0, 500)의 왼쪽 끝이다.
# 양쪽 스포너 모두 베기가 닿는 거리지만 왼쪽 스포너는 옆 섹터라 보이지 않는다.
NARROW_SECTOR_SIZE_CM = 500
VISIBLE = (200201, 200, 0, 0)
HIDDEN = (200202, -200, 0, 0)
# 휩쓸기(스킬 2): AutoTarget, 부채꼴 반지름 350, 120도, 최대 8, 배율 80 %, 재사용 대기 3초, 시전 시간 0.
SWEEP = 2
SWEEP_DAMAGE = {HYENA: 8 - 2, ALPHA: 8 - 4}
SWEEP_COOLDOWN_SECONDS = 3
# 오토타겟 시험: 섹터 300 cm, 조회 반경 1. -5000부터 세면 입장 좌표 (0, 0)은 섹터 (16, 16)이다. +x로 조준한다.
# - 앞: 섹터 (17, 16), 부채꼴 안
# - 옆: 섹터 (17, 17), 45도 방향이라 부채꼴 안
# - 뒤: 섹터 (15, 16), 보이지만 꼭짓점에서 300 cm 뒤라 몸 반지름과 허용 오차(190)를 더해도 닿지 않는다
SWEEP_SECTOR_SIZE_CM = 300
# 지속 범위 시험만 쓰는 섹터 크기. 맵 끝(-5000)부터 세면 y = 150이 경계라 옆 무리(y = 150)만 다른 섹터에 있다.
EFFECT_SECTOR_SIZE_CM = 515
SWEEP_AIM = (100, 0)
SWEEP_FRONT = (200301, 150, 0, 0)
SWEEP_SIDE = (200302, 150, 150, 0)
SWEEP_BACK = (200303, -300, 0, 0)
SWEEP_SPAWNERS = (SWEEP_FRONT, SWEEP_SIDE, SWEEP_BACK)
# 즉발 논타겟 시험: 회전 베기(스킬 5) 시전자 중심 원 반지름 300, 최대 16, 배율 90 %, 2타, 재사용 대기 4초.
SPIN = 5
SPIN_DAMAGE = {HYENA: 9 - 2, ALPHA: 9 - 4}
SPIN_COOLDOWN_SECONDS = 4
SPIN_ATTACK_COUNT = 2
HIT_RADIUS = {HYENA: 40, ALPHA: 60}
# 시험용 NonTarget 즉발(실제 표에 없음). 피해 배율 100 %(하이에나 8, 우두머리 6), 재사용 대기 100 ms.
# - 상한: 시전자 중심 원 반지름 300, 최대 5마리.
# - 조준점 원: 조준점 중심 원 반지름 100, 사거리 200.
AREA_DAMAGE = {HYENA: 10 - 2, ALPHA: 10 - 4}
CAPPED = 95
CAPPED_ROW = [CAPPED, 4000005, 'NonTarget', 0, 'Circle', 'Caster', 300, 0, 0, 0, 5, 100, 1, 100, 0, 0, '', 0, 0, 0, 0, 0]
AIMED = 96
# - 연타: Target, 8타, 배율 100 %(하이에나 8). 체력 50인 하이에나는 7타째에 죽고 8타째도 체력 0으로 온다.
MULTI = 97
MULTI_ROW = [MULTI, 4000001, 'Target', 250, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 8, 100, 0, 0, '', 0, 0, 0, 0, 0]
AIMED_ROW = [AIMED, 4000005, 'NonTarget', 200, 'Circle', 'Point', 100, 0, 0, 0, 16, 100, 1, 100, 0, 0, '', 0, 0, 0, 0, 0]
# 시전 시험: 꿰뚫기(스킬 3) AutoTarget 직사각형 폭 150 × 길이 600, 배율 120 %, 4타, 시전 600 ms, 이동 잠금 600 ms.
PIERCE = 3
PIERCE_DAMAGE = {HYENA: 12 - 2, ALPHA: 12 - 4}
PIERCE_CAST_SECONDS = 0.6
PIERCE_ATTACK_COUNT = 4
# 시험용 스킬(실제 표에 없음). 재사용 대기를 짧게 둬 같은 회차에서 여러 번 쓴다.
# - 읊조림: 시전자 중심 원 반지름 100, 시전 600 ms, 이동 잠금 600 ms. 하이에나 피해 8 - 2.
# - 일격: Target, 하이에나를 한 번에 죽인다(배율 10000 %).
# - 걸으며 쓰기: 시전자 중심 원, 시전 375 ms, 이동 잠금 0. 시전 중에 걸을 수 있다.
CHANT = 92
CHANT_DAMAGE = {HYENA: 10 - 2, ALPHA: 10 - 4}
CHANT_CAST_SECONDS = 0.6
CHANT_ROW = [CHANT, 4000002, 'AutoTarget', 0, 'Circle', 'Caster', 100, 0, 0, 0, 8, 100, 1, 100, 600, 600, '', 0, 0, 0, 0, 0]
NUKE = 93
NUKE_DAMAGE = 1000 - 2
NUKE_ROW = [NUKE, 4000001, 'Target', 250, 'None', 'Caster', 0, 0, 0, 0, 1, 10000, 1, 100, 0, 0, '', 0, 0, 0, 0, 0]
WALK_CAST = 94
# 시전 시험 픽스처의 시전 허용 오차(GameCheckKey 5). 실제 값(100 ms)보다 넓혀 일찍 끝냈는지를 시각으로 가린다.
CAST_TOLERANCE_MS = 400
WALK_CAST_ROW = [WALK_CAST, 4000002, 'AutoTarget', 0, 'Circle', 'Caster', 100, 0, 0, 0, 8, 100, 1, 100, 375, 0, '', 0, 0, 0, 0, 0]
# 실제 표에 없는 조합: 조준점에 놓는 원(Point) AutoTarget. 사거리 200, 반지름 100. 닿는 조준점은 사거리 + 허용 오차 150 = 350 cm까지다.
BURST = 90
BURST_ROW = [BURST, 4000002, 'AutoTarget', 200, 'Circle', 'Point', 100, 0, 0, 0, 8, 100, 1, 1000, 0, 0, '', 0, 0, 0, 0, 0]
# 이동 잠금 겹침 시험용: 시전자 중심 원(방향 필요 없음), 이동 잠금 1000 ms. 베기(300 ms)와 끝나는 시각이 멀어 타이밍 여유가 크다.
HOLD = 91
HOLD_ROW = [HOLD, 4000002, 'AutoTarget', 0, 'Circle', 'Caster', 100, 0, 0, 0, 8, 100, 1, 1000, 0, 1000, '', 0, 0, 0, 0, 0]
# 지속 범위 시험용(실제 표에 없음): 조준점 원 반지름 100, 사거리 200, 틱마다 최대 2마리, 배율 100 %, 시전 0,
# 지속 1000 ms, 틱 200 ms. 첫 틱은 놓은 프레임이고 끝나는 시각에는 틱 없이 사라지므로 5번이다.
POOL = 89
POOL_ROW = [POOL, 4000004, 'NonTarget', 200, 'Circle', 'Point', 100, 0, 0, 0, 2, 100, 1, 100, 0, 0, 'AreaEffect', 1000, 200, 0, 0, 0]
POOL_TICKS = 5
POOL_TICK_SECONDS = 0.2
POOL_DURATION_SECONDS = 1.0
POOL_MAX_TARGETS = 2
# 범위 밖 제외 시험용(실제 표에 없음): 장판과 같은 원이고 최대 16마리, 지속과 틱이 100 ms라 놓은 프레임의 한 틱만 난다.
WIDE = 88
WIDE_ROW = [WIDE, 4000004, 'NonTarget', 200, 'Circle', 'Point', 100, 0, 0, 0, 16, 100, 1, 100, 0, 0, 'AreaEffect', 100, 100, 0, 0, 0]
# 불기둥(실제 표의 스킬 4): 조준점 원 반지름 250, 사거리 800, 최대 16, 배율 30 %(3 - 방어력이 1 아래라 피해 1), 시전 1000 ms.
PILLAR = 4
PILLAR_CAST_SECONDS = 1.0
# 투사체 시험용(실제 표에 없음). 모두 시전자 위치에서 조준점 방향으로 날아간다. 날아가기 회차는 몬스터가 없는 쪽으로 쏜다.
# - 화살: 속도 1500, 사거리 900. 0.6초 날아간다.
# - 창: 속도 18000(20 FPS에 프레임당 900 cm), 사거리 10000. 맵 경계(±5000)에서 잘린다.
# - 느린 화살: 속도 100, 사거리 900. 9초 날아가므로 날아가는 도중에 시전자를 내보낸다.
ARROW = 87
ARROW_ROW = [ARROW, 4000006, 'NonTarget', 0, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 0, 0, 'Projectile', 0, 0, 1500, 30, 900]
ARROW_SECONDS = 0.6
LANCE = 86
LANCE_ROW = [LANCE, 4000006, 'NonTarget', 0, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 0, 0, 'Projectile', 0, 0, 18000, 30, 10000]
SLOW = 85
SLOW_ROW = [SLOW, 4000006, 'NonTarget', 0, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 0, 0, 'Projectile', 0, 0, 100, 30, 900]
# 날아가기 회차의 벽: 이 y보다 남쪽은 걸을 수 없는 곳이다.
WALL_Y_CM = -300
# 화염구(실제 표의 스킬 6): 시전 400 ms, 속도 1200, 사거리 1500.
FIREBALL = 6
# 투사체 맞히기 시험용(실제 표에 없음). 반지름 30, 배율 100 %(하이에나 8, 우두머리 6).
# - 관통 5: 속도 1500(프레임당 75 cm), 사거리 900, 5마리까지 맞힌다.
# - 저격: 속도 20000(프레임당 1000 cm), 사거리 2000, 1마리. 한 프레임에 앞뒤 무리를 모두 지나친다.
PIERCE5 = 84
PIERCE5_ROW = [PIERCE5, 4000006, 'NonTarget', 0, 'None', 'Caster', 0, 0, 0, 0, 5, 100, 1, 100, 0, 0, 'Projectile', 0, 0, 1500, 30, 900]
SNIPE = 83
SNIPE_ROW = [SNIPE, 4000006, 'NonTarget', 0, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 0, 0, 'Projectile', 0, 0, 20000, 30, 2000]
# - 기는 화살: 속도 200(프레임당 10 cm), 사거리 300, 5마리까지. 벽 모서리를 천천히 지난다.
CREEP = 82
CREEP_ROW = [CREEP, 4000006, 'NonTarget', 0, 'None', 'Caster', 0, 0, 0, 0, 5, 100, 1, 100, 0, 0, 'Projectile', 0, 0, 200, 30, 300]
# 맞히기 시험의 배치(섹터 300 cm, 입장 좌표에서 모두 보인다). 서쪽은 먼 무리(-400)가 가까운 무리(-100)보다 앞 섹터라
# 섹터 순회에서 먼저 나온다. 동쪽 옆 무리(150, 150)는 경로(y 0)에서 150 cm 떨어져 투사체 반지름 + 몸 반지름(최대 90)보다 멀다.
HIT_WEST_FAR = (200501, -400, 0, 0)
HIT_WEST_NEAR = (200502, -100, 0, 0)
HIT_EAST_NEAR = (200503, 150, 0, 0)
HIT_EAST_SIDE = (200504, 150, 150, 0)
HIT_EAST_FAR = (200505, 350, 0, 0)
# 남쪽 무리는 얇은 벽(y -200 ~ -220) 바로 뒤에 선다. 벽은 x 50에서 끝나고 그 동쪽은 트여 있다.
HIT_SOUTH = (200506, 10, -250, 0)
HIT_WALL_TOP, HIT_WALL_BOTTOM, HIT_WALL_END = -200, -220, 50
HIT_SPAWNERS = (HIT_WEST_FAR, HIT_WEST_NEAR, HIT_EAST_NEAR, HIT_EAST_SIDE, HIT_EAST_FAR, HIT_SOUTH)


def read_packet(peer):
    body = read_frame(peer)
    size = len(body)
    opcode = struct.unpack_from('<H', body)[0]
    if opcode == 4:
        return ('world_move', *struct.unpack_from('<BIQ', body, 2))
    if opcode == 6:
        return ('completion', *struct.unpack_from('<BQii', body, 2))
    if opcode == 7:
        object_type, net_entity_id, x_cm, y_cm = struct.unpack_from('<BQii', body, 2)
        if object_type == MONSTER:
            assert size == 40
            return ('monster', net_entity_id, x_cm, y_cm, *struct.unpack_from('<III', body, 28))
        if object_type == AREA_EFFECT:
            assert size == 48
            return ('area_effect', net_entity_id, x_cm, y_cm, *struct.unpack_from('<QIii', body, 28))
        if object_type == PROJECTILE:
            # 공통 필드의 이동 상태(이동 중인지, 목적지)까지 읽는다. 투사체의 진행은 이것으로 전달된다.
            assert size == 40
            moving = struct.unpack_from('<Bii', body, 19)
            return ('projectile', net_entity_id, x_cm, y_cm, *moving, *struct.unpack_from('<QI', body, 28))
        assert object_type == CHARACTER
        return ('character', net_entity_id, x_cm, y_cm)
    if opcode == 8:
        return ('despawn', *struct.unpack_from('<Q', body, 2))
    if opcode == 10:
        return ('res_move_start', body[2])
    if opcode == 11:
        return ('noti_move_start', *struct.unpack_from('<Qiiii', body, 2))
    if opcode == 13:
        return ('res_move_stop', body[2])
    if opcode == 14:
        return ('noti_move_stop', *struct.unpack_from('<Qii', body, 2))
    if opcode == 15:
        return ('noti_move_sync', *struct.unpack_from('<Qii', body, 2))
    if opcode == 17:
        assert size == 19
        return ('res_skill', *struct.unpack_from('<BIIii', body, 2))
    if opcode == 18:
        assert size == 30
        return ('noti_skill_cast', *struct.unpack_from('<QIiiii', body, 2))
    if opcode == 19:
        assert size == 30
        return ('noti_skill', *struct.unpack_from('<QIiiii', body, 2))
    if opcode == 20:
        caster_id, request_id, skill_id, count = struct.unpack_from('<QIIH', body, 2)
        assert size == 20 + 16 * count
        hits = [struct.unpack_from('<QII', body, 20 + 16 * index) for index in range(count)]
        return ('noti_skill_hit', caster_id, request_id, skill_id, hits)
    raise AssertionError(f'unexpected opcode {opcode}')


def assert_silent(peer, reason):
    peer.settimeout(0.3)
    try:
        packet = read_packet(peer)
    except TimeoutError:
        peer.settimeout(5)
        return
    raise AssertionError(f'{reason}: {packet}')


def run(executable, workspace, worker_count, data):
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, worker_count)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            def load(login_id, map_id=FIELD_MAP_ID, instance_id=0):
                """Log in and stop at the loading state of a map."""
                peer = connect(port, server)
                peer.settimeout(5)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(map_id, instance_id))
                kind, result, moved_map_id, moved_instance_id = read_packet(peer)
                assert (kind, result, moved_map_id) == ('world_move', 0, map_id)
                return peer, moved_instance_id

            def complete(peer, character_count):
                """Finish the entry. Returns (own entity, own position, monsters by entity, characters by entity)."""
                peer.sendall(completion_frame())
                listed = [read_packet(peer) for _ in range(MONSTER_COUNT + character_count)]
                kind, result, entity, x_cm, y_cm = read_packet(peer)
                assert (kind, result) == ('completion', 0)
                monsters = {packet[1]: packet[2:] for packet in listed if packet[0] == 'monster'}
                characters = {packet[1]: packet[2:] for packet in listed if packet[0] == 'character'}
                assert len(monsters) == MONSTER_COUNT and len(characters) == character_count, listed
                return entity, (x_cm, y_cm), monsters, characters

            first, channel = load(401)
            with first, contextlib.ExitStack() as peers:
                spawned = {spawner[0]: wait_spawn_logs(server, log_path, spawner[0], 4) for spawner in SPAWNERS}

                def monster_of(spawner, monster_id):
                    """NetEntityId of one monster of the kind at the spawner."""
                    return next(entity for monster, entity, _, _ in spawned[spawner[0]] if monster == monster_id)

                first_entity, first_position, monsters, _ = complete(first, 0)
                assert first_position == SPAWN
                assert all(hp == max_hp == MAX_HP[monster_id] for _, _, monster_id, hp, max_hp in monsters.values())
                second, _ = load(402, instance_id=channel)
                peers.enter_context(second)
                second_entity, _, _, characters = complete(second, 1)
                assert characters == {first_entity: SPAWN}
                assert read_packet(first) == ('character', second_entity, *SPAWN)

                request_id = 0

                def use(peer, skill_id, target_id, aim=(0, 0)):
                    nonlocal request_id
                    request_id += 1
                    peer.sendall(skill_frame(request_id, skill_id, target_id, aim, []))
                    return request_id

                def expect_slash(caster, caster_entity, observers, target_id, target_position, damage, hp):
                    """A slash that hits: the caster gets the response and the hit, observers get the activation and the hit."""
                    sent = use(caster, SLASH, target_id)
                    hit = ('noti_skill_hit', caster_entity, sent, SLASH, [(target_id, damage, hp)])
                    assert read_packet(caster) == ('res_skill', SUCCESS, sent, SLASH, *SPAWN)
                    assert read_packet(caster) == hit, 'the caster sees the target, so it receives the hit but not its own activation'
                    for observer in observers:
                        assert read_packet(observer) == ('noti_skill', caster_entity, SLASH, *SPAWN, *target_position)
                        assert read_packet(observer) == hit

                def expect_rejected(caster, skill_id, target_id, reason):
                    """The response carries the reason and no origin."""
                    sent = use(caster, skill_id, target_id)
                    assert read_packet(caster) == ('res_skill', reason, sent, skill_id, 0, 0)

                # 사거리 안의 하이에나: 피해 8, 남은 체력 42. 조준점은 요청의 값이 아니라 대상의 서버 좌표다.
                near_hyena = monster_of(NEAR, HYENA)
                expect_slash(first, first_entity, [second], near_hyena, NEAR[1:3], SLASH_DAMAGE[HYENA], 42)

                # 재사용 대기 안의 요청은 거절되고 아무에게도 알리지 않는다. 거절은 대기를 다시 시작하지 않는다.
                expect_rejected(first, SLASH, near_hyena, SKILL_COOLDOWN)
                assert_silent(second, 'a rejected skill notifies nobody')
                # 재사용 대기는 스킬을 쓴 캐릭터의 것이다. 다른 플레이어는 바로 쓸 수 있다.
                expect_slash(second, second_entity, [first], near_hyena, NEAR[1:3], SLASH_DAMAGE[HYENA], 34)

                # 표에 없는 스킬과 아직 처리하지 않는 스킬(NonTarget 투사체)은 거절한다. 재사용 대기보다 먼저 본다. 응답의 결과가 사유다.
                expect_rejected(first, 99, near_hyena, UNKNOWN_SKILL)
                expect_rejected(first, 6, near_hyena, REJECTED)

                # 닿는 거리는 대상의 몸 반지름을 포함한다. 하이에나는 440 cm에서 딱 닿고 441 cm에서 닿지 않는다.
                time.sleep(SLASH_COOLDOWN_SECONDS)
                expect_slash(first, first_entity, [second], monster_of(EDGE, HYENA), EDGE[1:3], SLASH_DAMAGE[HYENA], 42)
                time.sleep(SLASH_COOLDOWN_SECONDS)
                expect_rejected(first, SLASH, monster_of(OVER, HYENA), SKILL_OUT_OF_RANGE)
                assert_silent(second, 'an out-of-range skill notifies nobody')
                # 거절은 재사용 대기를 쓰지 않으므로 바로 다시 쓸 수 있다. 같은 거리의 우두머리는 몸이 커서 닿는다. 방어력 4라 피해는 6이다.
                expect_slash(first, first_entity, [second], monster_of(OVER, ALPHA), OVER[1:3], SLASH_DAMAGE[ALPHA], 144)

                # 대상이 맵에 없거나 몬스터가 아니면 거절하지 않는다. 승인하고 빗나간다. 발동은 요청의 조준점으로 알리고 피해 통지는 없다.
                for missing_target in (999999999, second_entity):
                    time.sleep(SLASH_COOLDOWN_SECONDS)
                    sent = use(first, SLASH, missing_target, (123, -45))
                    assert read_packet(first) == ('res_skill', SUCCESS, sent, SLASH, *SPAWN)
                    assert read_packet(second) == ('noti_skill', first_entity, SLASH, *SPAWN, 123, -45)
                    assert_silent(first, 'a miss sends no hit')
                    assert_silent(second, 'a miss sends no hit')

                # 입장 대기 중에 온 스킬 요청은 잘못된 요청이다. 응답 없이 연결을 끊는다.
                early, _ = load(404, instance_id=channel)
                with early:
                    early.sendall(skill_frame(1, SLASH, near_hyena, (0, 0), []))
                    assert_closed(early, 'a skill request while loading closes the connection')
                third, _ = load(403, instance_id=channel)
                peers.enter_context(third)

                # 늦게 온 관찰자는 깎인 체력을 받는다. 맞지 않은 몬스터는 최대 체력 그대로다.
                third_entity, _, late_monsters, _ = complete(third, 2)
                expected_hp = {near_hyena: 34, monster_of(EDGE, HYENA): 42, monster_of(OVER, ALPHA): 144}
                for entity, (_, _, monster_id, hp, max_hp) in late_monsters.items():
                    assert (hp, max_hp) == (expected_hp.get(entity, MAX_HP[monster_id]), MAX_HP[monster_id]), (entity, hp)
                for peer in (first, second):
                    assert read_packet(peer) == ('character', third_entity, *SPAWN)

                # 체력은 0 아래로 내려가지 않는다. 피해는 계산한 값 그대로 알리고 남은 체력만 0이 된다.
                # 체력이 0이 된 몬스터는 죽어서 맵에서 빠진다. 대상을 보던 플레이어는 모두 피해 통지 다음에 퇴장을 받는다.
                # 그 뒤의 요청은 맵에 없는 대상과 같다. 승인되고 빗나간다.
                time.sleep(SLASH_COOLDOWN_SECONDS)
                hp = 34
                for caster, caster_entity in ((third, third_entity), (first, first_entity), (second, second_entity)) * 2:
                    if hp == 0:
                        break
                    if hp == 34 - 3 * SLASH_DAMAGE[HYENA]:
                        time.sleep(SLASH_COOLDOWN_SECONDS)
                    hp = max(0, hp - SLASH_DAMAGE[HYENA])
                    observers = [peer for peer in (first, second, third) if peer is not caster]
                    expect_slash(caster, caster_entity, observers, near_hyena, NEAR[1:3], SLASH_DAMAGE[HYENA], hp)
                assert hp == 0
                for peer in (first, second, third):
                    assert read_packet(peer) == ('despawn', near_hyena)
                died_at = time.monotonic()
                sent = use(second, SLASH, near_hyena, (5, 6))
                assert read_packet(second) == ('res_skill', SUCCESS, sent, SLASH, *SPAWN)
                for observer in (first, third):
                    assert read_packet(observer) == ('noti_skill', second_entity, SLASH, *SPAWN, 5, 6)
                    assert_silent(observer, 'a dead monster is not hit again')
                assert_silent(second, 'a dead monster is not hit again')

                # 리스폰 시간 뒤에 스포너가 같은 종류를 새 객체(새 NetEntityId)로 최대 체력으로 다시 낸다. 보는 플레이어가 모두 받는다.
                respawned = [read_packet(peer) for peer in (first, second, third)]
                assert time.monotonic() - died_at >= RESPAWN_SECONDS - 0.1
                respawned_entity = respawned[0][1]
                assert respawned_entity != near_hyena
                assert respawned == [('monster', respawned_entity, *NEAR[1:3], HYENA, MAX_HP[HYENA], MAX_HP[HYENA])] * 3, respawned

                # 맵을 옮기면 캐릭터가 새 맵을 가리킨다. 마을에서 쓴 스킬의 발동은 마을의 관찰자가 받고 필드의 관찰자는 받지 않는다.
                # 재사용 대기는 캐릭터와 함께 넘어간다.
                def move_to_town(peer, entity, remaining, character_count):
                    peer.sendall(world_move_frame(TOWN_MAP_ID))
                    kind, result, moved_map_id, _ = read_packet(peer)
                    assert (kind, result, moved_map_id) == ('world_move', 0, TOWN_MAP_ID)
                    for other in remaining:
                        assert read_packet(other) == ('despawn', entity)
                    peer.sendall(completion_frame())
                    listed = [read_packet(peer) for _ in range(character_count)]
                    assert all(packet[0] == 'character' for packet in listed), listed
                    kind, result, town_entity, x_cm, y_cm = read_packet(peer)
                    assert (kind, result, town_entity) == ('completion', 0, entity)
                    return x_cm, y_cm

                move_to_town(second, second_entity, [first, third], 0)
                time.sleep(SLASH_COOLDOWN_SECONDS)
                sent = use(first, SLASH, 999999999)
                assert read_packet(first) == ('res_skill', SUCCESS, sent, SLASH, *SPAWN)
                assert read_packet(third) == ('noti_skill', first_entity, SLASH, *SPAWN, 0, 0)
                town_position = move_to_town(first, first_entity, [third], 1)
                assert read_packet(second)[:2] == ('character', first_entity)
                # 이동 잠금은 맵을 옮기면 지워진다. 방금 쓴 베기의 잠금(300 ms)이 새 맵의 첫 이동을 막지 않는다.
                # 제자리로 가는 이동이라 좌표는 그대로다.
                first.sendall(move_start_frame(town_position, town_position))
                assert read_packet(first) == ('res_move_start', SUCCESS), 'the move lock does not follow the character to another map'
                assert read_packet(second) == ('noti_move_start', first_entity, *town_position, *town_position)
                expect_rejected(first, SLASH, 999999999, SKILL_COOLDOWN)
                time.sleep(SLASH_COOLDOWN_SECONDS)
                sent = use(first, SLASH, 999999999, (7, 8))
                assert read_packet(first) == ('res_skill', SUCCESS, sent, SLASH, *town_position)
                assert read_packet(second) == ('noti_skill', first_entity, SLASH, *town_position, 7, 8)
                assert_silent(third, 'a skill used in another map is not announced in the map the caster left')

                # 이동 잠금(베기 300 ms): 이동 중에 쓰면 서버가 그 자리에 세운다. 관찰자는 정지를 발동보다 먼저 받는다.
                # 본인은 정지 통지를 받지 않고 응답의 기준점으로 멈춘 자리를 안다. 여기까지 서 있는 채로 쓴 스킬에는 정지 통지가 없었다.
                time.sleep(SLASH_COOLDOWN_SECONDS)
                destination = (town_position[0] + 3000, town_position[1])
                first.sendall(move_start_frame(destination, town_position))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, *town_position, *destination)
                time.sleep(0.5)
                sent = use(first, SLASH, 999999999, (7, 8))
                kind, result, replied_id, skill_id, stop_x, stop_y = read_packet(first)
                assert (kind, result, replied_id, skill_id) == ('res_skill', SUCCESS, sent, SLASH)
                assert town_position[0] < stop_x < destination[0] and stop_y == town_position[1], 'the origin is where the server stopped'
                assert read_packet(second) == ('noti_move_stop', first_entity, stop_x, stop_y)
                assert read_packet(second) == ('noti_skill', first_entity, SLASH, stop_x, stop_y, 7, 8)

                # 잠금 중의 이동 시작은 거절되고 아무에게도 알리지 않는다. 이미 서 있으므로 이동 정지는 그대로 성공한다.
                # 클라이언트는 요청을 보내면서 걷기 시작했으므로, 거절 응답 앞에 서버가 서 있는 좌표를 보정으로 받는다(오차가 없어도 온다).
                first.sendall(move_start_frame(destination, (stop_x, stop_y)) + move_stop_frame((stop_x, stop_y)))
                assert read_packet(first) == ('noti_move_sync', first_entity, stop_x, stop_y), 'the correction precedes the rejection'
                assert read_packet(first) == ('res_move_start', REJECTED)
                assert read_packet(first) == ('res_move_stop', SUCCESS)
                assert_silent(second, 'a locked caster does not move')

                # 잠금이 끝나면 멈춘 자리에서 다시 움직인다.
                first.sendall(move_start_frame(destination, (stop_x, stop_y)))
                assert read_packet(first) == ('res_move_start', SUCCESS)
                assert read_packet(second) == ('noti_move_start', first_entity, stop_x, stop_y, *destination)

                # 거절된 스킬은 잠그지도 세우지도 않는다. 재사용 대기 중의 요청 뒤에도 계속 움직이고 있다.
                expect_rejected(first, SLASH, 999999999, SKILL_COOLDOWN)
                assert_silent(second, 'a rejected skill does not stop the caster')
                # 걸어갈 수 없는 자리에서 멈췄다고 해서 서버가 지금 자리에 세우게 한다.
                first.sendall(move_stop_frame((stop_x - 1000, stop_y)))
                kind, entity, end_x, end_y = read_packet(second)
                assert (kind, entity) == ('noti_move_stop', first_entity)
                assert read_packet(first) == ('noti_move_sync', first_entity, end_x, end_y)
                assert read_packet(first) == ('res_move_stop', SUCCESS)
                assert end_x > stop_x and end_y == stop_y, 'the caster kept moving after the rejected skill'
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
    print(f'PASS: {executable.parent.parent.name}, workers={worker_count}: '
          'slash damage and remaining hp, reach with the body radius, cooldown per character, rejection reasons, '
          'miss on a missing target, death removes the monster and the spawner brings back a new one, '
          'activation to the viewers of the caster except the caster, hit to the viewers of the target, hp for a late observer, '
          'skill and cooldown after a map move, move lock stops the caster and rejects moves until it ends')


def run_hidden_target(executable, workspace, data):
    """Out of the view of the caster: a Target skill is approved and misses, a NonTarget range still hits by range."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1, view_radius=0)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            # 먼저 한 명이 필드를 만들고 나간다. 몬스터가 NetEntityId를 먼저 받아, 아래 시전자의 PlayerId와 NetEntityId가 달라진다.
            with connect(port, server) as opener:
                opener.settimeout(5)
                send_login(opener, '410')
                assert read_login(opener)[0] == 0
                opener.sendall(world_move_frame(FIELD_MAP_ID, 0))
                assert read_packet(opener)[:3] == ('world_move', 0, FIELD_MAP_ID)
                for spawner in (VISIBLE, HIDDEN):
                    wait_spawn_logs(server, log_path, spawner[0], 4)
            with connect(port, server) as peer:
                peer.settimeout(5)
                send_login(peer, '411')
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(FIELD_MAP_ID, 0))
                assert read_packet(peer)[:3] == ('world_move', 0, FIELD_MAP_ID)
                spawned = {spawner[0]: wait_spawn_logs(server, log_path, spawner[0], 4) for spawner in (VISIBLE, HIDDEN)}
                hyena = {placement: next(entity for monster, entity, _, _ in monsters if monster == HYENA)
                         for placement, monsters in spawned.items()}
                peer.sendall(completion_frame())
                listed = [read_packet(peer) for _ in range(4)]
                assert {packet[1] for packet in listed} == {entity for _, entity, _, _ in spawned[VISIBLE[0]]}, listed
                kind, result, entity, x_cm, y_cm = read_packet(peer)
                assert (kind, result, x_cm, y_cm) == ('completion', 0, *SPAWN)
                assert entity != player_id, 'the caster_id check below needs different ids'

                # 보이지 않는 몬스터: 승인되고 빗나간다. 시전자는 그 몬스터의 피해 통지를 받을 수 없으므로 서버 로그로 확인한다.
                peer.sendall(skill_frame(1, SLASH, hyena[HIDDEN[0]], (0, 0), []))
                assert read_packet(peer) == ('res_skill', SUCCESS, 1, SLASH, *SPAWN)
                # 보이는 몬스터는 같은 거리에서 맞는다.
                time.sleep(SLASH_COOLDOWN_SECONDS)
                peer.sendall(skill_frame(2, SLASH, hyena[VISIBLE[0]], (0, 0), []))
                assert read_packet(peer) == ('res_skill', SUCCESS, 2, SLASH, *SPAWN)
                assert read_packet(peer) == ('noti_skill_hit', entity, 2, SLASH, [(hyena[VISIBLE[0]], SLASH_DAMAGE[HYENA], 42)])
                # 회전 베기(NonTarget)는 범위로만 판정해 원(반지름 300) 안의 숨은 몬스터 4마리도 맞힌다.
                # 시전자는 보이는 4마리의 피해 통지만 받는다.
                peer.sendall(skill_frame(3, SPIN, 0, (0, 0), []))
                assert read_packet(peer) == ('res_skill', SUCCESS, 3, SPIN, *SPAWN)
                visible_hp = {entity: MAX_HP[monster] for monster, entity, _, _ in spawned[VISIBLE[0]]}
                visible_hp[hyena[VISIBLE[0]]] -= SLASH_DAMAGE[HYENA]
                spin_hits = [(target, SPIN_DAMAGE[monster], visible_hp[target] - SPIN_DAMAGE[monster] * count)
                             for monster, target, _, _ in spawned[VISIBLE[0]] for count in range(1, SPIN_ATTACK_COUNT + 1)]
                kind, attacker, hit_request_id, hit_skill_id, entries = read_packet(peer)
                assert (kind, attacker, hit_request_id, hit_skill_id) == ('noti_skill_hit', entity, 3, SPIN)
                assert sorted(entries) == sorted(spin_hits), entries
                assert_silent(peer, 'hits on monsters out of view go only to their viewers')
                # 숨은 몬스터의 피해 통지는 그 섹터로 가므로 시전자가 받지 못한다. 맞은 수는 서버 로그로 확인한다(보이는 4 + 숨은 4).
                # 로그는 따로 쓰이므로 종료 전에 세 줄이 다 나올 때까지 기다린다.
                expected = (f'event=skill_used caster_id={entity} request_id=1 skill_id=1 target_id={hyena[HIDDEN[0]]} hit_count=0',
                            f'event=skill_used caster_id={entity} request_id=2 skill_id=1 target_id={hyena[VISIBLE[0]]} hit_count=1',
                            f'event=skill_used caster_id={entity} request_id=3 skill_id={SPIN} target_id=0 hit_count=8')
                deadline = time.monotonic() + 5
                while not all(line in log_path.read_text(encoding='utf-8', errors='replace') for line in expected):
                    assert time.monotonic() < deadline, 'the skill logs did not appear'
                    time.sleep(0.05)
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
    print(f'PASS: {executable.parent.parent.name}, view radius 0: out of view, Target misses and NonTarget hits by range')


def field_entry(port, server, log_path, spawners):
    """Return enter(login_id, character_count, dead_count=0) -> (peer, own entity) for one field instance,
    and the spawned monsters by placement.

    The first entry waits for the spawner logs. Later entries join the same instance. dead_count monsters were killed before.
    area_effect_count area effects lie in the view of the entry point.
    """
    spawned = {}
    instance = [0]

    def enter(login_id, character_count, dead_count=0, area_effect_count=0):
        peer = connect(port, server)
        peer.settimeout(5)
        send_login(peer, str(login_id))
        result, player_id, _ = read_login(peer)
        assert result == 0 and player_id > 0
        peer.sendall(world_move_frame(FIELD_MAP_ID, instance[0]))
        kind, result, moved_map_id, instance[0] = read_packet(peer)
        assert (kind, result, moved_map_id) == ('world_move', 0, FIELD_MAP_ID)
        if not spawned:
            spawned.update({spawner[0]: wait_spawn_logs(server, log_path, spawner[0], 4) for spawner in spawners})
        peer.sendall(completion_frame())
        monster_count = 4 * len(spawners) - dead_count
        listed = [read_packet(peer) for _ in range(monster_count + character_count + area_effect_count)]
        assert sum(packet[0] == 'monster' for packet in listed) == monster_count, listed
        assert sum(packet[0] == 'area_effect' for packet in listed) == area_effect_count, listed
        kind, result, entity, x_cm, y_cm = read_packet(peer)
        assert (kind, result, x_cm, y_cm) == ('completion', 0, *SPAWN)
        return peer, entity

    return enter, spawned


def drain(peer):
    """Read and drop everything that arrives until the peer is silent."""
    peer.settimeout(0.3)
    try:
        while True:
            read_packet(peer)
    except TimeoutError:
        pass
    finally:
        peer.settimeout(5)


def run_auto_target(executable, workspace, data):
    """Instant AutoTarget skills: only listed targets inside the area are hit, hits are grouped by sector, bad lists close."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            enter, spawned = field_entry(port, server, log_path, SWEEP_SPAWNERS)
            observer, _ = enter(421, 0)
            with observer:
                front = [(monster, entity) for monster, entity, _, _ in spawned[SWEEP_FRONT[0]]]
                side = [(monster, entity) for monster, entity, _, _ in spawned[SWEEP_SIDE[0]]]
                back = [(monster, entity) for monster, entity, _, _ in spawned[SWEEP_BACK[0]]]

                # 목록이 MaxTargetCount(8)를 넘거나 같은 ID가 두 번 든 요청은 정상 클라이언트가 만들 수 없다. 응답 없이 끊는다.
                # 다른 거절 사유(방향 없음, 재사용 대기)가 겹쳐도 끊는다. 재사용 대기는 빈 목록 휩쓸기로 먼저 건다.
                oversized = [entity for _, entity in front + side + back[:1]]
                duplicated = [front[0][1], front[0][1]]
                for login_id, target_ids, aim, cooling_down in ((422, oversized, SWEEP_AIM, False), (423, duplicated, SWEEP_AIM, False),
                                                                (425, duplicated, SPAWN, False), (426, duplicated, SWEEP_AIM, True)):
                    bad, bad_entity = enter(login_id, 1)
                    with bad:
                        assert read_packet(observer) == ('character', bad_entity, *SPAWN)
                        if cooling_down:
                            bad.sendall(skill_frame(1, SWEEP, 0, SWEEP_AIM, []))
                            assert read_packet(bad) == ('res_skill', SUCCESS, 1, SWEEP, *SPAWN)
                            assert read_packet(observer) == ('noti_skill', bad_entity, SWEEP, *SPAWN, *SWEEP_AIM)
                        bad.sendall(skill_frame(2, SWEEP, 0, aim, target_ids))
                        assert_closed(bad, f'a bad target list ({login_id}) closes the connection')
                    assert read_packet(observer) == ('despawn', bad_entity)

                caster, caster_entity = enter(424, 1)
                with caster:
                    assert read_packet(observer) == ('character', caster_entity, *SPAWN)
                    # 앞 4마리, 옆 3마리, 뒤 1마리를 목록에 넣는다. 뒤의 하이에나는 부채꼴 밖이라 빠진다.
                    listed = front + side[1:] + back[:1]
                    target_ids = [entity for _, entity in listed]

                    # 조준점이 시전자의 서버 좌표와 같으면 방향이 없어 거절한다. 정상 클라이언트도 보낼 수 있으므로 끊지 않는다.
                    caster.sendall(skill_frame(1, SWEEP, 0, SPAWN, target_ids))
                    assert read_packet(caster) == ('res_skill', REJECTED, 1, SWEEP, 0, 0)
                    assert_silent(observer, 'a rejected skill notifies nobody')

                    # 맞은 대상은 섹터별로 묶여 온다. 앞(섹터 x 17)과 옆(섹터 y 17)이 따로 오고, 목록의 순서를 지킨다.
                    # 시전자와 관찰자는 두 섹터를 모두 보므로 둘 다 받는다. 시전자는 자기 발동을 받지 않는다.
                    caster.sendall(skill_frame(2, SWEEP, 0, SWEEP_AIM, target_ids))
                    assert read_packet(caster) == ('res_skill', SUCCESS, 2, SWEEP, *SPAWN)
                    hits = [('noti_skill_hit', caster_entity, 2, SWEEP,
                             [(entity, SWEEP_DAMAGE[monster], MAX_HP[monster] - SWEEP_DAMAGE[monster]) for monster, entity in group])
                            for group in (front, side[1:])]
                    assert [read_packet(caster) for _ in hits] == hits
                    assert read_packet(observer) == ('noti_skill', caster_entity, SWEEP, *SPAWN, *SWEEP_AIM)
                    assert [read_packet(observer) for _ in hits] == hits
                    assert_silent(caster, 'a target outside the area is not hit')
                    assert_silent(observer, 'a target outside the area is not hit')

                    # 재사용 대기는 Target 스킬과 같다.
                    caster.sendall(skill_frame(3, SWEEP, 0, SWEEP_AIM, target_ids))
                    assert read_packet(caster) == ('res_skill', SKILL_COOLDOWN, 3, SWEEP, 0, 0)

                    # 빈 목록은 빈 곳에 휘두른 것이다. 승인하고 발동을 알리며 피해 통지는 없다.
                    time.sleep(SWEEP_COOLDOWN_SECONDS)
                    caster.sendall(skill_frame(4, SWEEP, 0, SWEEP_AIM, []))
                    assert read_packet(caster) == ('res_skill', SUCCESS, 4, SWEEP, *SPAWN)
                    assert read_packet(observer) == ('noti_skill', caster_entity, SWEEP, *SPAWN, *SWEEP_AIM)
                    assert_silent(caster, 'an empty list hits nobody')
                    assert_silent(observer, 'an empty list hits nobody')

                    # 이동 잠금이 겹치면 늦게 끝나는 쪽이 남는다. 1000 ms 잠금 스킬 바로 뒤에 베기(300 ms)를 써도 덮어쓰지 않는다.
                    front_hyena = next(entity for monster, entity in front if monster == HYENA)
                    held_at = time.monotonic()
                    caster.sendall(skill_frame(5, HOLD, 0, SWEEP_AIM, []) + skill_frame(6, SLASH, front_hyena, (0, 0), []))
                    slash_hit = ('noti_skill_hit', caster_entity, 6, SLASH,
                                 [(front_hyena, SLASH_DAMAGE[HYENA], MAX_HP[HYENA] - SWEEP_DAMAGE[HYENA] - SLASH_DAMAGE[HYENA])])
                    assert read_packet(caster) == ('res_skill', SUCCESS, 5, HOLD, *SPAWN)
                    assert read_packet(caster) == ('res_skill', SUCCESS, 6, SLASH, *SPAWN)
                    assert read_packet(caster) == slash_hit
                    assert read_packet(observer) == ('noti_skill', caster_entity, HOLD, *SPAWN, *SWEEP_AIM)
                    assert read_packet(observer) == ('noti_skill', caster_entity, SLASH, *SPAWN, *SWEEP_FRONT[1:3])
                    assert read_packet(observer) == slash_hit
                    # 송신으로부터 600 ms: 베기의 잠금은 이미 끝났지만 앞의 잠금이 약 400 ms 남아 거절된다(허용 오차 100 ms).
                    # 서버가 승인한 시각이 송신보다 조금 늦어도 두 결과 사이에 수백 ms 여유가 있다. 거절 앞에 서 있는 좌표를 보정으로 받는다.
                    time.sleep(max(0.0, held_at + 0.6 - time.monotonic()))
                    caster.sendall(move_start_frame((500, 0), SPAWN))
                    assert read_packet(caster) == ('noti_move_sync', caster_entity, *SPAWN)
                    assert read_packet(caster) == ('res_move_start', REJECTED), 'a shorter move lock does not cut a longer one'
                    assert_silent(observer, 'a rejected move notifies nobody')

                    # 조준점에 놓는 원(Point)은 조준점이 사거리 + 허용 오차 안이어야 한다. 밖이면 SkillOutOfRange다.
                    caster.sendall(skill_frame(7, BURST, 0, (351, 0), []))
                    assert read_packet(caster) == ('res_skill', SKILL_OUT_OF_RANGE, 7, BURST, 0, 0)
                    caster.sendall(skill_frame(8, BURST, 0, (350, 0), []))
                    assert read_packet(caster) == ('res_skill', SUCCESS, 8, BURST, *SPAWN)
                    assert read_packet(observer) == ('noti_skill', caster_entity, BURST, *SPAWN, 350, 0)
            server.stdin.write(b'/exit\n')
            server.stdin.flush()
            assert server.wait(timeout=10) == 0
            # 거절은 남은 잠금(약 400 ms, 승인과 이 요청의 처리 시각 차이만큼 오차)과 허용 오차를 Info 로그로 남긴다.
            rejected = re.search(r'event=move_start_rejected reason=move_locked player_id=\d+ instance_id=\d+ '
                                 r'remaining_lock_ms=(\d+) tolerance_ms=100 ', log_path.read_text(encoding='utf-8', errors='replace'))
            assert rejected and 100 < int(rejected[1]) <= 450, 'the move lock rejection is logged with the remaining lock'
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace'), file=sys.stderr)
            raise
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    print(f'PASS: {executable.parent.parent.name}, auto target: listed targets inside the area are hit, '
          'hits grouped by sector, empty list, rejection without a direction, oversized or duplicated list closes before other reasons, '
          'overlapping move locks keep the later end, aim range of a Point area')


def area_targets(monsters, center, radius_cm):
    """The alive monsters whose body touches a NonTarget circle. monsters: placement -> [(monster, entity, x, y)].

    Returns entity -> (placement, monster).
    """
    inside = {}
    for placement, group in monsters.items():
        for monster, entity, x_cm, y_cm in group:
            if (x_cm - center[0]) ** 2 + (y_cm - center[1]) ** 2 <= (radius_cm + HIT_RADIUS[monster]) ** 2:
                inside[entity] = (placement, monster)
    return inside


def run_area(executable, workspace, data):
    """Instant NonTarget skills: the server finds the alive monsters in the area up to MaxTargetCount,
    hits grouped by sector; the aim range of a Point area; an empty area; a dead monster is not a target."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            enter, spawned = field_entry(port, server, log_path, SWEEP_SPAWNERS)
            observer, _ = enter(441, 0)
            caster, caster_entity = enter(442, 1)
            with observer, caster:
                assert read_packet(observer) == ('character', caster_entity, *SPAWN)
                alive = {placement: list(group) for placement, group in spawned.items()}
                hp = {entity: MAX_HP[monster] for group in alive.values() for monster, entity, _, _ in group}

                def expect_area(request_id, skill_id, aim, center, radius_cm, max_count, damage, attack_count=1):
                    """Use a NonTarget skill and check the hits. Which targets are hit beyond max_count and their order are not defined:
                    the hits are max_count (or all) of the monsters in the area, one notification per sector (= placement).
                    Each target has attack_count entries in a row (no target dies here)."""
                    caster.sendall(skill_frame(request_id, skill_id, 0, aim, []))
                    assert read_packet(caster) == ('res_skill', SUCCESS, request_id, skill_id, *SPAWN)
                    inside = area_targets(alive, center, radius_cm)
                    hits = []
                    caster.settimeout(0.3)
                    try:
                        while True:
                            hits.append(read_packet(caster))
                    except TimeoutError:
                        pass
                    finally:
                        caster.settimeout(5)
                    entries = [entity for hit in hits for entity, _, _ in hit[4]]
                    hit_entities = entries[::attack_count]
                    assert entries == [entity for entity in hit_entities for _ in range(attack_count)], hits
                    assert len(hit_entities) == min(len(inside), max_count) == len(set(hit_entities)), (hits, inside)
                    placements = []
                    for kind, attacker, hit_request_id, hit_skill_id, entries in hits:
                        assert (kind, attacker, hit_request_id, hit_skill_id) == ('noti_skill_hit', caster_entity, request_id, skill_id)
                        placements.append({inside[entity][0] for entity, _, _ in entries})
                        assert len(placements[-1]) == 1, 'one notification per sector'
                        for entity, hit_damage, hit_hp in entries:
                            monster = inside[entity][1]
                            hp[entity] = max(0, hp[entity] - damage[monster])
                            assert (hit_damage, hit_hp) == (damage[monster], hp[entity]), entries
                    assert len(placements) == len({next(iter(group)) for group in placements}), 'one notification per sector'
                    assert read_packet(observer) == ('noti_skill', caster_entity, skill_id, *SPAWN, *aim)
                    assert [read_packet(observer) for _ in hits] == hits
                    assert_silent(observer, 'only the monsters in the area are hit')
                    return len(hit_entities)

                # 연타: 대상 하나에 타마다 항목이 하나씩 온다. 체력이 0이 된 7타째 뒤의 8타째도 체력 0으로 온다. 사망은 피해 통지 뒤에 온다.
                monster, victim, x_cm, y_cm = next(entry for entry in alive[SWEEP_SIDE[0]] if entry[0] == HYENA)
                caster.sendall(skill_frame(10, MULTI, victim, (0, 0), []))
                assert read_packet(caster) == ('res_skill', SUCCESS, 10, MULTI, *SPAWN)
                multi_hit = ('noti_skill_hit', caster_entity, 10, MULTI,
                             [(victim, AREA_DAMAGE[HYENA], max(0, MAX_HP[HYENA] - AREA_DAMAGE[HYENA] * count)) for count in range(1, 9)])
                assert read_packet(caster) == multi_hit
                assert read_packet(caster) == ('despawn', victim)
                assert read_packet(observer) == ('noti_skill', caster_entity, MULTI, *SPAWN, x_cm, y_cm)
                assert read_packet(observer) == multi_hit
                assert read_packet(observer) == ('despawn', victim)
                alive[SWEEP_SIDE[0]].remove((monster, victim, x_cm, y_cm))

                # 회전 베기(실제 표의 스킬 5, 2타): 원은 방향이 없어 조준점이 시전자 좌표와 같아도 된다. 앞(150 cm), 옆(212 cm),
                # 뒤(300 cm)의 남은 11마리가 모두 원에 걸치고 섹터 셋으로 나뉘어 온다. 대상마다 두 항목이 연달아 온다.
                assert expect_area(1, SPIN, SPAWN, SPAWN, 300, 16, SPIN_DAMAGE, SPIN_ATTACK_COUNT) == 11
                # 상한: 범위 안 11마리 중 5마리만 맞는다. 어느 5마리인지는 정하지 않는다.
                assert expect_area(2, CAPPED, SPAWN, SPAWN, 300, 5, AREA_DAMAGE) == 5

                # 조준점 원(Point)은 조준점이 사거리 + 허용 오차(150) 안이어야 한다. 밖이면 SkillOutOfRange다.
                caster.sendall(skill_frame(3, AIMED, 0, (351, 0), []))
                assert read_packet(caster) == ('res_skill', SKILL_OUT_OF_RANGE, 3, AIMED, 0, 0)
                # 몬스터가 없는 곳에 쓰면 발동만 알리고 피해 통지는 없다.
                assert expect_area(4, AIMED, (0, -200), (0, -200), 100, 16, AREA_DAMAGE) == 0
                # 범위는 조준점에 놓인다. 앞 무리 위에 놓으면 앞 무리가 맞는다.
                time.sleep(0.2)
                assert expect_area(5, AIMED, SWEEP_FRONT[1:3], SWEEP_FRONT[1:3], 100, 16, AREA_DAMAGE) >= 4

                # 죽은 몬스터는 대상이 아니다. 앞의 하이에나 하나를 일격으로 죽인 뒤 다시 회전 베기를 쓰면 10마리만 맞는다.
                monster, victim, x_cm, y_cm = next(entry for entry in alive[SWEEP_FRONT[0]] if entry[0] == HYENA)
                caster.sendall(skill_frame(6, NUKE, victim, (0, 0), []))
                assert read_packet(caster) == ('res_skill', SUCCESS, 6, NUKE, *SPAWN)
                nuke_hit = ('noti_skill_hit', caster_entity, 6, NUKE, [(victim, NUKE_DAMAGE, 0)])
                assert read_packet(caster) == nuke_hit
                assert read_packet(caster) == ('despawn', victim)
                assert read_packet(observer) == ('noti_skill', caster_entity, NUKE, *SPAWN, x_cm, y_cm)
                assert read_packet(observer) == nuke_hit
                assert read_packet(observer) == ('despawn', victim)
                alive[SWEEP_FRONT[0]].remove((monster, victim, x_cm, y_cm))
                time.sleep(SPIN_COOLDOWN_SECONDS)
                assert expect_area(7, SPIN, SPAWN, SPAWN, 300, 16, SPIN_DAMAGE, SPIN_ATTACK_COUNT) == 10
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
    print(f'PASS: {executable.parent.parent.name}, non-target: alive monsters in the area up to the cap, '
          'hits grouped by sector, no direction needed for a circle, aim range of a Point area, an empty area, '
          'area at the aim point, a dead monster is not a target, attack counts (an entry per hit, all hits even after death)')


def run_cast(executable, workspace, data):
    """Skills with a cast time: the activation after the cast, rejection during the cast, the cast tolerance,
    a target that dies during the cast, leaving the map, and the spawn before the activation at a sector border."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            enter, spawned = field_entry(port, server, log_path, SWEEP_SPAWNERS)
            observer, _ = enter(431, 0)
            caster, caster_entity = enter(432, 1)
            killer, killer_entity = enter(433, 2)
            with observer, caster, killer:
                assert read_packet(observer) == ('character', caster_entity, *SPAWN)
                for peer in (observer, caster):
                    assert read_packet(peer) == ('character', killer_entity, *SPAWN)
                watchers = (observer, killer)
                front = [(monster, entity) for monster, entity, _, _ in spawned[SWEEP_FRONT[0]]]
                hyenas = [entity for monster, entity in front if monster == HYENA]
                alpha = next(entity for monster, entity in front if monster == ALPHA)
                hp = {entity: MAX_HP[monster] for monster, entity in front}

                def hit(request_id, skill_id, damages):
                    """The hit notification of the request. damages: (entity, damage) in the order of the request."""
                    hits = []
                    for entity, damage in damages:
                        hp[entity] = max(0, hp[entity] - damage)
                        hits.append((entity, damage, hp[entity]))
                    return ('noti_skill_hit', caster_entity, request_id, skill_id, hits)

                def wait_until(start, seconds):
                    time.sleep(max(0.0, start + seconds - time.monotonic()))

                # 꿰뚫기(실제 표의 스킬 3): 승인 응답은 바로, 관찰자는 시전 시작을 받는다. 피해는 시전 시간(600 ms) 뒤에
                # 발동 통지와 함께 온다. 관찰자는 시전 → 발동 → 피해 순서로 받는다.
                cast_at = time.monotonic()
                caster.sendall(skill_frame(1, PIERCE, 0, SWEEP_AIM, [entity for _, entity in front]))
                assert read_packet(caster) == ('res_skill', SUCCESS, 1, PIERCE, *SPAWN)
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill_cast', caster_entity, PIERCE, *SPAWN, *SWEEP_AIM)
                # 꿰뚫기는 4타다. 대상마다 네 항목이 연달아 오고 각 항목의 체력은 그 타를 반영한 값이다(하이에나 50 → 40 → 30 → 20 → 10).
                pierce_hit = hit(1, PIERCE, [(entity, PIERCE_DAMAGE[monster])
                                             for monster, entity in front for _ in range(PIERCE_ATTACK_COUNT)])
                assert read_packet(caster) == pierce_hit
                assert time.monotonic() - cast_at >= PIERCE_CAST_SECONDS - 0.05, 'the hit waits for the cast time'
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill', caster_entity, PIERCE, *SPAWN, *SWEEP_AIM)
                    assert read_packet(peer) == pierce_hit

                # 시전 중에는 다른 스킬을 쓸 수 없다(Rejected). 시전 허용 오차(이 픽스처는 400 ms로 넓혔다) 안이라도 거절될 요청은
                # 진행 중인 시전을 앞당기지 않는다: 거절 응답이 먼저 오고 피해는 시전이 저절로 끝나는 시각(600 ms)에 온다.
                # 서버가 승인하는 프레임(20 fps)은 송신보다 최대 50 ms 늦으므로 100 ms의 요청은 500 ms 이상, 300 ms의 요청은
                # 250~350 ms가 남은 때 처리된다. 앞의 것은 허용 오차 밖이고 뒤의 것은 안이다.
                cast_at = time.monotonic()
                caster.sendall(skill_frame(2, CHANT, 0, SWEEP_AIM, [alpha]))
                assert read_packet(caster) == ('res_skill', SUCCESS, 2, CHANT, *SPAWN)
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill_cast', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                wait_until(cast_at, 0.1)
                caster.sendall(skill_frame(3, SLASH, alpha, (0, 0), []))
                assert read_packet(caster) == ('res_skill', REJECTED, 3, SLASH, 0, 0), 'no other skill during a cast'
                wait_until(cast_at, 0.3)
                caster.sendall(skill_frame(4, 99, 0, (0, 0), []))
                assert read_packet(caster) == ('res_skill', UNKNOWN_SKILL, 4, 99, 0, 0), \
                    'a rejected request does not bring the cast forward'
                chant_hit = hit(2, CHANT, [(alpha, CHANT_DAMAGE[ALPHA])])
                assert read_packet(caster) == chant_hit
                assert time.monotonic() - cast_at >= CHANT_CAST_SECONDS - 0.05, 'the cast ends at its own time after a rejection'
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                    assert read_packet(peer) == chant_hit

                # 허용 오차 안의 정상 요청은 받아들인다. 진행 중인 시전을 그 자리에서 먼저 발동하고 새 스킬을 승인한다.
                # 피해가 시전이 저절로 끝나는 시각보다 일찍 와야 한다(저절로 끝난 뒤에 요청이 처리되면 순서는 같아도 늦다).
                cast_at = time.monotonic()
                caster.sendall(skill_frame(5, CHANT, 0, SWEEP_AIM, [alpha]))
                assert read_packet(caster) == ('res_skill', SUCCESS, 5, CHANT, *SPAWN)
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill_cast', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                wait_until(cast_at, 0.3)
                caster.sendall(skill_frame(6, SLASH, alpha, (0, 0), []))
                chant_hit = hit(5, CHANT, [(alpha, CHANT_DAMAGE[ALPHA])])
                slash_hit = hit(6, SLASH, [(alpha, SLASH_DAMAGE[ALPHA])])
                assert read_packet(caster) == chant_hit, 'the cast ending within the tolerance activates first'
                assert time.monotonic() - cast_at < CHANT_CAST_SECONDS - 0.1, 'the tolerance brings the cast forward'
                assert read_packet(caster) == ('res_skill', SUCCESS, 6, SLASH, *SPAWN)
                assert read_packet(caster) == slash_hit
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                    assert read_packet(peer) == chant_hit
                    assert read_packet(peer) == ('noti_skill', caster_entity, SLASH, *SPAWN, *SWEEP_FRONT[1:3])
                    assert read_packet(peer) == slash_hit

                # 시전 중에 대상이 죽으면 빗나간다. 발동은 알리고 피해 통지는 없다.
                time.sleep(SLASH_COOLDOWN_SECONDS)
                caster.sendall(skill_frame(7, CHANT, 0, SWEEP_AIM, [hyenas[1]]))
                assert read_packet(caster) == ('res_skill', SUCCESS, 7, CHANT, *SPAWN)
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill_cast', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                killer.sendall(skill_frame(1, NUKE, hyenas[1], (0, 0), []))
                assert read_packet(killer) == ('res_skill', SUCCESS, 1, NUKE, *SPAWN)
                nuke_hit = ('noti_skill_hit', killer_entity, 1, NUKE, [(hyenas[1], NUKE_DAMAGE, 0)])
                for peer in (observer, caster, killer):
                    if peer is not killer:
                        assert read_packet(peer) == ('noti_skill', killer_entity, NUKE, *SPAWN, *SWEEP_FRONT[1:3])
                    assert read_packet(peer) == nuke_hit
                    assert read_packet(peer) == ('despawn', hyenas[1])
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                for peer in (observer, caster, killer):
                    assert_silent(peer, 'a target that died during the cast is missed')

                # 시전 중에 맵을 옮기면 시전이 끊긴다. 옛 맵의 관찰자는 퇴장만 받고 발동은 받지 않는다.
                time.sleep(SLASH_COOLDOWN_SECONDS)
                caster.sendall(skill_frame(8, CHANT, 0, SWEEP_AIM, [hyenas[2]]))
                assert read_packet(caster) == ('res_skill', SUCCESS, 8, CHANT, *SPAWN)
                for peer in watchers:
                    assert read_packet(peer) == ('noti_skill_cast', caster_entity, CHANT, *SPAWN, *SWEEP_AIM)
                caster.sendall(world_move_frame(TOWN_MAP_ID))
                kind, result, moved_map_id, _ = read_packet(caster)
                assert (kind, result, moved_map_id) == ('world_move', 0, TOWN_MAP_ID)
                for peer in watchers:
                    assert read_packet(peer) == ('despawn', caster_entity)
                caster.sendall(completion_frame())
                kind, result, _, _, _ = read_packet(caster)
                assert (kind, result) == ('completion', 0)
                time.sleep(CHANT_CAST_SECONDS)
                for peer in (observer, caster, killer):
                    assert_silent(peer, 'a cast ends when the caster leaves the map')

                # 섹터 경계: 시전 중에 걷던 시전자가 관찰자의 시야에 들어오는 프레임에 시전이 끝나도 관찰자는 시전자의 스폰을
                # 발동보다 먼저 받는다. 섹터 300 cm, 시야 반경 1이라 (0, 0)의 관찰자는 x -500 이상을 본다.
                # (-700, 0)에서 450 cm/s(프레임마다 22.5 cm)로 +x로 걸으면 같은 프레임부터 세어 9번째 이동(약 400 ms 뒤)에
                # -497.5가 되어 시야에 들어온다. 걸으며 쓰는 시험용 스킬의 시전 375 ms는 그 프레임의 스킬 갱신에서 끝난다.
                walker, walker_entity = enter(434, 2, dead_count=1)
                with walker:
                    for peer in watchers:
                        assert read_packet(peer) == ('character', walker_entity, *SPAWN)
                    walker.sendall(move_start_frame((-700, 0), SPAWN))
                    assert read_packet(walker) == ('res_move_start', SUCCESS)
                    wait_arrival(server, log_path, walker_entity, (-700, 0))
                    for peer in watchers:
                        assert read_packet(peer)[:2] == ('noti_move_start', walker_entity)
                        assert read_packet(peer) == ('despawn', walker_entity)
                    drain(walker)
                    walker.sendall(skill_frame(1, WALK_CAST, 0, (0, 0), []) + move_start_frame((-400, 0), (-700, 0)))
                    assert read_packet(walker)[:3] == ('res_skill', SUCCESS, 1)
                    for peer in watchers:
                        entered = read_packet(peer)
                        assert entered[:2] == ('character', walker_entity), entered
                        activation = read_packet(peer)
                        assert activation == ('noti_skill', walker_entity, WALK_CAST, -700, 0, 0, 0), activation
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
    print(f'PASS: {executable.parent.parent.name}, cast: activation after the cast time (cast, activation, hit), '
          'rejection during the cast, a rejected request does not bring the cast forward, a request within the tolerance '
          'activates the cast first, a target dying during the cast is missed, leaving the map ends the cast, '
          'spawn before activation at a sector border')


def run_area_effect(executable, workspace, data):
    """Lasting NonTarget skills (area effects): the spawn to every viewer including the caster, ticks from the frame it is placed,
    the cap per tick, no hit outside, the despawn at the end without a tick, a late observer, removal when the caster leaves."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            enter, spawned = field_entry(port, server, log_path, SWEEP_SPAWNERS)
            observer, _ = enter(451, 0)
            caster, caster_entity = enter(452, 1)
            with observer, caster:
                assert read_packet(observer) == ('character', caster_entity, *SPAWN)
                front = {entity: monster for monster, entity, _, _ in spawned[SWEEP_FRONT[0]]}
                side = {entity: monster for monster, entity, _, _ in spawned[SWEEP_SIDE[0]]}
                hp = {entity: MAX_HP[monster] for entity, monster in {**front, **side}.items()}

                def place(peer_caster, peer_caster_entity, request_id, skill_id, aim, watchers):
                    """Use the skill and return the area effect entity and when the caster read its spawn.
                    The caster gets the spawn too; watchers get the activation first."""
                    peer_caster.sendall(skill_frame(request_id, skill_id, 0, aim, []))
                    assert read_packet(peer_caster) == ('res_skill', SUCCESS, request_id, skill_id, *SPAWN)
                    for peer in watchers:
                        assert read_packet(peer) == ('noti_skill', peer_caster_entity, skill_id, *SPAWN, *aim)
                    entity = None
                    spawned_at = None
                    for peer in (peer_caster, *watchers):
                        packet = read_packet(peer)
                        if peer is peer_caster:
                            spawned_at = time.monotonic()
                        assert packet[0] == 'area_effect' and packet[2:] == (*aim, peer_caster_entity, skill_id, *aim), packet
                        entity = packet[1]
                    return entity, spawned_at

                def read_skipping(peer, count, skipped):
                    """The next count packets of the peer that are not hit notifications or in skipped."""
                    packets = []
                    while len(packets) < count:
                        packet = read_packet(peer)
                        if packet[0] != 'noti_skill_hit' and packet not in skipped:
                            packets.append(packet)
                    return packets

                # 시험용 장판을 앞 무리(4마리) 위에 놓는다. 시전자와 관찰자 모두 장판의 스폰을 받는다(시전자도 객체를 받는다).
                # 놓은 프레임부터 200 ms마다 5번 피해가 나고, 틱마다 최대 2마리다. 앞 무리가 상한을 채우므로 옆 무리는 맞지 않는다.
                # (범위 밖 제외는 아래의 상한이 넉넉한 장판으로 따로 본다.)
                # 지속 1000 ms가 지나면 틱 없이 사라진다. 시각은 먼저 읽는 시전자의 소켓에서 각 패킷을 읽은 직후에 잰다.
                front_aim = SWEEP_FRONT[1:3]
                effect, spawned_at = place(caster, caster_entity, 1, POOL, front_aim, (observer,))
                timed = []
                while not timed or timed[-1][1] != ('despawn', effect):
                    packet = read_packet(caster)
                    timed.append((time.monotonic(), packet))
                hit_times = [at for at, packet in timed if packet[0] == 'noti_skill_hit']
                hits = [packet for _, packet in timed if packet[0] == 'noti_skill_hit']
                assert len(timed) == POOL_TICKS + 1 and len(hits) == POOL_TICKS, timed
                # 첫 틱은 스폰과 같은 프레임이라 스폰을 읽는 동안 이미 와 있다. 시각은 둘째 틱부터 잰다.
                # 틱 간격은 200 ms다. 서버 프레임(50 ms)과 수신 지연을 감안해 넉넉히 본다.
                span = hit_times[-1] - hit_times[1]
                assert abs(span - POOL_TICK_SECONDS * (POOL_TICKS - 2)) < 0.15, span
                # 수명은 스폰을 읽은 시각부터 퇴장을 읽은 시각까지다.
                lasted = timed[-1][0] - spawned_at
                assert abs(lasted - POOL_DURATION_SECONDS) < 0.2, lasted
                for kind, attacker, request_id, skill_id, entries in hits:
                    assert (attacker, request_id, skill_id) == (caster_entity, 1, POOL)
                    assert len(entries) == POOL_MAX_TARGETS and all(entity in front for entity, _, _ in entries), entries
                    for entity, damage, entry_hp in entries:
                        hp[entity] -= AREA_DAMAGE[front[entity]]
                        assert (damage, entry_hp) == (AREA_DAMAGE[front[entity]], hp[entity]), entries
                assert [read_packet(observer) for _ in timed] == [packet for _, packet in timed]
                assert_silent(caster, 'nothing after the area effect ends')
                assert_silent(observer, 'nothing after the area effect ends')

                # 범위 밖 제외: 상한이 넉넉한 장판을 앞 무리 위에 놓는다. 옆 무리(150 cm 떨어짐)는 몸이 큰 우두머리(반지름 60)만
                # 원(반지름 100)에 걸치고 하이에나(반지름 40)는 완전히 밖이다. 앞 무리 넷과 옆 우두머리만 맞는다.
                # 두 무리는 다른 섹터라 피해 통지가 섹터마다 하나씩 오고, 한 틱 뒤 사라진다.
                # 중심을 y = -10에 두면 원의 끝(y = 90)과 섹터 경계(y = 150) 사이가 정확히 몬스터 최대 몸 반지름(60)이다.
                # 사각형을 그만큼 넓혀야 옆 섹터를 돌아 우두머리를 맞힌다. 덜 넓히면(예: 42) 놓친다.
                wide_aim = (front_aim[0], front_aim[1] - 10)
                effect, _ = place(caster, caster_entity, 3, WIDE, wide_aim, (observer,))
                packets = []
                while not packets or packets[-1] != ('despawn', effect):
                    packets.append(read_packet(caster))
                hits = [packet for packet in packets if packet[0] == 'noti_skill_hit']
                assert len(packets) == 3 and len(hits) == 2, packets
                entries = []
                for kind, attacker, request_id, skill_id, sector_entries in hits:
                    assert (attacker, request_id, skill_id) == (caster_entity, 3, WIDE)
                    entries += sector_entries
                side_alpha = [entity for entity, monster in side.items() if monster == ALPHA]
                assert sorted(entity for entity, _, _ in entries) == sorted([*front, *side_alpha]), entries
                for entity, damage, entry_hp in entries:
                    monster = {**front, **side}[entity]
                    hp[entity] -= AREA_DAMAGE[monster]
                    assert (damage, entry_hp) == (AREA_DAMAGE[monster], hp[entity]), entries
                assert [read_packet(observer) for _ in packets] == packets
                assert_silent(caster, 'nothing after the area effect ends')
                assert_silent(observer, 'nothing after the area effect ends')

                # 늦게 온 관찰자는 입장할 때 장판을 받는다. 시전자가 연결을 끊으면 장판이 바로 사라지고 피해가 더 나지 않는다.
                # 빼는 순서: 장판의 퇴장, 시전자의 퇴장. 앞 무리의 하이에나는 거의 죽었으므로 옆 무리 위에 놓는다.
                side_aim = SWEEP_SIDE[1:3]
                placed_at = time.monotonic()
                effect, _ = place(caster, caster_entity, 2, POOL, side_aim, (observer,))
                late, late_entity = enter(453, 2, area_effect_count=1)
                with late:
                    caster.close()
                    for peer in (observer, late):
                        assert read_skipping(peer, 2, [('character', late_entity, *SPAWN)]) == \
                            [('despawn', effect), ('despawn', caster_entity)]
                    assert time.monotonic() - placed_at < POOL_DURATION_SECONDS - 0.2, 'removed before it would end by itself'
                    for peer in (observer, late):
                        assert_silent(peer, 'an area effect ends when its caster leaves')

                    # 불기둥(실제 표의 스킬 4): 시전 1000 ms 뒤 발동하고 그 프레임에 장판과 첫 틱이 온다(시전 → 발동 → 스폰 → 피해).
                    # 반지름 250이라 앞 무리(0 cm)와 옆 무리(150 cm)가 맞는다. 피해는 1이다(배율 30 %, 공격력 10에 방어력을 빼면 1 아래).
                    # 시전자가 맵을 옮기면 장판이 사라진다.
                    pillar, pillar_entity = enter(454, 2)
                    with pillar:
                        for peer in (observer, late):
                            assert read_packet(peer) == ('character', pillar_entity, *SPAWN)
                        cast_at = time.monotonic()
                        pillar.sendall(skill_frame(1, PILLAR, 0, front_aim, []))
                        assert read_packet(pillar) == ('res_skill', SUCCESS, 1, PILLAR, *SPAWN)
                        assert read_packet(observer) == ('noti_skill_cast', pillar_entity, PILLAR, *SPAWN, *front_aim)
                        assert read_packet(observer) == ('noti_skill', pillar_entity, PILLAR, *SPAWN, *front_aim)
                        assert time.monotonic() - cast_at >= PILLAR_CAST_SECONDS - 0.05, 'the area effect waits for the cast time'
                        packet = read_packet(observer)
                        assert packet[0] == 'area_effect' and packet[2:] == (*front_aim, pillar_entity, PILLAR, *front_aim), packet
                        effect = packet[1]
                        # 두 무리는 다른 섹터라 피해 통지가 섹터마다 하나씩 온다.
                        entries = []
                        for _ in range(2):
                            kind, attacker, request_id, skill_id, sector_entries = read_packet(observer)
                            assert (kind, attacker, request_id, skill_id) == ('noti_skill_hit', pillar_entity, 1, PILLAR)
                            entries += sector_entries
                        assert sorted(entity for entity, _, _ in entries) == sorted([*front, *side]), entries
                        assert all(damage == 1 for _, damage, _ in entries), entries
                        pillar.sendall(world_move_frame(TOWN_MAP_ID))
                        assert read_skipping(observer, 2, []) == [('despawn', effect), ('despawn', pillar_entity)]
                        assert_silent(observer, 'an area effect ends when its caster moves to another map')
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
    print(f'PASS: {executable.parent.parent.name}, area effect: spawn to every viewer including the caster, ticks from the frame '
          'it is placed, cap per tick, no hit outside, despawn at the end without a tick, late observer, removal when the caster '
          'disconnects or moves to another map, cast then activation then spawn then first tick')


def check_tick_interval_rejected(executable, workspace, data):
    """The server refuses to start when the shortest area effect tick (WIDE, 100 ms) is shorter than two map frames.
    At 19 FPS a frame is 52 ms. 20 FPS (50 ms, exactly two frames) starts in run_area_effect."""
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    config, count = re.subn(r'(?m)^(\s*- CONTENTS_FPS = )\w+(;)', r'\g<1>19\g<2>', config)
    assert count == 1
    low_fps = workspace / 'low-fps'
    low_fps.mkdir(parents=True)
    (low_fps / executable.name).write_bytes(executable.read_bytes())
    (low_fps / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')
    check_start_rejected(low_fps / executable.name, workspace / 'run', data,
                         'event=skill_tick_interval_too_short min_tick_interval_ms=100 frame_interval_ms=52')
    print(f'PASS: {executable.parent.parent.name}, area effect tick shorter than two map frames rejects the start')


def run_projectile(executable, workspace, data):
    """Projectiles without hits: the spawn with the moving state, the sector move notifications while flying, the despawn at
    the end of the range, at the map edge and at a wall, no direction, cast then activation then spawn, removal when the
    caster leaves."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            enter, _ = field_entry(port, server, log_path, SWEEP_SPAWNERS)
            caster, caster_entity = enter(461, 0)
            far, far_entity = enter(462, 1)
            edge, edge_entity = enter(465, 2)
            with caster, far, edge:
                # 섹터 300 cm, 시야 반경 1. 시전자(0, 0)는 y -500 ~ 400을, 멀리 선 관찰자(0, 900)는 y 400 ~ 1300을 본다.
                # 맵 끝 관찰자(0, 4950)는 마지막 섹터 33줄이라 y 4600 ~ 5000(32~33줄)만 본다. 450 cm/s로 11초 걸으므로
                # 멀리 선 관찰자와 함께 보내고 둘 다 도착하면 그동안 받은 통지를 비운다.
                assert read_packet(caster) == ('character', far_entity, *SPAWN)
                assert read_packet(caster) == ('character', edge_entity, *SPAWN)
                assert read_packet(far) == ('character', edge_entity, *SPAWN)
                far_position = (0, 900)
                far.sendall(move_start_frame(far_position, SPAWN))
                assert read_packet(far) == ('res_move_start', SUCCESS)
                edge_position = (0, 4950)
                edge.sendall(move_start_frame(edge_position, SPAWN))
                while (packet := read_packet(edge)) != ('res_move_start', SUCCESS):
                    assert packet[0].startswith('noti_move'), packet
                wait_arrival(server, log_path, far_entity, far_position)
                deadline = time.monotonic() + 15
                while arrivals(log_path, edge_entity, edge_position) == 0:
                    assert time.monotonic() < deadline, 'no arrival at the map edge'
                    time.sleep(0.05)
                drain(caster)
                drain(far)
                drain(edge)

                # 화살을 북쪽으로 쏜다. 시전자는 스폰을 받고(이동 상태와 목적지 (0, 900)), 화살이 y 400을 넘어 시야를 벗어나면 퇴장을 받는다.
                # 그때 관찰자는 날아가는 도중의 화살을 스폰으로 받고, 사거리 끝(0.6초)에서 퇴장을 받는다.
                north = (0, 500)
                caster.sendall(skill_frame(1, ARROW, 0, north, []))
                assert read_packet(caster) == ('res_skill', SUCCESS, 1, ARROW, *SPAWN)
                packet = read_packet(caster)
                spawned_at = time.monotonic()
                assert packet[0] == 'projectile' and packet[2:] == (*SPAWN, 1, *far_position, caster_entity, ARROW), packet
                arrow = packet[1]
                assert read_packet(caster) == ('despawn', arrow)
                packet = read_packet(far)
                assert packet[0:3] == ('projectile', arrow, 0) and 400 <= packet[3] < 700, packet
                assert packet[4:] == (1, *far_position, caster_entity, ARROW), packet
                assert read_packet(far) == ('despawn', arrow)
                lasted = time.monotonic() - spawned_at
                assert abs(lasted - ARROW_SECONDS) < 0.15, lasted
                assert_silent(caster, 'nothing after the arrow leaves the view')
                assert_silent(far, 'nothing after the arrow ends')

                # 맵 경계: 방향 (-0.6, 0.8)로 10000을 날아가면 y 5000에서 잘린다. 목적지는 같은 방향의 (-3750, 5000)이다.
                caster.sendall(skill_frame(2, LANCE, 0, (-300, 400), []))
                assert read_packet(caster) == ('res_skill', SUCCESS, 2, LANCE, *SPAWN)
                packet = read_packet(caster)
                assert packet[0] == 'projectile' and packet[2:] == (*SPAWN, 1, -3750, 5000, caster_entity, LANCE), packet
                assert read_packet(caster) == ('despawn', packet[1])
                drain(far)

                # 맵 경계의 퇴장은 마지막 섹터를 보는 관찰자로 본다(시전자는 첫 스텝에 시야 이탈로 퇴장을 받으므로 구분되지 않는다).
                # 창을 북쪽으로 쏘면 프레임당 900 cm라 y 4500(31줄) 다음 스텝이 남은 500 cm를 가서 경계 y 5000(33줄)에 닿는다.
                # 맵 끝 관찰자는 그 마지막 스텝의 섹터 이동으로만 스폰을 받고, 이어서 퇴장을 받는다.
                # 목적지가 경계를 조금이라도 넘어 맵 밖으로 보이면 마지막 섹터 이동이 빠져 둘 다 받지 못한다
                # (목적지를 1e-9 cm 밖으로 밀면 이 확인이 실패하는 것을 봤다).
                caster.sendall(skill_frame(4, LANCE, 0, (0, 400), []))
                assert read_packet(caster) == ('res_skill', SUCCESS, 4, LANCE, *SPAWN)
                packet = read_packet(caster)
                assert packet[0] == 'projectile' and packet[2:] == (*SPAWN, 1, 0, 5000, caster_entity, LANCE), packet
                lance = packet[1]
                assert read_packet(caster) == ('despawn', lance)
                packet = read_packet(edge)
                assert packet[0:4] == ('projectile', lance, 0, 5000) and packet[-2:] == (caster_entity, LANCE), packet
                assert read_packet(edge) == ('despawn', lance)
                assert_silent(edge, 'nothing after the lance ends at the edge')
                drain(far)

                # 조준점이 시전자 자리면 방향이 없어 거절한다. 아무도 받지 않는다.
                caster.sendall(skill_frame(3, ARROW, 0, SPAWN, []))
                assert read_packet(caster) == ('res_skill', REJECTED, 3, ARROW, 0, 0)
                assert_silent(caster, 'a rejected projectile notifies nobody')

                # 화염구(시전 400 ms): 관찰자는 시전 → 발동 → 스폰 순서로 받고, 시전자는 응답 뒤 스폰을 받는다.
                watcher, watcher_entity = enter(463, 1)
                with watcher:
                    assert read_packet(caster) == ('character', watcher_entity, *SPAWN)
                    caster.sendall(skill_frame(4, FIREBALL, 0, north, []))
                    assert read_packet(caster) == ('res_skill', SUCCESS, 4, FIREBALL, *SPAWN)
                    assert read_packet(watcher) == ('noti_skill_cast', caster_entity, FIREBALL, *SPAWN, *north)
                    assert read_packet(watcher) == ('noti_skill', caster_entity, FIREBALL, *SPAWN, *north)
                    for peer in (watcher, caster):
                        packet = read_packet(peer)
                        assert packet[0] == 'projectile' and packet[2:] == (*SPAWN, 1, 0, 1500, caster_entity, FIREBALL), packet
                    # 화염구가 y 400을 넘으면 두 사람의 시야를 벗어난다. 멀리 선 관찰자는 지나가는 화염구를 받고 버린다.
                    for peer in (watcher, caster):
                        assert read_packet(peer) == ('despawn', packet[1])
                    drain(far)

                    # 시전자가 끊기면 날아가는 투사체가 사라진다. 빼는 순서: 투사체의 퇴장, 시전자의 퇴장.
                    caster.sendall(skill_frame(5, SLOW, 0, north, []))
                    assert read_packet(caster) == ('res_skill', SUCCESS, 5, SLOW, *SPAWN)
                    assert read_packet(watcher) == ('noti_skill', caster_entity, SLOW, *SPAWN, *north)
                    packet = read_packet(watcher)
                    assert packet[0] == 'projectile' and packet[5:] == (*far_position, caster_entity, SLOW), packet
                    caster.close()
                    assert read_packet(watcher) == ('despawn', packet[1])
                    assert read_packet(watcher) == ('despawn', caster_entity)
                    assert_silent(watcher, 'a projectile ends when its caster leaves')

                    # 시전자가 맵을 옮겨도 사라진다.
                    mover, mover_entity = enter(464, 1)
                    with mover:
                        assert read_packet(watcher) == ('character', mover_entity, *SPAWN)
                        mover.sendall(skill_frame(1, SLOW, 0, north, []))
                        assert read_packet(mover) == ('res_skill', SUCCESS, 1, SLOW, *SPAWN)
                        assert read_packet(watcher) == ('noti_skill', mover_entity, SLOW, *SPAWN, *north)
                        packet = read_packet(watcher)
                        assert packet[0] == 'projectile' and packet[7] == mover_entity, packet
                        mover.sendall(world_move_frame(TOWN_MAP_ID))
                        assert read_packet(watcher) == ('despawn', packet[1])
                        assert read_packet(watcher) == ('despawn', mover_entity)
                        assert_silent(watcher, 'a projectile ends when its caster moves to another map')

                    # 벽: 사거리(900)가 남아도 벽 앞에서 멈춘다. 비스듬히 쏴도 방향은 그대로다. (0.6, -0.8)로 375를 가면 (225, -300)이다.
                    for request_id, aim, destination in ((1, (0, -400), (0, WALL_Y_CM)), (2, (300, -400), (225, WALL_Y_CM))):
                        watcher.sendall(skill_frame(request_id, ARROW, 0, aim, []))
                        assert read_packet(watcher) == ('res_skill', SUCCESS, request_id, ARROW, *SPAWN)
                        packet = read_packet(watcher)
                        spawned_at = time.monotonic()
                        assert packet[0] == 'projectile' and packet[2:] == (*SPAWN, 1, *destination, watcher_entity, ARROW), packet
                        assert read_packet(watcher) == ('despawn', packet[1])
                        assert time.monotonic() - spawned_at < ARROW_SECONDS - 0.15, 'the arrow ends at the wall'

                    # 벽에 붙어 벽 쪽으로 쏘면 날아갈 곳이 없어 나오자마자 사라진다.
                    wall_position = (0, WALL_Y_CM)
                    watcher.sendall(move_start_frame(wall_position, SPAWN))
                    assert read_packet(watcher) == ('res_move_start', SUCCESS)
                    wait_arrival(server, log_path, watcher_entity, wall_position)
                    drain(watcher)
                    watcher.sendall(skill_frame(3, ARROW, 0, (0, -600), []))
                    assert read_packet(watcher) == ('res_skill', SUCCESS, 3, ARROW, *wall_position)
                    packet = read_packet(watcher)
                    assert packet[0] == 'projectile' and packet[2:4] == wall_position and packet[5:7] == wall_position, packet
                    assert read_packet(watcher) == ('despawn', packet[1])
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
    print(f'PASS: {executable.parent.parent.name}, projectile: spawn with the moving state, sector move notifications while '
          'flying, despawn at the end of the range, destination clipped at the map edge and at a wall, '
          'no direction rejected, '
          'cast then activation then spawn, removal when the caster disconnects or moves to another map')


def write_hit_wall(data):
    """Put a thin wall south of the entry point. Three rooms: north of the wall, the opening east of it, south of it."""
    low, high = -5000, 5000
    rooms = ((low, HIT_WALL_TOP, high, high), (HIT_WALL_END, HIT_WALL_BOTTOM, high, HIT_WALL_TOP), (low, low, high, HIT_WALL_BOTTOM))
    vertices = [value for left, bottom, right, top in rooms for value in (left, bottom, right, bottom, right, top, left, top)]
    # Layout: MMOExportNavMeshCommandlet.h. 몬스터가 길을 찾지 않는 시험이라 방끼리 잇는 링크는 없다.
    polygons = [value for index in range(len(rooms)) for value in (4, *range(index * 4, index * 4 + 4), 0)]
    values = (0x56414E4D, 1, FIELD_MAP_ID, len(rooms) * 4, len(rooms), 0, *vertices, *polygons)
    (data / 'NavMesh' / f'{FIELD_MAP_ID}.navmesh').write_bytes(struct.pack(f'<{len(values)}i', *values))


def run_projectile_hits(executable, workspace, data):
    """Projectile hits: only monsters on the path, the nearest first even when the sector order differs, no skipping at a
    fast speed, the pierce count, the despawn right after the last hit, no hit through a wall."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        server = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            enter, spawned = field_entry(port, server, log_path, HIT_SPAWNERS)
            caster, caster_entity = enter(471, 0)
            with caster:
                group = {spawner[0]: {entity: monster for monster, entity, _, _ in spawned[spawner[0]]} for spawner in HIT_SPAWNERS}
                monsters = {entity: monster for members in group.values() for entity, monster in members.items()}
                hp = {entity: MAX_HP[monster] for entity, monster in monsters.items()}

                def fire(request_id, skill_id, aim):
                    """Fire and return the packets about it until the caster is silent, and the hit entries in arrival order.
                    The projectile despawns once for the caster: when it ends, or earlier when it leaves the view of the caster."""
                    caster.sendall(skill_frame(request_id, skill_id, 0, aim, []))
                    assert read_packet(caster) == ('res_skill', SUCCESS, request_id, skill_id, *SPAWN)
                    packet = read_packet(caster)
                    assert packet[0] == 'projectile' and packet[2:5] == (*SPAWN, 1), packet
                    projectile = packet[1]
                    packets = []
                    try:
                        while True:
                            packets.append(read_packet(caster))
                            if packets[-1] == ('despawn', projectile):
                                caster.settimeout(0.5)
                    except TimeoutError:
                        pass
                    finally:
                        caster.settimeout(5)
                    assert packets.count(('despawn', projectile)) == 1, packets
                    entries = []
                    for packet in packets:
                        if packet == ('despawn', projectile):
                            continue
                        kind, attacker, hit_request_id, hit_skill_id, hits = packet
                        assert (kind, attacker, hit_request_id, hit_skill_id) == ('noti_skill_hit', caster_entity, request_id, skill_id), packet
                        for entity, damage, entry_hp in hits:
                            hp[entity] -= AREA_DAMAGE[monsters[entity]]
                            assert (damage, entry_hp) == (AREA_DAMAGE[monsters[entity]], hp[entity]), hits
                        entries += [entity for entity, _, _ in hits]
                    return packets, entries

                # 저격(1마리)을 서쪽으로 쏜다. 첫 프레임에 1000 cm를 나가 가까운 무리(-100)와 먼 무리(-400)를 함께 지나친다.
                # 섹터 순회에서는 먼 무리가 먼저지만 시작점에서 가까운 무리의 한 마리만 맞고 그 자리에서 사라진다.
                # 지금 위치만 보면 -1000에 있어 둘 다 놓친다. 맞고 끝나는 프레임에는 섹터를 옮기지 않으므로,
                # 시전자의 시야 밖(-1000)으로 나가는 프레임이어도 시전자는 피해 통지 다음에 퇴장을 받는다.
                packets, entries = fire(1, SNIPE, (-500, 0))
                assert packets[-1][0] == 'despawn', packets
                assert len(entries) == 1 and entries[0] in group[HIT_WEST_NEAR[0]], entries

                # 관통 5를 동쪽으로 쏜다. 경로 위의 가까운 무리(150) 넷을 먼저, 먼 무리(350)에서 한 마리를 맞힌 뒤 사거리 끝(900) 전에 사라진다.
                # 시전자의 시야 안에서 끝나므로 퇴장은 마지막 피해 바로 뒤에 온다. 옆 무리(150, 150)와 서쪽 무리는 맞지 않는다.
                packets, entries = fire(2, PIERCE5, (500, 0))
                assert packets[-1][0] == 'despawn', packets
                assert len(entries) == 5 and len(set(entries)) == 5, entries
                assert set(entries[:4]) == set(group[HIT_EAST_NEAR[0]]), entries
                assert entries[4] in group[HIT_EAST_FAR[0]], entries

                # 관통 5를 남쪽으로 쏘면 벽 앞(0, -200)에서 끝난다. 남쪽 무리는 거기서 51 cm라 몸이 겹치지만 벽 뒤라 맞지 않는다.
                _, entries = fire(3, PIERCE5, (0, -500))
                assert not entries, ('nobody is hit through the wall', entries)

                # 기는 화살이 벽의 끝을 돌아 지나간다. 남쪽 무리와 겹치기 시작할 때는 벽에 가려 있고, 모서리를 지나 드러나면 맞는다.
                _, entries = fire(4, CREEP, (280, -960))
                assert sorted(entries) == sorted(group[HIT_SOUTH[0]]), ('hit once in the open', entries)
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
    print(f'PASS: {executable.parent.parent.name}, projectile hits: only monsters on the path, the nearest first against the '
          'sector order, no skipping at a fast speed, pierce count, despawn right after the last hit, no hit through a wall')

if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-skill-') as temp:
        workspace = Path(temp)
        data = create_fixture(workspace / 'fixture', SPAWNERS, SECTOR_SIZE_CM, RESPAWN_SECONDS)
        narrow_data = create_fixture(workspace / 'narrow-fixture', (VISIBLE, HIDDEN), NARROW_SECTOR_SIZE_CM)
        sweep_data = create_fixture(workspace / 'sweep-fixture', SWEEP_SPAWNERS, SWEEP_SECTOR_SIZE_CM, skills=[BURST_ROW, HOLD_ROW])
        area_data = create_fixture(workspace / 'area-fixture', SWEEP_SPAWNERS, SWEEP_SECTOR_SIZE_CM,
                                   skills=[CAPPED_ROW, AIMED_ROW, NUKE_ROW, MULTI_ROW])
        cast_data = create_fixture(workspace / 'cast-fixture', SWEEP_SPAWNERS, SWEEP_SECTOR_SIZE_CM,
                                   skills=[CHANT_ROW, NUKE_ROW, WALK_CAST_ROW], check_values={5: CAST_TOLERANCE_MS})
        effect_data = create_fixture(workspace / 'effect-fixture', SWEEP_SPAWNERS, EFFECT_SECTOR_SIZE_CM, skills=[POOL_ROW, WIDE_ROW])
        projectile_data = create_fixture(workspace / 'projectile-fixture', SWEEP_SPAWNERS, SWEEP_SECTOR_SIZE_CM,
                                         skills=[ARROW_ROW, LANCE_ROW, SLOW_ROW])
        write_ground(projectile_data, WALL_Y_CM, 5000)
        projectile_hit_data = create_fixture(workspace / 'projectile-hit-fixture', HIT_SPAWNERS, SWEEP_SECTOR_SIZE_CM,
                                             skills=[PIERCE5_ROW, SNIPE_ROW, CREEP_ROW])
        write_hit_wall(projectile_hit_data)
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            # 워커 수가 바꾸는 것은 맵 사이의 인계다. 1개와 2개는 test_dynamic_maps, test_spawn_notifications,
            # test_world_entry_timeout이 나눠 보므로 여기서는 2개로만 돈다.
            run(executable, workspace / configuration, 2, data)
            run_hidden_target(executable, workspace / f'{configuration}-hidden', narrow_data)
            run_auto_target(executable, workspace / f'{configuration}-auto', sweep_data)
            run_area(executable, workspace / f'{configuration}-area', area_data)
            run_cast(executable, workspace / f'{configuration}-cast', cast_data)
            run_area_effect(executable, workspace / f'{configuration}-effect', effect_data)
            check_tick_interval_rejected(executable, workspace / f'{configuration}-tick', effect_data)
            run_projectile(executable, workspace / f'{configuration}-projectile', projectile_data)
            run_projectile_hits(executable, workspace / f'{configuration}-projectile-hit', projectile_hit_data)
