"""Medians of run_light_cost.sh: design B minus today's light -> Saved/Paris/light3/cost.txt"""
import re, statistics as st
R = "D:/UE5Projects/RTS_Survival/Saved/"
got, out = {}, []
for run, kind in ((1, "today"), (2, "B"), (3, "B"), (4, "today")):
    for line in open(R + "Logs/PerfProbe_PLight_%d.log" % run, errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+) gpu_p90=[\d.]+ game=([\d.]+) render=([\d.]+)", line)
        if m and int(m[3]) > 0: got.setdefault((int(m[1]), int(m[2]), kind, run), {})[int(m[3])] = (float(m[4]), float(m[6]))
for v, place in enumerate(("street St-Germain", "Arc", "Tower")):
    for c, what in enumerate(("shadows kept", "shadows drawn new every frame")):
        for k, part in enumerate(("card", "render thread")):
            med = {run: st.median(x[k] for x in got[v, c, kind, run].values()) for run, kind in ((1, "today"), (2, "B"), (3, "B"), (4, "today")) if (v, c, kind, run) in got}
            if len(med) == 4: out.append("%-18s %-30s %-13s today %.2f %.2f   B %.2f %.2f   difference %+.2f ms (from %+.2f to %+.2f)" % (place, what, part, med[1], med[4], med[2], med[3], (med[2] + med[3] - med[1] - med[4]) / 2, min(med[2], med[3]) - max(med[1], med[4]), max(med[2], med[3]) - min(med[1], med[4])))
            else: out.append("%s %s %s: runs missing %s" % (place, what, part, sorted(med)))
open(R + "Paris/light3/cost.txt", "w").write("\n".join(out) + "\n"); print("\n".join(out))
