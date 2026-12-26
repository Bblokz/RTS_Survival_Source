"""Frees building places in the Soviet yard.  python yard_plan.py <rects.json> [out.json]
rects.json: {"name": [centre x, centre y, size x, size y, margin]} in metres.  Reads solid_base.json (req/solid_list.py), the saved walk grid and the build data.
Groups of stores (drums, missiles, net, soot mark) that stand in a rectangle move together to the nearest free place beside it; street pieces and trees in it go.
Prints everything else solid that is in the way: houses, BACK_, FILL_, other teams.  Changes nothing itself."""
import json, math, sys
import numpy as np
W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"
GRID, GEN = "r8wire", "gen_r8"
R = {n: v for n, v in json.load(open(sys.argv[1])).items()}
SOLID = [p for p in json.load(open(W + "solid_base.json"))["pieces"]]
D = json.load(open(W + GEN + "/Coop_Paris_dress.json"))
G = np.fromfile(W + GRID + "/gaps_grid.bin", np.uint8).reshape(4, 1400, 900)


def rect(v, extra=0.0):
    a, b, m = v[2] / 2 + extra, v[3] / 2 + extra, v[4]
    return np.array([(v[0] - a - m, v[1] - b - m), (v[0] + a + m, v[1] - b - m), (v[0] + a + m, v[1] + b + m), (v[0] - a - m, v[1] + b + m)]) * 100


def apart(P, Q, gap=0.0):
    """True when two convex outlines are more than gap cm apart (along an edge normal)."""
    for A in (P, Q):
        for i in range(len(A)):
            e = A[(i + 1) % len(A)] - A[i]; L = math.hypot(*e)
            if L < 1e-6: continue
            n = np.array((-e[1], e[0])) / L; p, q = P @ n, Q @ n
            if max(p.min(), q.min()) - min(p.max(), q.max()) > gap: return True
    return False


R_OK = lambda q: abs(q[1]) < 34600 and q[0] < 22000 and G[3][int((q[1] + 35000) // 50), int((q[0] + 22500) // 50)]
for p in SOLID: p["poly"] = np.array(p["outline"], float)
inside = {n: [p for p in SOLID if not apart(p["poly"], rect(v))] for n, v in R.items()}
hit = {id(p): p for v in inside.values() for p in v}
stores = {p["name"]: p for p in SOLID if p["name"].startswith("CITY_Stores")}
groups = []                                                              # one camp in the build data: two drums, missiles, perhaps a net, in this order
for n in sorted(stores):
    if not groups or ("Drums" in stores[n]["mesh"] and "Drums" not in stores[groups[-1][-1]]["mesh"]): groups.append([])
    groups[-1].append(n)
out, moves = [], []
moving = [g for g in groups if any(id(stores[n]) in hit for n in g)]
gone = {n for g in moving for n in g}
for p in hit.values():
    if p["name"].startswith(("CITY_Street", "CITY_Trees")): out.append([p["name"], p["origin"][0], p["origin"][1], "stands in a building place of the Soviet base"]); gone.add(p["name"])
rest = [p for p in SOLID if p["name"] not in gone]
soot = {i: d for i, d in enumerate(D["decals"]) if d["kind"] == "spill" and any(math.hypot(d["x"] - stores[n]["origin"][0], d["y"] - stores[n]["origin"][1]) < 260 for n in stores)}
for g in moving:
    P = [stores[n] for n in g]; c = np.mean([p["origin"][:2] for p in P], axis=0); best = None
    for r in range(200, 7001, 100):
        for k in range(max(12, r // 40)):
            s = np.array((math.cos(2 * math.pi * k / max(12, r // 40)), math.sin(2 * math.pi * k / max(12, r // 40)))) * r
            if not R_OK(c + s): continue
            for turn in (0, 45, -45, 90, -90, 135, -135, 180):
                a = math.radians(turn); M = np.array(((math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))))              # row vectors
                go = lambda q: (np.asarray(q, float) - c) @ M + c + s
                polys = [go(p["poly"]) for p in P]
                if any(abs(q[:, 1]).max() > 34600 or q[:, 0].max() > 22000 for q in polys): continue
                if any(np.hypot(q[:, 0] - 8500, q[:, 1] + 28500).min() < 5200 for q in polys): continue                      # the inside of the yard stays free for units
                if any(not apart(q, rect(v, 0.5)) for q in polys for v in R.values()): continue
                if any(not apart(q, o["poly"], 100.0) for q in polys for o in rest if math.dist(o["centre"], q.mean(0)) < 3500): continue
                if any(not G[3][int((y + 35000) // 50), int((x + 22500) // 50)] for q in polys for x, y in np.vstack([q, q.mean(0)[None]])): continue      # open ground for a light tank: level, no other closed place
                best = (go, turn, s); break
            if best is not None: break
        if best is not None: break
    if best is None: print("NO ROOM within 70 m for", g); continue
    go, turn, s = best
    for p in P: q = go(p["origin"][:2]); moves.append([p["name"], p["origin"][0], p["origin"][1], round(q[0]), round(q[1]), turn])
    for i, d in soot.items():
        if math.hypot(d["x"] - c[0], d["y"] - c[1]) < 400: q = go((d["x"], d["y"])); moves.append(["MARK_spill_%04d" % i, d["x"], d["y"], round(q[0]), round(q[1]), turn])
    rest += [dict(p, poly=go(p["poly"]), centre=list(go(p["centre"]))) for p in P]
    print("group of %d from (%d,%d) moves %.0f m, turned %d, to (%d,%d): %s" % (len(g), *c, math.hypot(*s) / 100, turn, *(c + s), " ".join(n[-4:] for n in g)))
for n, v in inside.items():
    print("%-12s" % n, "in the way and not mine to move:", [(p["name"], p["instance"], p["centre"], "destructible" if p["destructible"] else "stays") for p in v if p["name"] not in gone] or "nothing")
print("pieces that go:", [o[0] for o in out])
if len(sys.argv) > 2: json.dump(dict(out=out, moves=moves), open(sys.argv[2], "w"), indent=1)
