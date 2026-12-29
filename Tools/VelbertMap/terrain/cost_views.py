"""Cameras for run_game.sh; with <tag>: the table from the probe log."""
import math
import os
import re
import statistics as st
import sys

NAMES = ("start", "workshop", "lie2", "overview_low", "yard", "village", "ravine1", "lie1", "lie3", "stumps", "foil")
NAMES = tuple(os.environ["VEL_COST_VIEWS"].split(",")) if os.environ.get("VEL_COST_VIEWS") else NAMES   # a part of them, for a second run
MODES = ("all", "noliving", "nohaze", "nodecals", "dark", "oldrims", "noplants", "dark again")                       # req/cost_mode.py
MODES = tuple(os.environ["VEL_COST_MODES"].split(",")) if os.environ.get("VEL_COST_MODES") else MODES
YARD = ("yard", -6400.0, -30000.0, 2600.0, 58, 0, True)                  # the workshop's yard at the usual zoom: 122 ground decals
VILLAGE = ("village", -10800.0, -33000.0, 5200.0, 58, 0, True)
STUMPS = ("stumps", 6943.0, -32686.0, 5200.0, 58, 0, True)                    # where most of living's ember stumps and most of its foil stand in one picture
FOIL = ("foil", 27000.0, -8700.0, 5200.0, 58, 0, True)
if len(sys.argv) == 1:
    import numpy as np
    from vel_views import VIEWS
    Z = np.load("V:/RR_Velbert/terrain/gen/height.npy")
    out = []
    for n in NAMES:
        _, x, y, arm, p, w, _ = next(v for v in list(VIEWS) + [YARD, VILLAGE, STUMPS, FOIL] if v[0] == n)
        z = max(float(Z[int(50400 - x) // 100, int(y + 50400) // 100]), 0.0)
        back = arm * math.cos(math.radians(p))
        out.append("%d,%d,%d,%d,%d" % (x - back * math.cos(math.radians(w)), y - back * math.sin(math.radians(w)), z + arm * math.sin(math.radians(p)), -p, w))
    print(";".join(out * int(os.environ.get("VEL_COST_ROUNDS", 1))))                 # the whole tour more than once: the runs of a view lie minutes apart
else:
    # <tag> prints the table; with "again" only the names of the views whose two runs differ by more than 5 % (gpu median, any mode)
    LOG = "D:/UE5Projects/RTS_Survival/Saved/Logs/PerfProbe_VEL_TER_%s.log" % os.environ.get("VEL_COST_LOG", "cost")
    rows = {}
    for line in open(LOG, encoding="utf-8", errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+) gpu_p90=([\d.]+) game=([\d.]+) render=([\d.]+)", line)
        if m:
            rows.setdefault((int(m[1]) % len(NAMES), int(m[2])), []).append([float(v) for v in m.groups()[3:]])
    apart = lambda r: 100.0 * (max(q[0] for q in r) - min(q[0] for q in r)) / min(q[0] for q in r)
    if sys.argv[-1] == "again":
        print(",".join(sorted({NAMES[k] for (k, v), r in rows.items() if apart(r) > 5.0}, key=NAMES.index)))
        sys.exit()
    print("1920 x 1080, Epic.  view, mode, gpu ms median of the runs, worst gpu p90, lowest game ms, lowest render ms, the single gpu medians, apart %")
    for (k, v), r in sorted(rows.items()):
        print("%-14s %-13s %6.2f %6.2f %6.2f %6.2f   %s  %.0f%%" % (NAMES[k], MODES[v], st.median(q[0] for q in r), max(q[1] for q in r), min(q[2] for q in r), min(q[3] for q in r), " ".join("%.2f" % q[0] for q in r), apart(r)))
