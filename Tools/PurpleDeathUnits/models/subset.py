"""For compile.sh: the cache commandlet always adds some 2100 packages that the project starts with, but it can be told to do only those whose name gives a certain
remainder. Prints lines "divisor remainder" that together hit all the given packages, each hitting few others. usage: python subset.py /Game/A /Game/B ..."""
import sys


def crc(name):
    """FCrc::StrCrc_DEPRECATED over 16-bit letters."""
    value = 0xFFFFFFFF
    for letter in name.upper().encode("utf-16-le"):
        value ^= letter << 24
        for _ in range(8):
            value = ((value << 1) ^ 0x04C11DB7 if value & 0x80000000 else value << 1) & 0xFFFFFFFF
    return ~value & 0xFFFFFFFF


left = {n: crc(n) for n in sys.argv[1:]}
while left:
    best = (0, 0, 0)
    for divisor in range(1500, 60000):
        groups = {}
        for n, v in left.items():
            groups.setdefault(v % divisor, []).append(n)
        rest, names = max(groups.items(), key=lambda q: len(q[1]))
        if len(names) > best[0]:
            best = (len(names), divisor, rest)
            if len(names) == len(left):
                break
    print(best[1], best[2])
    left = {n: v for n, v in left.items() if v % best[1] != best[2]}
