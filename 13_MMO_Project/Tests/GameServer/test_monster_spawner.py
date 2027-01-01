"""Exercise monster spawners: fill at map creation on the ground, the list for a late player, view filtering of a wide radius,
and list packets that split at their maximum count."""
import contextlib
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

from net_frame import NOTI_DESPAWN_LIST, NOTI_MOVE_START_LIST, NOTI_SPAWN_LIST, read_frame, read_raw_frame, split_list
from test_login import (GAME_DATA_TABLES, ROOT, add_flat_navmesh, completion_frame, connect, read_login, send_login, world_move_frame)
from test_movement import assert_silent, move_start_frame

CHARACTER = 1
MONSTER = 2
FIELD_MAP_ID = 2
SPAWN = (0, 0)
VIEW_RADIUS = 1
# 이 시험은 필드의 섹터를 300 cm로 고정한다(실제 Map 표의 값과 무관). -5000부터 세면 섹터 16이 -200..100이고,
# 조회 반경 1이면 섹터 n은 n-1..n+1을 본다.
# 스포너는 보는 플레이어가 없어도 맵이 만들어지면 구성 전체를 낸다. 시야 밖 몬스터는 다가갔을 때 받는다.
# - 가까운 스포너: 입장 좌표와 같은 섹터, 반경 0.
# - 먼 스포너: x 섹터 19(700..1000)의 가운데, 반경 100. 입장 좌표(섹터 16)에서는 보이지 않고 x 섹터 18에 가면 보인다.
# - 넓은 스포너: 반경 700으로 여러 섹터에 걸친다. (550, 500)까지 걸어간 플레이어의 시야에는 원의 일부만 들어온다.
NEAR = (200001, 0, 0, 0)
FAR = (200002, 850, 0, 100)
WIDE = (200003, 550, 1300, 700)
# 필드에서 걸을 수 있는 땅의 위쪽 끝이다. 넓은 스포너의 중심은 땅 위에 있고, 원의 위쪽 40%쯤은 땅 밖이다.
GROUND_TOP = 1400
# 목록 패킷이 나뉘는지 보는 배치다. 스포너 하나가 넷을 낸다.
# - 서쪽 128마리: x 섹터 15(-500..-200). 입장 좌표(섹터 16)에서 보이고, x 섹터 17로 넘어가면 보이지 않는다.
# - 동쪽 16마리: x 섹터 18(400..700). 입장 좌표에서는 보이지 않고, 같은 경계를 넘을 때 보인다.
LIST_WEST = tuple((200601 + index, -350, 0, 0) for index in range(32))
LIST_EAST = tuple((200701 + index, 550, 0, 0) for index in range(4))
MAP_MIN_CM = -5000
SECTOR_SIZE_CM = 300
# 그룹 1의 구성: 하이에나(1) 3 + 우두머리(2) 1.
COMPOSITION = [1, 1, 1, 2]
# GlobalKey: 맵 하나에서 한 프레임에 행동할 수 있는 몬스터 수.
MAX_MONSTER_ACTIONS_KEY = 4
# Monster 표의 MaxHp다.
MAX_HP = {1: 50, 2: 150}


def create_fixture(workspace, spawners, sector_size_cm=SECTOR_SIZE_CM, respawn_seconds=None, skills=(),
                   check_values=None, global_values=None, monsters_act=False, player_hp=None, monster_skills=None,
                   is_field_town=False):
    """Copy the game data and replace the placements of the field map with the given spawners.

    respawn_seconds replaces the respawn time of every spawner kind to shorten tests that wait for a respawn.
    skills are extra Skill rows (field values in the Skill.csv column order) for combinations the real table does not have.
    check_values replaces GameCheckKey values by KeyId to widen tolerances that a test must measure.
    global_values replaces GlobalKey values by KeyId.
    Monsters stay where they were spawned unless monsters_act is set, so that a test can place its targets.
    player_hp replaces the hp of every character.
    monster_skills replaces the MonsterSkill rows with (monster_id, skill_id, weight).
    is_field_town makes the field map a town where those who die on it live again.
    """
    if not monsters_act:
        # 한 프레임에 행동할 수 있는 몬스터 수를 0으로 두면 플레이어를 찾지 않고, 맞아도 걷거나 공격하지 않는다.
        global_values = {**(global_values or {}), MAX_MONSTER_ACTIONS_KEY: 0}
    source = workspace / 'Csv'
    shutil.copytree(ROOT / 'GameData/Csv', source)
    map_csv = source / 'Map.csv'
    with map_csv.open(encoding='utf-8-sig', newline='') as file:
        map_rows = list(csv.reader(file))
    map_fields = next(row for row in map_rows if row[0] == '#Field')
    field = next(row for row in map_rows if row[0] == '' and row[map_fields.index('MapId')] == str(FIELD_MAP_ID))
    field[map_fields.index('SectorSizeCm')] = str(sector_size_cm)
    if is_field_town:
        field[map_fields.index('MapType')] = 'Town'
        field[map_fields.index('RespawnMapId')] = str(FIELD_MAP_ID)
    with map_csv.open('w', encoding='utf-8', newline='') as file:
        csv.writer(file).writerows(map_rows)
    if respawn_seconds is not None:
        spawner_csv = source / 'Spawner.csv'
        with spawner_csv.open(encoding='utf-8-sig', newline='') as file:
            spawner_rows = list(csv.reader(file))
        spawner_fields = next(row for row in spawner_rows if row[0] == '#Field')
        for row in spawner_rows:
            if row[0] == '':
                row[spawner_fields.index('RespawnSeconds')] = str(respawn_seconds)
        with spawner_csv.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows(spawner_rows)
    for name, value_field, values in (('GameCheckKey.csv', 'Value', check_values), ('GlobalKey.csv', 'ServerValue', global_values)):
        if not values:
            continue
        key_csv = source / name
        with key_csv.open(encoding='utf-8-sig', newline='') as file:
            key_rows = list(csv.reader(file))
        key_fields = next(row for row in key_rows if row[0] == '#Field')
        # 표가 받지 않는 0도 시험에서는 쓴다.
        next(row for row in key_rows if row[0] == '#Min')[key_fields.index(value_field)] = '0'
        for row in key_rows:
            if row[0] == '' and int(row[key_fields.index('KeyId')]) in values:
                row[key_fields.index(value_field)] = str(values[int(row[key_fields.index('KeyId')])])
        with key_csv.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows(key_rows)
    if player_hp is not None:
        stats_csv = source / 'CharacterBaseStats.csv'
        with stats_csv.open(encoding='utf-8-sig', newline='') as file:
            stats_rows = list(csv.reader(file))
        stats_fields = next(row for row in stats_rows if row[0] == '#Field')
        for row in stats_rows:
            if row[0] == '':
                row[stats_fields.index('MaxHp')] = str(player_hp)
        with stats_csv.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows(stats_rows)
    if monster_skills is not None:
        monster_skill_csv = source / 'MonsterSkill.csv'
        with monster_skill_csv.open(encoding='utf-8-sig', newline='') as file:
            header = [row for row in csv.reader(file) if row[0] != '']
        with monster_skill_csv.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows([*header, *(['', index, *row] for index, row in enumerate(monster_skills, 1))])
    if skills:
        skill_csv = source / 'Skill.csv'
        with skill_csv.open(encoding='utf-8-sig', newline='') as file:
            skill_rows = list(csv.reader(file))
        with skill_csv.open('w', encoding='utf-8', newline='') as file:
            # 클라 전용 열(이펙트)처럼 시험 행이 적지 않은 뒤쪽 선택 열은 빈칸으로 채운다.
            width = len(next(row for row in skill_rows if row[0] == '#Field'))
            csv.writer(file).writerows([*skill_rows, *(['', *row] + [''] * (width - 1 - len(row)) for row in skills)])
    for name, rows_to_add in (('MapPlacement.csv', [['', placement_id, FIELD_MAP_ID, 'Spawner', x_cm, y_cm]
                                                    for placement_id, x_cm, y_cm, _ in spawners]),
                              ('MapSpawnerPlacement.csv', [['', placement_id, 1, radius_cm]
                                                           for placement_id, _, _, radius_cm in spawners])):
        path = source / name
        with path.open(encoding='utf-8-sig', newline='') as file:
            rows = [row for row in csv.reader(file) if row[0] != '']
        with path.open('w', encoding='utf-8', newline='') as file:
            csv.writer(file).writerows([*rows, *rows_to_add])
    generated = workspace / 'Generated'
    subprocess.run(['dotnet', 'run', '--project', str(ROOT / 'Tools/GameDataGenerator'), '-c', 'Release',
                    '--', '--emit', str(source), str(generated), *GAME_DATA_TABLES],
                   check=True, timeout=90, cwd=ROOT, stdout=subprocess.DEVNULL)
    return add_flat_navmesh(source, generated / 'Data/Server')


def write_ground(data, bottom_cm, top_cm):
    """Replace the navmesh of the field map with one rectangle over the full width. Everything else is off the ground."""
    # Layout: MMOExportNavMeshCommandlet.h. Header, 4 vertices, then one polygon of 4 vertex indices and no links.
    values = (0x56414E4D, 1, FIELD_MAP_ID, 4, 1, 0, MAP_MIN_CM, bottom_cm, -MAP_MIN_CM, bottom_cm, -MAP_MIN_CM, top_cm, MAP_MIN_CM, top_cm,
              4, 0, 1, 2, 3, 0)
    (data / 'NavMesh' / f'{FIELD_MAP_ID}.navmesh').write_bytes(struct.pack(f'<{len(values)}i', *values))


def read_packet(peer):
    """Read one packet and return spawns in a comparable form. Movement packets are returned by opcode only."""
    body = read_frame(peer)
    size = len(body)
    opcode = struct.unpack_from('<H', body)[0]
    if opcode == 4:
        return ('world_move', *struct.unpack_from('<BIQ', body, 2))
    if opcode == 6:
        return ('completion', *struct.unpack_from('<BQii', body, 2))
    if opcode == 7:
        # 객체 종류 -> 공통 필드 -> 종류별 필드(몬스터는 MonsterId·체력·최대 체력, 캐릭터는 닉네임·체력·최대 체력) 순서다.
        object_type, net_entity_id, x_cm, y_cm, is_moving = struct.unpack_from('<BQiiB', body, 2)
        if object_type == MONSTER:
            assert size == 40 and is_moving == 0, 'a monster spawn carries MonsterId, hp and max hp and does not move'
            monster_id, hp, max_hp = struct.unpack_from('<III', body, 28)
            assert hp == max_hp == MAX_HP[monster_id], 'an untouched monster has the full hp of the Monster table'
            return ('monster', net_entity_id, x_cm, y_cm, monster_id)
        assert object_type == CHARACTER
        return ('character', net_entity_id, x_cm, y_cm)
    return ('other', opcode)


def spawn_logs(log_path, placement_id):
    """Return (monster_id, net_entity_id, x_cm, y_cm) of every monster the spawner has put into a map so far."""
    text = log_path.read_text(encoding='utf-8', errors='replace')
    return [tuple(map(int, match)) for match in re.findall(
        rf'event=monster_spawned entered=1 instance_id=\d+ placement_id={placement_id} monster_id=(\d+) net_entity_id=(\d+)'
        r' x_cm=(-?\d+) y_cm=(-?\d+) \|', text)]


def wait_spawn_logs(server, log_path, placement_id, count):
    deadline = time.monotonic() + 5
    while server.poll() is None and time.monotonic() < deadline:
        spawned = spawn_logs(log_path, placement_id)
        if len(spawned) >= count:
            return spawned
        time.sleep(0.025)
    raise AssertionError(f'spawner {placement_id} did not spawn {count} monsters: {spawn_logs(log_path, placement_id)}')


def sector(value_cm):
    return (value_cm - MAP_MIN_CM) // SECTOR_SIZE_CM


def is_in_view(viewer, x_cm, y_cm):
    """Whether a point lies in the sectors a player standing at viewer has in view. Coordinates are integer cm."""
    return abs(sector(x_cm) - sector(viewer[0])) <= VIEW_RADIUS and abs(sector(y_cm) - sector(viewer[1])) <= VIEW_RADIUS


def write_config(executable, workspace, port, worker_count, view_radius=VIEW_RADIUS):
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    for key, value in (('PORT', port), ('CONTENTS_WORKER_COUNT', worker_count), ('CONSOLE_LOG_LEVEL', 'Debug'),
                       ('SECTOR_VIEW_RADIUS', view_radius)):
        config, count = re.subn(rf'(?m)^(\s*- {key} = )\w+(;)', lambda match: f'{match[1]}{value}{match[2]}', config)
        assert count == 1, key
    (workspace / 'Config.conf').write_text(config, encoding='utf-16', newline='\r\n')


def check_start_rejected(executable, workspace, data, expected):
    """The server refuses to start with these placements and reports the expected event."""
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    result = subprocess.run([str(workspace / executable.name)], cwd=workspace, input=b'/exit\n', capture_output=True, timeout=10)
    assert result.returncode == 1 and expected.encode() in result.stdout, result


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
            def load(login_id, instance_id=0):
                """Log in and stop at the loading state of a field channel."""
                peer = connect(port, server)
                peer.settimeout(5)
                send_login(peer, str(login_id))
                result, player_id, _ = read_login(peer)
                assert result == 0 and player_id > 0
                peer.sendall(world_move_frame(FIELD_MAP_ID, instance_id))
                kind, result, moved_map_id, moved_instance_id = read_packet(peer)
                assert (kind, result, moved_map_id) == ('world_move', 0, FIELD_MAP_ID)
                return peer, moved_instance_id

            first, channel = load(401)
            with first, contextlib.ExitStack() as peers:
                # 맵이 만들어지면 보는 플레이어가 없어도 모든 스포너가 구성 전체를 낸다. 로딩 중인 플레이어는 아직 섹터에 없다.
                logged = {spawner[0]: wait_spawn_logs(server, log_path, spawner[0], len(COMPOSITION)) for spawner in (NEAR, FAR, WIDE)}
                for placement_id, x_cm, y_cm, radius_cm in (NEAR, FAR, WIDE):
                    assert sorted(monster for monster, *_ in logged[placement_id]) == COMPOSITION
                    for _, _, spawned_x_cm, spawned_y_cm in logged[placement_id]:
                        assert (spawned_x_cm - x_cm) ** 2 + (spawned_y_cm - y_cm) ** 2 <= radius_cm ** 2, logged[placement_id]
                        assert spawned_y_cm <= GROUND_TOP, f'a monster is off the ground: {logged[placement_id]}'
                assert len({(x_cm, y_cm) for _, _, x_cm, y_cm in logged[WIDE[0]]}) > 1, 'positions are drawn inside the radius'

                def packets_of(placement_id):
                    return sorted(('monster', entity, x_cm, y_cm, monster) for monster, entity, x_cm, y_cm in logged[placement_id])

                def check_no_respawn():
                    time.sleep(0.3)
                    assert all(len(spawn_logs(log_path, spawner[0])) == len(COMPOSITION) for spawner in (NEAR, FAR, WIDE))

                # 입장하면 시야 안에 이미 있는 가까운 스포너의 몬스터를 완료 응답보다 앞서 목록으로 받는다. 시야 밖 몬스터는 받지 않는다.
                first.sendall(completion_frame())
                near_packets = [read_packet(first) for _ in COMPOSITION]
                assert sorted(near_packets) == packets_of(NEAR[0]), near_packets
                kind, result, first_entity, *first_spawn = read_packet(first)
                assert (kind, result, *first_spawn) == ('completion', 0, *SPAWN)
                assert first_entity not in {packet[1] for packet in near_packets}
                check_no_respawn()

                # 늦게 들어온 플레이어도 같은 몬스터와 먼저 온 플레이어를 목록으로 받는다. 새로 스폰되지는 않는다.
                second, _ = load(402, channel)
                peers.enter_context(second)
                second.sendall(completion_frame())
                listed = [read_packet(second) for _ in range(len(COMPOSITION) + 1)]
                assert sorted(packet for packet in listed if packet[0] == 'monster') == packets_of(NEAR[0]), listed
                assert [packet for packet in listed if packet[0] == 'character'] == [('character', first_entity, *SPAWN)]
                kind, result, _, *second_spawn = read_packet(second)
                assert (kind, result, *second_spawn) == ('completion', 0, *SPAWN)

                def walk(target, origin, expected):
                    """Walk first to target and return the monsters announced on the way. Other notifications are skipped."""
                    first.sendall(move_start_frame(target, origin))
                    received = []
                    deadline = time.monotonic() + 8
                    first.settimeout(1)
                    try:
                        # 받을 것을 다 받은 뒤에도 1초 동안 더 읽어, 받지 말아야 할 몬스터가 오지 않는지 본다.
                        while time.monotonic() < deadline:
                            packet = read_packet(first)
                            if packet[0] == 'monster':
                                assert packet not in received, 'a monster is announced once'
                                received.append(packet)
                    except TimeoutError:
                        assert len(received) >= len(expected), (received, expected)
                    assert sorted(received) == sorted(expected), (received, expected)

                # 먼 스포너의 섹터가 보이는 곳으로 걸어가면 미리 나와 있던 넷을 그때 받는다. 넓은 스포너는 아직 시야 밖이다.
                assert not any(is_in_view((550, 0), x_cm, y_cm) for _, _, x_cm, y_cm in logged[WIDE[0]])
                walk((550, 0), SPAWN, packets_of(FAR[0]))
                # 입장 좌표에 남은 플레이어는 먼 스포너의 섹터를 보지 않으므로 그 몬스터를 하나도 받지 않는다.
                second.settimeout(0.5)
                with contextlib.suppress(TimeoutError):
                    while True:
                        assert read_packet(second)[0] != 'monster', 'a player outside the view receives no monster spawn'

                # 넓은 스포너 쪽으로 걸어가면 시야에 들어온 섹터의 몬스터만 받는다. 무엇이 시야에 드는지는 서버 로그의 생성 좌표로 정한다.
                # 걷는 동안 y 시야가 위로만 넓어지고 넓은 스포너의 몬스터는 모두 y 600 이상이라, 도착 지점의 시야로 판정하면 된다.
                visible = [packet for packet in packets_of(WIDE[0]) if is_in_view((550, 500), packet[2], packet[3])]
                walk((550, 500), (550, 0), visible)
                hidden = len(COMPOSITION) - len(visible)
                check_no_respawn()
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
          'fill at map creation without a viewer and on the ground, list on entry and for a late player, monsters received on approach, '
          f'no notification for monsters outside the view ({hidden} of {len(COMPOSITION)} of the wide spawner hidden this run)')


def run_lists(executable, workspace, data):
    """One player enters next to 128 monsters and crosses one sector boundary: lists split at 14 spawns and 126 despawns."""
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
            with connect(port, server) as peer:
                peer.settimeout(5)
                send_login(peer, '411')
                assert read_login(peer)[0] == 0
                peer.sendall(world_move_frame(FIELD_MAP_ID, 0))
                assert read_packet(peer)[:2] == ('world_move', 0)
                west, east = ({entity for spawner in spawners
                               for _, entity, _, _ in wait_spawn_logs(server, log_path, spawner[0], len(COMPOSITION))}
                              for spawners in (LIST_WEST, LIST_EAST))
                assert (len(west), len(east)) == (128, 16)

                def read_lists(opcode, counts):
                    """Read consecutive list packets of one kind with these element counts and return every entity ID."""
                    entities = []
                    for count in counts:
                        body = read_raw_frame(peer)
                        assert struct.unpack_from('<HH', body) == (opcode, count), (body[:4], opcode, count)
                        # 제거는 opcode 바로 뒤, 생성은 객체 종류 1바이트 뒤에 객체 ID가 있다.
                        entities += [struct.unpack_from('<Q', single, 2 if opcode == NOTI_DESPAWN_LIST else 3)[0]
                                     for single in split_list(body)]
                    assert len(set(entities)) == len(entities), 'an object is announced once'
                    return set(entities)

                # 입장: 주변 객체 128개가 13개씩 나뉘어 오고, 마지막 목록 뒤에 내 상태와 완료 응답이 온다.
                peer.sendall(completion_frame())
                assert read_lists(NOTI_SPAWN_LIST, [13] * 9 + [11]) == west
                assert read_packet(peer)[:2] == ('completion', 0)

                # 섹터 이동: 한 번의 경계 통과로 서쪽이 사라지고 동쪽이 나타난다. 제거가 모두 온 뒤에 생성이 온다.
                peer.sendall(move_start_frame((200, 0), SPAWN))
                assert read_packet(peer) == ('other', 10)
                # 요청자도 섹터를 보는 플레이어라 자기 이동 시작을 받는다. 섹터 이동보다 먼저 온다.
                assert struct.unpack_from('<HH', read_raw_frame(peer)) == (NOTI_MOVE_START_LIST, 1)
                assert read_lists(NOTI_DESPAWN_LIST, [126, 2]) == west
                assert read_lists(NOTI_SPAWN_LIST, [13, 3]) == east
                assert_silent(peer, 'one crossing sends nothing else')
            server.stdin.write(b'/exit\n')
            server.stdin.flush()
            assert server.wait(timeout=10) == 0
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace')[-4000:], file=sys.stderr)
            raise
        finally:
            if server.poll() is None:
                server.kill()
                server.wait(timeout=5)
            server.stdin.close()
    print(f'PASS: {executable.parent.parent.name}: entry list split into 13s before the completion, '
          'despawn lists (126, 2) before spawn lists (13, 3) on one sector crossing')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-monster-spawner-') as temp:
        workspace = Path(temp)
        # 반경에는 시야와 묶인 상한이 없다. 여러 섹터에 걸치는 반경 700도 서버가 시작한다.
        data = create_fixture(workspace / 'accepted', (NEAR, FAR, WIDE))
        # 맵의 스폰 좌표나 스포너의 중심이 땅 밖이면 게임 데이터 검증이 거절한다.
        off_ground = []
        for table, bottom_cm, top_cm in (('World/Map.sdat', SPAWN[1] + 1, -MAP_MIN_CM),
                                         ('Placement/MapSpawnerPlacement.sdat', MAP_MIN_CM, WIDE[2] - 1)):
            rejected = workspace / f'off-ground-{len(off_ground)}'
            shutil.copytree(data, rejected)
            write_ground(rejected, bottom_cm, top_cm)
            off_ground.append((rejected, f'event=game_data_table_failed target=Server stage=validate file={table} |'))
        write_ground(data, MAP_MIN_CM, GROUND_TOP)
        # 스폰 범위가 맵 경계(±5000)를 1 cm라도 넘으면 게임 데이터 검증이 거절한다.
        outside = create_fixture(workspace / 'outside', ((NEAR[0], 4801, 0, 200),))
        lists = create_fixture(workspace / 'lists', (*LIST_WEST, *LIST_EAST))
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            check_start_rejected(executable, workspace / f'{configuration}-outside', outside, 'event=game_data_start_failed |')
            for index, (rejected, expected) in enumerate(off_ground):
                check_start_rejected(executable, workspace / f'{configuration}-off-ground-{index}', rejected, expected)
            run_lists(executable, workspace / f'{configuration}-lists', lists)
            # 워커 수가 바꾸는 것은 맵 사이의 인계다. 1개와 2개는 test_dynamic_maps, test_spawn_notifications,
            # test_world_entry_timeout이 나눠 보므로 여기서는 2개로만 돈다.
            run(executable, workspace / configuration, 2, data)
