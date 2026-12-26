"""Reads the six cost runs of run_turn.sh (all, without the ground fog, nothing, nothing, without the ground fog, all) and prints medians and spread -> Saved/Paris/atmo/cost.txt"""
import os
import re
import statistics as st

R = "D:/UE5Projects/RTS_Survival/Saved/"
got, out = {}, []
for run, kind in ((1, "all"), (2, "nofog"), (3, "none"), (4, "none"), (5, "nofog"), (6, "all")):
    path = R + "Logs/PerfProbe_PAtmoCost_%d.log" % run
    if not os.path.exists(path):
        out.append("run %d (%s) is missing" % (run, kind))
        continue
    seen = set()
    for line in open(path, errors="ignore"):
        key = line.split("RTS_PERF_PROBE ")[-1]
        if key.startswith("step view") and key not in seen:
            seen.add(key)
            num = {k: float(re.search(k + r"=([\d.]+)", key)[1]) for k in ("view", "gpu_median", "render", "game")}
            got.setdefault((int(num["view"]), kind), []).append((run, num))
for v in sorted({k[0] for k in got}):
    row = {}
    for kind in ("all", "nofog", "none"):
        for part in ("gpu_median", "render"):
            a = [n[part] for _r, n in got.get((v, kind), [])]
            if a:
                row[kind, part] = st.median(a)
                out.append("view %d %-7s %-10s median %.2f ms, %.2f to %.2f, each: %s" % (v, kind, part, st.median(a), min(a), max(a), " ".join("run%d:%.2f" % (r, n[part]) for r, n in got[(v, kind)])))
    for name, more, less, limit in (("fires and smoke", "nofog", "none", 0.8), ("ground fog", "all", "nofog", 0.3), ("everything", "all", "none", 1.1)):
        for part in ("gpu_median", "render"):
            if (more, part) in row and (less, part) in row:
                out.append("view %d COST %-15s %-10s %+.2f ms%s" % (v, name, part, row[more, part] - row[less, part], " (limit +%.1f)" % limit if part[0] == "g" else ""))
open(R + "Paris/atmo/cost.txt", "w").write("\n".join(out) + "\n")
print("\n".join(out))
