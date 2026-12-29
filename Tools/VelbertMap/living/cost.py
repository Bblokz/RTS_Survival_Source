"""Cameras of cost.sh; with `table`: package cost per view from the probe log (with minus without)."""
import math
import re
import statistics as st
import sys

# name, north, east, arm: the places with the most living things on screen, usual and widest zoom
VIEWS = (("lie1_wide", -400, -10800, 5200), ("lie3_wide", 11000, 32000, 5200), ("lie3", 10200, 31000, 3000), ("works", -6300, -26000, 3000), ("works_wide", -6200, -30500, 5200), ("guns", 23100, -16700, 3000), ("heath_wide", -14000, -6000, 5200), ("warm", -25200, -19000, 3000))
if len(sys.argv) == 1:
    import numpy as np
    Z = np.load("V:/RR_Velbert/terrain/gen/height.npy")
    out = []
    for _n, x, y, arm in VIEWS:
        z, p = max(float(Z[int(50400 - x) // 100, int(y + 50400) // 100]), 0.0), math.radians(58)
        out.append("%d,%d,%d,-58,0" % (x - arm * math.cos(p), y, z + arm * math.sin(p)))
    print(";".join(out))
else:
    rows = {}
    for line in open("D:/UE5Projects/RTS_Survival/Saved/Logs/PerfProbe_VEL_LIV_cost.log", encoding="utf-8", errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+) gpu_p90=([\d.]+) game=([\d.]+) render=([\d.]+)", line)
        if m:
            rows.setdefault((int(m[1]), int(m[2])), []).append([float(v) for v in m.groups()[3:]])
        elif "VELLIV COST ERROR" in line:
            print(line.strip())
    print("1920 x 1080, Epic, median of the repeats: with / without / difference (gpu, game, render ms); spread of the gpu repeats with, without")
    for k, v in enumerate(VIEWS):
        if (k, 0) in rows and (k, 1) in rows:
            a, b = [[st.median(c) for c in zip(*rows[k, n])] for n in (0, 1)]
            sp = [max(r[0] for r in rows[k, n]) - min(r[0] for r in rows[k, n]) for n in (0, 1)]
            print("%-11s " % v[0] + "   ".join("%s %6.2f %6.2f %+5.2f" % (t, a[i], b[i], a[i] - b[i]) for t, i in (("gpu", 0), ("game", 2), ("render", 3))) + "   spread %.2f %.2f" % tuple(sp))
