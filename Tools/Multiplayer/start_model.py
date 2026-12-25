"""Independent protocol 20 control vectors. Packet length on the RPC is an additional uint16."""
import hashlib
import struct
from pathlib import Path

PROTOCOL, FORMAT = 30, 7
HEADER = struct.Struct('<BB4IIIHI')


def text(value):
    raw = value.encode('utf8')
    return struct.pack('<H', len(raw)) + raw


def packet(kind, body):
    assert 0 < kind <= 46 and len(body) <= 768
    return HEADER.pack(kind, 1, 1, 2, 3, 4, 1, 1, len(body), 1) + body


def vectors():
    pack = struct.pack
    manifest = hashlib.sha256(text('unit')).hexdigest().upper()
    common = text('map') + text('pkg') + text('setup')
    ready = pack('<II', PROTOCOL, FORMAT) + common + pack('<III', 2, 3, 1) + text(manifest)
    ready += pack('<I', 1) + text('') + pack('<6I', 1, 1, 12, 1000, 500, 15)
    proposal = pack('<IQII', 1, 3000000, 0, 1) + text(hashlib.sha256(ready).hexdigest().upper())
    prepare = bytes([0]) + text('map') + text('setup') + pack('<I', 7) + text('pkg') + pack('<II', 1, 1) + text(manifest)
    probe = pack('<IQ', 7, 1000000)
    abort = pack('<I', 1) + text('Protocol') + text(str(PROTOCOL)) + text(str(PROTOCOL - 1))
    rows = [(1, 1, 1, 1, 1, 1), (2, 1, 1, 2, 2, 2), (3, 2, 2, 255, 3, 0)]
    shared = pack('<IBB', 1, 7, 3) + b''.join(pack('<BBBBBI', *row) for row in rows)
    receipt = text(hashlib.sha256(shared).hexdigest().upper())
    for kind, body in enumerate([prepare, pack('<II', 0, 1) + text('unit'), probe,
                                 probe + pack('<QQ', 1001000, 1001001), ready, proposal,
                                 proposal, proposal, proposal, abort, pack('<IIQII', 1, 200, 190, 1000, 12),
                                 proposal, shared + bytes([2]), receipt + bytes([2]), proposal, b''], 1):
        yield packet(kind, body).hex().upper()


    yield packet(44, pack('<I', 7)).hex().upper()
    yield packet(45, pack('<IB', 2, 1)).hex().upper()
    yield packet(46, bytes([2])).hex().upper()


if __name__ == '__main__':
    data = list(vectors())
    assert HEADER.size == 32
    assert data == Path(__file__).with_name('start_known_bytes.txt').read_text().splitlines()
    print('19 control vectors passed')
