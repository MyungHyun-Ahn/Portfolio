"""Net-mode frames for the GameServer tests: the same checksum and encoding as NetworkCommonLib CEncryption (PacketCodec.h).

Header: code(uint8) length(uint16) random_key(uint8) checksum(uint8). The checksum byte and the body are encoded together.
"""
import struct
import weakref

PACKET_CODE = 0x77
# Common/Packet/Game/Custom/GameProtocol.h의 Game::kPacketKey와 같은 값이다.
PACKET_KEY = 0x5d
RANDOM_KEY = 0
RES_WORLD_MOVE_COMPLETION = 6
NOTI_SPAWN, NOTI_DESPAWN, NOTI_MOVE_START = 7, 8, 11
NOTI_SPAWN_LIST, NOTI_DESPAWN_LIST, NOTI_MOVE_START_LIST = 21, 22, 23
# 객체 종류(EObjectType)별로 공통 필드 26바이트 뒤에 붙는 길이다. 캐릭터(1)는 닉네임 길이에 따라 다르다.
SPAWN_COMMON_BYTES = 26
SPAWN_EXTRA_BYTES = {2: 12, 3: 20, 4: 12}
# 목록에서 풀어 놓고 아직 읽지 않은 통지.
_pending = weakref.WeakKeyDictionary()
# 완료 응답으로 받은 내 객체 ID. 이동 시작 목록은 요청자도 함께 받으므로 클라이언트처럼 자기 이동을 건너뛸 때 쓴다.
_self_entities = weakref.WeakKeyDictionary()


def encode_frame(body):
    data = bytearray([sum(body) & 0xFF]) + body
    plain = encoded = 0
    for i, byte in enumerate(data):
        plain = byte ^ ((plain + RANDOM_KEY + 1 + i) & 0xFF)
        encoded = plain ^ ((encoded + PACKET_KEY + 1 + i) & 0xFF)
        data[i] = encoded
    return struct.pack('<BHB', PACKET_CODE, len(body), RANDOM_KEY) + bytes(data)


def read_exact(peer, size):
    data = bytearray()
    while len(data) < size:
        block = peer.recv(size - len(data))
        if not block:
            raise EOFError('GameServer closed the connection')
        data.extend(block)
    return data


def split_list(body):
    """Split a list notification into the single bodies (NotiSpawn, NotiDespawn, NotiMoveStart) it carries, in order."""
    opcode, count = struct.unpack_from('<HH', body)
    assert count > 0, 'an empty list is never sent'
    bodies = []
    offset = 4
    for _ in range(count):
        if opcode == NOTI_DESPAWN_LIST:
            single, size = NOTI_DESPAWN, 8
        elif opcode == NOTI_MOVE_START_LIST:
            single, size = NOTI_MOVE_START, 24
        else:
            single, size = NOTI_SPAWN, SPAWN_COMMON_BYTES
            if body[offset] == 1:
                size += 4 + 2 * struct.unpack_from('<I', body, offset + SPAWN_COMMON_BYTES)[0]
            else:
                size += SPAWN_EXTRA_BYTES[body[offset]]
        bodies.append(struct.pack('<H', single) + body[offset:offset + size])
        offset += size
    assert offset == len(body), 'a list carries exactly its elements'
    return bodies


def has_pending(peer):
    """Whether notifications of an already received list are still unread. Silence checks must look here before the socket."""
    return bool(_pending.get(peer))


def read_frame(peer):
    """Read one packet body. A list notification is returned as the single notifications it carries, one per call.

    The peer's own moves are skipped, as the client does.
    """
    while not has_pending(peer):
        body = read_raw_frame(peer)
        opcode = struct.unpack_from('<H', body)[0]
        if opcode == RES_WORLD_MOVE_COMPLETION:
            _self_entities[peer] = struct.unpack_from('<Q', body, 3)[0]
        if opcode not in (NOTI_SPAWN_LIST, NOTI_DESPAWN_LIST, NOTI_MOVE_START_LIST):
            return body
        _pending[peer] = [single for single in split_list(body)
                          if opcode != NOTI_MOVE_START_LIST or struct.unpack_from('<Q', single, 2)[0] != _self_entities.get(peer)]
    return _pending[peer].pop(0)


def read_raw_frame(peer):
    """Read one frame, check the code and checksum, and return the decoded body.

    TimeoutError means that no frame started. A frame that stops in the middle is a failure, not silence.
    """
    assert not has_pending(peer), 'the previous list has unread notifications'
    header = read_exact(peer, 1)
    try:
        header += read_exact(peer, 3)
        code, size, random_key = struct.unpack('<BHB', header)
        assert code == PACKET_CODE
        data = read_exact(peer, size + 1)
    except TimeoutError as error:
        raise AssertionError('a frame stopped in the middle') from error
    prev_plain = prev_encoded = 0
    for i, byte in enumerate(data):
        plain = byte ^ ((prev_encoded + PACKET_KEY + 1 + i) & 0xFF)
        data[i] = plain ^ ((prev_plain + random_key + 1 + i) & 0xFF)
        prev_encoded, prev_plain = byte, plain
    assert data[0] == sum(data[1:]) & 0xFF, 'checksum mismatch'
    return bytes(data[1:])
