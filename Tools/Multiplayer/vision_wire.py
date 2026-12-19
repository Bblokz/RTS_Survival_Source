"""S6 payload model. The link header and message IDs belong to the shared integration."""
from struct import Struct, error

COMMON = Struct('<QIIQQB')
VISION = Struct('<IBIH')
POINT = Struct('<ii')
GEOMETRY = Struct('<iiiH')
COUNT = Struct('<I')
SIDE = 256
HISTORY = SIDE * SIDE // 8
MAP = (7 << 2) | 3
GOLDEN = (
    '011f0000000000000002000000030000000400000000000000050000000000000001',
    '011f00000000000000020000000300000004000000000000000500000000000000010000000002a00f00008403',
    '010000000000000000020000000300000004000000000000000500000000000000010200000002a00f00008403f6ffffff14000000',
)


def encode(row, mine):
    body = COMMON.pack(*row[:6])
    if not mine:
        body += VISION.pack(*row[6:10])
        if not row[0]:
            body += POINT.pack(*row[10:])
    return body


def decode(data, mine, host=False, reliable=True):
    if host or not reliable or not data or not 1 <= data[0] <= 14:
        raise ValueError('direction, delivery or count')
    offset, result, keys = 1, [], set()

    def take(layout):
        nonlocal offset
        try:
            values = layout.unpack_from(data, offset)
        except error as exc:
            raise ValueError('short') from exc
        offset += layout.size
        return values

    for _ in range(data[0]):
        row = take(COMMON)
        address, life, rev, stamp, expiry, state = row
        kind, ident = address & 3, address >> 2
        if not life or not rev or state > 2 or (expiry and (state != 1 or expiry <= stamp)):
            raise ValueError('invalid state')
        if address and ((kind == 0 and ident < 2) or (kind == 1 and not 32 <= ident < 2**28)
                        or (kind >= 2 and not 0 < ident < 2**32)):
            raise ValueError('identity')
        reveal = 0
        if not mine:
            row += take(VISION)
            reveal, owner, radius, modifier = row[6:]
            if owner not in (1, 2, 3) or radius > 1000000 or (reveal and not radius) or not 1 <= modifier <= 1000:
                raise ValueError('invalid vision')
            if not address:
                row += take(POINT)
        key = (address, life, reveal)
        if key in keys or (not address and life != reveal):
            raise ValueError('duplicate or null')
        keys.add(key)
        result.append(row)
    if offset != len(data):
        raise ValueError('trailing')
    return result


def snapshot_test():
    header = GEOMETRY.pack(-100, 0, 25600, SIDE)
    assert header.hex() == '9cffffff00000000006400000001'
    explored = bytes([1]) + bytes(HISTORY - 2) + bytes([128])
    reveal, source, mine = (bytes.fromhex(GOLDEN[i])[1:] for i in (2, 1, 0))
    data = header + explored + COUNT.pack(2) + reveal + source + COUNT.pack(1) + mine
    assert len(data) == 8343

    def restore(packet):
        if packet[:len(header)] != header:
            raise ValueError('geometry')
        offset = len(header) + HISTORY
        identities = set()
        for private in (False, True):
            count, = COUNT.unpack_from(packet, offset)
            offset += COUNT.size
            if count > 16384:
                raise ValueError('size')
            last = (0, 0)
            for _ in range(count):
                address = COMMON.unpack_from(packet, offset)[0]
                size = COMMON.size + (0 if private else VISION.size + (0 if address else POINT.size))
                row, = decode(bytes([1]) + packet[offset:offset+size], private)
                key = (address, 0 if private else row[6])
                if key <= last or row[3] > 4 or row[5] == 2 or (row[4] and row[4] <= 4):
                    raise ValueError('order or lifetime')
                if private and row[:2] not in identities:
                    raise ValueError('missing source')
                if not private and not row[6]:
                    identities.add(row[:2])
                last = key
                offset += size
        if offset != len(packet):
            raise ValueError('trailing')
        return packet[len(header):len(header)+HISTORY]

    assert restore(data) == explored
    for bad in (data[:-1], data + b'x', data[1:], data.replace(source, reveal),
                data[:len(header)+HISTORY] + COUNT.pack(16385), data.replace(reveal + source, source + reveal)):
        try:
            restore(bad)
        except (ValueError, error):
            continue
        raise AssertionError('snapshot accepted')


def self_test():
    snapshot_test()
    for index, hex_bytes in enumerate(GOLDEN):
        mine = index == 0
        common = (MAP, 2, 3, 4, 5, 1)
        sample = (common, common + (0, 2, 4000, 900),
                  (0, 2, 3, 4, 5, 1, 2, 2, 4000, 900, -10, 20))[index]
        data = bytes.fromhex(hex_bytes)
        assert data == bytes([1]) + encode(sample, mine)
        assert decode(data, mine) == [sample]
        invalid = [data[:size] for size in range(len(data))]
        invalid += [data + b'x', bytes([2]) + data[1:] * 2, bytes([15]) + data[1:] * 15]
        fields = [(1, 0), (2, 0), (5, 3), (4, 4), (0, 4), (0, 1)]
        if not mine:
            fields += [(7, 222), (8, 1000001), (9, 0)]
        for field, value in fields:
            invalid.append(bytes([1]) + encode(sample[:field] + (value,) + sample[field + 1:], mine))
        for packet, host, reliable in [(p, False, True) for p in invalid] + [(data, True, True), (data, False, False)]:
            try:
                decode(packet, mine, host, reliable)
            except ValueError:
                continue
            raise AssertionError(packet.hex())
    print('Vision wire passed golden and hostile inputs')


if __name__ == '__main__':
    self_test()
