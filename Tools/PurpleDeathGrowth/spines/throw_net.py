"""Compares the two PCs of throw_net.sh by the clock on the wall: when do the soldiers lie, and which way, on the host and on the guest? usage: python throw_net.py <folder of the match>"""
import math
import re
import sys

FOOT = (-11950, 31500)


def read(path):
    downs, falls, throws, was = [], [], [], {}
    for line in open(path, errors="ignore"):
        c = re.match(r"\[[\d.]+-(\d+)\.(\d+)\.(\d+):(\d+)\]", line)
        if not c:
            continue
        clock = int(c[1]) * 3600 + int(c[2]) * 60 + int(c[3]) + int(c[4]) / 1000
        if "PD_SPINE throws scythe" in line:
            throws.append(clock)
        m = re.search(r"PD_LOOK [\d.]+ (\S+) alive=(\d) health=(\d+) prone=(\d) fall=(\d) yaw=(-?\d+) at (-?\d+) (-?\d+)", line)
        if m and "Mauser" in m[1]:
            down = m[5] == "1"
            if down and not was.get(m[1]):
                downs.append([clock, m[1][-3:], int(m[6]), math.degrees(math.atan2(int(m[8]) - FOOT[1], int(m[7]) - FOOT[0])) + 90, clock])
            if down:
                next(d for d in reversed(downs) if d[1] == m[1][-3:])[4] = clock
            was[m[1]] = down
        m = re.search(r"PD_FALL [\d.]+ (\S+) died at (-?\d+) (-?\d+) body went yaw=(-?\d+) by=(\d+)", line)
        if m and "Mauser" in m[1]:
            falls.append((clock, m[1][-3:], int(m[4]), int(m[5]), math.degrees(math.atan2(int(m[3]) - FOOT[1], int(m[2]) - FOOT[0])) + 90))
    return downs, falls, throws


beside = lambda a, b: (a - b + 180) % 360 - 180
start = None
for side in ("host", "guest"):
    downs, falls, throws = read(sys.argv[1] + "/%s.log" % side)
    start = start or throws[0]
    print("==", side, "| thrown at", ["%.1f" % (t - start) for t in throws])
    for clock, name, yaw, blade, last in downs:
        print("  %6.1f s %s falls, seen down for %.1f s, lies %d degrees beside the way of the blade" % (clock - start, name, last - clock, beside(yaw, blade)))
    for clock, name, yaw, by, blade in falls:
        print("  %6.1f s %s dead: body went %d cm, %d degrees beside the way of the blade" % (clock - start, name, by, beside(yaw, blade)))
