"""Net-mode frames for the GameServer tests: the same checksum and encoding as NetworkCommonLib CEncryption (PacketCodec.h).

Header: code(uint8) length(uint16) random_key(uint8) checksum(uint8). The checksum byte and the body are encoded together.
"""
import struct

PACKET_CODE = 0x77
# Common/Packet/Game/Custom/GameProtocol.h의 Game::kPacketKey와 같은 값이다.
PACKET_KEY = 0x5d
RANDOM_KEY = 0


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


def read_frame(peer):
    """Read one frame, check the code and checksum, and return the decoded body."""
    code, size, random_key = struct.unpack('<BHB', read_exact(peer, 4))
    assert code == PACKET_CODE
    data = read_exact(peer, size + 1)
    prev_plain = prev_encoded = 0
    for i, byte in enumerate(data):
        plain = byte ^ ((prev_encoded + PACKET_KEY + 1 + i) & 0xFF)
        data[i] = plain ^ ((prev_plain + random_key + 1 + i) & 0xFF)
        prev_encoded, prev_plain = byte, plain
    assert data[0] == sum(data[1:]) & 0xFF, 'checksum mismatch'
    return bytes(data[1:])
