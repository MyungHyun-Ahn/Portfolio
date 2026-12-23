"""UE map-to-map move over one TCP connection: a rejected request keeps the town, an accepted one opens the field level.

Run from the checkout after building MMO_ClientEditor (UE_EDITOR may override the exe).
"""
import socket
import struct
import subprocess
import tempfile
from pathlib import Path

from WorldEntryWire import ROOT, command, frame, send, wait_log

TOWN = (1, 9000000001, 9000000055, 0, 0)
FIELD = (2, 9000000002, 9000000056, 100, -100)


def run():
    assert __debug__
    out = ROOT / 'Build/Tests/MapMoveWire'
    out.mkdir(parents=True, exist_ok=True)
    log = Path(tempfile.mkdtemp(prefix='run-', dir=out)) / 'UE.log'
    print('UE evidence:', log, flush=True)
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(90)
        cmd = command(listener, log)
        cmd[cmd.index('-ExecCmds=MMO.Test.WorldEntry')] += ',MMO.Test.MapMove'
        cmd[cmd.index('-seconds=8')] = '-seconds=16'
        cmd.extend(['-MapMoveWire', '-WatchMapArea'])
        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        try:
            conn, _ = listener.accept()
            with conn:
                conn.settimeout(45)
                login = frame(conn)
                assert login[:2] == b'\x01\x00', login.hex()
                send(conn, 'HBQI', 2, 0, 23, TOWN[0])
                for map_id, instance, entity, x_cm, y_cm in (TOWN, FIELD):
                    # 승인하면 UE가 그 맵의 레벨을 열고, 레벨이 준비된 뒤에 완료 요청을 보낸다.
                    assert frame(conn) == struct.pack('<HIQ', 3, map_id, 0)
                    send(conn, 'HBIQ', 4, 0, map_id, instance)
                    assert frame(conn) == struct.pack('<H', 5)
                    send(conn, 'HBQii', 6, 0, entity, x_cm, y_cm)
                    wait_log(log, rf'event=self_spawned id={entity} x={x_cm} y={y_cm}')
                    if map_id == FIELD[0]:
                        # 필드의 몬스터: 표에 있는 우두머리는 표시하고, 표에 없는 ID는 표시하지 않는다. 퇴장하면 지운다.
                        send(conn, 'HBQiiBiiIII', 7, 2, 9100000001, 400, -100, 0, 0, 0, 2, 150, 150)
                        send(conn, 'HBQiiBiiIII', 7, 2, 9100000002, 500, -100, 0, 0, 0, 99, 1, 1)
                        wait_log(log, r'event=nearby_monster_spawned id=9100000001 monster_id=2 x_cm=400 y_cm=-100 mesh=[01] scale_percent=\d+ ')
                        wait_log(log, r'event=nearby_monster_unknown id=9100000002 monster_id=99 ')
                        send(conn, 'HQ', 8, 9100000001)
                        wait_log(log, r'event=nearby_monster_despawned id=9100000001 ')
                    if map_id == TOWN[0]:
                        # 없는 맵으로의 요청은 거절한다. UE는 마을에 그대로 있고, 다음 프레임은 필드로의 요청이다.
                        send(conn, 'HBQiiBiiQIii', 7, 3, 700, -240, 95, 0, 0, 0, 999, 4, -240, 95)
                        assert frame(conn) == struct.pack('<HIQ', 3, 9, 0)
                        send(conn, 'HBIQ', 4, 1, 0, 0)
                        wait_log(log, r'event=world_move_rejected map=9 ')
            assert proc.wait(timeout=60) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    assert text.count('event=world_move_requested map=9 ') == 1 and text.count('event=world_move_requested map=2 ') == 1, text[-3000:]
    assert text.count('event=world_move_rejected') == 1
    assert 'event=world_travel_requested map=1 instance=9000000001 package=/Game/Maps/Lvl_FlatTest' in text
    assert 'event=world_travel_requested map=2 instance=9000000002 package=/Game/Maps/Lvl_HyenaForest' in text
    assert text.count('event=world_ready') == 2 and 'submitted=0' not in text
    assert 'event=world_package_missing' not in text and 'event=world_level_missing' not in text
    # 마을의 본인 캐릭터는 필드로 떠날 때 한 번 정리되고, 필드에서 새 ID로 다시 만들어진다.
    assert 'event=map_move_wire step=2 area_alive=1' in text and 'event=map_area_cleared alive=0' in text
    assert text.count('event=self_spawned') == 2
    assert text.count('event=nearby_monster_spawned') == 1
    print('PASS: rejected map move stays in the town level, accepted move opens the field level, completes entry and shows a monster')


if __name__ == '__main__':
    run()
