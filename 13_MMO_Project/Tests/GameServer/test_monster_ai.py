"""Exercise the monster AI: which player a monster chases, which skill it picks, how it walks there, where it stands,
and the cap on actions per frame.

A monster sends nothing when it picks a target, so that part is read from the server log. Walking is read from the packets of a player.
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

from net_frame import NOTI_DESPAWN, NOTI_MOVE_START, NOTI_SPAWN, RES_WORLD_MOVE_COMPLETION, read_frame
from test_login import ROOT, completion_frame, connect, read_login, send_login, world_move_frame
from test_monster_spawner import MAX_MONSTER_ACTIONS_KEY, create_fixture, wait_spawn_logs, write_config
from test_move_validation import distance_to_path
from test_movement import arrivals, move_start_frame, skill_frame, wait_arrival

FIELD_MAP_ID = 2
NOTI_MOVE_STOP = 14
MONSTER_TYPE = 2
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
# 스킬이 닿는 거리와, 걸어가서 멈추는 거리(닿는 거리의 80 %)다.
REACH = {BITE: 150, CLAW: 200}
STOP = {BITE: 120, CLAW: 160}
# 한 프레임에 걷는 거리는 하이에나가 가장 길다. 대상의 옆자리로 가다가 멈추는 거리 안에 들면 거기서 서므로, 이만큼 더 가까울 수 있다.
MONSTER_STEP_CM = 20
# GlobalKey의 행동 간격(ms)이다. 따로 바꾸지 않은 시험은 실제 값(500)을 쓴다.
MONSTER_ACTION_INTERVAL_KEY = 3
ACTION_INTERVAL_SECONDS = 0.5
# 인식 범위 800 + 플레이어의 몸 반지름 42. 몸이 범위에 걸치면 알아챈다.
DETECT_CM = 842
INSIDE = (200801, DETECT_CM, 0, 0)
OUTSIDE = (200802, 0, DETECT_CM + 1, 0)
# 시험용 스킬(실제 표에 없음): 인식 범위 밖의 몬스터를 때리는 사거리 2000의 Target. 하이에나 피해 8이라 죽지 않는다.
SHOT = 98
SHOT_ROW = [SHOT, 4000001, 'Target', 2000, 'None', 'Caster', 0, 0, 0, 0, 1, 100, 1, 100, 0, 0, '', 0, 0, 0, 0, 0]
EAST = (200811, 300, 0, 0)
WEST = (200812, -300, 0, 0)
AWAY = (200813, 700, 0, 0)
# 흩어지기: 한자리에서 나온 8마리.
PACK = ((200815, 700, 0, 0), (200816, 700, 0, 0))
# 행동 수 제한: 16마리. 비중: 우두머리 40마리라 한 스킬만 뽑힐 확률은 0.7^40(백만분의 1 아래)이다.
CAPPED = tuple((200821 + index, 700, 0, 0) for index in range(4))
PICKS = tuple((200831 + index, 300, 0, 0) for index in range(40))
# 벽 시험: 입장 좌표와 AWAY 사이를 두께 20 cm의 벽이 막는다. 벽은 맵의 아래 끝에 붙어 있어 위로만 돌아갈 수 있다.
WALL_LEFT, WALL_RIGHT, WALL_TOP = 390, 410, 300
# 모서리 시험: 입장 좌표의 플레이어를 알아채지 못하는 거리에서 맞고 벽을 돌아온다. 섹터가 1000 cm라 y가 -1000보다 작으면 보지 못한다.
BEHIND_WALL = (200814, 900, 0, 0)
CORNER_SECTOR_SIZE_CM = 1000
OBSERVER_COUNT = 16
PLAYER_STEP_CM = 22.5
# 섹터 시험: 섹터 300 cm, 조회 반경 1이라 플레이어는 자기 섹터와 양옆만 본다.
NARROW_SECTOR_SIZE_CM = 300


class Player:
    """A logged-in player at a known position. It keeps what a client would know about the objects in its view."""

    def __init__(self, server, peer):
        self.server = server
        self.peer = peer
        self.entity = None
        self.position = SPAWN
        self.visible = {}
        # 몬스터마다 받은 것을 모두 모은다. 시야를 벗어나도 지우지 않는다.
        self.tracks = {}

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

    def receive(self):
        """Read one packet. An object is announced before anything else about it, and nothing follows its despawn."""
        body = read_frame(self.peer)
        opcode = struct.unpack_from('<H', body)[0]
        if opcode == RES_WORLD_MOVE_COMPLETION:
            result, self.entity = struct.unpack_from('<BQ', body, 2)
            assert result == 0
            return
        if opcode not in (NOTI_SPAWN, NOTI_DESPAWN, NOTI_MOVE_START, NOTI_MOVE_STOP):
            return

        now = time.monotonic()
        if opcode == NOTI_SPAWN:
            object_type, entity, x_cm, y_cm, is_moving, *destination = struct.unpack_from('<BQiiBii', body, 2)
            assert entity not in self.visible, f'{entity} is announced twice'
            self.visible[entity] = object_type
            if object_type == MONSTER_TYPE:
                track = self.tracks.setdefault(entity, SimpleNamespace(
                    speed=SPEED[struct.unpack_from('<I', body, 28)[0]], spawns=[], segments=[],
                    stops=[], stop_times=[], restarts=[]))
                track.spawns.append(((x_cm, y_cm), tuple(destination) if is_moving else None))
                self.move(track, (x_cm, y_cm), tuple(destination) if is_moving else (x_cm, y_cm), now)
            return

        entity = struct.unpack_from('<Q', body, 2)[0]
        assert entity in self.visible, f'opcode {opcode} for {entity}, which is not in view'
        if opcode == NOTI_DESPAWN:
            del self.visible[entity]
        elif self.visible[entity] == MONSTER_TYPE:
            track = self.tracks[entity]
            if opcode == NOTI_MOVE_START:
                x_cm, y_cm, *destination = struct.unpack_from('<iiii', body, 10)
                track.segments.append(((x_cm, y_cm), tuple(destination)))
                # 프레임 단위로 걷고 알리므로 이어 걸을 때도 0.1초쯤 벌어진다. 그보다 길면 서 있다가 다시 걷는 것이다.
                if now > track.arrives_at + 0.2:
                    track.restarts.append(time.time())
                self.move(track, (x_cm, y_cm), tuple(destination), now)
            else:
                position = struct.unpack_from('<ii', body, 10)
                track.stops.append(position)
                track.stop_times.append(time.time())
                self.move(track, position, position, now)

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

    def shoot(self, target):
        self.peer.sendall(skill_frame(1, SHOT, target, (0, 0), []))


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
        assert (opcode, result) == (4, 0)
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

    def idles(self):
        return {monster for _, monster in self.events(r'event=monster_idle monster_id=\d+ net_entity_id=(\d+) \|')}

    def wait(self, condition, reason, seconds=3):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if condition():
                return
            time.sleep(0.05)
        raise AssertionError(f'{reason}: chases {self.targets()}, idle {self.idles()}')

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
    """A monster that loses its target takes the nearest player in range, or waits where it is until one comes."""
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
        assert not server.idles(), 'a monster that finds another player does not go idle'

        # 남은 넷째는 범위 밖이라 모두 대기로 돌아간다. 넷째가 보고 있으므로 섹터는 활성이다.
        second.peer.close()
        server.wait(lambda: server.idles() == both, 'monsters go idle without a player in range')
        assert server.targets() == expected, server.targets()

        # 대기로 돌아간 몬스터도 다시 다가온 플레이어를 알아챈다.
        fourth.walk((0, -400))
        expected = {monster: [*targets, fourth.entity] for monster, targets in expected.items()}
        server.wait(lambda: server.targets() == expected, 'an idle monster detects the next player')
    print(f'PASS: {executable.parent.parent.name}: nearest player after losing the target, idle without one, detected again')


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
            sides = {destination[0] for _, destination in track.segments}
            assert max(sides) - min(sides) <= 1, f'a monster changes its side: {track.segments}'
            paths = max(paths, len(track.segments))
        assert paths > 5, f'the path changes behind a running player, but there were {paths} paths'
    print(f'PASS: {executable.parent.parent.name}: {len(monsters)} monsters from one point stand up to {widest:.0f} cm apart '
          f'and keep their sides over {paths} paths without a pause')


def run_lost(executable, workspace, data):
    """A monster whose target disappears while it walks stops where it is and tells the players that see it."""
    with running(executable, workspace, data) as server, server.enter() as observer:
        hit = next(entity for entity, monster_id in server.monsters(OUTSIDE).items() if monster_id == HYENA)
        # 보고 있는 플레이어는 이 몬스터의 인식 범위 밖에 있다. 안쪽 무리가 누구를 쫓는지는 보지 않는다.
        observer.walk((0, -1000))
        with server.enter() as shooter:
            shooter.shoot(hit)
            server.wait(lambda: hit in server.targets(), 'the monster chases the attacker')
            # 723 cm를 걷는 데 1.8초가 걸린다. 행동 간격이 지나고 아직 걷는 중일 때 대상이 사라진다.
            time.sleep(1)
        server.wait(lambda: hit in server.idles(), 'the monster goes idle when its target leaves')
        at = observer.settle([hit])[hit]
        track = observer.tracks[hit]
        assert track.stops == [at] and len(track.segments) == 1, track
        assert distance_to_path(at, track.segments[0]) < 1 and 200 < at[1] < OUTSIDE[2] - 200, track
        assert hit not in {monster for _, monster, *_ in server.monster_arrivals()}
    print(f'PASS: {executable.parent.parent.name}: a monster stops on its way when the target leaves')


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


def write_wall(data):
    """Split the field with a thin wall. Three rooms: left of the wall, the gap above it, right of it."""
    low, high = -5000, 5000
    rooms = ((low, low, WALL_LEFT, high), (WALL_LEFT, WALL_TOP, WALL_RIGHT, high), (WALL_RIGHT, low, high, high))
    vertices = [value for left, bottom, right, top in rooms for value in (left, bottom, right, bottom, right, top, left, top)]
    # Layout: MMOExportNavMeshCommandlet.h. 폴리곤을 나가는 쪽에서 볼 때 링크의 시작이 오른쪽, 끝이 왼쪽이다.
    polygons = [4, 0, 1, 2, 3, 1, 1, WALL_LEFT, WALL_TOP, WALL_LEFT, high,
                4, 4, 5, 6, 7, 2, 2, WALL_RIGHT, WALL_TOP, WALL_RIGHT, high, 0, WALL_LEFT, high, WALL_LEFT, WALL_TOP,
                4, 8, 9, 10, 11, 1, 1, WALL_RIGHT, high, WALL_RIGHT, WALL_TOP]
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
        for monster, at in standing.items():
            # 걷는 중에 시야에 들어왔으므로 스폰에 목적지가 실려 온다. 그 뒤의 이동까지 따라가면 서 있는 자리가 같다.
            (position, destination), = ahead.tracks[monster].spawns
            assert destination is not None and destination[0] < position[0], ahead.tracks[monster]
            assert ahead.tracks[monster].position == at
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


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-monster-ai-') as temp:
        workspace = Path(temp)

        def create(name, spawners, sector_size_cm=SECTOR_SIZE_CM, **options):
            return create_fixture(workspace / name, spawners, sector_size_cm, monsters_act=True, **options)

        detect = create('detect', (INSIDE, OUTSIDE), skills=(SHOT_ROW,))
        away = create('away', (AWAY,))
        scenarios = [
            (run_detect, detect),
            (run_lost, detect),
            (run_retarget, create('retarget', (EAST, WEST))),
            (run_walk, away),
            (run_spread, create('spread', PACK)),
            (run_meet, create('meet', (OUTSIDE,), skills=(SHOT_ROW,), global_values={MONSTER_ACTION_INTERVAL_KEY: 10000})),
            (run_wall, write_wall(create('wall', (AWAY,)))),
            (run_corner, write_wall(create('corner', (BEHIND_WALL,), CORNER_SECTOR_SIZE_CM, skills=(SHOT_ROW,)))),
            (run_sectors, create('sectors', (EAST,), NARROW_SECTOR_SIZE_CM)),
            (run_cap, create('cap', CAPPED, global_values={MAX_MONSTER_ACTIONS_KEY: 1})),
            (run_pick, create('pick', PICKS)),
        ]
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for scenario, data in scenarios:
                scenario(executable, workspace / f'{configuration}-{scenario.__name__}', data)
