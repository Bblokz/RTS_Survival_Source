"""Reads the fights of damage.sh with infantry (settings men0/1, mix0/1, run0/1): soldiers lost per minute, who killed them, who wins. usage: python men.py [name part, default inf_]"""
import glob
import os
import re
import sys
from statistics import mean, stdev

RUNS = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/runs/"
START, MEN = 33.0, 24                                                       # the order to attack; 8 squads of 3


def read(path):
    """The fight ends when the nest is dead, the last man is gone or the script ends; the run past the scythes does not end with the nest."""
    now, dead, nest, throws, hits, kills = 0.0, [], [], [], [], []
    for line in open(path, errors="ignore"):
        m = re.search(r"PD_REPORT t(\d+) Nest_Arc health=([-\d.]+)", line)
        if m:
            now = float(m[1])
            nest.append((now, float(m[2])))
        m = re.search(r"PD_FALL ([\d.]+) ", line)
        if m:
            dead.append(float(m[1]))                                        # by blades, by falling walls and by the growth itself, which kills most
        if "PD_SPINE throws scythe" in line:
            throws.append(now)
        m = re.search(r"PD_SPINE hit (\w+) .*lost=([\d.]+)", line)
        if m:
            hits.append((now, m[1], float(m[2])))
            if re.search(r" left=-?0\.0 ", line):
                kills.append((now, m[1]))
    gone = next((t for t, h in nest if h < 0), None) if "_run" not in path else None
    end = gone or (max(dead) if len(dead) >= MEN else now)
    lost = sum(1 for t in dead if t <= end)
    count = lambda kind: sum(1 for t, k, d in hits if k == kind and t <= end)
    return dict(won=gone is not None, scythed=sum(1 for t, q in kills if q == "scythe" and t <= end) / (end - START) * 60, seconds=end - START, lost=lost, rate=lost / (end - START) * 60, throws=sum(1 for t in throws if t <= end),
                blows={k: count(k) for k in ("scythe", "quill", "lancet")}, damage=sum(d for t, k, d in hits if t <= end and k == "scythe"),
                kills={k: sum(1 for t, q in kills if q == k and t <= end) for k in ("scythe", "quill", "lancet")}, valid=len(nest) > 5)


groups = {}
for path in sorted(glob.glob(RUNS + (sys.argv[1] if len(sys.argv) > 1 else "inf_") + "*.log")):
    r, name = read(path), os.path.basename(path)[:-4]
    print("%-14s %s %4.0f s, soldiers lost %2d = %4.1f a minute, squads thrown %2d, hits %s, killed by %s%s" % (
        name, "WON " if r["won"] else "LOST", r["seconds"], r["lost"], r["rate"], r["throws"], r["blows"], r["kills"], "" if r["valid"] else "  NOT VALID"))
    if r["valid"]:
        groups.setdefault(name.rsplit("_", 1)[0], []).append(r)
for name, runs in groups.items():
    part = lambda key: "%.1f +- %.1f" % (mean(r[key] for r in runs), stdev([r[key] for r in runs]) if len(runs) > 1 else 0)
    print("%s: n=%d, soldiers lost a minute %s (by scythes %s), a fight %s, fight %s s, scythe damage a fight %s, thrown %s, won %d" % (
        name, len(runs), part("rate"), part("scythed"), part("lost"), part("seconds"), part("damage"), part("throws"), sum(r["won"] for r in runs)))
