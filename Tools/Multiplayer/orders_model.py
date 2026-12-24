"""Independent S4 payload model. Link and W discriminators are assigned by the shared writer."""
import hashlib
import pathlib
import re
import struct
import unittest

HEADER = struct.Struct("<BBHBBHHIHH")
ADDRESS = struct.Struct("<QIII")
POINT = struct.Struct("<iii")
PART = struct.Struct("<IHHI32s")
RECEIPT = struct.Struct("<IIIIHHBBH")
PIECE = struct.Struct("<BBhhhHbbHH")
ABILITIES = (0, 9, 24, 41, 26, 27, 33, 37, 52, 55, 25, 58, 30, 48, 49, 42,
             43, 44, 21, 10, 56, 57, 54, 19, 61, 34, 6, 16, 8, 59, 60, 29,
             47, 46, 17, 5, 32, 57, 20, 23, 22, 40, 36, 50, 51, 21, 33, 45,
             18)
MASKS = (7, 7, 1, 0, 0, 0, 8, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32)
MOVE = "0000010000000000000000000000010000000800000000000000010000000100000001000000ffffffff02000000030000000040"
DIGEST = "a506e2de0a84ef3b016a0e55990e5c8e056fbcbdd973a861ba176620782b7aee"
SLICE = 768 - PART.size


def require(condition):
    if not condition:
        raise ValueError("invalid payload")


def address(key):
    return ADDRESS.pack(key, 1, 1, 1)


def example(command, kind=0, flags=0, sources=1):
    count = 0 if command in (11, 21) else sources
    anchors = 2 if command in (15, 16) else int(bool(flags & 32))
    data = HEADER.pack(command, kind, flags, ABILITIES[kind], int(command in (4, 13)),
                       0, 0, int(17 <= command <= 20), count, anchors)
    data += b"".join(address(8 + 4*i) for i in range(count))
    if 35 <= kind <= 46:
        data += address(4*(count+2))
    if has_point(command, kind):
        data += POINT.pack(-1, 2, 3) + struct.pack("<H", 16384)
    return data + POINT.pack(1, 2, 3)*anchors


def has_point(command, kind):
    return command in (0, 1, 10, 14, 17, 18, 21) or 25 <= kind <= 34 or kind >= 47


def decode(data):
    require(HEADER.size <= len(data) <= 65536)
    cmd, kind, flags, ability, sub, comp, opt, rev, count, anchors = HEADER.unpack_from(data)
    require(cmd < len(MASKS) and kind < len(ABILITIES) and (cmd == 2) == bool(kind))
    require(flags & ~MASKS[cmd] == 0 and ability == ABILITIES[kind])
    require(1 <= count <= 512 if cmd < 7 else count == int(cmd not in (11, 21)))
    require(not comp or cmd in (7, 8, 9, 10, 13, 14, 15, 16))
    require(not opt or cmd in (7, 8, 9, 12, 13, 14, 17, 18))
    window = cmd < 2 and sub == 4
    require(not rev or 17 <= cmd <= 20 or window)
    if window:
        require(rev and flags == 1 and not anchors and data[-14:] == bytes(14))
    require(not sub or cmd in (0, 1, 4, 5, 6, 10, 11, 13, 14, 16, 17, 18, 21)
            or 12 <= kind <= 17 or 31 <= kind <= 33 or kind in (20, 22, 28, 29, 34, 44, 47))
    require(kind not in (28, 29) or sub <= 3)
    require(kind != 34 or sub <= 1)
    require(cmd != 4 or 1 <= sub <= 2)
    require(cmd != 5 or sub <= 5)
    require(cmd != 10 or sub <= 6)
    require(cmd != 13 or 1 <= sub <= 9)
    if cmd in (15, 16):
        require(2 <= anchors <= 256 and sub <= 1)
    elif cmd < 2:
        require(window or (sub <= 3 and anchors <= 1))
    else:
        require(anchors == int(bool(flags & 32)))
    targets = int(35 <= kind <= 46 or (cmd == 10 and bool(sub)))
    require(len(data) == HEADER.size + ADDRESS.size*(count+targets) + 14*has_point(cmd, kind) + 12*anchors)
    seen = set()
    for i in range(count + targets):
        key, incarnation, owner, capability = ADDRESS.unpack_from(data, HEADER.size + ADDRESS.size*i)
        require(key >= 4 and key != 4 and incarnation and owner and capability)
        require(key % 4 < 2 or key >> 2 <= 0xffffffff)
        if 17 <= cmd <= 20:
            require(rev == capability)
        if i < count:
            require(key % 4 != 1 and key not in seen)
            seen.add(key)
    return cmd, kind, flags


def parts(data, request=1):
    require(0 < request < 0xffffffff and 0 < len(data) <= 65536)
    digest = hashlib.sha256(data).digest()
    count = (len(data)+SLICE-1)//SLICE
    return [PART.pack(request, index, count, len(data), digest) + data[index*SLICE:(index+1)*SLICE]
            for index in range(count)]


def assemble(packets):
    require(packets and len(packets[0]) >= PART.size)
    request, _, count, total, digest = PART.unpack_from(packets[0])
    require(0 < request < 0xffffffff and 0 < total <= 65536)
    require(len(packets) == count == (total+SLICE-1)//SLICE)
    for index, packet in enumerate(packets):
        require(len(packet) == PART.size + min(SLICE, total-index*SLICE))
        require(PART.unpack_from(packet) == (request, index, count, total, digest))
    data = b"".join(packet[PART.size:] for packet in packets)
    require(hashlib.sha256(data).digest() == digest)
    return decode(data)


def query(data, received):
    require(len(data) == 4)
    request, = struct.unpack("<I", data)
    require(0 < request <= received < 0xffffffff)
    return request


def line_blocks(points):
    require(0 < len(points) <= 512)
    first = 0
    while first < len(points):
        origin = points[first]
        body = b""
        for point in points[first:first+38]:
            delta = [a-b for a, b in zip(point, origin)]
            if any(not -32768 <= n <= 32767 for n in delta):
                break
            body += PIECE.pack(0, 0, *delta, 0, 0, 0, 1000, 0)
        # RuntimeActor LinePart discriminator with empty optional state flags.
        count = len(body)//16
        yield (struct.pack("<BIIHHBI", 7, 1, 1, len(points), first, 11, 1) + POINT.pack(*origin)
               + bytes(15) + bytes((count, 0)) + body)
        first += count


class Model(unittest.TestCase):
    def test_pawn_layout(self):
        self.assertEqual((address(8) + bytes([2])).hex(), "080000000000000001000000010000000100000002")

    def test_known(self):
        self.assertEqual(address(8).hex(), "0800000000000000010000000100000001000000")
        self.assertEqual(example(0, flags=1).hex(), MOVE)
        self.assertEqual(parts(bytes.fromhex(MOVE))[0].hex(), "010000000000010034000000"+DIGEST+MOVE)
        receipt = RECEIPT.pack(1, 2, 3, 0, 0, 1, 1, 11, 2) + bytes((0, 1))
        self.assertEqual(receipt.hex(), "0100000002000000030000000000000000000100010b02000001")
        self.assertEqual((struct.pack("<I", 1)+receipt).hex(), "01000000"+receipt.hex())
        self.assertEqual(query(bytes.fromhex("01000000"), 1), 1)
        self.assertEqual(next(line_blocks([(1, 2, 3)])).hex(),
                         "070100000001000000010000000b01000000010000000200000003000000"
                         + "00"*15+"0100"+"00"*12+"e8030000")

    def test_coverage(self):
        header = (pathlib.Path(__file__).resolve().parents[2] /
                  "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h").read_text(encoding="utf-8")
        for name, entries in (("ERTSPlayerCommandType", MASKS), ("ERTSUnitOrderKind", ABILITIES)):
            body = header.split("enum class "+name)[1].split("{")[1].split("}")[0]
            self.assertEqual(len(re.findall(r"^\s*\w+\s*,?\s*$", body, re.M)), len(entries))
        for cmd, mask in enumerate(MASKS):
            for kind in (range(1, len(ABILITIES)) if cmd == 2 else [0]):
                for flags in range(mask+1):
                    if flags & ~mask:
                        continue
                    data = example(cmd, kind, flags)
                    self.assertEqual(assemble(parts(data)), (cmd, kind, flags))
                    for invalid in [data+b"price", *(data[:n] for n in range(len(data)))]:
                        self.assertRaises(ValueError, decode, invalid)

    def test_formation_and_facing(self):
        for kind, maximum in [(28, 3), (29, 3), (34, 1)]:
            data = bytearray(example(2, kind, sources=2))
            data[5] = maximum
            self.assertEqual(decode(bytes(data)), (2, kind, 0))
            data[5] += 1
            self.assertRaises(ValueError, decode, bytes(data))

    def test_hostile(self):
        data = example(0, sources=512)
        packets = parts(data)
        for group in [packets[::-1], packets[:-1], [packets[0]]*len(packets), [b""],
                      [packets[0][:-1]]+packets[1:], [bytes(768)]+packets[1:]]:
            self.assertRaises(ValueError, assemble, group)
        for offset in (0, 1, 2, 4, 5, 7, 9, 12, 15, 17):
            self.assertRaises(ValueError, assemble, parts(data[:offset]+b"\xff"+data[offset+1:]))
        self.assertRaises(ValueError, decode, data[:38]+data[18:38]+data[58:])
        self.assertRaises(ValueError, decode, example(0, sources=513))
        self.assertRaises(ValueError, parts, data, 0xffffffff)
        self.assertRaises(ValueError, parts, bytes(65537))
        for bad in [b"", bytes(4), bytes(5), struct.pack("<I", 2), bytes([255])*4]:
            self.assertRaises(ValueError, query, bad, 1)

    def test_windows(self):
        for command in (0, 1):
            packet = HEADER.pack(command, 0, 1, 0, 4, 0, 0, 0x12345678, 1, 0) + address(8) + bytes(14)
            self.assertEqual(decode(packet), (command, 0, 1))
            self.assertRaises(ValueError, decode, packet[:10] + bytes(4) + packet[14:])
            self.assertRaises(ValueError, decode, packet[:-1] + bytes([1]))
        self.assertEqual(struct.pack('<IH', 0x12345678, 3).hex(), '785634120300')
        self.assertEqual(struct.pack('<IH', 0, 0), bytes(6))

    def test_lines(self):
        for size in (1, 38, 39, 512):
            blocks = list(line_blocks([(i*100, 0, 0) for i in range(size)]))
            self.assertEqual(len(blocks), (size+37)//38)
            self.assertEqual(sum(block[45] for block in blocks), size)
        self.assertEqual(len(list(line_blocks([(0, 0, 0), (32768, 0, 0)]))), 2)


if __name__ == "__main__":
    unittest.main()
