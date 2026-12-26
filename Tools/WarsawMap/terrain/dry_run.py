"""python dry_run.py <gen folder>   before a build, no editor: counts per package, what stands in the building area of the start, and what comes closer to a tested vehicle way than in the built plan <WORK>/gen."""
import glob
import json
import math
import os
import sys

import numpy as np

W = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/"
new, old = sys.argv[1].rstrip("/") + "/", (sys.argv[2].rstrip("/") + "/") if len(sys.argv) > 2 else W + "terrain/gen/"
HQ = (9500.0, 30500.0)


def read(folder):
    with open(folder + "Ger_Warschau_dress.json") as handle:
        plan = json.load(handle)
    out = [(e["bp"].split("/")[-1], e["x"], e["y"], float(e.get("r", 0.0) or 0.0), e["kind"]) for e in plan["actors"]]
    out += [("ruin " + str(e.get("piece", e.get("name", "?"))), e["x"], e["y"], 0.0, "ruin") for e in plan["ruins"]]
    out += [("line " + str(e[0]).split("/")[-1], *[float(v) for v in e if isinstance(v, (int, float))][:2], 0.0, "line") for e in plan.get("line", [])]
    return plan, out


plan, items = read(new)
_, before = read(old)
print("plan:", {k: len(v) for k, v in plan.items() if hasattr(v, "__len__")})
for path in sorted(glob.glob(W + "*/placement.json")):
    with open(path) as handle:
        rows = json.load(handle)["actors"]
    name = path.replace("\\", "/").split("/")[-2]
    print("package %-10s %3d rows" % (name, len(rows)))
    for a in rows:
        at = a.get("at") or a.get("location") or [a.get("x", 1e9), a.get("y", 1e9)]
        items.append((name + " " + str(a.get("label") or a.get("name")), float(at[0]), float(at[1]), 0.0, "package"))
inside = [(n, round(math.hypot(x - HQ[0], y - HQ[1]) / 100.0)) for n, x, y, r, k in items if math.hypot(x - HQ[0], y - HQ[1]) < 6000.0]
print("inside the building area (60 m):", inside or "nothing")
with open(new + "nav_ways.json") as handle:
    routes = json.load(handle)["routes"]
seen = {(n, round(x), round(y)) for n, x, y, r, k in before}
bad = {}
for name, route in routes.items():
    for cls in ("medium", "heavy"):
        if not route.get(cls):
            continue
        w = np.array(route[cls]["way"], float)[:, :2]
        a, b = w[:-1], w[1:]
        d = b - a
        for n, x, y, r, k in items:
            if (n, round(x), round(y)) in seen or k == "package":
                continue
            p = np.array([x, y])
            t = np.clip(((p - a) * d).sum(1) / np.maximum((d * d).sum(1), 1e-6), 0, 1)
            m = float(np.hypot(*(a + d * t[:, None] - p).T).min())
            if m < 800.0:
                bad[(n, round(x), round(y))] = min(m, bad.get((n, round(x), round(y)), 1e9))
print("new since the built plan, middle nearer than 8 m to a tested way of medium or heavy vehicles: %d" % len(bad))
for k, m in sorted(bad.items(), key=lambda e: e[1])[:40]:
    print("   %-40s (%d, %d)  %.1f m" % (*k, m / 100.0))
with open(old + "Ger_Warschau_dress.json") as handle:
    was = json.load(handle)
for kind in ("actors", "ruins", "decals", "belt"):
    key = lambda e: (e["bp"].split("/")[-1] if "bp" in e else e.get("piece", e.get("mat", "").split("/")[-1]), round(e["x"]), round(e["y"])) if isinstance(e, dict) else (e[0].split("/")[-1], round(e[1]), round(e[2]))
    a, b = {key(e) for e in was[kind]}, {key(e) for e in plan[kind]}
    print("%s: %d rows, was %d, gone %d, new %d" % (kind, len(plan[kind]), len(was[kind]), len(a - b), len(b - a)))
    if kind in ("actors", "ruins"):
        print("   gone", sorted(a - b), "\n   new ", sorted(b - a))
