"""Frees building places in the Soviet yard.  python yard_plan.py <rects.json> [out.json] [places.json]
places.json, chosen by hand: {"CITY_Stores_0722": [x, y, direction of the long side in degrees]}, named by the first piece of a group; only checked, not searched. Better than the search in a narrow yard.
rects.json: {"name": [centre x, centre y, size x, size y, margin]} in metres.  Reads solid_base.json (req/solid_list.py), the saved walk grid and the build data.
Groups of stores (drums, missiles, net, soot mark) that stand in a rectangle move together to the nearest free place beside it, street pieces alone; trees in it go.
Pieces that left_out.json takes out count as gone.
Prints everything else solid that is in the way: houses, BACK_, FILL_, other teams.  Changes nothing itself."""
import json, math, sys
import numpy as np
from scipy import ndimage
from PIL import Image, ImageDraw
W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"
GRID, GEN = "r8wire", "gen_r8wire"          # the state before the stores moved, like solid_base.json; renew all three (solid_list.py, gap_grid.py) before the next plan
R = {n: v for n, v in json.load(open(sys.argv[1])).items()}
GONE = {e[0] for e in json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/left_out.json")) if len(e) == 4}
SOLID = [p for p in json.load(open(W + "solid_base.json"))["pieces"] if p["name"] not in GONE]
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


def passages_stay(polys):
    """No way of the heaviest tank closes: in the 60 m around, open ground that hung together still does."""
    c = np.vstack(polys).mean(0); j, i = int((c[1] + 35000) // 50), int((c[0] + 22500) // 50)
    y0, x0 = max(0, j - 60), max(0, i - 60); free = NOW[y0:j + 60, x0:i + 60]
    im = Image.new("L", free.shape[::-1])
    for q in polys: ImageDraw.Draw(im).polygon([((x + 22500) / 50 - x0, (y + 35000) / 50 - y0) for x, y in q], fill=1)
    shut = ndimage.distance_transform_edt(np.array(im) == 0) * 50 < 450.0                   # half of a 9 m way
    after = free & ~shut
    wide = lambda f: ndimage.label(f, np.ones((3, 3)))[0]
    a, b = wide(free), wide(after)
    for k in range(1, a.max() + 1):
        parts = np.unique(b[(a == k) & after]); parts = [q for q in parts if (b == q).sum() > 100]
        if len(parts) > 1: return False
    return True


NOW = G[0] > 0
STREET = lambda q: q[0] < 1800 + 0.354 * (q[1] + 21000) + 700 or (7700 < q[0] < 10800 and q[1] > -24400)       # the quay road with its houses, the avenue to the north
HAND = json.load(open(sys.argv[3])) if len(sys.argv) > 3 else {}


def by_hand(P, x, y, along):
    """The group turned so that its largest piece lies along the wanted direction, middle at x, y; says what is wrong with the place."""
    q = max((p["poly"] for p in P), key=lambda q: np.ptp(q[:, 0]) * np.ptp(q[:, 1])); _, v = np.linalg.eigh(np.cov(q.T)); turn = round((along - math.degrees(math.atan2(v[1, 1], v[0, 1])) + 90) % 180 - 90)
    a = math.radians(turn); M = np.array(((math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a)))); mid = q.mean(0); s = np.array((x, y), float)
    go = lambda k: (np.asarray(k, float) - mid) @ M + s
    polys, bad = [go(p["poly"]) for p in P], []
    bad += [n for n, v in R.items() if any(not apart(q, rect(v)) for q in polys)]
    bad += [o["name"] for o in rest if any(not apart(q, o["poly"], 400.0 if o["name"].startswith("RES_") else 60.0) for q in polys)]
    bad += ["closed ground (%d,%d)" % (c[0], c[1]) for q in polys for c in np.vstack([q, q.mean(0)[None]]) if not G[3][int((c[1] + 35000) // 50), int((c[0] + 22500) // 50)]]
    bad += ["map edge"] * any(abs(q[:, 1]).max() > 34700 for q in polys) + ["a way closes"] * (not passages_stay(polys))
    print("   by hand", P[0]["name"], "from (%d,%d) to (%d,%d)" % (*np.vstack([p["poly"] for p in P]).min(0), *np.vstack(polys).max(0)), "wrong:" if bad else "place is good", *bad)
    return go, turn, s - mid


R_OK = lambda q: abs(q[1]) < 34600 and q[0] < 22000 and G[3][int((q[1] + 35000) // 50), int((q[0] + 22500) // 50)]
for p in SOLID: p["poly"] = np.array(p["outline"], float)
inside = {n: [p for p in SOLID if not apart(p["poly"], rect(v))] for n, v in R.items()}
hit = {id(p): p for v in inside.values() for p in v}
stores = {p["name"]: p for p in SOLID if p["name"].startswith(("CITY_Stores", "CITY_Street"))}
groups = []                                                              # one camp in the build data: two drums, missiles, perhaps a net, in this order
for n in sorted(stores):
    if not groups or "_Street_" in n or ("Drums" in stores[n]["mesh"] and "Drums" not in stores[groups[-1][-1]]["mesh"]): groups.append([])
    groups[-1].append(n)
out, moves = [], []
moving = [g for g in groups if any(id(stores[n]) in hit for n in g)]
gone = {n for g in moving for n in g}
for p in hit.values():
    if p["name"].startswith("CITY_Trees"): out.append([p["name"], p["origin"][0], p["origin"][1], "stands in a building place of the Soviet base"]); gone.add(p["name"])
rest = [p for p in SOLID if p["name"] not in gone]
soot = {i: d for i, d in enumerate(D["decals"]) if d["kind"] == "spill" and any(math.hypot(d["x"] - stores[n]["origin"][0], d["y"] - stores[n]["origin"][1]) < 260 for n in stores)}
for g in moving:
    P = [stores[n] for n in g]; c = np.mean([p["origin"][:2] for p in P], axis=0); best = by_hand(P, *HAND[g[0]]) if g[0] in HAND else None
    for r in range(200, 9001, 100) if best is None else ():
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
                if any(not apart(q, o["poly"], 600.0 if o["name"].startswith("RES_") else 100.0) for q in polys for o in rest if math.dist(o["centre"], q.mean(0)) < 3500): continue
                if any(not G[3][int((y + 35000) // 50), int((x + 22500) // 50)] for q in polys for x, y in np.vstack([q, q.mean(0)[None]])): continue      # open ground for a light tank: level, no other closed place
                if any(STREET(v) for q in polys for v in q) or not passages_stay(polys): continue
                best = (go, turn, s); break
            if best is not None: break
        if best is not None: break
    if best is None: print("NO ROOM within 90 m for", g); continue
    go, turn, s = best
    im = Image.new("L", NOW.shape[::-1])
    for p in P: ImageDraw.Draw(im).polygon([((x + 22500) / 50, (y + 35000) / 50) for x, y in go(p["poly"])], fill=1)
    NOW &= ndimage.distance_transform_edt(np.array(im) == 0) * 50 >= 300.0
    for p in P: q = go(p["origin"][:2]); moves.append([p["name"], p["origin"][0], p["origin"][1], round(q[0]), round(q[1]), turn])
    for i, d in soot.items():
        if math.hypot(d["x"] - c[0], d["y"] - c[1]) < 400: q = go((d["x"], d["y"])); moves.append(["MARK_spill_%04d" % i, d["x"], d["y"], round(q[0]), round(q[1]), turn])
    rest += [dict(p, poly=go(p["poly"]), centre=list(go(p["centre"]))) for p in P]
    print("group of %d from (%d,%d) moves %.0f m, turned %d, to (%d,%d): %s" % (len(g), *c, math.hypot(*s) / 100, turn, *(c + s), " ".join(n[-4:] for n in g)))
for n, v in inside.items():
    print("%-12s" % n, "in the way and not mine to move:", [(p["name"], p["instance"], p["centre"], "destructible" if p["destructible"] else "stays") for p in v if p["name"] not in gone] or "nothing")
print("pieces that go:", [o[0] for o in out])
if len(sys.argv) > 2: json.dump(dict(out=out, moves=moves), open(sys.argv[2], "w"), indent=1)
