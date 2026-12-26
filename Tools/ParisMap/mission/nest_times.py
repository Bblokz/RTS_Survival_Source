"""Sums up a NestTimes case: for each turn the seconds, and which weapon did the damage from how far.

    python nest_times.py <host.log>
"""
import collections
import re
import sys

HIT = re.compile(r"WAR_HURT \S+ (\S*Nest\S*) .* weapon=(\S+) type=(\S+) damage=([\d.]+) metres=([\d.]+)")
turn, hits = None, None
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    note = re.search(r"RTS_PARIS_NEST (.*)", line)
    if note and " start " in note[1]:
        turn, hits = note[1], collections.defaultdict(list)
        print(turn)
    elif note:
        print(note[1])
        for (weapon, kind), rows in sorted((hits or {}).items(), key=lambda row: -sum(d for d, _ in row[1])):
            print("    %-24s %-12s %5.0f damage, %3d hits, %.1f to %.1f m" % (
                weapon, kind.split("::")[-1], sum(d for d, _ in rows), len(rows), min(m for _, m in rows), max(m for _, m in rows)))
        turn = None
    hit = HIT.search(line)
    if hit and turn:
        hits[(hit[2], hit[3])].append((float(hit[4]), float(hit[5])))

# The flamethrower squad: per soldier and turn, what each damage tick's two rays met, and how far the aim was off.
FLAME = re.compile(r"RTS_PARIS_FLAME t=([\d.]+) turn=(\d+) (\S+) muzzle=\(\S+?,\S+?,(-?\d+)\) flat=(\d+) .*box=(-?\d+)\.\.(-?\d+) "
                   r"level .*?first=(\S+) after=(\d+) inside=\d nest=(\d) lower .*?first=(\S+) after=(\d+) inside=\d nest=(\d)")
AIM = re.compile(r"RTS_PARIS_AIM t=([\d.]+) turn=(\d+) (\S+) muzzle_off=(-?\d+) body_off=(-?\d+) drawn=(\d)")
ticks, aims, ends = collections.defaultdict(list), {}, []
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    aim, flame = AIM.search(line), FLAME.search(line)
    if aim:
        aims[aim.group(1, 2, 3)] = (abs(int(aim[4])), abs(int(aim[5])))
    elif flame:
        ticks[(int(flame[2]), flame[3])].append((flame, aims.get(flame.group(1, 2, 3), (0, 0))))
    elif "RTS_PARIS_SOLDIER_DEAD" in line:
        ends.append(line[line.index("RTS_PARIS_SOLDIER_DEAD"):].strip())


def middle(values):
    return sorted(values)[len(values) // 2]


for (turn, soldier), rows in sorted(ticks.items()):
    print("turn %d %s: %d ticks" % (turn, soldier, len(rows)))
    for name, level, lower in (("both rays", "1", "1"), ("only the level ray", "1", "0"), ("only the lower ray", "0", "1"), ("no ray", "0", "0")):
        part = [row for row in rows if (row[0][10], row[0][13]) == (level, lower)]
        if not part:
            continue
        print("    %-18s %3d ticks, %.1f m, muzzle off %d (most %d), body off %d (most %d) degrees, muzzle %d cm over the box's foot (box %d high)" % (
            name, len(part), middle([int(f[5]) for f, _ in part]) / 100.0, middle([a[0] for _, a in part]), max(a[0] for _, a in part),
            middle([a[1] for _, a in part]), max(a[1] for _, a in part), middle([int(f[4]) - int(f[6]) for f, _ in part]),
            int(part[0][0][7]) - int(part[0][0][6])))
        for label, first, nest in (("level", 8, 10), ("lower", 11, 13)):
            missed = collections.Counter(re.sub(r"_\d+(?=\.|$)", "", f[first]) for f, _ in part if f[nest] == "0")
            if missed:
                print("        %s ray met instead: %s" % (label, ", ".join("%s %d" % pair for pair in missed.most_common(4))))
for end in ends:
    print(end)
