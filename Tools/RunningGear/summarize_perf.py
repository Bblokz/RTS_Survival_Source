"""Table of the 512-tank rounds: summarize_perf.py [log folder]"""
import re, statistics as st, sys
L = sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/RunningGear/logs"
KEYS = ["avg_ms", "p50_ms", "p95_ms", "p99_ms", "game_ms", "render_ms", "gpu_ms", "moving", "in_view", "alive"]
for view in ("overview", "battle"):
    mean = {}
    for kind in ("regular", "live"):
        rows = []
        for n in "123":
            for line in open("%s/perf_%s_%s.log" % (L, kind, n), errors="ignore"):
                if "perf view=" + view in line:
                    rows.append(dict(re.findall(r"(\w+)=([\d.]+)", line)))
        mean[kind] = {k: st.mean(float(r[k]) for r in rows) for k in KEYS if k in rows[0]}
        print(view, kind, "avg per round", [r["avg_ms"] for r in rows], " ".join("%s=%.2f" % kv for kv in mean[kind].items()), "fps %.1f" % (1000 / mean[kind]["avg_ms"]))
    d = mean["live"]["avg_ms"] - mean["regular"]["avg_ms"]
    print("  live-track costs %+.2f ms = %+.1f %% = %.1f us per tank" % (d, 100 * d / mean["regular"]["avg_ms"], 1000 * d / 512))
