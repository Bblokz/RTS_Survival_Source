"""Reads runs of scripts/throw_test.txt: does the blow of a scythe throw a squad flat, for how long, and not again at once? And which way do the dead fall? usage: python throw.py <log> ..."""
import math
import re
import sys


def beside(a, b):
    return (a - b + 180) % 360 - 180


for path in sys.argv[1:]:
    looks, throws, hits, falls, foot, now = {}, [], [], [], None, 0.0
    for line in open(path, errors="ignore"):
        m = re.search(r"PD_SCRIPT ([\d.]+) ", line)
        now = float(m[1]) if m else now
        m = re.search(r"spine 2 (-?\d+) (-?\d+)", line)
        foot = (int(m[1]), int(m[2])) if m and "PD_SCRIPT" in line else foot
        m = re.search(r"PD_LOOK ([\d.]+) (\S+) alive=(\d) health=(\d+) prone=(\d) fall=(\d) yaw=(-?\d+) at (-?\d+) (-?\d+)", line)
        if m:
            looks.setdefault(float(m[1]), []).append((m[2], int(m[3]), int(m[4]), int(m[5]), int(m[6]), int(m[7]), int(m[8]), int(m[9])))
        if "PD_SPINE throws scythe" in line:
            throws.append(now)
        m = re.search(r"PD_SPINE hit (\w+) .* lost=([\d.]+)", line)
        if m:
            hits.append((now, m[1], float(m[2])))
        m = re.search(r"PD_FALL ([\d.]+) (\S+) died at (-?\d+) (-?\d+) body went yaw=(-?\d+) by=(\d+) looked=(-?\d+)", line)
        if m:
            falls.append((float(m[1]), m[2], *map(int, m.groups()[2:])))
    print("==", path.split("/")[-1])
    print("blows of the scythe (men hit):", {t: sum(1 for h in hits if h[0] == t and h[1] == "scythe") for t in sorted({h[0] for h in hits if h[1] == "scythe"})}, " other hits:", sum(1 for h in hits if h[1] != "scythe"))
    print("thrown at:", throws)
    line = ""
    for t in sorted(looks):
        men = [m for m in looks[t] if m[1] and m[4]]
        line += "%s" % sum(1 for m in men if m[3] or m[4]) if men else "-"
    if looks:
        print("men down, every 0.25 s from %.1f: %s" % (min(looks), line))
        for t0 in throws:
            after = [(t, m) for t in sorted(looks) if t0 < t < t0 + .5 for m in looks[t] if m[1] and m[4]]
            print("  after %.1f they lie with yaw" % t0, [(m[5], "blade %d" % (math.degrees(math.atan2(m[7] - foot[1], m[6] - foot[0])) + 90)) for t, m in after[:3]])
    for t, name, x, y, way, by, looked in falls:
        blade = math.degrees(math.atan2(y - foot[1], x - foot[0])) + 90 if foot else 0
        print("  died %.1f %s: body went %d cm, %d degrees beside the way of the blade (away from where he looked: %d)" % (t, name[-12:], by, beside(way, blade), beside(way, looked + 180)))
