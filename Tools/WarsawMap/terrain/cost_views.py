"""Cameras for run_cost.sh; with <tag>: the table from the probe log and the CSV files written since the run began."""
import csv
import glob
import math
import os
import re
import statistics as st
import sys

R = "D:/UE5Projects/RTS_Survival/Saved/"
NAMES = ("01_hq", "11_royal_route", "12_main_gate", "20_overview_top")
if len(sys.argv) == 1:
    src = open(os.path.dirname(os.path.abspath(__file__)) + "/warsaw_shots.py").read()
    views = {m[0]: [float(v) for v in m[1].split(",")] for m in re.findall(r'\("(\d\d_\w+)", ([-\d., ]+)\)', src)}
    out = []
    for n in NAMES:
        v = views[n]
        if len(v) == 4:
            x, y, p, w = v
            back, z = 5200 * math.cos(math.radians(p)), (1200.0 if y < -7500 else 0.0) + 5200 * math.sin(math.radians(p))
            v = [x - back * math.cos(math.radians(w)), y - back * math.sin(math.radians(w)), z, -p, w]
        out.append("%d,%d,%d,%d,%d" % tuple(v))
    print(";".join(out))
else:
    begin, rows = os.path.getmtime(R + "Warsaw/terrain/%s/cost_start" % sys.argv[1]), {}
    for line in open(R + "Logs/PerfProbe_WAR_TER_cost.log", encoding="utf-8", errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+) gpu_p90=([\d.]+) game=([\d.]+) render=([\d.]+)", line)
        if m:
            rows.setdefault((int(m[1]), int(m[2])), []).append([float(v) for v in m.groups()[3:]])
    files, calls = sorted((f for f in glob.glob(R + "Profiling/CSV/*.csv") if os.path.getmtime(f) > begin), key=os.path.getmtime), []
    for f in files:
        with open(f, encoding="utf-8", errors="ignore") as handle:
            table = list(csv.reader(handle))
        if not table or "RHI/DrawCalls" not in table[0]:
            continue
        c = table[0].index("RHI/DrawCalls")
        values = [float(r[c]) for r in table[1:] if len(r) > c and re.fullmatch(r"[\d.]+", r[c])]
        calls.append(st.median(values) if values else -1)
    print("1920 x 1080, Epic. Median of 3 runs.  view, variant, gpu ms, gpu p90, game ms, render ms")
    for (k, v), r in sorted(rows.items()):
        print("%-18s %-22s %s" % (NAMES[k], ("all", "without Niagara", "without light functions")[v], "  ".join("%6.2f" % st.median(c) for c in zip(*r))))
    print("draw calls per profile, in the order of the run:", calls)
