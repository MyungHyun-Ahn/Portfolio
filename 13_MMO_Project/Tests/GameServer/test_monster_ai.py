"""Exercise the monster AI: which player a monster chases, which skill it picks, and the cap on actions per frame.

A monster sends nothing when it picks a target, so the tests read the server log.
"""
import contextlib
import datetime
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from net_frame import RES_WORLD_MOVE_COMPLETION, read_frame
from test_login import ROOT, completion_frame, connect, read_login, send_login, world_move_frame
from test_monster_spawner import create_fixture, wait_spawn_logs, write_config
from test_movement import move_start_frame, skill_frame, wait_arrival

FIELD_MAP_ID = 2
SPAWN = (0, 0)
# 실제 Map 표와 같은 섹터 크기다. 아래 좌표는 모두 입장 좌표의 시야 안이라, 플레이어가 있으면 몬스터가 활성이다.
SECTOR_SIZE_CM = 2000
HYENA = 1
ALPHA = 2
# 스포너 하나의 구성: 하이에나 3 + 우두머리 1. 반경이 0이라 모두 스포너의 좌표에 선다.
GROUP_SIZE = 4
BITE = 100001
CLAW = 100002
# GlobalKey: 한 프레임에 행동할 수 있는 몬스터 수. 행동 간격은 실제 값(500 ms)을 쓴다.
MAX_ACTIONS_KEY = 4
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
# 행동 수 제한: 16마리. 비중: 우두머리 40마리라 한 스킬만 뽑힐 확률은 0.7^40(백만분의 1 아래)이다.
CAPPED = tuple((200821 + index, 300, 0, 0) for index in range(4))
PICKS = tuple((200831 + index, 300, 0, 0) for index in range(40))


class Server:
    """A running server with one field channel. Players are identified by their NetEntityId."""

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
        return peer

    def complete(self, peer):
        """Finish the entry at the spawn position and return the NetEntityId of the player."""
        peer.sendall(completion_frame())
        while True:
            body = read_frame(peer)
            if struct.unpack_from('<H', body)[0] == RES_WORLD_MOVE_COMPLETION:
                result, entity = struct.unpack_from('<BQ', body, 2)
                assert result == 0
                return entity

    def enter(self):
        peer = self.load()
        return peer, self.complete(peer)

    def walk(self, peer, entity, target, origin=SPAWN):
        peer.sendall(move_start_frame(target, origin))
        wait_arrival(self.process, self.log_path, entity, target)

    def monsters(self, spawner):
        """NetEntityId -> MonsterId of the group of a spawner."""
        return {entity: monster_id for monster_id, entity, _, _ in
                wait_spawn_logs(self.process, self.log_path, spawner[0], GROUP_SIZE)}

    def log(self):
        return self.log_path.read_text(encoding='utf-8', errors='replace')

    def chases(self):
        """Every chase so far in order: (time in seconds, monster, target, skill)."""
        return [(datetime.datetime.fromisoformat(at).timestamp(), int(monster), int(target), int(skill))
                for at, monster, target, skill in re.findall(
                    r'\[(\d{4}-\d\d-\d\dT[\d:.]+)Z\].*event=monster_chase monster_id=\d+ net_entity_id=(\d+) target_id=(\d+)'
                    r' skill_id=(\d+) \|', self.log())]

    def targets(self):
        """The players each monster has chased, in order."""
        result = {}
        for _, monster, target, _ in self.chases():
            result.setdefault(monster, []).append(target)
        return result

    def idles(self):
        return {int(monster) for monster in re.findall(r'event=monster_idle monster_id=\d+ net_entity_id=(\d+) \|', self.log())}

    def wait(self, condition, reason, seconds=3):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if condition():
                return
            time.sleep(0.05)
        raise AssertionError(f'{reason}: chases {self.targets()}, idle {self.idles()}')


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
    with running(executable, workspace, data) as server:
        first, first_entity = server.enter()
        with first:
            inside, outside = server.monsters(INSIDE), server.monsters(OUTSIDE)
            server.wait(lambda: server.targets().keys() >= inside.keys(), 'a player at the edge of the range is detected')
            # 행동 간격이 두 번 지나도 범위 밖의 무리는 알아채지 못하고, 쫓고 있는 무리는 추적을 다시 시작하지 않는다.
            time.sleep(2 * ACTION_INTERVAL_SECONDS + 0.2)
            assert server.targets() == {monster: [first_entity] for monster in inside}, server.targets()

            def shoot(peer, target):
                peer.sendall(skill_frame(1, SHOT, target, (0, 0), []))

            # 범위 밖에서 맞은 몬스터만 때린 사람을 쫓는다. 같은 자리의 나머지 셋은 그대로다.
            hit = next(entity for entity, monster_id in outside.items() if monster_id == HYENA)
            shoot(first, hit)
            expected = {monster: [first_entity] for monster in (*inside, hit)}
            server.wait(lambda: server.targets() == expected, 'only the monster that was hit chases the attacker')

            # 쫓는 중에 다른 플레이어에게 맞아도 대상을 바꾸지 않는다.
            second, second_entity = server.enter()
            with second:
                shoot(second, hit)
                used = f'event=skill_used caster_id={second_entity} request_id=1 skill_id={SHOT} target_id={hit} hit_count=1 '
                server.wait(lambda: used in server.log(), 'the second player hits the monster')
                time.sleep(ACTION_INTERVAL_SECONDS + 0.2)
                assert server.targets() == expected, server.targets()
    print(f'PASS: {executable.parent.parent.name}: detect range with the body radius, chase after a hit, target kept')


def run_retarget(executable, workspace, data):
    """A monster that loses its target takes the nearest player in range, or waits where it is until one comes."""
    with running(executable, workspace, data) as server, contextlib.ExitStack() as peers:
        first, first_entity = server.enter()
        peers.enter_context(first)
        east, west = server.monsters(EAST), server.monsters(WEST)
        both = east.keys() | west.keys()
        server.wait(lambda: server.targets() == {monster: [first_entity] for monster in both}, 'every monster chases the only player')

        # 둘째는 동쪽 무리, 셋째는 서쪽 무리에 가깝다. 두 무리 모두 두 사람을 범위 안에 둔다. 넷째는 어느 무리에서도 범위 밖이다.
        others = []
        for position in ((300, 100), (-300, 100), (0, -1000)):
            peer, entity = server.enter()
            peers.enter_context(peer)
            server.walk(peer, entity, position)
            others.append((peer, entity))
        (second, second_entity), (third, third_entity), (fourth, fourth_entity) = others
        assert all(targets == [first_entity] for targets in server.targets().values()), 'a closer player does not take over the chase'

        first.close()
        expected = {**{monster: [first_entity, second_entity] for monster in east},
                    **{monster: [first_entity, third_entity] for monster in west}}
        server.wait(lambda: server.targets() == expected, 'each group turns to its nearest player')

        third.close()
        expected.update({monster: [first_entity, third_entity, second_entity] for monster in west})
        server.wait(lambda: server.targets() == expected, 'a farther player in range is still chased')
        assert not server.idles(), 'a monster that finds another player does not go idle'

        # 남은 넷째는 범위 밖이라 모두 대기로 돌아간다. 넷째가 보고 있으므로 섹터는 활성이다.
        second.close()
        server.wait(lambda: server.idles() == both, 'monsters go idle without a player in range')
        assert server.targets() == expected, server.targets()

        # 대기로 돌아간 몬스터도 다시 다가온 플레이어를 알아챈다.
        server.walk(fourth, fourth_entity, (0, -400), (0, -1000))
        expected = {monster: [*targets, fourth_entity] for monster, targets in expected.items()}
        server.wait(lambda: server.targets() == expected, 'an idle monster detects the next player')
    print(f'PASS: {executable.parent.parent.name}: nearest player after losing the target, idle without one, detected again')


def run_cap(executable, workspace, data):
    """With one action per frame, 16 waiting monsters take turns and every one of them gets its turn."""
    with running(executable, workspace, data) as server, server.load() as peer:
        monsters = [monster for spawner in CAPPED for monster in server.monsters(spawner)]
        # 첫 판단 시각(행동 간격 안의 무작위)이 모두 지나게 기다린다. 제한이 없으면 입장한 프레임에 16마리가 함께 판단한다.
        time.sleep(ACTION_INTERVAL_SECONDS + 0.2)
        assert not server.chases(), 'monsters without a viewer do not act'
        entity = server.complete(peer)
        # 추적을 시작한 몬스터도 다시 차례를 기다리므로, 오래 기다린 순서로 고르지 않으면 뒤의 몬스터에게 차례가 오지 않는다.
        server.wait(lambda: server.targets().keys() == set(monsters), 'every monster gets its turn')
        chases = server.chases()
        assert server.targets() == {monster: [entity] for monster in monsters}
        elapsed = chases[-1][0] - chases[0][0]
        assert elapsed > 0.5, f'16 turns take 15 frames of 50 ms, not {elapsed:.3f} s'
    print(f'PASS: {executable.parent.parent.name}: 16 monsters at one action per frame all acted within {elapsed:.2f} s')


def run_pick(executable, workspace, data):
    """Each monster picks among its own skills. The leader uses both of its skills."""
    with running(executable, workspace, data) as server:
        peer, _ = server.enter()
        with peer:
            monsters = {entity: monster_id for spawner in PICKS for entity, monster_id in server.monsters(spawner).items()}
            server.wait(lambda: server.targets().keys() == monsters.keys(), 'every monster chases')
            picked = {monster_id: [skill for _, monster, _, skill in server.chases() if monsters[monster] == monster_id]
                      for monster_id in (HYENA, ALPHA)}
            assert set(picked[HYENA]) == {BITE}, picked
            assert set(picked[ALPHA]) == {BITE, CLAW}, picked
    print(f'PASS: {executable.parent.parent.name}: hyenas always bite, {len(PICKS)} leaders picked claw '
          f'{picked[ALPHA].count(CLAW)} times')


if __name__ == '__main__':
    configurations = sys.argv[1:] or ['Debug', 'Release']
    with tempfile.TemporaryDirectory(prefix='game-server-monster-ai-') as temp:
        workspace = Path(temp)
        scenarios = [
            (run_detect, create_fixture(workspace / 'detect', (INSIDE, OUTSIDE), SECTOR_SIZE_CM, skills=(SHOT_ROW,))),
            (run_retarget, create_fixture(workspace / 'retarget', (EAST, WEST), SECTOR_SIZE_CM)),
            (run_cap, create_fixture(workspace / 'cap', CAPPED, SECTOR_SIZE_CM, global_values={MAX_ACTIONS_KEY: 1})),
            (run_pick, create_fixture(workspace / 'pick', PICKS, SECTOR_SIZE_CM)),
        ]
        for configuration in configurations:
            assert configuration in ('Debug', 'Release')
            executable = ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe'
            for scenario, data in scenarios:
                scenario(executable, workspace / f'{configuration}-{scenario.__name__}', data)
