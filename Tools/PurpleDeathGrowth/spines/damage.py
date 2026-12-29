"""Reads the fights of damage.sh: what the spines do to a normal attack, per minute of fight, and who wins. usage: python damage.py [name part, default dmg_hull]"""
import glob
import os
import re
import sys
from statistics import mean, stdev

RUNS = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/runs/"
START = 33.0                                                                 # the order to attack
KINDS = ("tusk", "scythe", "quill")


def read(path):
    """The fight ends when the nest is dead or the last tank is gone; hits after that do not count. Script time runs 1 s ahead of growth time at most."""
    hits, ends, nest, shift = [], [], [], []
    now = 0.0
    for line in open(path, errors="ignore"):
        m = re.search(r"PD_SPINE hit (\w+) .*lost=([\d.]+) .* t=([\d.]+)", line)
        if m:
            hits.append((now, m[1], float(m[2])))
        m = re.search(r"PD_END ([\d.]+) (pz\d) (\w+)", line)
        if m:
            ends.append(float(m[1]))
        m = re.search(r"PD_REPORT t(\d+) Nest_Arc health=([-\d.]+)", line)
        if m:
            now = float(m[1])
            nest.append((now, float(m[2])))
    dead = next((t for t, h in nest if h < 0), None)
    end = dead or (max(ends) if len(ends) == 6 else 200.0)
    done = {k: sum(d for t, kind, d in hits if kind == k and t <= end) for k in KINDS}
    return dict(end=end, won=dead is not None, lost=sum(1 for t in ends if t <= end), done=done, total=sum(done.values()), rate=sum(done.values()) / (end - START) * 60, valid=len(nest) > 5 and min(h for t, h in nest) < .9)


groups = {}
for path in sorted(glob.glob(RUNS + (sys.argv[1] if len(sys.argv) > 1 else "dmg_hull") + "*.log")):
    r = read(path)
    name = os.path.basename(path)[:-4]
    print("%-16s %s %5.0f s, tanks lost %d, spine damage %5.0f = %4.0f a minute  %s%s" % (name, "WON " if r["won"] else "LOST", r["end"] - START, r["lost"], r["total"], r["rate"], {k: round(v) for k, v in r["done"].items()}, "" if r["valid"] else "  NOT VALID"))
    if r["valid"]:
        groups.setdefault(name.rsplit("_", 1)[0], []).append(r)
for name, all_runs in groups.items():
    rates = [r["rate"] for r in all_runs]
    print("%s: n=%d, a minute %.0f +- %.0f, a fight %.0f, won %d, tanks lost %.1f" % (name, len(rates), mean(rates), stdev(rates) if len(rates) > 1 else 0, mean(r["total"] for r in all_runs), sum(r["won"] for r in all_runs), mean(r["lost"] for r in all_runs)))
