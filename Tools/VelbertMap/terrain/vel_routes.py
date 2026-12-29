"""Routes over the finished ground, before any editor runs: the generator's heights and closed ground against the layout tool's numbers.

    python Source/Tools/VelbertMap/terrain/vel_routes.py      after vel_terrain_gen.py

Reads V:/RR_Velbert/terrain/gen/, out_C/check.txt. Writes gen/routes.txt and gen/nav_ways.json (ways and closed places for vel_nav_check.py)."""
import json
import math
import os
import re

import numpy as np
from scipy import ndimage, sparse
from scipy.sparse import csgraph

import vel_terrain_gen as G
from vel_terrain_gen import BRG

CLASSES = {"infantry": 35.0, "small": 120.0, "medium": 160.0, "heavy": 200.0}
CHECK = os.path.join(G.ROOT, "MapDesigner", "MissionIdeas", "decoy", "out_C", "check.txt")
GOALS = ("goal", "goal_2", "goal_3", "workshop", "control", "garrison", "fob", "radixite", "metal", "radixite_2", "metal_2", "radixite_3", "battery", "battery_2", "battery_3", "garrison_2", "garrison_3",
         "garrison_4", "garrison_5", "ambush", "spawn", "exit", "bonus", "hidden")
K = 2                                                 # cells of 2 m
# from, to, classes that may not get through, the way round is at least so long (m)
# The saved map has the broken bridge hb2 OPEN for every class: navigation that is empty when the map is saved can never open in play. The running game shuts it for medium and heavy tanks.
# VELBERT_HB2=shut: the table for state 0, only on paper (routes_hb2_shut.txt).
HB2_SHUT = os.environ.get("VELBERT_HB2") == "shut"
CLOSED = [("footbridge 1 north bank to south bank", (2700, -2400), (4500, 3600), ("small", "medium", "heavy"), 250),
          ("footbridge 2", (7200, 18900), (7500, 24900), ("small", "medium", "heavy"), 250),
          ("stair 1", (3900, -1800), (3000, -5400), ("small", "medium", "heavy"), 250), ("stair 2", (4500, 3300), (4500, 6900), ("small", "medium", "heavy"), 250),
          ("stair 3", (7200, 19800), (6000, 16500), ("small", "medium", "heavy"), 250), ("stair 4", (6300, 24300), (7500, 28200), ("small", "medium", "heavy"), 225),
          ("spur between stump hill and hill 1", (3300, -21800), (8000, -20600), ("infantry", "small", "medium", "heavy"), 300),
          ("wall of hill 1, west", (-12500, -9000), (-8500, -9000), ("infantry", "small", "medium", "heavy"), 60),
          ("wall of hill 2, north", (15800, 9000), (12200, 9000), ("infantry", "small", "medium", "heavy"), 60),
          ("down into ravine 1", (-24000, -1200), (-24000, 2000), ("infantry", "small", "medium", "heavy"), 60)]

if HB2_SHUT:
    CLOSED.append(("broken bridge", (-7900, 17500), (-6900, 24900), ("medium", "heavy"), 600))


class Ways:
    def __init__(self, gen):
        self.g = gen
        gen.shut = gen.closed_ground()
        gx, gy = np.gradient(gen.Z, axis=0) / 100.0, np.gradient(gen.Z, axis=1) / 100.0
        steep = np.degrees(np.arctan(np.hypot(gx, gy))) > 42.0
        solid = np.zeros(G.SHAPE, dtype=bool)
        for r in gen.spec.regions:
            if r.kind == "rock":
                solid |= gen.polygon(r.raw["polygon"])
        base = steep | gen.shut | solid | ((gen.d_out > 0) & ~gen.corridor)
        self.blocked = {}
        for cls, radius in CLASSES.items():
            m = base.copy()
            for i in BRG.STAIRS:
                s, v, half = gen.frames[i]
                m = np.where((np.abs(s) <= half + 100) & (np.abs(v) <= 250), cls != "infantry", m)
                m |= (np.abs(s) <= half + 60) & (np.abs(v) > 250) & (np.abs(v) <= 420)
            for i in BRG.CROSSINGS:
                c = BRG.crossing(i)
                s, v, _ = gen.frames[i]
                s0, s1, clear = c["deck_from_to_m"][0] * 100, c["deck_from_to_m"][1] * 100, c["clear_width_m"] * 50
                deck = (s >= s0 - 100) & (s <= s1 + 100) & (np.abs(v) <= clear)
                if i == "hb2" and HB2_SHUT:
                    hole = deck & (gen.deep > 0.03) & (v > 100)
                    m = np.where(deck & ~hole, cls in ("medium", "heavy"), m) | hole
                else:
                    m = np.where(deck, i[0] == "f" and cls != "infantry", m)
            r = max(0.0, radius - 60.0) / 100.0                     # cells are 1 m: a little less than the agent
            free = ndimage.distance_transform_edt(~m) > r
            self.blocked[cls] = ~free
        self.shape = (G.VX // K, G.VY // K)
        self.cache, self.graphs = {}, {}

    def cell(self, p):
        r, c = self.g.rc(p[0], p[1])
        return min(r // K, self.shape[0] - 1), min(c // K, self.shape[1] - 1)

    def graph(self, cls):
        if cls not in self.graphs:
            R, C = self.shape
            free = ~self.blocked[cls][: R * K, : C * K].reshape(R, K, C, K).any(axis=(1, 3)) if cls != "infantry" else self.blocked[cls][: R * K, : C * K].reshape(R, K, C, K).mean(axis=(1, 3)) < 0.5
            idx = np.arange(R * C).reshape(R, C)
            i, j, w = [], [], []
            for dr, dc in ((0, 1), (1, 0), (1, 1), (1, -1)):
                a = (slice(0, R - dr), slice(max(0, -dc), C - max(0, dc)))
                b = (slice(dr, R), slice(max(0, dc), C - max(0, -dc)))
                ok = free[a] & free[b]
                if dr and dc:
                    ok &= free[slice(0, R - 1), slice(max(0, dc), C - max(0, -dc))] & free[slice(1, R), slice(max(0, -dc), C - max(0, dc))]
                i.append(idx[a][ok]), j.append(idx[b][ok]), w.append(np.full(ok.sum(), K * math.hypot(dr, dc)))
            self.graphs[cls] = (sparse.coo_matrix((np.concatenate(w), (np.concatenate(i), np.concatenate(j))), shape=(R * C, R * C)).tocsr(), free)
        return self.graphs[cls]

    def snap(self, cls, p):
        free = self.graph(cls)[1]
        r, c = self.cell(p)
        rr, cc = np.mgrid[max(0, r - 7):r + 8, max(0, c - 7):c + 8]
        ok = free[np.minimum(rr, self.shape[0] - 1), np.minimum(cc, self.shape[1] - 1)]
        if not ok.any():
            return None
        d = np.where(ok, np.hypot(rr - r, cc - c), 1e9)
        k = d.argmin()
        return rr.flat[k], cc.flat[k]

    def field(self, cls, start):
        key = (cls, tuple(start))
        if key not in self.cache:
            at = self.snap(cls, start)
            self.cache[key] = csgraph.dijkstra(self.graph(cls)[0], directed=False, indices=at[0] * self.shape[1] + at[1], return_predecessors=True) if at else None
        return self.cache[key]

    def route(self, cls, a, b):
        """(metres or None, [(x, y)] about every 40 m)"""
        f, to = self.field(cls, a), self.snap(cls, b)
        if f is None or to is None:
            return None, []
        k = to[0] * self.shape[1] + to[1]
        if not np.isfinite(f[0][k]):
            return None, []
        cells, length = [], float(f[0][k])
        while k >= 0:
            cells.append(k)
            k = f[1][k]
        cells = cells[::-1]
        pick = cells[::20] + ([cells[-1]] if (len(cells) - 1) % 20 else [])
        pts = [[round(G.SIZE_X / 2 - (q // self.shape[1] + 0.25) * K * 100), round(-G.SIZE_Y / 2 + (q % self.shape[1] + 0.25) * K * 100)] for q in pick]
        return length, pts


def expected():
    out = {}
    for line in open(CHECK, encoding="utf-8"):
        m = re.match(r"\w+\s+(\w+)\s+\d+ \| inf\s+(\S+) sma\s+(\S+) med\s+(\S+) hea\s+(\S+)", line)
        if m:
            out[m[1]] = [None if v == "-" else float(v) for v in m.groups()[1:]]
    return out


def main(gen=None):
    if gen is None:
        gen = G.Gen()
        gen.build_heights()
    ways, want, lines, bad, routes = Ways(gen), expected(), [], 0, {}
    lines.append("route from the HQ, finished ground / layout in m")
    for g in GOALS:
        at = [float(v) for v in gen.feature(g).points[0]]
        row, entry = "%-14s" % g, {}
        for k, cls in enumerate(CLASSES):
            L, pts = ways.route(cls, gen.hq, at)
            w = want[g][k]
            if not HB2_SHUT and cls in ("medium", "heavy") and w and w > 1.2 * want[g][1]:      # the layout's numbers are for the broken bridge
                w = want[g][1]
            ok = (L is None) == (w is None) and (L is None or abs(L - w) <= 0.08 * w + 12.0)
            bad += not ok
            row += "%16s" % (("-" if L is None else "%d" % L) + "/" + ("-" if w is None else "%d" % w) + ("" if ok else " !"))
            if L is not None:
                entry[cls] = {"metres": round(L), "way": [[round(float(gen.hq[0])), round(float(gen.hq[1]))]] + pts[1:-1] + [at]}
        routes[g] = entry
        lines.append(row)
    # the inspection column, leg by leg with the layout's own points; every point must stand on the mesh of every class (nav_check: strict)
    home = [[float(x), float(y)] for x, y in next(p.raw["points"] for p in gen.spec.paths if p.id == "home")]
    home[5] = [20600.0, 10500.0]                                                    # 5 m south of the layout: the point itself lies 2 m from the wall of ramp r3 (the package mission knows)
    spawn = [float(v) for v in gen.feature("spawn").points[0]]
    legs = [("north entry, out of sight", [32300.0, -15100.0], spawn), ("spawn - column 1", spawn, home[1])]
    legs += [("column %d - %d" % (k, k + 1), home[k], home[k + 1]) for k in range(len(home) - 1)] + [("column end - out of sight", home[-1], [23750.0, 39800.0])]
    base_to_lie = ("forward base - lie 3, hb2 open", [float(v) for v in gen.feature("fob").points[0]], [float(v) for v in gen.feature("goal_3").points[0]])
    for name, a, b in legs + ([] if HB2_SHUT else [base_to_lie]):
        row, entry, straight = "%-28s" % name, {}, math.hypot(b[0] - a[0], b[1] - a[1]) / 100.0
        for cls in CLASSES:
            L, pts = ways.route(cls, a, b)
            bad += L is None
            row += "%16s" % ("%s/%d%s" % ("-" if L is None else "%d" % L, straight, " !" if L is None else ""))
            if L is not None:
                entry[cls] = {"metres": round(max(L, straight)), "way": [a] + pts[1:-1] + [b]}
        routes[name] = entry
        lines.append(row)
    # hill 1 held by the player: ramp r1 and r2 shut, how far must a tank from the north drive to the workshop?
    north, shop = (22300.0, -10800.0), (-7000.0, -30800.0)
    hill = {}
    for cls in ("medium", "heavy"):
        a, pts = ways.route(cls, north, shop)
        hill[cls] = {"open_m": round(a or 0), "open": [list(north)] + pts[1:-1] + [list(shop)]}
        lines.append("%s from the northern road to the workshop, hill 1 open: %s m" % (cls, a and round(a)))
    keep = {c: m.copy() for c, m in ways.blocked.items()}
    for i in ("r1", "r2"):
        s, v, half = gen.frames[i]
        for c in ways.blocked:
            ways.blocked[c] |= (np.abs(s) < 300) & (np.abs(v) < 1200)
    ways.graphs, ways.cache = {}, {}
    for cls in ("medium", "heavy"):
        b, pts = ways.route(cls, north, shop)
        hill[cls].update(held_m=round(b or 0), held=[list(north)] + pts[1:-1] + [list(shop)])
        lines.append("%s from the northern road to the workshop, hill 1 held (ramps 1 and 2 shut): %s m (layout about 1084)" % (cls, b and round(b)))
    ways.blocked, ways.graphs, ways.cache = keep, {}, {}
    lines.append("must be closed (direct way), allowed only as a way round of at least the length in brackets")
    for name, a, b, shut, least in CLOSED:
        for cls in shut:
            L, _ = ways.route(cls, a, b)
            ok = L is None or L >= least
            bad += not ok
            lines.append("%s %-40s%-10s%s (%d)" % ("ok  " if ok else "OPEN", name, cls, "closed" if L is None else "%d m round" % L, least))
    for cls in CLASSES:
        f = ways.field(cls, gen.hq)
        free = ways.graph(cls)[1]
        lines.append("%s reaches %.0f %% of the play area" % (cls, 100.0 * (np.isfinite(f[0]).reshape(ways.shape) & free).sum() * K * K / gen.inside.sum()))
    lines.append("not as wanted: %d" % bad)
    with open(G.OUT + ("/routes_hb2_shut.txt" if HB2_SHUT else "/routes.txt"), "w") as handle:
        handle.write("\n".join(lines) + "\n")
    with open(G.OUT + ("/nav_ways_hb2_shut.json" if HB2_SHUT else "/nav_ways.json"), "w") as handle:
        json.dump({"hill_one": hill, "routes": routes, "strict": [[n, a, b] for n, a, b in legs], "closed": [[n, a, b, s, m] for n, a, b, s, m in CLOSED]}, handle)
    print("\n".join(lines))
    return bad


if __name__ == "__main__":
    main()
