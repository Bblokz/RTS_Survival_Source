"""S5 private payloads. Control kinds and generation framing belong to S1."""
import hashlib
import struct
import unittest

CHUNK = 760
BEGIN = struct.Struct('<IBIQIIH')
KEY = struct.Struct('<BQII')
VALUE = struct.Struct('<iiiiiQ')
TIMER = struct.Struct('<QIIIBIQ')
NOTICE = struct.Struct('<IBHiiQQ')
GOLDEN = '54730A3E8B23A48FB9A5FB39E4BDB83513CC7BD654272439B46AC5099F912EFB'
ROW = '0100000000000000000700000000000000017b000000f40100000000000000000000000000000000000000000000'


def change(key, value):
    body = KEY.pack(*key)
    if value is None:
        return body + bytes(1)
    state, timer = value
    return body + bytes([2 if timer else 1]) + VALUE.pack(*state) + (TIMER.pack(*timer) if timer else b'')


def digest(revision, stamp, rows):
    data = struct.pack('<BIQI', 2, revision, stamp, len(rows))
    data += b''.join(change(k, rows[k]) for k in sorted(rows))
    return hashlib.sha256(data).hexdigest().upper()


def reply(revision, checksum=None):
    data = struct.pack('<I', revision)
    if checksum is not None:
        data += struct.pack('<H', 64) + checksum.encode('ascii')
    return data


def chunks(revision, base, stamp, changes, rows):
    data = b''.join(change(k, changes[k]) for k in sorted(changes))
    parts = (len(data) + CHUNK - 1) // CHUNK
    yield BEGIN.pack(revision, 2, base, stamp, len(changes), len(data), parts)
    for index in range(parts):
        yield struct.pack('<IHH', revision, index, parts) + data[index*CHUNK:(index+1)*CHUNK]
    yield reply(revision, digest(revision, stamp, rows))


def accept(kind, data, revision, checksum, previous, baseline=False, sent=True):
    if not sent or not revision:
        return False
    if kind == 'Applied':
        return data == reply(revision, checksum)
    return kind == 'Need' and not baseline and data == reply(previous)


def apply(packets, previous, current):
    revision, owner, base, stamp, count, size, parts = BEGIN.unpack(packets[0])
    if owner != 2 or revision <= previous or (base and (base != previous or revision != base + 1)):
        raise ValueError('scope')
    if not 0 < count <= 16384 or not 18*count <= size <= 79*count:
        raise ValueError('count')
    if parts != (size+CHUNK-1)//CHUNK or len(packets) != parts+2:
        raise ValueError('parts')
    data = bytearray()
    for i, part in enumerate(packets[1:-1]):
        if part[:8] != struct.pack('<IHH', revision, i, parts) or len(part) != 8+min(CHUNK, size-i*CHUNK):
            raise ValueError('index')
        data.extend(part[8:])
    rows = current.copy() if base else {}
    pos, last = 0, ()
    for _ in range(count):
        key = KEY.unpack_from(data, pos)
        pos += KEY.size
        mode, pos = data[pos], pos+1
        if key <= last or not 1 <= key[0] <= 26 or mode > 2:
            raise ValueError('key')
        last = key
        if not mode:
            if not base or key not in rows:
                raise ValueError('unknown tombstone')
            del rows[key]
            continue
        value = VALUE.unpack_from(data, pos)
        pos += VALUE.size
        timer = None
        if mode == 2:
            timer = TIMER.unpack_from(data, pos)
            pos += TIMER.size
            start, duration, elapsed, rate, held, version, end = timer
            if not rate or not version or held > 1 or not duration or elapsed > duration:
                raise ValueError('timer')
            if end != (0 if held else start+((duration-elapsed)*1000+rate-1)//rate):
                raise ValueError('deadline')
        rows[key] = value, timer
    if pos != size or not 0 < len(rows) <= 8192 or packets[-1] != reply(revision, digest(revision, stamp, rows)):
        raise ValueError('digest')
    return rows


class TestOwner(unittest.TestCase):
    def test_bytes(self):
        rows = {(1, 0, 7, 0): ((123, 500, 0, 0, 0, 0), None)}
        packets = list(chunks(1, 0, 42, rows, rows))
        self.assertEqual(packets[0].hex(), '0100000002000000002a00000000000000010000002e0000000100')
        self.assertEqual(packets[1].hex(), '0100000000000100'+ROW)
        self.assertEqual(packets[2], bytes.fromhex('010000004000')+GOLDEN.encode())
        self.assertEqual(reply(1).hex(), '01000000')
        self.assertEqual(NOTICE.pack(1, 2, 3, -1, 5, 6, 7).hex(),
                         '01000000020300ffffffff0500000006000000000000000700000000000000')
        self.assertEqual(apply(packets, 0, {}), rows)

    def test_hostile(self):
        for kind, good in [('Applied', reply(2, GOLDEN)), ('Need', reply(1))]:
            check = lambda body, **kw: accept(kind, body, 2, GOLDEN, 1, **kw)
            self.assertTrue(check(good))
            self.assertFalse(check(good, sent=False))
            self.assertFalse(check(good+b'x'))
            for i in range(len(good)):
                self.assertFalse(check(good[:i]))
                self.assertFalse(check(good[:i]+bytes([good[i]^1])+good[i+1:]))
        self.assertFalse(accept('Need', reply(1), 2, GOLDEN, 1, baseline=True))
        self.assertFalse(accept('Rows', reply(1), 2, GOLDEN, 1))

    def test_requirements_and_pose(self):
        rows = {(14, 8, 513, 1): ((2, 1026, 3, 0, 7, 0x010003), None),
                (26, 8, 7, 1): ((-199, 98, 1, 32768, 0, 1), None)}
        self.assertEqual(apply(list(chunks(1, 0, 42, rows, rows)), 0, {}), rows)

    def test_atomic(self):
        rows = {(7, 999, i, 0): ((i, 1, 2, 3, 4, 5), (10, 100, 25, 1000, 0, 1, 85)) for i in range(32)}
        packets = list(chunks(1, 0, 42, rows, rows))
        self.assertEqual(apply(packets, 0, {}), rows)
        for i, p in enumerate(packets):
            for bad in (p[:-1], p+b'x', bytes(len(p)), p[:4]+b'\xff'+p[5:]):
                with self.assertRaises((ValueError, struct.error, IndexError)):
                    apply(packets[:i]+[bad]+packets[i+1:], 0, {})
        key = min(rows)
        after = rows.copy()
        del after[key]
        delta = list(chunks(2, 1, 60, {key: None}, after))
        self.assertEqual(apply(delta, 1, rows), after)
        self.assertIn(key, rows)
        with self.assertRaises(ValueError):
            apply(delta, 0, rows)


if __name__ == '__main__':
    unittest.main()
