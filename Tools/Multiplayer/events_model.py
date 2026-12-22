"""Protocol 24 reference vectors. Run --check without Unreal or third-party modules."""
import argparse
import math
from pathlib import Path
import re
import struct
from random import Random


def address(identity, kind=0):
    assert 0 <= identity < 2**62 and 0 <= kind < 4
    value = identity * 4 + kind
    result = bytearray()
    while value >= 128:
        result.append(128 + value % 128)
        value //= 128
    return bytes(result + bytes([value]))


def point(x, y, z):
    values = (round((x+1048576)/2), round((y+1048576)/2), round((z+32768)/4))
    return sum(v << shift for v, shift in zip(values, (0, 20, 40))).to_bytes(7, "little")


def event(tag, body, target=b"", age=0, seq=0x1234, generation=7):
    assured = tag not in (1, 11, 12, 15, 20, 22)
    soldier = assured and target and target[0] % 4 == 1
    data = bytes([tag + (128 if soldier else 0)])
    if assured:
        data += struct.pack("<H", seq)
    if soldier:
        data += bytes([generation])
    data += bytes([age // 2]) if age < 510 else struct.pack("<BH", 255, min(age, 65535))
    if tag == 2:
        return data + body[:2] + target + body[2:]
    return data + target + body


def batch(kind, entries):
    return struct.pack("<BIHBB", 1, 2000, 42, len(entries), kind) + (
        bytes([9]) if kind in (3, 4, 6) else b"") + b"".join(entries)


def vectors():
    pawn = address(42)
    soldier = address((3 << 5) | 2, 1)
    runtime = address(4, 2)
    wall = address(33, 3)
    origin = point(0, 0, 0)
    yield "swapped", 3, event(1, struct.pack("<BHBBI", 137, 258, 5, 20, 0x12345678), soldier, 508)
    yield "hidden", 3, event(1, bytes([7]) + origin + bytes([1,0,0,0,0]), soldier)
    yield "burst", 3, event(1, struct.pack("<BBBI", 9, 5, 20, 0x12345678), soldier, 508)
    yield "cancel", 3, event(1, struct.pack("<BBI", 73, 0, 0), soldier, 508)
    yield "launch", 3, event(2, struct.pack("<HBB", 12, 3, 1) + origin +
                             struct.pack("<HHHHH", 16384, 0, 1000, 10, 500), pawn)
    yield "impact", 3, event(3, struct.pack("<HB", 12, 1) + origin + bytes([128, 128, 192]) +
                             runtime + bytes(4))
    yield "death", 3, event(4, bytes([2, 10, 11, 12]), soldier, 600)
    yield "break", 3, event(5, bytes([1, 4, 0]) + bytes(range(7)), wall)
    yield "drop", 3, event(6, bytes([0, 1]) + origin + origin, address(0))
    yield "one", 3, event(6, bytes([2, 1]) + origin, runtime, 510)
    yield "cast", 3, event(7, bytes([7, 1, 2, 3]) + origin * 2 + bytes([90]))
    yield "notice", 3, event(8, bytes([1, 2]), b"\0")
    yield "throw", 3, event(9, bytes(12), soldier)
    yield "explode", 3, event(10, bytes(9))
    yield "strafe", 3, event(11, bytes(12), pawn)
    yield "knockdown", 3, event(12, bytes([42]), soldier)
    yield "behaviour", 3, event(20, struct.pack("<QQ", 0x0807060504030201, 0), soldier)
    cue = bytes([5, 7, 9]) + struct.pack("<i", -2) + origin * 2
    yield "cue", 3, event(21, cue, pawn)
    yield "worldcue", 3, event(21, bytes([12, 2, 0]) + origin, address(0))
    yield "softcue", 3, event(22, bytes([14, 0, 3]), soldier)
    yield "escape", 3, event(13, pawn + bytes([3, 2, 1]), runtime)
    yield "soldier", 4, soldier + bytes([140, 45, 50, 128, 9])
    yield "mount", 5, pawn + bytes([137]) + runtime + bytes([8])
    yield "look", 6, pawn + bytes([1, 44, 1])
    yield "soldiermax", 6, soldier + bytes([2, 160, 0])
    yield "fittings", 6, pawn + bytes([128, 8, 2, 4, 5])
    yield "turret", 6, pawn + bytes([128, 16, 1])
    yield "racks", 6, pawn + bytes([128, 32, 1, 255])
    yield "magazine", 6, pawn + bytes([128, 64, 3, 5])
    yield "timer", 6, wall + bytes([128, 2, 4, 2, 100, 8, 0])


def loss_check():
    rng = Random(42)
    waiting = {}
    played = set()
    duplicates = 0
    delivered = 0
    for frame in range(1500):
        if frame < 1200:
            waiting[frame] = frame
            delivered += rng.random() >= .1
        for seq, due in list(waiting.items()):
            if due != frame:
                continue
            received = rng.random() >= .1
            if received:
                duplicates += seq in played
                played.add(seq)
            if frame > seq and received and rng.random() >= .1:
                del waiting[seq]
            else:
                waiting[seq] = frame + (1 if frame == seq else math.ceil(.09 * 60))
    assert len(played) == 1200 and duplicates and not waiting and delivered >= 1020


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for name, kind, entry in vectors():
        print(name, kind, entry.hex().upper())
    if args.check:
        loss_check()
        assert batch(6, [address(98, 1) + bytes([2, 160, 0])]).hex() == "01d00700002a00010609890302a000"
        tests = Path(__file__).resolve().parents[2] / "RTS_Survival/Game/Net/Events/Tests/RTSNetEventWireTests.cpp"
        fixtures = re.findall(r'Check\(\*this, (\d), TEXT\("([0-9A-F]+)"\)\); // (\w+)', tests.read_text())
        assert fixtures == [(str(kind), entry.hex().upper(), name) for name, kind, entry in vectors()]
        assert event(4, bytes(4), address(98, 1), age=509)[4] == 254
        assert event(4, bytes(4), address(98, 1), age=510)[4:7] == bytes([255, 254, 1])
        assert address(2**62-1, 3) == b"\xff"*9 + b"\x01"
        assert len(batch(3, [event(4, bytes(4), address(98, 1))])) == 21
        print("event model checks passed")
