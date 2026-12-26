"""views = the three places with the most of this set in view (living2_count.py's cameras). read = medians and spread of shown minus hidden."""
import json, re, statistics as st, sys
R = "D:/UE5Projects/RTS_Survival/"
BUSY = ("10 Kleber", "03 Tower", "09 St-Germain south")
if sys.argv[1] == "views":
    sys.argv = ["shots.py", "views", "12"]; import io, contextlib, os; b = io.StringIO()
    with contextlib.redirect_stdout(b): exec(open(R + "Source/Tools/ParisMap/living2/shots.py").read(), {"__file__": R + "Source/Tools/ParisMap/living2/shots.py", "__name__": "x"})
    v = b.getvalue().strip().split(";"); print(";".join(v[int(n[:2]) - 1] for n in BUSY))
else:
    rows = {}
    for line in open(R + "Saved/Logs/PerfProbe_L2_cost.log", encoding="utf-8", errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+) gpu_p90=[\d.]+ game=([\d.]+) render=([\d.]+)", line)
        if m: rows[tuple(map(int, m.groups()[:3]))] = tuple(map(float, m.groups()[3:]))
    out = {}
    for v, name in enumerate(BUSY):
        for label, one, two in (("whole set", 0, 1), ("flocks, new birds", 0, 3), ("flocks, old birds", 2, 3), ("new minus old birds", 0, 2)):
            for k, what in enumerate(("gpu", "game", "render")):
                pairs = [r for r in range(1, 8) if (v, one, r) in rows and (v, two, r) in rows]   # repeat 0 is warm-up
                d = sorted(rows[(v, one, r)][k] - rows[(v, two, r)][k] for r in pairs)
                if not d: print("no data", name, label, what); continue
                a = st.median(rows[(v, one, r)][k] for r in pairs); out["%s | %s | %s" % (name, label, what)] = dict(shown=a, diff=st.median(d), low=d[0], high=d[-1])
                print("%-20s %-20s %-6s shown %6.2f ms   difference: median %+.3f ms, from %+.3f to %+.3f (%d pairs)" % (name, label, what, a, st.median(d), d[0], d[-1], len(d)))
    json.dump(out, open(R + "Saved/Paris/living2/cost.json", "w"), indent=1)
