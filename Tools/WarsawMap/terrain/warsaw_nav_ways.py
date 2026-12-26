"""Offline: the layout tool's own ways per class, thinned to legs, for warsaw_nav_check.py.
    python Source/Tools/WarsawMap/terrain/warsaw_nav_ways.py   ->  Saved/Warsaw/terrain/gen/nav_ways.json + reach_<class> masks as nav_masks.npz"""
import json
import math
import os
import sys

import numpy as np

ROOT = "D:/UE5Projects/RTS_Survival/"
sys.path.insert(0, ROOT + "MapDesigner/Warsaw")
from check_warsaw import CLASSES, World, path_length_cm  # noqa: E402

OUT = ROOT + "Saved/Warsaw/terrain/gen/"
GOALS = ("ford_e", "ford_e2", "cr_n", "cr_m", "cr_s", "pocket_oldtown", "pocket_brewery", "pocket_power", "ambush_1", "ambush_2", "ambush_3",
         "west_gate", "weigh", "dump", "truck", "junction", "palmhouse", "boats", "rad_base", "met_base", "met_island", "rad_island", "met_low", "rad_saxon", "met_west")
ESC, STEPS = ("ksiazeca", "karowa", "mostowa"), (-10300.0, -1500.0, 8200.0)
W = World(ROOT + "MapDesigner/Warsaw/warsaw_C.layout.json")
# the task's rule: on the escarpment only ramps and the three steps climb; on the quay the slipways and the four fallen pieces
cliff = np.asarray(W.spec.raw["mission"]["cliff"], float)
order = np.argsort(cliff[:, 0])
X, Y = W.xy[..., 0], W.xy[..., 1]
top, foot = (np.interp(X, cliff[order, 0], cliff[order, k]) for k in (1, 2))
face = (Y > top + 500) & (Y < foot - 500)
for r in ESC:
    face &= ~W.footprint(r)
for x in STEPS:
    face &= np.abs(X - x) > 260
W.masks["infantry"] |= face
W.cache.clear()


def thin(cells, step=5500.0):
    pts = [np.asarray(W.R.to_world(*c), float) for c in cells]
    out, run = [pts[0]], 0.0
    for a, b in zip(pts[:-1], pts[1:]):
        run += math.hypot(*(b - a))
        if run >= step:
            out.append(b)
            run = 0.0
    if math.hypot(*(out[-1] - pts[-1])) > 1.0:
        out.append(pts[-1])
    return [[round(float(v)) for v in p] for p in out]


def way(cls, a, b, shut):
    cells = W.route(cls, a, b, shut, cells=True)
    return None if cells is None else {"metres": round(path_length_cm(W.R, cells) / 100.0), "way": thin(cells)}


routes = {}
ids = {f.id for f in W.spec.features}
for g in GOALS:
    if g in ids:
        routes["hq to " + g] = {c: way(c, "hq", g, ("south_postern",)) for c in CLASSES}
        routes["hq to " + g] = {c: v for c, v in routes["hq to " + g].items() if v and not (c in ("medium", "heavy") and g in ("ford_e2", "cr_m"))}
for g in ("ambush_1", "ambush_2", "ambush_3"):
    for p in ("pocket_oldtown", "pocket_brewery", "pocket_power"):
        routes["%s to %s" % (g, p[7:])] = {c: way(c, g, p, ("west_gate", "south_postern")) for c in ("medium",)}
for r in ESC:
    others = tuple(q for q in ESC if q != r)
    routes["only %s to Old Town" % r] = {c: way(c, "hq", "pocket_oldtown", others + ("west_gate", "south_postern")) for c in ("small", "medium", "heavy")}
for p in W.spec.paths:
    if p.raw.get("wa") in ("raid", "convoy", "convoy_b"):
        cls = p.raw.get("vehicle_class") or ("medium" if p.raw["wa"] == "raid" else "heavy")
        pts = [np.asarray(q, float) for q in p.pts]
        length = sum(math.hypot(*(b - a)) for a, b in zip(pts[:-1], pts[1:])) / 100.0
        routes[p.id] = {c: {"metres": round(length), "way": [[round(float(v)) for v in q] for q in pts]} for c in (("medium", "heavy") if p.raw["wa"] == "convoy_b" else (cls,))}
at = lambda f: [float(v) for v in W.at[f]]


def across(fid, reach=1500.0):
    f = W.f[fid]
    b = math.radians(f.raw["bearing"])
    d = (math.cos(b), math.sin(b))
    return [at(fid)[k] - reach * d[k] for k in (0, 1)], [at(fid)[k] + reach * d[k] for k in (0, 1)]


closed = []
for fid in ("ford_e2", "cr_m"):
    a, b = across(fid)
    closed.append([fid + " straight over", a, b, ["medium", "heavy"], 80.0])
gate, post, vault = at("west_gate"), at("south_postern"), at("vault")
out_ = lambda g: [g[k] + (g[k] - (18700.0, -17900.0)[k]) * 0.18 for k in (0, 1)]
closed += [["main gate shut: outside to vault", out_(gate), vault, list(CLASSES), 1e9], ["second way shut: outside to vault", out_(post), vault, list(CLASSES), 1e9]]
for x in (-28000.0, -15000.0, 3000.0, 11500.0, 17000.0):
    t, f = (float(np.interp(x, cliff[order, 0], cliff[order, k])) for k in (1, 2))
    closed.append(["slope at x %d" % x, [x, f + 500.0], [x, t - 500.0], list(CLASSES), 60.0])
for x in STEPS:
    t, f = (float(np.interp(x, cliff[order, 0], cliff[order, k])) for k in (1, 2))
    closed.append(["stone steps at x %d, vehicles" % x, [x, f + 450.0], [x, t - 450.0], ["small", "medium", "heavy"], 60.0])
_c, _s = math.cos(math.radians(18.0)), math.sin(math.radians(18.0))          # 2.2 m between the vault's dock ramp and the fort wall: squads yes, vehicles no
_strip = lambda y: [16800.0 - 1540.0 * _c - y * _s, -18800.0 - 1540.0 * _s + y * _c]
closed.append(["strip west of the vault, vehicles", _strip(-1300.0), _strip(1300.0), ["small", "medium", "heavy"], 40.0])
routes["Old Town to the second way"] = {}                       # up to 11 m before its doors, as a squad or tank would gather there
for c in CLASSES:
    e = way(c, "pocket_oldtown", "south_postern", ("west_gate",))
    if e:
        e["way"][-1] = [round(v) for v in out_(post)]
    routes["Old Town to the second way"][c] = e
for name in ("hq to west_gate", "convoy"):                       # the gate is shut at the start: the way ends 11 m in front of it, not in the doors
    for e in routes.get(name, {}).values():
        if e and math.hypot(e["way"][-1][0] - gate[0], e["way"][-1][1] - gate[1]) < 900.0:
            e["way"][-1] = [round(v) for v in out_(gate)]
os.makedirs(OUT, exist_ok=True)
with open(OUT + "nav_ways.json", "w") as handle:
    json.dump({"routes": routes, "closed": closed}, handle, indent=1)
np.savez_compressed(OUT + "nav_masks.npz", **{c: W.masks[c] for c in CLASSES}, cell=W.R.cell, xmax=W.R.xmax, ymin=W.R.ymin)
for k, v in routes.items():
    print("%-28s" % k, {c: (e["metres"], len(e["way"])) if e else None for c, e in v.items()})
