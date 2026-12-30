"""Compares what the host and the guest of run_net.sh saw of the worms at the same moment (both logs come from one PC).
compare_net.py [folder], default Saved/Multiplayer/pd_worms"""
import collections, math, re, sys

HOME = sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/Multiplayer/pd_worms"
LINE = re.compile(r"^\[[\d.]+-(\d+)\.(\d+)\.(\d+):(\d+)\].*PD_WORM_WATCH (\S+?)_C (.*)")
FLAGS = ("below", "raised", "coiled", "lying")


def place(text):
    found = re.findall(r"[XYZ]=(-?[\d.]+)", text)
    return [float(x) for x in found] if len(found) == 3 else None


def read(name):
    seen = []
    for line in open("%s/%s.log" % (HOME, name), encoding="utf-8", errors="ignore"):
        m = LINE.match(line)
        if m:
            row = dict(re.findall(r"(\w+)=(V\([^)]*\)|\S+)", m[6]))
            seen.append((int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + int(m[4]) / 1000, m[5], row))
    return seen


def dist(a, b):
    a, b = place(a), place(b)
    return math.dist(a, b) if a and b else None


host, guest = read("host"), read("client")
for unit in sorted({h[1] for h in host}):
    mine, off, pairs = collections.defaultdict(list), collections.Counter(), 0
    theirs = [g for g in guest if g[1] == unit]
    ours = [h for h in host if h[1] == unit]
    for when, _, row in ours:
        near = min(theirs, key=lambda g: abs(g[0] - when), default=None)
        if not near or abs(near[0] - when) > 0.3:
            off["not there"] += 1
            continue
        pairs += 1
        for flag in FLAGS:
            off[flag] += row[flag] != near[2][flag]
        off["health"] += abs(float(row["health"]) - float(near[2]["health"])) > 1
        off["wreck held"] += (row["wreck"] == "-") != (near[2]["wreck"] == "-")
        for key in ("at", "mouth", "wreck"):
            d = dist(row[key], near[2][key])
            if d is not None:
                mine[key].append(d)
                # Without the graphics card a body that only crawls is not animated, so its mouth says nothing.
                if key == "mouth" and any(row[f] == near[2][f] == "1" for f in ("raised", "coiled")):
                    mine["mouth in a fight"].append(d)
    held = {f: sum(r[2][f] == "1" for r in ours) for f in FLAGS}
    print("%-18s host %d guest %d pairs %d | differs: %s | host had: %s | %s" % (
        unit, len(ours), len(theirs), pairs, " ".join("%s=%d" % x for x in sorted(off.items())),
        " ".join("%s=%d" % x for x in held.items()),
        " ".join("%s middle %.0f worst %.0f cm;" % (k, sorted(v)[len(v) // 2], max(v)) for k, v in mine.items())))
