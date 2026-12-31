"""Exercise the monster AI: which player a monster chases, which skill it picks, how it walks there, where it stands,
how it attacks, what happens to a player it brings down and how that player revives, when it goes home and heals there,
and the cap on actions per frame.

A monster sends nothing when it picks a target, so that part is read from the server log. Walking and attacks are read from the packets
of a player.
"""
import contextlib
import datetime
import math
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from types import SimpleNamespace

from net_frame import (NOTI_DESPAWN, NOTI_MOVE_START, NOTI_SPAWN, RES_WORLD_MOVE_COMPLETION, encode_frame, get_my_status,
                       read_frame)
from test_login import ROOT, completion_frame, connect, read_login, send_login, world_move_frame
from test_monster_spawner import MAX_MONSTER_ACTIONS_KEY, create_fixture, wait_spawn_logs, write_config
from test_move_validation import distance_to_path
from test_movement import arrivals, move_start_frame, move_stop_frame, skill_frame, wait_arrival

TOWN_MAP_ID = 1
FIELD_MAP_ID = 2
RES_WORLD_MOVE = 4
RES_MOVE_START = 10
RES_MOVE_STOP = 13
NOTI_MOVE_STOP = 14
RES_SKILL = 17
NOTI_SKILL_CAST = 18
NOTI_SKILL = 19
NOTI_SKILL_HIT = 20
NOTI_HP_CHANGE = 24
REQ_REVIVE, RES_REVIVE = 26, 27
SUCCESS, REJECTED = 0, 1
# 거절한 부활 응답(ResRevive)이다. 결과 뒤의 맵, 인스턴스, 좌표는 모두 0이다.
REVIVE_REJECTED = (REJECTED, 0, 0, 0, 0)
CHARACTER_TYPE, MONSTER_TYPE = 1, 2
SPAWN = (0, 0)
# 실제 Map 표와 같은 섹터 크기다. 아래 좌표는 모두 입장 좌표의 시야 안이라, 플레이어가 있으면 몬스터가 활성이다.
SECTOR_SIZE_CM = 2000
HYENA = 1
ALPHA = 2
# Monster 표의 이동 속도(cm/s)다. 플레이어는 450이다.
SPEED = {HYENA: 400, ALPHA: 350}
# 스포너 하나의 구성: 하이에나 3 + 우두머리 1. 반경이 0이라 모두 스포너의 좌표에 선다.
GROUP_SIZE = 4
BITE = 100001
CLAW = 100002
# 걷는 것을 보는 시험은 몬스터마다 스킬을 하나만 준다. 스킬이 바뀌면 멈추는 거리도 바뀌어 설 자리를 미리 알 수 없다.
ONE_SKILL_EACH = ((HYENA, BITE, 100), (ALPHA, CLAW, 100))
# 몬스터가 계속 때리므로 플레이어가 죽지 않을 만큼 체력을 준다.
STURDY_HP = 1000000
# 스킬이 닿는 거리와, 걸어가서 멈추는 거리(닿는 거리의 80 %)다.
REACH = {BITE: 150, CLAW: 200}
STOP = {BITE: 120, CLAW: 160}
# Skill 표의 재사용 대기와 이동 잠금(초)이다.
COOLDOWN = {BITE: 1.5, CLAW: 4}
MOVE_LOCK = {BITE: 0.6, CLAW: 0.9}
# 한 프레임에 걷는 거리는 하이에나가 가장 길다. 대상의 옆자리로 가다가 멈추는 거리 안에 들면 거기서 서므로, 이만큼 더 가까울 수 있다.
MONSTER_STEP_CM = 20
# GlobalKey의 행동 간격(ms)이다. 따로 바꾸지 않은 시험은 실제 값(500)을 쓴다.
MONSTER_ACTION_INTERVAL_KEY = 3
ACTION_INTERVAL_SECONDS = 0.5
# GlobalKey의 부활 대기 시간(초)이다. 마을 부활 시험만 짧게 바꾸고, 나머지는 실제 값(5)을 쓴다.
REVIVE_DELAY_KEY = 7
REVIVE_DELAY_SECONDS = 2
# 물기 한 번에 죽는 플레이어의 체력이다.
FRAIL_HP = 3
# 한 배치의 네 마리가 한 번씩 물어야 죽는 체력이다. 하이에나 3마리는 3씩, 우두머리는 10을 깎는다.
FOUR_BITES_HP = 19
# 인식 범위 800 + 플레이어의 몸 반지름 42. 몸이 범위에 걸치면 알아챈다.
DETECT_CM = 842
INSIDE = (200801, DETECT_CM, 0, 0)
OUTSIDE = (200802, 0, DETECT_CM + 1, 0)
# 시험용 스킬(실제 표에 없음): 인식 범위 밖의 몬스터를 때리는 사거리 2000의 Target. 하이에나 피해 8이라 죽지 않는다.
SHOT = 98
SHOT_ROW = [SHOT, 4000001, 'Target', 2000, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 0, 0, '', 0, 0, 0, 0, 0]
# 시험용 스킬: 찍은 곳의 반경 500을 바로 때린다. 재사용 대기가 없는 것과 같아 프레임마다 쓸 수 있다.
BURST = 99
BURST_ROW = [BURST, 4000001, 'NonTarget', 2000, 'Circle', 'Point', 500, 0, 0, 0, 16, 100, 1, 1, 0, 0, '', 0, 0, 0, 0, 0]
# 시험용 스킬: 재사용 대기가 8초인 할퀴기, 시전이 1초인 물기, 시전이 이동 잠금만큼 길고 재사용 대기가 더 짧은 물기.
RARE_CLAW = 95
RARE_CLAW_ROW = [RARE_CLAW, 4000001, 'NonTarget', 0, 'Cone', 'Caster', 200, 120, 0, 0, 8, 120, 1, 8000, 600, 900, '', 0, 0, 0, 0, 0]
SLOW_BITE = 96
SLOW_BITE_ROW = [SLOW_BITE, 4000001, 'Target', 150, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 1500, 1000, 1000, '', 0, 0, 0, 0, 0]
FAST_BITE = 97
FAST_BITE_ROW = [FAST_BITE, 4000001, 'Target', 150, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 300, 300, '', 0, 0, 0, 0, 0]
# 시험용 스킬(플레이어): 시전 없이 바로 놓는 4초짜리 지속 범위와, 몬스터의 1초짜리 물기보다 늦게 끝나는 2초짜리 시전.
PILLAR = 93
PILLAR_ROW = [PILLAR, 4000001, 'NonTarget', 800, 'Circle', 'Point', 250, 0, 0, 0, 16, 50, 1, 100, 0, 0, 'AreaEffect', 4000, 500, 0, 0, 0]
LONG_CAST = 94
LONG_CAST_ROW = [LONG_CAST, 4000001, 'NonTarget', 0, 'Circle', 'Caster', 300, 0, 0, 0, 16, 100, 1, 100, 2000, 2000, '', 0, 0, 0, 0, 0]
EAST = (200811, 300, 0, 0)
WEST = (200812, -300, 0, 0)
AWAY = (200813, 700, 0, 0)
# 스폰된 자리에서 이보다 멀어지면 돌아간다(Monster 표의 ChaseRangeCm).
CHASE_RANGE_CM = 2500
# 새로 쫓기 시작하는 플레이어는 스폰된 자리에서 이 안에 있어야 한다(추적 한계의 80 %, GlobalKey 6).
HUNTING_RADIUS_CM = 2000
# 인식 범위 밖에서 맞고 한참 걸어와도 입장 좌표의 플레이어를 알아채지 못하는 거리다.
FAR = (200817, 0, 1600, 0)
# 입장 좌표의 플레이어에게 처음부터 스킬이 닿아, 한 발도 걷지 않고 쫓는 무리다.
NEAR = (200820, 100, 0, 0)
# 입장 좌표의 플레이어와 좌표가 같은 무리와, 스킬이 처음부터 닿는 16마리다.
SPOT = (200841, 0, 0, 0)
CROWD = tuple((200842 + index, 100, 0, 0) for index in range(4))
# 흩어지기: 한자리에서 나온 8마리.
PACK = ((200815, 700, 0, 0), (200816, 700, 0, 0))
# 행동 수 제한: 16마리. 비중: 우두머리 40마리라 한 스킬만 뽑힐 확률은 0.7^40(백만분의 1 아래)이다.
CAPPED = tuple((200821 + index, 700, 0, 0) for index in range(4))
PICKS = tuple((200831 + index, 300, 0, 0) for index in range(40))
# 벽 시험: 입장 좌표와 AWAY 사이를 두께 20 cm의 벽이 막는다. 벽은 맵의 아래 끝에 붙어 있어 위로만 돌아갈 수 있다.
WALL_LEFT, WALL_RIGHT, WALL_TOP = 390, 410, 300
# 긴 벽: AWAY에서 벽의 모서리까지 27.2 m라, 벽 너머로 가려면 추적 한계(25 m)를 벗어난다. 조금 짧은 벽의 모서리는 21.7 m다.
LONG_WALL_TOP, SHORTER_WALL_TOP = 2700, 2150
# 벽의 왼쪽에서 벽을 따라 내려오는 8마리. 벽 옆에 선 플레이어의 옆자리는 절반쯤이 벽 반대편이다.
ALONG_WALL = ((200818, 300, 800, 0), (200819, 300, 800, 0))
# 모서리 시험: 입장 좌표의 플레이어를 알아채지 못하는 거리에서 맞고 벽을 돌아온다. 섹터가 1000 cm라 y가 -1000보다 작으면 보지 못한다.
BEHIND_WALL = (200814, 900, 0, 0)
CORNER_SECTOR_SIZE_CM = 1000
OBSERVER_COUNT = 16
PLAYER_STEP_CM = 22.5
# 섹터 시험: 섹터 300 cm, 조회 반경 1이라 플레이어는 자기 섹터와 양옆만 본다.
NARROW_SECTOR_SIZE_CM = 300
# 맵을 옮기지 않는 마을 부활: 시야가 가로세로 3칸(1500 cm)이라, 무리에게 죽는 곳과 입장 좌표에서 서로가 보이지 않는다.
SAME_TOWN_SECTOR_SIZE_CM = 500
AHEAD = (200850, 0, 1900, 0)


class Player:
    """A logged-in player at a known position. It keeps what a client would know about the objects in its view."""

    def __init__(self, server, peer):
        self.server = server
        self.peer = peer
        self.entity = None
        self.position = SPAWN
        self.visible = {}
        # 가장 최근에 받은 패킷과, 다른 캐릭터가 나타났을 때의 (좌표, 이동 중인지, 체력).
        self.body = b''
        self.characters = {}
        # 내 스킬의 타격, 내가 받은 체력 변화(NotiHpChange), 다른 캐릭터의 체력 변화.
        self.own_hits = []
        self.own_healths = []
        self.healths = {}
        # 마지막으로 옮겨 간 맵 인스턴스.
        self.instance = None
        # 몬스터마다 받은 것을 모두 모은다. 시야를 벗어나도 지우지 않는다.
        self.tracks = {}
        # 몬스터의 시전(cast), 발동(fire), 타격(hit)을 받은 순서대로 모은다.
        self.attacks = []

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.peer.close()

    def complete(self):
        """Finish the entry at the spawn position."""
        self.peer.sendall(completion_frame())
        while self.entity is None:
            self.receive()
        return self

    def move_to(self, map_id, channel=0):
        """Go to another map and finish the entry there. The character stays the same, so its NetEntityId does too."""
        self.peer.sendall(world_move_frame(map_id, channel))
        while struct.unpack_from('<H', body := read_frame(self.peer))[0] != RES_WORLD_MOVE:
            pass
        assert body[2] == 0
        self.instance = struct.unpack_from('<Q', body, 7)[0]
        self.entity, self.position, self.visible = None, SPAWN, {}
        self.complete()

    def receive(self):
        """Read one packet. An object is announced before anything else about it, and nothing follows its despawn."""
        self.body = body = read_frame(self.peer)
        opcode = struct.unpack_from('<H', body)[0]
        if opcode == RES_WORLD_MOVE_COMPLETION:
            result, self.entity = struct.unpack_from('<BQ', body, 2)
            assert result == 0
            return
        if opcode in (NOTI_SKILL_CAST, NOTI_SKILL, NOTI_SKILL_HIT):
            self.receive_skill(opcode, body)
            return
        if opcode not in (NOTI_SPAWN, NOTI_DESPAWN, NOTI_MOVE_START, NOTI_MOVE_STOP, NOTI_HP_CHANGE):
            return

        now = time.monotonic()
        if opcode == NOTI_SPAWN:
            object_type, entity, x_cm, y_cm, is_moving, *destination = struct.unpack_from('<BQiiBii', body, 2)
            assert entity not in self.visible, f'{entity} is announced twice'
            self.visible[entity] = object_type
            if object_type == MONSTER_TYPE:
                track = self.tracks.setdefault(entity, SimpleNamespace(
                    speed=SPEED[struct.unpack_from('<I', body, 28)[0]], spawns=[], segments=[],
                    stops=[], stop_times=[], restarts=[], healths=[], hp_changes=[]))
                track.healths.append(struct.unpack_from('<II', body, 32))
                track.spawns.append(((x_cm, y_cm), tuple(destination) if is_moving else None))
                self.move(track, (x_cm, y_cm), tuple(destination) if is_moving else (x_cm, y_cm), now)
            elif object_type == CHARACTER_TYPE:
                hp, _ = struct.unpack('<II', body[-8:])
                self.characters[entity] = ((x_cm, y_cm), bool(is_moving), hp)
            return

        entity = struct.unpack_from('<Q', body, 2)[0]
        if opcode == NOTI_HP_CHANGE and entity == self.entity:
            self.own_healths.append(struct.unpack_from('<I', body, 10)[0])
            return
        assert entity in self.visible, f'opcode {opcode} for {entity}, which is not in view'
        if opcode == NOTI_DESPAWN:
            del self.visible[entity]
        elif opcode == NOTI_HP_CHANGE and self.visible[entity] == CHARACTER_TYPE:
            self.healths.setdefault(entity, []).append(struct.unpack_from('<I', body, 10)[0])
        elif self.visible[entity] == MONSTER_TYPE:
            track = self.tracks[entity]
            if opcode == NOTI_MOVE_START:
                x_cm, y_cm, *destination = struct.unpack_from('<iiii', body, 10)
                track.segments.append(((x_cm, y_cm), tuple(destination)))
                # 프레임 단위로 걷고 알리므로 이어 걸을 때도 0.1초쯤 벌어진다. 그보다 길면 서 있다가 다시 걷는 것이다.
                if now > track.arrives_at + 0.2:
                    track.restarts.append(time.time())
                self.move(track, (x_cm, y_cm), tuple(destination), now)
            elif opcode == NOTI_HP_CHANGE:
                track.hp_changes.append(struct.unpack_from('<I', body, 10)[0])
            else:
                position = struct.unpack_from('<ii', body, 10)
                track.stops.append(position)
                track.stop_times.append(time.time())
                self.move(track, position, position, now)

    def receive_skill(self, opcode, body):
        caster = struct.unpack_from('<Q', body, 2)[0]
        # 피해는 맞은 대상을 보는 플레이어가 받으므로 시전자가 보이지 않을 수 있다.
        assert opcode == NOTI_SKILL_HIT or caster in self.visible, f'opcode {opcode} of {caster}, which is not in view'
        now = time.time()
        if opcode == NOTI_SKILL_HIT and caster == self.entity:
            self.own_hits += [(now, target) for target, *_ in struct.iter_unpack('<QII', body[20:])]
        if self.visible.get(caster) != MONSTER_TYPE:
            return
        if opcode == NOTI_SKILL_HIT:
            _, skill, count = struct.unpack_from('<IIH', body, 10)
            for target, damage, hp in struct.iter_unpack('<QII', body[20:20 + 16 * count]):
                self.attacks.append(SimpleNamespace(kind='hit', at=now, monster=caster, skill=skill, target=target, damage=damage, hp=hp))
            return
        skill, x_cm, y_cm, *aim = struct.unpack_from('<Iiiii', body, 10)
        self.attacks.append(SimpleNamespace(kind='cast' if opcode == NOTI_SKILL_CAST else 'fire', at=now, monster=caster, skill=skill,
                                            origin=(x_cm, y_cm), aim=tuple(aim)))

    def next_attack(self, kind, monster=None):
        """Receive until the monster (any if not given) casts, fires or hits again, and return that event."""
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            seen = len(self.attacks)
            self.receive()
            for event in self.attacks[seen:]:
                if event.kind == kind and monster in (None, event.monster):
                    return event
        raise AssertionError(f'no {kind} of {monster}: {self.attacks}')

    def wait_for(self, opcode, entity=None):
        """Receive until a packet of this kind (about the entity, if given) and return what follows the opcode."""
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            self.receive()
            if struct.unpack_from('<H', self.body)[0] == opcode and entity in (None, *struct.unpack_from('<Q', self.body.ljust(10), 2)):
                return self.body[2:]
        raise AssertionError(f'no opcode {opcode} about {entity}')

    @staticmethod
    def move(track, start, destination, now):
        track.position = destination
        track.arrives_at = now + math.dist(start, destination) / track.speed

    def pump(self, seconds):
        """Receive everything that comes within the given time."""
        deadline = time.monotonic() + seconds
        with contextlib.suppress(TimeoutError):
            while (remaining := deadline - time.monotonic()) > 0:
                self.peer.settimeout(remaining)
                self.receive()
        self.peer.settimeout(5)

    def settle(self, monsters):
        """Wait until the monsters stand still and return where each one stands."""
        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            before = [(len(self.tracks[entity].segments), len(self.tracks[entity].stops)) for entity in monsters]
            # 행동 간격보다 오래 새 이동이 없고, 받은 구간을 다 걸을 시간이 지났으면 서 있는 것이다.
            self.pump(ACTION_INTERVAL_SECONDS + 0.2)
            after = [(len(self.tracks[entity].segments), len(self.tracks[entity].stops)) for entity in monsters]
            if before == after and all(self.tracks[entity].arrives_at + 0.1 < time.monotonic() for entity in monsters):
                return {entity: self.tracks[entity].position for entity in monsters}
        raise AssertionError(f'monsters keep walking: {self.tracks}')

    def stood_at(self, monster):
        """When the monster came to a stand: its arrival in the server log, or the stop this player received."""
        arrivals = [at for at, entity, *_ in self.server.monster_arrivals() if entity == monster]
        return max((*arrivals, *self.tracks[monster].stop_times))

    def walk(self, target):
        count = arrivals(self.server.log_path, self.entity, target)
        self.start_walk(target)
        wait_arrival(self.server.process, self.server.log_path, self.entity, target, count + 1)
        self.position = target

    def start_walk(self, target):
        self.peer.sendall(move_start_frame(target, self.position))

    def revive(self, *use_items):
        """Ask to live again, once for each use_item, all in one send. Return (result, map ID, map instance, x, y) of each."""
        self.peer.sendall(b''.join(encode_frame(struct.pack('<HB', REQ_REVIVE, use_item)) for use_item in use_items))
        return [struct.unpack('<BIQii', self.wait_for(RES_REVIVE)) for _ in use_items]

    def shoot(self, target, request_id=1):
        self.peer.sendall(skill_frame(request_id, SHOT, target, (0, 0), []))


class Server:
    """A running server with one field channel."""

    def __init__(self, process, port, log_path):
        self.process = process
        self.port = port
        self.log_path = log_path
        self.channel = 0
        self.login_id = 500

    def load(self):
        """Log in and stop at the loading state of the field channel. The map and its monsters exist from here on."""
        self.login_id += 1
        peer = connect(self.port, self.process)
        peer.settimeout(5)
        send_login(peer, str(self.login_id))
        assert read_login(peer)[0] == 0
        peer.sendall(world_move_frame(FIELD_MAP_ID, self.channel))
        opcode, result, _, self.channel = struct.unpack_from('<HBIQ', read_frame(peer))
        assert (opcode, result) == (RES_WORLD_MOVE, 0)
        return Player(self, peer)

    def enter(self):
        return self.load().complete()

    def monsters(self, *spawners):
        """NetEntityId -> MonsterId of the groups of the spawners."""
        return {entity: monster_id for spawner in spawners for monster_id, entity, _, _ in
                wait_spawn_logs(self.process, self.log_path, spawner[0], GROUP_SIZE)}

    def log(self):
        return self.log_path.read_text(encoding='utf-8', errors='replace')

    def events(self, pattern):
        """(time in seconds, matched numbers...) of every log line with the pattern, in order."""
        return [(datetime.datetime.fromisoformat(at).replace(tzinfo=datetime.timezone.utc).timestamp(), *map(int, values))
                for at, *values in re.findall(r'\[(\d{4}-\d\d-\d\dT[\d:.]+)Z\].*' + pattern, self.log())]

    def chases(self):
        """Every chase so far: (time, monster, target, skill)."""
        return self.events(r'event=monster_chase monster_id=\d+ net_entity_id=(\d+) target_id=(\d+) skill_id=(\d+) \|')

    def monster_arrivals(self):
        """Every end of a walk so far: (time, monster, x, y)."""
        return self.events(r'event=monster_arrived monster_id=\d+ net_entity_id=(\d+) x_cm=(-?\d+) y_cm=(-?\d+) \|')

    def targets(self):
        """The players each monster has chased, in order."""
        result = {}
        for _, monster, target, _ in self.chases():
            result.setdefault(monster, []).append(target)
        return result

    def skills(self):
        """The skill each monster holds."""
        return {monster: skill for _, monster, _, skill in self.chases()}

    def returns(self):
        """The monsters that have given up a chase so far."""
        return {monster for _, monster in self.events(r'event=monster_return monster_id=\d+ net_entity_id=(\d+) \|')}

    def idles(self):
        """The monsters that have come home so far."""
        return {monster for _, monster in self.events(r'event=monster_idle monster_id=\d+ net_entity_id=(\d+) \|')}

    def wait(self, condition, reason, seconds=3):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if condition():
                return
            time.sleep(0.05)
        raise AssertionError(f'{reason}: chases {self.targets()}, returns {self.returns()}, idle {self.idles()}')

    def check_in_reach(self, standing, position):
        """Every monster stands where the skill it holds reaches the position."""
        skills = self.skills()
        for monster, at in standing.items():
            # 좌표를 정수로 옮기므로 1 cm까지 다를 수 있다.
            assert math.dist(at, position) <= REACH[skills[monster]] + 1, (monster, skills[monster], at, position)

    def check_approached(self, standing, position):
        """Every monster walked up to the approach distance of a player that stood still, and not closer than it had to."""
        skills = self.skills()
        for monster, at in standing.items():
            stop = STOP[skills[monster]]
            assert stop - MONSTER_STEP_CM - 1 <= math.dist(at, position) <= stop + 1, (monster, skills[monster], at, position)


def check_continuous(track, first=0):
    """Every segment starts on the previous one, so nobody jumps or walks back to pick up the new path."""
    for before, after in zip(track.segments[first:], track.segments[first + 1:]):
        if before[0] != before[1]:
            assert distance_to_path(after[0], before) < 1.5, (before, after)


@contextlib.contextmanager
def running(executable, workspace, data):
    workspace.mkdir()
    shutil.copy2(executable, workspace / executable.name)
    shutil.copytree(data, workspace / 'Data/Server')
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    write_config(executable, workspace, port, 1)
    log_path = workspace / 'server.log'
    with log_path.open('wb') as log:
        process = subprocess.Popen([str(workspace / executable.name)], cwd=workspace, stdin=subprocess.PIPE,
                                   stdout=log, stderr=subprocess.STDOUT)
        try:
            yield Server(process, port, log_path)
            process.stdin.write(b'/exit\n')
            process.stdin.flush()
            assert process.wait(timeout=10) == 0
        except Exception:
            print(log_path.read_text(encoding='utf-8', errors='replace')[-6000:], file=sys.stderr)
            raise
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=5)
            process.stdin.close()


def run_detect(executable, workspace, data):
    """The detect range counts the body of the player. A hit starts a chase from any distance and does not change the target."""
    with running(executable, workspace, data) as server, server.enter() as first:
        inside, outside = server.monsters(INSIDE), server.monsters(OUTSIDE)
        server.wait(lambda: server.targets().keys() >= inside.keys(), 'a player at the edge of the range is detected')
        # 행동 간격이 두 번 지나도 범위 밖의 무리는 알아채지 못하고, 쫓고 있는 무리는 추적을 다시 시작하지 않는다.
        time.sleep(2 * ACTION_INTERVAL_SECONDS + 0.2)
        assert server.targets() == {monster: [first.entity] for monster in inside}, server.targets()

        # 범위 밖에서 맞은 몬스터만 때린 사람을 쫓는다. 같은 자리의 나머지 셋은 그대로다.
        hit = next(entity for entity, monster_id in outside.items() if monster_id == HYENA)
        first.shoot(hit)
        expected = {monster: [first.entity] for monster in (*inside, hit)}
        server.wait(lambda: server.targets() == expected, 'only the monster that was hit chases the attacker')

        # 쫓는 중에 다른 플레이어에게 맞아도 대상을 바꾸지 않는다.
        with server.enter() as second:
            second.shoot(hit)
            used = f'event=skill_used caster_id={second.entity} request_id=1 skill_id={SHOT} target_id={hit} hit_count=1 '
            server.wait(lambda: used in server.log(), 'the second player hits the monster')
            time.sleep(ACTION_INTERVAL_SECONDS + 0.2)
            assert server.targets() == expected, server.targets()
    print(f'PASS: {executable.parent.parent.name}: detect range with the body radius, chase after a hit, target kept')


def run_retarget(executable, workspace, data):
    """A monster that loses its target takes the nearest player in range, or goes home and waits there until one comes."""
    with running(executable, workspace, data) as server, contextlib.ExitStack() as players:
        first = players.enter_context(server.enter())
        east, west = server.monsters(EAST), server.monsters(WEST)
        both = east.keys() | west.keys()
        server.wait(lambda: server.targets() == {monster: [first.entity] for monster in both}, 'every monster chases the only player')

        # 둘째는 동쪽 무리, 셋째는 서쪽 무리에 가깝다. 두 무리 모두 두 사람을 범위 안에 둔다. 넷째는 어느 무리에서도 범위 밖이다.
        others = []
        for position in ((300, 100), (-300, 100), (0, -1000)):
            others.append(players.enter_context(server.enter()))
            others[-1].walk(position)
        second, third, fourth = others
        assert all(targets == [first.entity] for targets in server.targets().values()), 'a closer player does not take over the chase'

        first.peer.close()
        expected = {**{monster: [first.entity, second.entity] for monster in east},
                    **{monster: [first.entity, third.entity] for monster in west}}
        server.wait(lambda: server.targets() == expected, 'each group turns to its nearest player')

        third.peer.close()
        expected.update({monster: [first.entity, third.entity, second.entity] for monster in west})
        server.wait(lambda: server.targets() == expected, 'a farther player in range is still chased')
        assert not server.returns(), 'a monster that finds another player does not go home'

        # 남은 넷째는 범위 밖이라 모두 제자리로 돌아가 대기한다. 넷째가 보고 있으므로 섹터는 활성이다.
        second.peer.close()
        server.wait(lambda: server.idles() == both, 'monsters go home without a player in range')
        homes = {**{monster: EAST[1:3] for monster in east}, **{monster: WEST[1:3] for monster in west}}
        assert fourth.settle(both) == homes, 'every monster stands where it was spawned itself'
        assert server.targets() == expected, server.targets()

        # 대기로 돌아간 몬스터도 다시 다가온 플레이어를 알아챈다.
        fourth.walk((0, -400))
        expected = {monster: [*targets, fourth.entity] for monster, targets in expected.items()}
        server.wait(lambda: server.targets() == expected, 'an idle monster detects the next player')
    print(f'PASS: {executable.parent.parent.name}: nearest player after losing the target, home without one, detected again')


def run_walk(executable, workspace, data):
    """A monster walks up to the approach distance, stands while the skill reaches, and follows a player that leaves."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(AWAY)
        standing = player.settle(monsters)
        server.check_approached(standing, SPAWN)
        for _, monster, *at in server.monster_arrivals():
            assert tuple(at) == standing[monster], 'the client and the server agree where a monster stands'
        for started, monster, _, _ in server.chases():
            walked = math.dist(AWAY[1:3], standing[monster]) / SPEED[monsters[monster]]
            took = player.stood_at(monster) - started
            assert took < walked + 0.2, f'{took:.2f} s for a walk of {walked:.2f} s'

        # 대상이 물러나도 스킬이 닿으면 따라 걷지 않는다. 물기는 145, 할퀴기는 185 cm까지다.
        player.walk((-25, 0))
        assert player.settle(monsters) == standing, 'a monster in reach of its target stays'

        # 닿지 않을 만큼 달아나면 걷던 자리에서 이어지는 길로 쫓는다.
        before = {monster: len(player.tracks[monster].segments) for monster in monsters}
        player.walk((-25, -1500))
        server.check_in_reach(player.settle(monsters), player.position)
        for monster in monsters:
            check_continuous(player.tracks[monster])
        paths = max(len(player.tracks[monster].segments) - before[monster] for monster in monsters)
    print(f'PASS: {executable.parent.parent.name}: approach distance, no step while in reach, {paths} paths behind '
          'a running player')


def run_spread(executable, workspace, data):
    """Monsters that come from one point stand around their target, and each keeps its side while the target runs."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(*PACK)
        standing = player.settle(monsters)
        server.check_approached(standing, SPAWN)
        widest = max(math.dist(one, other) for one in standing.values() for other in standing.values())
        assert widest >= 50, f'the monsters stand on one point: {standing}'
        assert all(x_cm >= 0 for x_cm, _ in standing.values()), f'a monster walks past its target: {standing}'

        # 대상이 달아난다. 받은 시각으로 멈칫했는지 보므로 플레이어가 걷는 3.3초 동안 계속 받는다.
        walked = {monster: len(player.tracks[monster].segments) for monster in monsters}
        running_since = time.time()
        player.start_walk((0, -1500))
        player.position = (0, -1500)
        player.pump(3.4)
        server.check_in_reach(player.settle(monsters), player.position)
        paths = 0
        for monster in monsters:
            track = player.tracks[monster]
            # 스킬이 닿는 동안 서 있다가 한 번 출발하고, 그 뒤로는 대상이 멈출 때까지 서지 않는다.
            starts = [round(at - running_since, 2) for at in track.restarts if at > running_since]
            assert len(starts) == 1, f'a monster pauses during the chase: {starts}'
            # 대상이 x = 0을 따라 달아나므로 갈 자리의 y만 바뀐다. 길을 찾을 때마다 방향을 새로 뽑으면 x도 바뀐다.
            # 공격이 끝날 때마다 방향을 새로 뽑으므로, 달아나는 대상을 쫓는 동안만 본다.
            sides = {destination[0] for _, destination in track.segments[walked[monster]:]}
            assert max(sides) - min(sides) <= 1, f'a monster changes its side: {track.segments}'
            paths = max(paths, len(track.segments))
        assert paths > 5, f'the path changes behind a running player, but there were {paths} paths'
    print(f'PASS: {executable.parent.parent.name}: {len(monsters)} monsters from one point stand up to {widest:.0f} cm apart '
          f'and keep their sides over {paths} paths without a pause')


def run_lost(executable, workspace, data):
    """A monster whose target disappears while it walks stops there, walks home and waits. The players that see it are told."""
    with running(executable, workspace, data) as server, server.enter() as observer:
        hit = next(entity for entity, monster_id in server.monsters(OUTSIDE).items() if monster_id == HYENA)
        # 보고 있는 플레이어는 이 몬스터의 인식 범위 밖에 있다. 안쪽 무리가 누구를 쫓는지는 보지 않는다.
        observer.walk((0, -1000))
        with server.enter() as shooter:
            shooter.shoot(hit)
            server.wait(lambda: hit in server.targets(), 'the monster chases the attacker')
            # 723 cm를 걷는 데 1.8초가 걸린다. 행동 간격이 지나고 아직 걷는 중일 때 대상이 사라진다.
            time.sleep(1)
        server.wait(lambda: hit in server.returns(), 'the monster gives up when its target leaves')
        at = observer.settle([hit])[hit]
        track = observer.tracks[hit]
        (stop,), (chase, way_home) = track.stops, track.segments
        assert distance_to_path(stop, chase) < 1 and 200 < stop[1] < OUTSIDE[2] - 200, track
        assert way_home == (stop, OUTSIDE[1:3]) and at == OUTSIDE[1:3], track
        assert hit in server.idles(), 'the monster waits at home'
    print(f'PASS: {executable.parent.parent.name}: a monster stops on its way when the target leaves and walks home')


def check_hunting_area(positions, home, inside):
    """Make sure that a scenario puts its players on the intended side of the hunting area."""
    for position in positions:
        assert (math.dist(position, home) <= HUNTING_RADIUS_CM) == inside, position


def run_return(executable, workspace, data):
    """Monsters led too far from where they were spawned walk home and heal there.

    A hit on the way counts only from inside the hunting area.
    """
    with running(executable, workspace, data) as server, contextlib.ExitStack() as players:
        player = players.enter_context(server.enter())
        monsters = server.monsters(AWAY)
        player.settle(monsters)
        # 바깥 플레이어는 돌아오는 길에서 300 cm 옆에 선다. 안쪽 플레이어는 길에서 1200 cm 떨어져 있어 알아채지 못한다.
        outside, inside = players.enter_context(server.enter()), players.enter_context(server.enter())
        outside.walk((-1400, -300))
        inside.walk((-400, -1200))
        check_hunting_area([outside.position], AWAY[1:3], False)
        check_hunting_area([inside.position], AWAY[1:3], True)
        for x_cm in (-1500, -3000):
            player.walk((x_cm, 0))
        server.wait(lambda: server.returns() == monsters.keys(), 'every monster gives up')

        ignoring, answering, _ = (entity for entity, monster_id in monsters.items() if monster_id == HYENA)
        for shooter, target in ((outside, ignoring), (inside, answering)):
            shooter.shoot(target)
            used = f'event=skill_used caster_id={shooter.entity} request_id=1 skill_id={SHOT} target_id={target} hit_count=1 '
            server.wait(lambda: used in server.log(), 'a player hits a monster on its way')
            assert target not in server.idles(), 'the monster is hit on its way home'

        home = monsters.keys() - {answering}
        standing = inside.settle(monsters)
        assert {standing[monster] for monster in home} == {AWAY[1:3]}, f'a monster stands exactly where it was spawned: {standing}'
        server.check_approached({answering: standing[answering]}, inside.position)
        assert server.idles() == home
        assert server.targets() == {**{monster: [player.entity] for monster in home}, answering: [player.entity, inside.entity]}
        for monster in monsters:
            # 돌아서는 자리에서 처음 멈춘다. 그 앞의 정지는 입장 좌표의 플레이어 앞에 섰을 때의 것이다.
            turned_at = max(math.dist(stop, AWAY[1:3]) for stop in inside.tracks[monster].stops)
            assert CHASE_RANGE_CM - 1 < turned_at <= CHASE_RANGE_CM + MONSTER_STEP_CM + 1, turned_at

        # 맞은 것은 둘뿐이다. 돌아온 쪽은 가득 찬 체력을 한 번 알리고, 다치지 않은 몬스터는 돌아와도 알리지 않는다.
        max_hp = {monster: inside.tracks[monster].healths[0][1] for monster in monsters}
        assert {monster: inside.tracks[monster].hp_changes for monster in monsters} == {
            monster: [max_hp[monster]] if monster == ignoring else [] for monster in monsters}
        # 다시 쫓은 쪽은 다친 채로 남는다. 나중에 들어온 플레이어가 받는 체력으로 서버의 값을 확인한다.
        with server.enter() as late:
            hurt = {monster for monster in monsters if late.tracks[monster].healths[0][0] < max_hp[monster]}
        assert hurt == {answering}, {monster: late.tracks[monster].healths for monster in monsters}
    print(f'PASS: {executable.parent.parent.name}: monsters turn back {CHASE_RANGE_CM} cm from home, answer only a hit '
          'from inside the hunting area, and heal when they are home')


def run_rejoin(executable, workspace, data):
    """Monsters on their way home chase a player inside the hunting area again, and never one outside it that is closer."""
    with running(executable, workspace, data) as server, contextlib.ExitStack() as players:
        player = players.enter_context(server.enter())
        monsters = server.monsters(AWAY)
        player.settle(monsters)
        # 돌아서는 자리(-1800, 0)에서 바깥 플레이어는 약 300 cm, 안쪽 플레이어는 약 550 cm다. 둘 다 인식 범위 안이다.
        outside, inside = players.enter_context(server.enter()), players.enter_context(server.enter())
        outside.walk((-1500, -100))
        inside.walk((-1250, 0))
        check_hunting_area([outside.position], AWAY[1:3], False)
        check_hunting_area([inside.position], AWAY[1:3], True)
        for x_cm in (-1500, -3000):
            player.walk((x_cm, 0))
        expected = {monster: [player.entity, inside.entity] for monster in monsters}
        server.wait(lambda: server.targets() == expected, 'every monster chases the player inside the hunting area')
        assert server.returns() == monsters.keys() and not server.idles()
        server.check_in_reach(outside.settle(monsters), inside.position)

        # 대상이 사라졌을 때 가까이 있는 바깥 플레이어를 고르지 않고 돌아간다.
        inside.peer.close()
        server.wait(lambda: server.idles() == monsters.keys(), 'every monster goes home', 12)
        assert set(outside.settle(monsters).values()) == {AWAY[1:3]}
        assert server.targets() == expected, server.targets()
    print(f'PASS: {executable.parent.parent.name}: monsters on their way home chase again, but only inside the hunting area')


def run_heal(executable, workspace, data):
    """A monster heals the moment it is home: before a hit in the very next frame, and also when it never had to walk."""
    with running(executable, workspace, data) as server, contextlib.ExitStack() as players:
        player = players.enter_context(server.enter())
        away, near = server.monsters(AWAY), server.monsters(NEAR)
        monsters = away.keys() | near.keys()
        player.settle(monsters)
        # 사냥 영역 안이지만 두 무리의 인식 범위 밖이다. 여기서 때리면 돌아온 몬스터가 다시 쫓는다.
        shooter = players.enter_context(server.enter())
        shooter.walk((700, -1500))
        for home in (AWAY[1:3], NEAR[1:3]):
            check_hunting_area([shooter.position], home, True)

        def shots(caster):
            return {target: at for at, target in server.events(
                rf'event=skill_used caster_id={caster.entity} request_id=\d+ skill_id={SHOT} target_id=(\d+) hit_count=1 ')}

        for request_id, monster in enumerate(monsters, 1):
            player.shoot(monster, request_id)
            server.wait(lambda: monster in shots(player), 'every monster is hurt')
        player.peer.close()

        # 제자리에 도착했다는 로그를 보자마자 때려, 도착한 바로 다음 프레임에 맞게 한다.
        arrived = {}
        deadline = time.monotonic() + 6
        while arrived.keys() != away.keys():
            assert time.monotonic() < deadline, f'monsters do not come home: {arrived}'
            for at, monster, *position in server.monster_arrivals():
                if monster not in arrived and tuple(position) == AWAY[1:3]:
                    arrived[monster] = at
                    shooter.shoot(monster, len(arrived))
            time.sleep(0.003)
        expected = {monster: [player.entity, shooter.entity] if monster in away else [player.entity] for monster in monsters}
        server.wait(lambda: server.targets() == expected, 'every monster answers the hit')
        shooter.settle(monsters)

        hits = shots(shooter)
        delays = {monster: hits[monster] - at for monster, at in arrived.items()}
        # 프레임 간격은 50 ms지만 타이머 오차로 46~62 ms다. 두 프레임은 90 ms가 넘는다.
        assert min(delays.values()) < 0.08, f'no monster was hit in the frame after its arrival: {delays}'
        max_hp = {monster: shooter.tracks[monster].healths[0][1] for monster in monsters}
        changes = {monster: shooter.tracks[monster].hp_changes for monster in monsters}
        assert changes == {monster: [max_hp[monster]] for monster in monsters}, (delays, changes)
        assert not any(shooter.tracks[monster].segments for monster in near), 'the group in reach never walks'
        with server.enter() as late:
            hurt = {monster for monster in monsters if late.tracks[monster].healths[0][0] < max_hp[monster]}
        assert hurt == away.keys(), {monster: late.tracks[monster].healths for monster in monsters}
    print(f'PASS: {executable.parent.parent.name}: monsters heal as soon as they are home, {min(delays.values()) * 1000:.0f} ms before '
          'the next hit, and without a step when they never left')


def run_beyond(executable, workspace, data):
    """A monster still beyond its chase range is not turned around by a hit, not even from inside the hunting area."""
    with running(executable, workspace, data) as server, server.enter() as player, server.enter() as inside:
        hit = next(entity for entity, monster_id in server.monsters(OUTSIDE).items() if monster_id == HYENA)
        inside.walk((1200, -500))
        check_hunting_area([inside.position], OUTSIDE[1:3], True)
        player.shoot(hit)
        server.wait(lambda: hit in server.targets(), 'the monster chases the attacker')
        player.walk((0, -2500))
        server.wait(lambda: hit in server.returns(), 'the monster gives up')
        # 행동 간격이 10초라 돌아갈 길을 아직 찾지 못하고, 추적 한계를 막 벗어난 자리에 서 있다.
        inside.shoot(hit)
        used = f'event=skill_used caster_id={inside.entity} request_id=1 skill_id={SHOT} target_id={hit} hit_count=1 '
        server.wait(lambda: used in server.log(), 'the player inside the hunting area hits the monster')
        time.sleep(0.3)
        assert server.targets() == {hit: [player.entity]}, server.targets()
    print(f'PASS: {executable.parent.parent.name}: a monster beyond its chase range does not answer a hit')


def run_first_hit(executable, workspace, data):
    """A monster hit before its very first update chases the attacker, not a closer player."""
    with running(executable, workspace, data) as server, server.enter() as attacker, server.enter() as bystander:
        first = server.monsters(OUTSIDE)
        # 때리는 플레이어는 인식 범위 밖에, 다른 플레이어는 안에 있다.
        bystander.walk((0, 500))
        # 프레임(50 ms)마다 한 번 넘게 때려, 막 리스폰한 몬스터가 첫 프레임에 맞게 한다.
        respawned = {}
        for request_id in range(1, 400):
            attacker.peer.sendall(skill_frame(request_id, BURST, 0, OUTSIDE[1:3], []))
            time.sleep(0.02)
            if request_id % 20 == 0:
                respawned = {monster: targets for monster, targets in server.targets().items() if monster not in first}
                if len(respawned) >= GROUP_SIZE:
                    break
        assert len(respawned) >= GROUP_SIZE, server.targets()
        assert all(targets == [attacker.entity] for targets in respawned.values()), (attacker.entity, bystander.entity, respawned)
        assert not server.returns() & respawned.keys(), 'a chase that has just started is not dropped'
    print(f'PASS: {executable.parent.parent.name}: {len(respawned)} monsters hit right after their respawn chase the attacker')


def run_seen_hit(executable, workspace, data):
    """A monster hit in the very frame its sector becomes active again chases the attacker."""
    with running(executable, workspace, data) as server, server.enter() as player:
        hit = next(entity for entity, monster_id in server.monsters(BEHIND_WALL).items() if monster_id == HYENA)
        # y가 -1000보다 작으면 몬스터의 섹터를 보지 못해 몬스터가 멈춘다. 보이지 않는 대상에게 쓴 스킬은 거절된다.
        player.walk((0, -1200))
        time.sleep(0.3)
        player.start_walk((0, -900))
        for request_id in range(1, 100):
            player.shoot(hit, request_id)
            time.sleep(0.02)
            if hit in server.targets():
                break
        time.sleep(0.3)
        assert server.targets() == {hit: [player.entity]} and not server.returns(), (server.targets(), server.returns())
    print(f'PASS: {executable.parent.parent.name}: a monster hit as soon as it comes into view chases the attacker')


def run_unseen(executable, workspace, data):
    """A chase that nobody sees is over. The target that comes back from another map, out of detect range, is not chased on."""
    with running(executable, workspace, data) as server, server.enter() as player:
        hit = next(entity for entity, monster_id in server.monsters(FAR).items() if monster_id == HYENA)
        player.shoot(hit)
        server.wait(lambda: hit in server.targets(), 'the monster chases the attacker')
        time.sleep(1)
        # 다시 접속하면 ID가 새로 나오므로 같은 캐릭터가 맵을 옮겼다가 돌아와야 한다.
        entity = player.entity
        player.move_to(TOWN_MAP_ID)
        # 1초 넘게 멈춰 있던 추적은 이어 가지 않는다.
        time.sleep(1.5)
        player.move_to(FIELD_MAP_ID, server.channel)
        assert player.entity == entity

        at = player.settle([hit])[hit]
        _, (frozen_at, destination) = player.tracks[hit].spawns
        assert destination is not None and DETECT_CM < frozen_at[1] < FAR[2] - 200, 'the monster froze on its way, out of detect range'
        assert at == FAR[1:3], f'the monster goes home instead of chasing on: {player.tracks[hit]}'
        assert server.returns() == server.idles() == {hit} and server.targets() == {hit: [entity]}
    print(f'PASS: {executable.parent.parent.name}: a monster frozen in a chase goes home when its target comes back')


def run_meet(executable, workspace, data):
    """A target that walks up to a walking monster stops it before the end of its path, without waiting for its next action."""
    with running(executable, workspace, data) as server, server.enter() as player:
        # 맞은 몬스터는 바로 길을 찾는다. 다음 행동은 10초 뒤라 길을 다시 찾지 못하고, 매 프레임의 거리 확인으로만 설 수 있다.
        hit = next(entity for entity, monster_id in server.monsters(OUTSIDE).items() if monster_id == HYENA)
        player.shoot(hit)
        server.wait(lambda: hit in server.targets(), 'the monster chases the attacker')
        player.walk((0, 500))
        at = player.settle([hit])[hit]
        track = player.tracks[hit]
        assert track.stops == [at] and len(track.segments) == 1, track
        # 길 끝은 처음 서 있던 플레이어에게서 120 cm 떨어진 곳이다. 서로 다가오므로 그보다 훨씬 앞에서 선다.
        assert abs(math.dist(track.segments[0][1], SPAWN) - STOP[BITE]) <= 1 and at[1] > 400, track
        assert math.dist(at, player.position) <= REACH[BITE], track
        assert hit not in {monster for _, monster, *_ in server.monster_arrivals()}
    print(f'PASS: {executable.parent.parent.name}: a monster stops in front of a player that walks towards it')


def write_wall(data, top_cm=WALL_TOP):
    """Split the field with a thin wall. Three rooms: left of the wall, the gap above it, right of it."""
    low, high = -5000, 5000
    rooms = ((low, low, WALL_LEFT, high), (WALL_LEFT, top_cm, WALL_RIGHT, high), (WALL_RIGHT, low, high, high))
    vertices = [value for left, bottom, right, top in rooms for value in (left, bottom, right, bottom, right, top, left, top)]
    # Layout: MMOExportNavMeshCommandlet.h. 폴리곤을 나가는 쪽에서 볼 때 링크의 시작이 오른쪽, 끝이 왼쪽이다.
    polygons = [4, 0, 1, 2, 3, 1, 1, WALL_LEFT, top_cm, WALL_LEFT, high,
                4, 4, 5, 6, 7, 2, 2, WALL_RIGHT, top_cm, WALL_RIGHT, high, 0, WALL_LEFT, high, WALL_LEFT, top_cm,
                4, 8, 9, 10, 11, 1, 1, WALL_RIGHT, high, WALL_RIGHT, top_cm]
    values = (0x56414E4D, 1, FIELD_MAP_ID, 12, len(rooms), 4, *vertices, *polygons)
    (data / 'NavMesh' / f'{FIELD_MAP_ID}.navmesh').write_bytes(struct.pack(f'<{len(values)}i', *values))
    return data


def crosses_wall(start, destination):
    steps = max(1, int(math.dist(start, destination) * 2))
    points = ((start[0] + (destination[0] - start[0]) * step / steps, start[1] + (destination[1] - start[1]) * step / steps)
              for step in range(steps + 1))
    return any(WALL_LEFT + 0.01 < x_cm < WALL_RIGHT - 0.01 and y_cm < WALL_TOP - 0.01 for x_cm, y_cm in points)


def run_wall(executable, workspace, data):
    """Monsters walk around a wall without stopping at its corners, also when the path changes on the way."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(AWAY)
        standing = player.settle(monsters)
        server.check_approached(standing, SPAWN)
        started = {monster: at for at, monster, _, _ in server.chases()}
        for monster, at in standing.items():
            segments = player.tracks[monster].segments
            corners = [AWAY[1:3], (WALL_RIGHT, WALL_TOP), (WALL_LEFT, WALL_TOP)]
            assert segments == list(zip(corners, [*corners[1:], segments[-1][1]])), segments
            assert distance_to_path(at, segments[-1]) < 1.5, (at, segments)
            walked = sum(map(math.dist, corners, [*corners[1:], at])) / SPEED[monsters[monster]]
            assert player.stood_at(monster) - started[monster] < walked + 0.2, 'a monster does not stop at a corner'
        assert all(tuple(at) == standing[monster] for _, monster, *at in server.monster_arrivals()), 'a corner is not an arrival'

    with running(executable, workspace.with_name(workspace.name + '-moving'), data) as server, server.enter() as player:
        # 몬스터가 벽을 도는 동안 대상이 계속 움직인다. 어디에서 길을 다시 찾아도 벽을 지나지 않고 이어진다.
        monsters = server.monsters(AWAY)
        for position in ((0, -300), (300, -300), (300, 100), (0, 0), (0, -300)):
            player.walk(position)
        standing = player.settle(monsters)
        server.check_in_reach(standing, player.position)
        paths = 0
        for monster in monsters:
            track = player.tracks[monster]
            check_continuous(track)
            paths = max(paths, len(track.segments))
            assert not any(crosses_wall(*segment) for segment in track.segments), track.segments
        assert paths > 6, f'the path changes on the way, but there were {paths} segments'
    print(f'PASS: {executable.parent.parent.name}: around a wall without a stop at the corners, {paths} segments behind a moving player')


def run_hidden(executable, workspace, data):
    """A player behind a wall is not chased anew when the way there leads out of the chase range. An ongoing chase ends once."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(AWAY)
        hit = next(entity for entity, monster_id in monsters.items() if monster_id == HYENA)
        # 입장 좌표는 인식 범위와 사냥 영역 안이지만 벽 너머다. 알아채지도 않고, 맞아도 쫓지 않는다.
        player.shoot(hit)
        used = f'event=skill_used caster_id={player.entity} request_id=1 skill_id={SHOT} target_id={hit} hit_count=1 '
        server.wait(lambda: used in server.log(), 'the player hits the monster through the wall')
        time.sleep(2 * ACTION_INTERVAL_SECONDS + 0.2)
        assert not server.chases(), server.targets()

        # 벽을 돌아 나와 곧장 갈 길이 생기면 쫓는다.
        for position in ((WALL_LEFT, LONG_WALL_TOP), (WALL_RIGHT, LONG_WALL_TOP), (WALL_RIGHT, 1700)):
            player.walk(position)
        player.shoot(hit, 2)
        server.wait(lambda: server.targets() == {hit: [player.entity]}, 'the monster chases the player on its side of the wall')

        # 다시 벽 뒤로 숨으면 추적 한계까지 따라왔다가 돌아간다. 사냥 영역 안에 서 있는 플레이어 옆을 지나도 다시 쫓지 않는다.
        # 벽에서 떨어져 선다. 스킬은 벽에 막히지 않아, 벽에 붙어 서면 몬스터가 벽 반대편에서 스킬이 닿는다고 보고 멈춘다.
        for position in ((WALL_RIGHT, LONG_WALL_TOP), (WALL_LEFT, LONG_WALL_TOP), (0, 1800)):
            player.walk(position)
        check_hunting_area([player.position], AWAY[1:3], True)
        server.wait(lambda: hit in server.returns(), 'the monster gives up at its chase range', 6)
        assert player.settle([hit])[hit] == AWAY[1:3]
        assert server.targets() == {hit: [player.entity]}, server.targets()

    # 모서리가 추적 한계 안이면 벽 너머의 플레이어도 쫓는다.
    shorter = workspace.with_name(workspace.name + '-shorter')
    write_wall(shutil.copytree(data, shorter.with_name(shorter.name + '-data')), SHORTER_WALL_TOP)
    with running(executable, shorter, shorter.with_name(shorter.name + '-data')) as server, server.enter() as player:
        monsters = server.monsters(AWAY)
        server.wait(lambda: server.targets() == {monster: [player.entity] for monster in monsters}, 'the way around is short enough')
    print(f'PASS: {executable.parent.parent.name}: a player behind a wall is chased only if the way stays inside the chase range')


def run_beside_wall(executable, workspace, data):
    """Monsters spread around a player next to a wall without walking around it to a spot on its other side."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(*ALONG_WALL)
        # 벽에서 10 cm 떨어져 선다. 몬스터는 벽과 나란히 다가오므로, 멈출 거리만큼 떨어진 자리가 두께 20 cm의 벽을 쉽게 넘는다.
        player.walk((WALL_LEFT - 10, 0))
        server.wait(lambda: server.targets().keys() == monsters.keys(), 'every monster chases')
        server.check_in_reach(player.settle(monsters), player.position)
        for monster in monsters:
            # 벽 반대편으로 가는 길은 위로 올라가 벽의 끝을 지난다. 그 길도 추적 한계 안이라 귀환으로는 드러나지 않는다.
            segments = player.tracks[monster].segments
            assert all(x_cm <= WALL_LEFT and y_cm < ALONG_WALL[0][2] for _, (x_cm, y_cm) in segments), segments
    print(f'PASS: {executable.parent.parent.name}: {len(monsters)} monsters reach a player beside a wall without a detour around it')


def run_corner(executable, workspace, data):
    """A player that starts to see a monster in the very frame it turns a corner is not sent past the corner."""
    with running(executable, workspace, data) as server, contextlib.ExitStack() as players:
        shooter = players.enter_context(server.enter())
        hit = next(entity for entity, monster_id in server.monsters(BEHIND_WALL).items() if monster_id == HYENA)
        # 시야의 경계 밖에 한 스텝씩 떨어져 선다. 함께 출발하면 프레임마다 한 명씩 시야에 들어온다.
        observers = [players.enter_context(server.enter()) for _ in range(OBSERVER_COUNT)]
        for index, observer in enumerate(observers, 1):
            observer.position, start = (0, -1000 - round(PLAYER_STEP_CM * index - 5)), observer.position
            observer.peer.sendall(move_start_frame(observer.position, start))
        for observer in observers:
            wait_arrival(server.process, server.log_path, observer.entity, observer.position, 1)

        # 맞은 몬스터는 1.4초 뒤에 첫 모서리에 닿는다. 관찰자는 1.05초부터 1.8초까지 차례로 들어온다.
        shooter.shoot(hit)
        server.wait(lambda: hit in server.targets(), 'the monster chases the attacker')
        time.sleep(1)
        # 먼 관찰자부터 출발시킨다. 요청이 두 프레임에 나뉘어 처리돼도 비는 프레임이 없다.
        for observer in reversed(observers):
            observer.start_walk((0, -900))
        shooter.settle([hit])

        track = shooter.tracks[hit]
        corners = [BEHIND_WALL[1:3], (WALL_RIGHT, WALL_TOP), (WALL_LEFT, WALL_TOP), track.segments[-1][1]]
        segments = {segment[1]: segment for segment in zip(corners, corners[1:])}
        assert track.segments == list(segments.values()), track
        spawns = []
        for observer in observers:
            observer.pump(0.1)
            # 첫 스폰은 입장할 때 본 것이고, 둘째가 시야에 다시 들어올 때 받은 것이다.
            _, spawn = observer.tracks[hit].spawns
            spawns.append(spawn)
            assert observer.tracks[hit].position == track.position, observer.tracks[hit]
        assert {corners[1], corners[-1]} <= {destination for _, destination in spawns}, f'nobody came before or after the corners: {spawns}'
        for position, destination in spawns:
            assert distance_to_path(position, segments[destination]) < 1.5, f'the path skips a corner: {position} -> {destination}'
    print(f'PASS: {executable.parent.parent.name}: {OBSERVER_COUNT} players start to see a monster around a corner, frame by frame')


def run_sectors(executable, workspace, data):
    """Monsters that walk across sectors leave and enter the views of standing players. Player.receive checks the order."""
    with running(executable, workspace, data) as server, contextlib.ExitStack() as players:
        target = players.enter_context(server.enter())
        monsters = server.monsters(EAST)
        target.settle(monsters)
        # 뒤에 남을 플레이어는 입장 좌표에, 앞에서 기다릴 플레이어는 목적지에 선다. 대상은 먼저 온 플레이어다.
        behind = players.enter_context(server.enter())
        ahead = players.enter_context(server.enter())
        ahead.walk((-1000, 0))
        ahead.pump(0.3)
        assert behind.visible.keys() >= monsters.keys() and not ahead.visible.keys() & monsters.keys()
        for monster in monsters:
            ahead.tracks[monster].spawns.clear()

        # 몬스터가 있는 섹터가 늘 누군가의 시야에 들도록 조금씩 물러난다.
        for x_cm in (-250, -500, -750, -1000):
            target.walk((x_cm, 0))
            time.sleep(0.4)
        standing = target.settle(monsters)
        server.check_in_reach(standing, target.position)
        behind.pump(0.3)
        ahead.pump(0.3)
        assert not behind.visible.keys() & monsters.keys(), 'monsters leave the view of the player behind'
        assert ahead.visible.keys() >= monsters.keys(), 'monsters enter the view of the player ahead'
        walking = 0
        for monster, at in standing.items():
            # 걷는 중에 시야에 들어오면 스폰에 목적지가 실려 온다. 그 뒤의 이동까지 따라가면 서 있는 자리가 같다.
            # 섹터를 넘는 걸음에 목적지에 닿은 몬스터는 서 있는 채로 온다. 거의 닿았으면 반올림한 목적지가 지금 자리와 같다.
            (position, destination), = ahead.tracks[monster].spawns
            assert destination is None or destination[0] <= position[0], ahead.tracks[monster]
            assert ahead.tracks[monster].position == at
            walking += destination is not None and destination[0] < position[0]
        assert walking, 'at least one monster enters the view while walking'
        assert server.targets() == {monster: [target.entity] for monster in monsters}
    print(f'PASS: {executable.parent.parent.name}: monsters cross sectors, despawn behind and spawn ahead while walking')


def run_cap(executable, workspace, data):
    """With one action per frame, 16 waiting monsters take turns, every one of them gets its turn, and walking is not capped."""
    with running(executable, workspace, data) as server, server.load() as player:
        monsters = server.monsters(*CAPPED)
        # 첫 행동 시각(행동 간격 안의 무작위)이 모두 지나게 기다린다. 제한이 없으면 입장한 프레임에 16마리가 함께 플레이어를 찾는다.
        time.sleep(ACTION_INTERVAL_SECONDS + 0.2)
        assert not server.chases(), 'monsters without a viewer do not act'
        player.complete()
        # 추적을 시작한 몬스터도 길을 찾을 차례를 기다리므로, 오래 기다린 순서로 고르지 않으면 뒤의 몬스터에게 차례가 오지 않는다.
        server.wait(lambda: server.targets().keys() == monsters.keys(), 'every monster gets its turn')
        chases = server.chases()
        assert server.targets() == {monster: [player.entity] for monster in monsters}
        elapsed = chases[-1][0] - chases[0][0]
        assert elapsed > 0.5, f'16 turns take 15 frames of 50 ms, not {elapsed:.3f} s'

        # 플레이어 찾기와 길 찾기에 32프레임(1.6초), 걷는 데 1.7초가 든다. 걷기도 한 프레임에 하나로 묶였다면 20초가 넘는다.
        server.check_approached(player.settle(monsters), SPAWN)
        arrived = max(map(player.stood_at, monsters)) - chases[0][0]
        assert arrived < 4.5, f'{arrived:.2f} s'
    print(f'PASS: {executable.parent.parent.name}: 16 monsters at one action per frame all acted within {elapsed:.2f} s '
          f'and arrived within {arrived:.2f} s')


def run_pick(executable, workspace, data):
    """Each monster picks among its own skills. The leader uses both of its skills."""
    with running(executable, workspace, data) as server, server.enter():
        monsters = server.monsters(*PICKS)
        server.wait(lambda: server.targets().keys() == monsters.keys(), 'every monster chases')
        skills = server.skills()
        picked = {kind: [skills[monster] for monster, monster_id in monsters.items() if monster_id == kind] for kind in (HYENA, ALPHA)}
        assert set(picked[HYENA]) == {BITE}, picked
        assert set(picked[ALPHA]) == {BITE, CLAW}, picked
    print(f'PASS: {executable.parent.parent.name}: hyenas always bite, {len(PICKS)} leaders picked claw '
          f'{picked[ALPHA].count(CLAW)} times')


def run_attack(executable, workspace, data):
    """A monster attacks as soon as it stands in reach, and again each time its skill is ready. It stands still meanwhile."""
    with running(executable, workspace, data) as server, server.enter() as player, server.enter() as bystander:
        hit = next(entity for entity, monster_id in server.monsters(OUTSIDE).items() if monster_id == HYENA)
        player.shoot(hit)
        first = player.next_attack('cast', hit)
        # 행동 간격이 10초인데도 선 프레임이나 그다음 프레임에 문다.
        waited = first.at - player.stood_at(hit)
        assert waited < 0.15, f'the monster stands {waited:.2f} s before it bites'
        assert abs(math.dist(first.origin, SPAWN) - STOP[BITE]) <= MONSTER_STEP_CM + 1 and first.aim == SPAWN, first

        # 공격하는 중에 다른 플레이어에게 맞아도 대상을 바꾸지 않는다.
        bystander.shoot(hit)
        # 세 번째 물기는 3.4초쯤 맞고, 네 번째는 4.5초 뒤에 시작한다.
        player.pump(4)
        assert server.targets() == {hit: [player.entity]}, server.targets()
        attacks = [event for event in player.attacks if event.monster == hit]
        casts, fires, hits = ([event for event in attacks if event.kind == kind] for kind in ('cast', 'fire', 'hit'))
        assert len(casts) == 3 and [event.kind for event in attacks[:9]] == ['cast', 'fire', 'hit'] * 3, attacks
        for before, after in zip(casts, casts[1:]):
            # 쿨타임은 1.5초다. 끝난 프레임에 바로 쓴다.
            assert 1.45 < after.at - before.at < 1.65, after.at - before.at
        for cast, fire in zip(casts, fires):
            assert 0.25 < fire.at - cast.at < 0.45, fire.at - cast.at
        # 공격력 8에 방어력 5라 한 번에 3이 깎인다.
        assert [(event.target, event.damage, event.hp) for event in hits] == [
            (player.entity, 3, STURDY_HP - 3 * count) for count in (1, 2, 3)], hits
        assert len(player.tracks[hit].segments) == 1 and {event.origin for event in (*casts, *fires)} == {first.origin}, player.tracks[hit]
    print(f'PASS: {executable.parent.parent.name}: a monster bites {waited * 1000:.0f} ms after it stands, then every 1.5 s')


def run_dodge(executable, workspace, data):
    """A bite misses a player that has left its range before it lands. One small step is not enough, and brings the monster closer."""
    with running(executable, workspace, data) as server, server.enter() as player:
        hit = next(entity for entity, monster_id in server.monsters(OUTSIDE).items() if monster_id == HYENA)
        player.shoot(hit)
        player.next_attack('cast', hit)
        # 시전 0.3초 동안 약 130 cm를 달아난다. 맞는 거리는 사거리 150 + 플레이어의 몸 반지름 42다.
        player.walk((0, -600))
        second = player.next_attack('cast', hit)
        kinds = [event.kind for event in player.attacks if event.monster == hit]
        assert kinds == ['cast', 'fire', 'cast'], player.attacks
        assert math.dist(second.origin, player.position) <= REACH[BITE] + 1, second

        # 몬스터의 반대쪽으로 40 cm 물러나면 사거리는 벗어나지만 몸이 아직 걸쳐 맞는다. 몬스터는 다시 다가와 문다.
        distance = math.dist(second.origin, player.position)
        player.walk(tuple(round(at + (at - origin) * 40 / distance) for at, origin in zip(player.position, second.origin)))
        assert math.dist(second.origin, player.position) > REACH[BITE], (second, 'the step leaves the range')
        assert player.next_attack('hit', hit).target == player.entity
        third = player.next_attack('cast', hit)
        assert abs(math.dist(third.origin, player.position) - STOP[BITE]) <= MONSTER_STEP_CM + 1, third
    print(f'PASS: {executable.parent.parent.name}: a bite misses a player that ran away and hits one that took a small step')


def run_same_spot(executable, workspace, data):
    """A monster on the very spot of its target attacks the way it faces, and hits."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(SPOT)
        alpha = next(entity for entity, monster_id in monsters.items() if monster_id == ALPHA)
        player.pump(1.5)
        for monster in monsters:
            # 한 번도 움직이지 않은 몬스터는 +X 쪽을 본다.
            cast, fire, hit = [event for event in player.attacks if event.monster == monster][:3]
            assert cast.origin == SPAWN and cast.aim == (100, 0), cast
            assert (fire.kind, hit.kind, hit.target) == ('fire', 'hit', player.entity), (fire, hit)

        # 우두머리를 걷게 한 뒤, 할퀴기의 쿨타임(8초)이 끝나기 전에 우두머리가 선 자리로 간다.
        player.walk((0, -600))
        player.pump(1.2)
        player.walk(player.tracks[alpha].position)
        claw = player.next_attack('cast', alpha)
        start, end = player.tracks[alpha].segments[-1]
        walked = math.atan2(end[1] - start[1], end[0] - start[0])
        aimed = math.atan2(claw.aim[1] - claw.origin[1], claw.aim[0] - claw.origin[0])
        assert claw.origin == player.position and abs(math.dist(claw.origin, claw.aim) - 100) <= 1, claw
        assert abs(math.remainder(aimed - walked, math.tau)) < 0.03, (claw, player.tracks[alpha].segments[-1])
        assert player.next_attack('hit', alpha).target == player.entity
    print(f'PASS: {executable.parent.parent.name}: monsters on the spot of their target attack the way they face')


def run_choice(executable, workspace, data):
    """The leader never waits for one skill while the other is ready."""
    with running(executable, workspace, data) as server, server.enter() as player:
        alpha = next(entity for entity, monster_id in server.monsters(NEAR).items() if monster_id == ALPHA)
        player.pump(11)
        casts = [event for event in player.attacks if event.monster == alpha and event.kind == 'cast']
        ready = dict.fromkeys(COOLDOWN, 0)
        for cast, after in zip(casts, casts[1:]):
            ready[cast.skill] = cast.at + COOLDOWN[cast.skill]
            free_at = cast.at + MOVE_LOCK[cast.skill]
            assert after.skill == min(ready, key=ready.get), [(event.skill, event.at) for event in casts]
            waited = after.at - max(free_at, ready[after.skill])
            assert -0.05 < waited < 0.15, f'{waited:.2f} s after the skill is ready'
        used = [event.skill for event in casts]
        assert used.count(CLAW) >= 2 and used.count(BITE) >= 4, used
    print(f'PASS: {executable.parent.parent.name}: the leader used {used.count(BITE)} bites and {used.count(CLAW)} claws without waiting')


def run_attack_cap(executable, workspace, data):
    """Attacks count as actions too. With one action per frame, every one of 16 monsters still gets its turn."""
    with running(executable, workspace, data) as server, server.load() as player:
        monsters = server.monsters(*CROWD)
        time.sleep(ACTION_INTERVAL_SECONDS + 0.2)
        player.complete()
        player.pump(5)
        started = server.chases()[0][0]
        casts = {monster: [event.at - started for event in player.attacks if event.monster == monster and event.kind == 'cast']
                 for monster in monsters}
        # 16마리가 플레이어를 찾고 무는 데 32프레임(1.6초)이 든다. 공격을 세지 않으면 찾는 데 든 16프레임 뒤에 모두 물었다.
        last = max(times[0] for times in casts.values())
        assert 1.4 < last < 2.5, f'{last:.2f} s'
        assert all(len(casts[monster]) >= 2 for monster, monster_id in monsters.items() if monster_id == HYENA), casts
    print(f'PASS: {executable.parent.parent.name}: 16 monsters at one action per frame all attacked within {last:.2f} s')


def run_frozen_attack(executable, workspace, data):
    """An attack that nobody sees is over. It does not go off when the player comes back, and the monster goes home."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(FAR)
        player.walk((0, 900))
        caster = player.next_attack('cast')
        # 시전은 1초다. 끝나기 전에 떠나면 보는 플레이어가 없어 시전한 채로 멈춘다.
        player.move_to(TOWN_MAP_ID)
        time.sleep(1.5)
        player.move_to(FIELD_MAP_ID, server.channel)
        assert set(player.settle(monsters).values()) == {FAR[1:3]}, 'every monster goes home'
        server.wait(lambda: server.idles() == monsters.keys(), 'every monster waits at home')
        used = server.events(r'event=skill_used caster_id=(\d+) ')
        assert caster.monster in monsters and not used, (caster, used)
        assert server.targets() == {monster: [player.entity] for monster in monsters}, server.targets()
    print(f'PASS: {executable.parent.parent.name}: a cast frozen without viewers never goes off')


def run_down(executable, workspace, data):
    """Bites that land in one frame bring a player down once. The one that is down is left alone, a new player is not."""
    with running(executable, workspace, data) as server, server.load() as first:
        monsters = server.monsters(*CROWD)
        # 첫 행동 시각이 모두 지나게 기다렸다가 들어가면 모두 같은 프레임에 시전한다.
        time.sleep(ACTION_INTERVAL_SECONDS + 0.2)
        first.complete()
        first.pump(1.5)
        fires, hits = ([event for event in first.attacks if event.kind == kind] for kind in ('fire', 'hit'))
        assert len(fires) == len(monsters) and [(event.target, event.hp) for event in hits] == [(first.entity, 0)], first.attacks
        server.wait(lambda: server.idles() == monsters.keys(), 'no one is left to chase')
        with server.enter() as second:
            server.wait(lambda: server.targets() == {monster: [first.entity, second.entity] for monster in monsters},
                        'the player that is up is chased')
    print(f'PASS: {executable.parent.parent.name}: {len(fires)} bites at once bring a player down once')


def run_fallen_walker(executable, workspace, data):
    """A player killed on the move stops there for the others, and stays connected while its requests are refused."""
    with running(executable, workspace, data) as server, server.enter() as watcher, server.enter() as player:
        server.monsters(FAR)
        player.start_walk((0, 2400))
        hit = player.next_attack('hit')
        assert (hit.target, hit.hp) == (player.entity, 0), hit
        stopped = struct.unpack('<ii', watcher.wait_for(NOTI_MOVE_STOP, player.entity)[8:])
        assert 700 < stopped[1] < 1600, stopped
        assert [(event.target, event.hp) for event in watcher.attacks if event.kind == 'hit'] == [(player.entity, 0)], watcher.attacks

        # 죽은 것을 알기 전에 보낸 요청이다. 이동 정지는 바뀌는 것이 없어 받아 준다.
        player.peer.sendall(move_start_frame(SPAWN, stopped) + move_stop_frame(stopped)
                            + skill_frame(1, LONG_CAST, 0, stopped, []) + world_move_frame(TOWN_MAP_ID))
        results = [player.wait_for(opcode)[0] for opcode in (RES_MOVE_START, RES_MOVE_STOP, RES_SKILL, RES_WORLD_MOVE)]
        assert results == [REJECTED, SUCCESS, REJECTED, REJECTED], results

        # 나중에 들어온 플레이어에게도 그 자리에 쓰러져 있다.
        player.pump(0.5)
        with server.enter() as late:
            position, is_moving, hp = late.characters[player.entity]
            assert (position, is_moving, hp) == (stopped, False, 0), (late.characters, stopped)
        assert len(server.events(r'event=character_died player_id=\d+ net_entity_id=(\d+) ')) == 1
    print(f'PASS: {executable.parent.parent.name}: a player killed on the move stops at {stopped} for the others')


def run_fallen_caster(executable, workspace, data):
    """What a player was casting is lost with it. What it had placed stays and hurts, but nobody chases the dead."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(NEAR)
        player.next_attack('cast')
        # 물기는 1초 뒤에 맞는다. 그 전에 지속 범위를 놓고 2초짜리 시전을 시작한다.
        player.peer.sendall(skill_frame(1, PILLAR, 0, NEAR[1:3], []) + skill_frame(2, LONG_CAST, 0, SPAWN, []))
        for request in ((1, PILLAR), (2, LONG_CAST)):
            result = struct.unpack_from('<BII', player.wait_for(RES_SKILL))
            assert result == (SUCCESS, *request), result
        hit = player.next_attack('hit')
        assert (hit.target, hit.hp) == (player.entity, 0), hit
        player.pump(2.5)
        used = [skill for _, skill in server.events(rf'event=skill_used caster_id={player.entity} request_id=\d+ skill_id=(\d+) ')]
        assert used == [PILLAR], used
        # 0.5초마다 네 마리가 모두 맞는다. 죽은 뒤에도 네 번은 더 맞는다.
        after = [target for at, target in player.own_hits if at > hit.at]
        assert set(after) == monsters.keys() and len(after) >= 4 * len(monsters), after
        assert server.targets() == {monster: [player.entity] for monster in monsters}, server.targets()
    print(f'PASS: {executable.parent.parent.name}: a cast dies with its caster, a placed area hits {len(after)} more times')


def run_revive_in_place(executable, workspace, data):
    """With the item a player lives again at once where it fell. It walks and casts again, and the monsters come back for it."""
    with running(executable, workspace, data) as server, server.enter() as watcher, server.enter() as player:
        server.monsters(FAR)
        # 살아 있으면 부활하지 않는다.
        assert player.revive(0, 1) == [REVIVE_REJECTED] * 2
        player.start_walk((0, 2400))
        hit = player.next_attack('hit')
        assert (hit.target, hit.hp) == (player.entity, 0), hit
        player.position = struct.unpack('<ii', watcher.wait_for(NOTI_MOVE_STOP, player.entity)[8:])
        # 쫓던 몬스터가 모두 돌아선 뒤에 살아난다. 그래야 다음에 맞는 것이 다시 쫓아와서 때린 것이다.
        server.wait(lambda: server.returns() == server.targets().keys(), 'nobody chases the dead')

        # use_item은 0과 1만 쓴다.
        assert player.revive(2, 255) == [REVIVE_REJECTED] * 2
        # 부활 대기 시간(5초)이 지나기 전이다.
        assert player.revive(1) == [(SUCCESS, FIELD_MAP_ID, server.channel, *player.position)] and time.time() < hit.at + 5
        assert player.own_healths == [FRAIL_HP], player.own_healths
        assert struct.unpack('<QI', watcher.wait_for(NOTI_HP_CHANGE, player.entity)) == (player.entity, FRAIL_HP)
        player.start_walk((0, 2400))
        player.peer.sendall(skill_frame(1, LONG_CAST, 0, player.position, []))
        results = [player.wait_for(opcode)[0] for opcode in (RES_MOVE_START, RES_SKILL)]
        assert results == [SUCCESS, SUCCESS], results
        hit = player.next_attack('hit')
        assert (hit.target, hit.hp) == (player.entity, 0), hit
        assert server.targets()[hit.monster] == [player.entity] * 2, server.targets()
    print(f'PASS: {executable.parent.parent.name}: a player lives again at {player.position} and is chased again')


def run_revive_unlocked(executable, workspace, data):
    """The move lock of what a player was casting ends with its death. It walks as soon as it lives again."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(NEAR)
        # 네 마리가 0.5초 안에 물기를 시작하고, 물기는 1초 뒤에 맞는다. 2초짜리 이동 잠금은 죽을 때 0.5초쯤 남아 있다.
        # 모두 물고 난 뒤에 죽으므로, 살아난 직후에는 물리지 않는다.
        player.next_attack('cast')
        player.peer.sendall(skill_frame(1, LONG_CAST, 0, SPAWN, []))
        assert player.wait_for(RES_SKILL)[0] == SUCCESS
        while not any(event.kind == 'hit' and event.hp == 0 for event in player.attacks):
            player.receive()
        bites = [event.monster for event in player.attacks if event.kind == 'hit']
        assert sorted(bites) == sorted(monsters), bites
        assert player.revive(1) == [(SUCCESS, FIELD_MAP_ID, server.channel, *SPAWN)]
        player.start_walk((-400, 0))
        assert player.wait_for(RES_MOVE_START)[0] == SUCCESS
    print(f'PASS: {executable.parent.parent.name}: a player that died casting walks as soon as it lives again')


def run_revive_in_town(executable, workspace, data):
    """Without the item a player waits, then starts over in the town of the map it died on."""
    with running(executable, workspace, data) as server, server.enter() as townsman, server.enter() as watcher, server.enter() as player:
        server.monsters(FAR)
        townsman.move_to(TOWN_MAP_ID)
        player.start_walk((0, 2400))
        hit = player.next_attack('hit')
        assert (hit.target, hit.hp) == (player.entity, 0), hit

        # 부활 대기 시간은 서버가 죽인 때부터 잰다. 받은 때(hit.at)는 그보다 늦으므로 대기 시간이 지나면 반드시 받아 준다.
        time.sleep(hit.at + REVIVE_DELAY_SECONDS - 0.3 - time.time())
        assert player.revive(0) == [REVIVE_REJECTED]
        time.sleep(hit.at + REVIVE_DELAY_SECONDS - time.time())
        # 입장을 마치기 전에는 아직 죽어 있지만 다시 부활하지 않는다. 붙어 온 요청은 이미 마을이 처리한다.
        assert player.revive(0, 0, 1) == [(SUCCESS, TOWN_MAP_ID, townsman.instance, 0, 0), *[REVIVE_REJECTED] * 2]

        # 원래 맵에서는 쓰러진 채로 사라진다.
        watcher.wait_for(NOTI_DESPAWN, player.entity)
        assert player.entity not in watcher.healths, watcher.healths

        # 마을에는 가득 찬 체력으로 들어온다. 같은 캐릭터라 ID는 그대로다.
        entity, player.entity, player.visible = player.entity, None, {}
        player.complete()
        assert player.entity == entity and get_my_status(player.peer) == (FRAIL_HP, FRAIL_HP), get_my_status(player.peer)
        townsman.pump(0.5)
        assert townsman.characters[entity] == (SPAWN, False, FRAIL_HP), townsman.characters

        # 마을에서 걷고, 다시 사냥터로 간다. 살아서 옮길 때는 체력을 채우지 않으므로 한 번만 살아난다.
        player.position = SPAWN
        player.start_walk((300, 0))
        assert player.wait_for(RES_MOVE_START)[0] == SUCCESS
        player.move_to(FIELD_MAP_ID, server.channel)
        assert server.log().count('event=character_revived ') == 1
    print(f'PASS: {executable.parent.parent.name}: a player that waited {REVIVE_DELAY_SECONDS} s starts over in the town')


def run_revive_in_same_town(executable, workspace, data):
    """A player that dies in the town it would live again in stays on the map. It stands at the spawn position, and everyone sees that."""
    with (running(executable, workspace, data) as server, server.enter() as townsman, server.enter() as between,
          server.enter() as distant, server.enter() as player):
        monsters = server.monsters(AHEAD)
        # between은 죽는 곳과 입장 좌표를 모두 보고, townsman은 입장 좌표만, distant는 죽는 곳만 본다.
        between.walk((950, 600))
        distant.walk((950, 1050))
        player.start_walk((0, 1200))
        hit = player.next_attack('hit')
        assert (hit.target, hit.hp) == (player.entity, 0), hit
        assert player.revive(0) == [REVIVE_REJECTED]
        time.sleep(hit.at + REVIVE_DELAY_SECONDS - time.time())
        for viewer in (townsman, between, distant):
            viewer.pump(0.3)
        assert [player.entity in viewer.visible for viewer in (townsman, between, distant)] == [False, True, True]

        assert player.revive(0) == [(SUCCESS, FIELD_MAP_ID, server.channel, *SPAWN)]
        assert player.own_healths == [FRAIL_HP], player.own_healths
        # 응답보다 먼저 새 자리의 시야로 바뀐다.
        assert player.visible.keys() == {townsman.entity, between.entity}, (player.visible, monsters)
        townsman.wait_for(NOTI_SPAWN)
        assert townsman.characters[player.entity] == (SPAWN, False, FRAIL_HP), townsman.characters
        assert struct.unpack('<QI', between.wait_for(NOTI_HP_CHANGE, player.entity)) == (player.entity, FRAIL_HP)
        # 걸어온 것이 아니므로 계속 보던 플레이어에게도 사라졌다가 나타난 것으로 온다.
        between.wait_for(NOTI_DESPAWN, player.entity)
        between.wait_for(NOTI_SPAWN)
        assert between.characters[player.entity] == (SPAWN, False, FRAIL_HP), between.characters
        distant.wait_for(NOTI_DESPAWN, player.entity)

        # 서버도 새 자리에서 걷기 시작한다. 새로 보게 된 플레이어에게는 한 번만 나타나므로 다음에 받는 것이 이 이동이다.
        player.position = SPAWN
        player.walk((300, 0))
        townsman.receive()
        assert struct.unpack_from('<HQ', townsman.body) == (NOTI_MOVE_START, player.entity), townsman.body.hex()
        assert server.log().count('event=character_revived ') == 1
    print(f'PASS: {executable.parent.parent.name}: a player that died in its town starts over at the spawn position without changing maps')


def run_back_to_back(executable, workspace, data):
    """A skill whose cast is as long as its move lock goes off in the skill step of the frame, not when the next one starts."""
    with running(executable, workspace, data) as server, server.enter() as player:
        monsters = server.monsters(NEAR)
        player.pump(4)
        gaps = []
        for monster in monsters:
            events = [event for event in player.attacks if event.monster == monster and event.kind != 'hit']
            assert len(events) > 10 and all(event.kind == ('cast', 'fire')[index % 2] for index, event in enumerate(events)), events
            gaps += [after.at - fire.at for fire, after in zip(events[1::2], events[2::2])]
        # 발동은 프레임의 끝에서, 다음 시전은 그다음 프레임(50 ms 뒤)에서 한다. 시전하면서 앞의 것을 발동하면 둘이 함께 온다.
        middle = sorted(gaps)[len(gaps) // 2]
        assert middle > 0.03, f'{middle * 1000:.0f} ms'
    print(f'PASS: {executable.parent.parent.name}: the next cast starts {middle * 1000:.0f} ms after the last one went off')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-monster-ai-') as temp:
        workspace = Path(temp)

        def create(name, spawners, sector_size_cm=SECTOR_SIZE_CM, **options):
            options = {'player_hp': STURDY_HP, 'monster_skills': ONE_SKILL_EACH, **options}
            return create_fixture(workspace / name, spawners, sector_size_cm, monsters_act=True, **options)

        detect = create('detect', (INSIDE, OUTSIDE), skills=(SHOT_ROW,))
        away = create('away', (AWAY,), skills=(SHOT_ROW,))
        corner = write_wall(create('corner', (BEHIND_WALL,), CORNER_SECTOR_SIZE_CM, skills=(SHOT_ROW,)))
        slow = create('slow', (OUTSIDE,), skills=(SHOT_ROW,), global_values={MONSTER_ACTION_INTERVAL_KEY: 10000})
        always_bite = ((HYENA, BITE, 100), (ALPHA, BITE, 100))
        rare_claw = ((HYENA, BITE, 100), (ALPHA, RARE_CLAW, 100))
        slow_bite = ((HYENA, SLOW_BITE, 100), (ALPHA, SLOW_BITE, 100))
        fast_bite = ((HYENA, FAST_BITE, 100), (ALPHA, FAST_BITE, 100))
        walker = create('walker', (FAR,), skills=(LONG_CAST_ROW,), player_hp=FRAIL_HP, monster_skills=always_bite)
        caster = create('caster', (NEAR,), skills=(SLOW_BITE_ROW, PILLAR_ROW, LONG_CAST_ROW), player_hp=FRAIL_HP,
                        monster_skills=slow_bite)
        town = create('town', (FAR,), player_hp=FRAIL_HP, monster_skills=always_bite,
                      global_values={REVIVE_DELAY_KEY: REVIVE_DELAY_SECONDS})
        scenarios = [
            (run_detect, detect),
            (run_lost, detect),
            (run_retarget, create('retarget', (EAST, WEST))),
            (run_walk, away),
            (run_return, away),
            (run_rejoin, away),
            (run_heal, create('heal', (AWAY, NEAR), skills=(SHOT_ROW,))),
            (run_unseen, create('unseen', (FAR,), skills=(SHOT_ROW,))),
            (run_first_hit, create('respawn', (OUTSIDE,), skills=(BURST_ROW,), respawn_seconds=1)),
            (run_spread, create('spread', PACK)),
            (run_meet, slow),
            (run_beyond, slow),
            (run_wall, write_wall(create('wall', (AWAY,)))),
            (run_hidden, write_wall(create('hidden', (AWAY,), skills=(SHOT_ROW,)), LONG_WALL_TOP)),
            (run_beside_wall, write_wall(create('beside', ALONG_WALL), LONG_WALL_TOP)),
            (run_corner, corner),
            (run_seen_hit, corner),
            (run_sectors, create('sectors', (EAST,), NARROW_SECTOR_SIZE_CM)),
            (run_cap, create('cap', CAPPED, global_values={MAX_MONSTER_ACTIONS_KEY: 1})),
            (run_pick, create('pick', PICKS, monster_skills=None)),
            (run_attack, slow),
            (run_dodge, slow),
            (run_same_spot, create('spot', (SPOT,), skills=(RARE_CLAW_ROW,), monster_skills=rare_claw)),
            (run_choice, create('choice', (NEAR,), monster_skills=None)),
            (run_attack_cap, create('attack_cap', CROWD, global_values={MAX_MONSTER_ACTIONS_KEY: 1})),
            (run_frozen_attack, create('frozen', (FAR,), skills=(SLOW_BITE_ROW,), monster_skills=slow_bite)),
            (run_down, create('down', CROWD, player_hp=FRAIL_HP, monster_skills=always_bite)),
            (run_fallen_walker, walker),
            (run_fallen_caster, caster),
            (run_revive_in_place, walker),
            (run_revive_unlocked, create('locked', (NEAR,), skills=(SLOW_BITE_ROW, LONG_CAST_ROW), player_hp=FOUR_BITES_HP,
                                         monster_skills=slow_bite)),
            (run_revive_in_town, town),
            (run_revive_in_same_town, create('same_town', (AHEAD,), SAME_TOWN_SECTOR_SIZE_CM, player_hp=FRAIL_HP, is_field_town=True,
                                             monster_skills=always_bite, global_values={REVIVE_DELAY_KEY: REVIVE_DELAY_SECONDS})),
            (run_back_to_back, create('fast', (NEAR,), skills=(FAST_BITE_ROW,), monster_skills=fast_bite)),
        ]
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for scenario, data in scenarios:
                scenario(executable, workspace / f'{configuration}-{scenario.__name__}', data)
