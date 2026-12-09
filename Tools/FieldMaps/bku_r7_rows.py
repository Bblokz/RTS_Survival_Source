"""Field_BerlinKanal round 7 (2026-12-09): the round-6 row houses rebuilt more spacious. Offline; writes
r6/rows_<tag>.json for bku_r7.apply_rows7() (which also places the arches and keeps the footprint decal rects).

    python bku_r7_rows.py <dump tag> <out tag> [--seed 7]        # whole map only: apply_rows clears every row actor

Owner (2026-12-09, two screenshots): "make the ruins more spacious so infantry can navigate inside, create some arc
ways to enter the gardens and increase the area the garden walls surround". What changed against bku_r6_rows.py:
- one RNG per block (seeded by block id), so a change in one block does not reshuffle the others;
- a 4 m alley between neighbouring houses (ALLEY). Its street mouth gets a garden archway
  (BP_BerlinRuin_G1_GardenArch, 2.4 m passage, infantry only) or a low wall with a gate, or stays open;
- open pieces first: B plots (front + back facade) are 15 m deep with an empty floor (the B8 debris bed, which
  nav-blocks the whole plot, only in a third of them), E5 / E7 shells scaled up to 1.15 (the kit's filler limit);
  wall cores (E3, B7) and heap fins are rare;
- mostly one terrace per block, so the walled gardens run from the houses' backs to the far street (double terraces
  only where both rows still leave 11 m of garden); a garden divider on every other party line only (two plots share
  a garden); gates in the garden street walls become archways about half the time;
- every house writes a footprint decal rect ("decals": slab under solid houses, floor-plan trace under open shells).
Round-6 header follows.

Field_BerlinKanal round 2+: Berlin perimeter blocks (Blockrandbebauung) with walled back gardens, in place of the
loose ruin scatter of the original dressing.

Per block (layout region blk_*, kinds town / rough):
- Corners: the corner piece is squared to the streets (the first build turned E1/B5 to the 45-degree diagonal).
  E1_CornerTower fronts local +X and -Y (turret at +X/-Y), B5_CornerL fronts +X and +Y. At most one E1 per block.
- Long edges: one continuous terrace between the corners on a single building line 1 m inside the block edge, party
  walls touching. The span is filled exactly from E3_CoreRow (30 m terrace with a gateway), B7_WallCore (16 m),
  B plots (12 m: facade, back wall, debris bed), E5 / E7 / E4 houses, frontage scaled 0.92-1.08 to close the span.
  Bombed gaps (E6 heap or a bare debris bed) leave the neighbour's party wall standing as a B4 firewall when the
  neighbour is tall. Rough blocks: more gaps, more stubs and heaps.
- Short edges: a 1.9 m garden wall on the street line with a gate, sometimes one small house in the middle.
- Inside: back gardens, one strip per house of the shallower row (or both rows back to back with a spine wall when
  there is room), low dividing walls on the party lines, now and then a piece missing; a dead tree or a heap.
Every footprint keeps clear of roads, round-5 lanes, rails, canal and the design keep-zones; a slot that fails stays
open (rubble only). Existing ruins, skirts, heaps, trees (and their char-only nav blockers) inside the block are
listed for removal.
"""
import argparse
import json
import math
import os
import random

import numpy as np

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
R6 = SAVED + "r6/"
TERRAIN = SAVED + "terrain/"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
RUIN_BP = ENV + "Berlin/RuinKit/Blueprints/BP_BerlinRuin_"
HEAP_BP = ENV + "Berlin/RuinKit/Cover/BP_BerlinCoverHeap_"
GARDEN_BP = ENV + "Berlin/GardenWalls/BP_BerlinGarden_"
TREE_BP = ENV + "DestructableEnvActor/BP_Scorch_Dest_Dead"
FOOT = "SM_BerlinFoot_"

# local bounds (cm, mesh): x = depth (+X = street front), y = frontage. feet: (mesh, x, y, yaw)
PIECES = {
    "E3_CoreRow": dict(x=(-710, 768), y=(-1500, 1500), h=1840,
                       feet=[("RowStrip", 650, 750, 0), ("RowStrip", 650, -750, 0), ("RowStrip", -575, 750, 180),
                             ("RowStrip", -575, -750, 180)]),
    "B7_WallCore": dict(x=(-640, 640), y=(-800, 800), h=1145, feet=[("RowStrip", 525, 0, 0), ("RowStrip", -525, 0, 180)]),
    "E5_Shell1St_A": dict(x=(-528, 528), y=(-633, 628), h=460, feet=[("Shell_A", 0, 0, 0)]),
    "E5_Shell1St_B": dict(x=(-529, 529), y=(-628, 628), h=460, feet=[("Shell_B", 0, 0, 0)]),
    "E7_HalfHouse_A": dict(x=(-334, 328), y=(-420, 431), h=796, feet=[("HalfHouse_A", 0, 0, 0)]),
    "E7_HalfHouse_B": dict(x=(-324, 324), y=(-425, 425), h=796, feet=[("HalfHouse_B", 0, 0, 0)]),
    "E4_StubRing_A": dict(x=(-475, 475), y=(-528, 528), h=115, feet=[("StubHeap", 0, 0, 0)]),
    "E4_StubRing_B": dict(x=(-475, 475), y=(-528, 528), h=115, feet=[("StubHeap", 0, 0, 0)]),
    "E6_HeapFin_A": dict(x=(-480, 472), y=(-529, 530), h=620, feet=[("StubHeap", 0, 0, 0)]),
    "E6_HeapFin_B": dict(x=(-477, 477), y=(-530, 530), h=620, feet=[("StubHeap", 0, 0, 0)]),
    "BPLOT": dict(x=(-673, 673), y=(-600, 600), h=0, feet=[("SlabPlot_A", 0, 0, 0)]),
    "BPLOT_STUB": dict(x=(-640, 640), y=(-450, 450), h=124, feet=[("StubHeap", 0, 0, 0)]),
    "GAP": dict(x=(-450, 450), y=(-500, 500), h=0, feet=[]),
}
CORNERS = {
    # fronts: local axis of each street face, its offset, and the extent of the piece along that street
    "E1_CornerTower": dict(x=(-780, 1075), y=(-1225, 930), sy=-1, h=2080, feet=[("CornerTenement", 150, -150, 0)]),
    "B5_CornerL": dict(x=(-350, 493), y=(-350, 510), sy=+1, h=1110, feet=[("CornerL", 0, 0, 0)]),
    # r7b: half the B5 corners become gutted E5 shells (B5 is a solid rubble mass with one 63 m2 nav box)
    "E5_Shell1St_A": dict(x=(-528, 528), y=(-633, 628), sy=+1, h=460, feet=[("Shell_A", 0, 0, 0)]),
    "E5_Shell1St_B": dict(x=(-529, 529), y=(-628, 628), sy=+1, h=460, feet=[("Shell_B", 0, 0, 0)]),
}
CORNER_SHELL_P = 0.5
TALL = {"E3_CoreRow", "B7_WallCore", "E1_CornerTower", "BPLOT3"}
INSET = 100.0               # building line inside the block edge
GARDEN_RUN = 400.0
GARDEN_HALF = {"run": 200.0, "long": 400.0}
MAIN_ROAD_CLEAR, BRANCH_CLEAR, STREET_CLEAR, TRACK_CLEAR, RAIL_CLEAR = 1150.0, 900.0, 550.0, 420.0, 600.0
ALLEY = 400.0               # r7: gap between neighbouring houses = one garden-wall slot = the archway's width
ALLEY_MAX = 600.0           # r7: alleys may widen to this to close a terrace (an arch stands in the middle)
ARCH = "G1_GardenArch"      # ruin-kit piece (RuinKit/Blueprints/BP_BerlinRuin_G1_GardenArch), +X along the wall
PLOT_HALF = 640.0           # r7: B plot facades stand this far either side of the plot centre (r6: 450)
PLOT_RECT = 760.0           # r7: B plot depth half incl. the facades' aprons
SHELL_SCALE = (1.0, 1.15)   # r7: E5 / E7 / E4 shells scaled in plan (kit filler limit 1.15)


def dist_seg(p, a, b):
    ab = b - a
    t = np.clip(((p - a) @ ab) / max(float(ab @ ab), 1e-9), 0.0, 1.0)
    return np.linalg.norm(p - (a + np.outer(t, ab) if p.ndim == 2 else a + t * ab), axis=-1)


def dist_poly(pts, line):
    line = np.asarray(line, float)
    d = np.full(len(pts), 1e12)
    for a, b in zip(line[:-1], line[1:]):
        d = np.minimum(d, dist_seg(pts, a, b))
    return d


class Gen:
    def __init__(self, dump_tag, seed):
        self.L = json.load(open(TERRAIN + "BKU_layout.json"))
        self.dump = json.load(open(R6 + "dump_%s.json" % dump_tag))
        self.r5 = json.load(open(SAVED + "r5/BKU_r5.json"))
        self.seed = seed
        self.rng = random.Random(seed)
        self.out = {"remove_actors": [], "remove_feet": [], "ruins": [], "feet": [], "walls": [], "props": [],
                    "blocks": [], "rects": [], "arches": [], "decals": []}
        self.hrects = []
        lines = []
        for p in self.L["paths"]:
            clear = {"main_road": MAIN_ROAD_CLEAR, "branch_road": BRANCH_CLEAR}.get(p["id"])
            if clear is None:
                clear = STREET_CLEAR if p["kind"] == "road" else TRACK_CLEAR
            lines.append((p["points"], clear))
        lines.append((self.L["rail_line"], RAIL_CLEAR))
        for s in self.L.get("sidings", []):
            lines.append((s, RAIL_CLEAR))
        for lane in self.r5["lanes"]:
            lines.append((lane["points"], lane["width"] / 2.0 + 250.0))
        lines.append((self.L["canal"]["axis"], self.L["canal"]["half_cm"] + 450.0))
        self.lines = lines
        f = {x["id"]: x for x in self.L["features"]}
        keep = [(f["hq"]["points"][0], 6800.0), (f["director"]["points"][0], 4800.0),
                (f["battery_dest"]["points"][0], 1800.0), (f["radio_post"]["points"][0], 1200.0),
                (f["fork"]["points"][0], 1400.0)]
        for x in self.L["features"]:
            if x["id"].startswith("slot_"):
                keep.append((x["points"][0], 1300.0))
            if x["kind"] == "defense_point":
                keep.append((x["points"][0], 700.0))
        for k in ("road_bridge", "rail_bridge", "weir"):
            keep.append((self.L["dams"][k]["centre"], 2600.0))
        keep.append((self.L["depot"]["centre"], 4200.0))
        self.keep = keep

    # ---------------------------------------------------------------------------------------------- checks
    def rect_pts(self, c, X, Y, x0, x1, y0, y1):
        out = []
        for u in np.linspace(x0, x1, 4):
            for v in np.linspace(y0, y1, 5):
                out.append(c + X * u + Y * v)
        return np.array(out)

    def footprint_ok(self, pts):
        for line, clear in self.lines:
            if dist_poly(pts, line).min() < clear:
                return False
        for q, rad in self.keep:
            if np.min(np.hypot(pts[:, 0] - q[0], pts[:, 1] - q[1])) < rad:
                return False
        return True

    def house(self, bid, c, X, Y, x0, x1, y0, y1, floor="slab"):
        """a house footprint: clip rect for the garden walls + a footprint decal rect. floor: 'slab' (solid house:
        foundation slab with kerb lip) or 'trace' (gutted shell / empty plot: floor-plan footings)."""
        self.hrects.append((np.asarray(c, float), np.asarray(X, float), np.asarray(Y, float), x0, x1, y0, y1))
        self.out["rects"].append([bid, [list(map(float, c + X * u + Y * v)) for u, v in
                                        ((x0, y0), (x0, y1), (x1, y1), (x1, y0))]])
        c2 = np.asarray(c, float) + np.asarray(X, float) * (x0 + x1) / 2.0 + np.asarray(Y, float) * (y0 + y1) / 2.0
        self.out["decals"].append({"kind": floor, "x": round(float(c2[0]), 1), "y": round(float(c2[1]), 1),
                                   "yaw": round(math.degrees(math.atan2(X[1], X[0])) % 360.0, 2),
                                   "depth": round(float(abs(x1 - x0)), 1), "front": round(float(abs(y1 - y0)), 1),
                                   "block": bid})

    def arch(self, c, t, block):
        """garden archway centred on c, its wall line along unit vector t (mesh +X)."""
        shade = self.rng.uniform(0.62, 0.8)
        warm = self.rng.uniform(0.0, 0.05)
        self.out["arches"].append({"piece": ARCH, "x": round(float(c[0]), 1), "y": round(float(c[1]), 1),
                                   "yaw": round(math.degrees(math.atan2(t[1], t[0])) % 360.0, 2), "block": block,
                                   "tint": [round(shade + warm, 3), round(shade, 3), round(shade - warm, 3)],
                                   "soot": round(self.rng.uniform(0.6, 1.2), 3)})

    def clip(self, p0, p1, margin=45.0, min_len=220.0):
        """sub-segments of p0 -> p1 outside every house footprint of the block (grown by margin)."""
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        L = float(np.linalg.norm(p1 - p0))
        if L < 1.0:
            return []
        n = max(2, int(L / 40.0))
        ts = np.linspace(0.0, 1.0, n)
        P = p0 + np.outer(ts, p1 - p0)
        free = np.ones(n, bool)
        for c, X, Y, x0, x1, y0, y1 in self.hrects:
            d = P - c
            u, v = d @ X, d @ Y
            free &= ~((u > x0 - margin) & (u < x1 + margin) & (v > min(y0, y1) - margin) & (v < max(y0, y1) + margin))
        segs, k = [], 0
        while k < n:
            if not free[k]:
                k += 1
                continue
            j = k
            while j + 1 < n and free[j + 1]:
                j += 1
            a, b = P[k], P[j]
            if np.linalg.norm(b - a) >= min_len:
                segs.append((a, b))
            k = j + 1
        return segs

    def clipped_run(self, p0, p1, height, block, **kw):
        n = 0
        for a, b in self.clip(p0, p1):
            n += self.wall_run(a, b, height, block, **kw)
        return n

    # ---------------------------------------------------------------------------------------------- output
    def tint(self):
        shade = self.rng.uniform(0.82, 1.06)
        warm = self.rng.uniform(-0.035, 0.035)
        return [round(shade + warm, 3), round(shade, 3), round(shade - warm, 3)], round(self.rng.uniform(0.55, 1.35), 3)

    def ruin(self, piece, c, yaw, block, sy=1.0, feet=None, bucket=None, sx=1.0):
        t, soot = self.tint()
        self.out["ruins"].append({"piece": piece, "x": round(float(c[0]), 1), "y": round(float(c[1]), 1),
                                  "yaw": round(math.degrees(yaw) % 360.0, 2), "sx": round(sx, 3), "sy": round(sy, 3),
                                  "tint": t, "soot": soot, "block": block})
        bucket = self.rng.randrange(4) if bucket is None else bucket
        ca, sa = math.cos(yaw), math.sin(yaw)
        for mesh, fx, fy, fyaw in (feet or []):
            fy *= sy
            fx *= sx
            # a skirt turned 180 deg swaps which world axis its own x / y scale runs along only by sign: same scales
            self.out["feet"].append({"mesh": FOOT + mesh, "x": round(float(c[0] + fx * ca - fy * sa), 1),
                                     "y": round(float(c[1] + fx * sa + fy * ca), 1),
                                     "yaw": round((math.degrees(yaw) + fyaw) % 360.0, 2), "sx": round(sx, 3),
                                     "sy": round(sy, 3), "bucket": bucket, "block": block})

    def bplot(self, c, X, Y, yaw, block, top, sy):
        """Ger_Berlin B plot: front facade, back wall, maybe a side wall, debris bed, slab-plot skirt."""
        ab = lambda: "A" if self.rng.random() < 0.5 else "B"
        if top <= 1:
            front, back = "B6_Stub_" + ab(), "B6_Stub_" + ab()
        elif top == 2:
            front = "B2_Facade2St_" + ab()
            back = "B2_Facade2St_" + ab() if self.rng.random() < 0.5 else "B6_Stub_" + ab()
        else:
            front = "B3_Facade4St" if self.rng.random() < 0.5 else "B2_Facade2St_" + ab()
            back = "B4_Firewall" if self.rng.random() < 0.5 else "B2_Facade2St_" + ab()
        bucket = self.rng.randrange(4)
        # r7: the facades stand PLOT_HALF out (15 m deep plot) and the floor between them is mostly left open
        self.ruin(front, c + X * PLOT_HALF, yaw, block, sy)
        if self.rng.random() < 0.9:
            self.ruin(back, c - X * PLOT_HALF, yaw + math.pi, block, sy)
        if self.rng.random() < 0.35:
            side = 1.0 if self.rng.random() < 0.5 else -1.0
            self.ruin("B1_Facade1St_" + ab(), c + Y * side * (600.0 * sy - 40.0), yaw + side * math.pi / 2, block)
        skirt = [("SlabPlot_" + ab(), 0, 0, 0)] if top > 1 else [("StubHeap", 0, 0, 0)]
        self.last_open = self.rng.random() >= 0.33
        if not self.last_open:
            self.ruin("B8_DebrisBed", c, yaw, block, sy, feet=skirt, bucket=bucket, sx=1.12)
        else:
            # open floor: the skirt alone (no collision, no nav) plus one small heap against a facade
            yaw_d = math.degrees(yaw)
            ca, sa = math.cos(yaw), math.sin(yaw)
            for mesh, fx, fy, fyaw in skirt:
                self.out["feet"].append({"mesh": FOOT + mesh, "x": round(float(c[0]), 1), "y": round(float(c[1]), 1),
                                         "yaw": round(yaw_d % 360.0, 2), "sx": 1.18, "sy": round(sy, 3),
                                         "bucket": bucket, "block": block})
            q = c + X * self.rng.choice([-1.0, 1.0]) * (PLOT_HALF - 230.0) + Y * self.rng.uniform(-300, 300) * sy
            self.out["props"].append({"bp": HEAP_BP + self.rng.choice(["Brick", "Collapse_S", "Concrete_A"]),
                                      "x": round(float(q[0]), 1), "y": round(float(q[1]), 1),
                                      "yaw": round(self.rng.uniform(0, 360), 1), "s": round(self.rng.uniform(0.6, 0.8), 2),
                                      "block": block, "kind": "heap"})
        return "BPLOT3" if top >= 3 and front == "B3_Facade4St" else "BPLOT"

    def wall_piece(self, piece, c, yaw_deg, block, sx=1.0):
        shade = self.rng.uniform(0.6, 0.78)
        warm = self.rng.uniform(0.0, 0.05)
        self.out["walls"].append({"piece": piece, "x": round(float(c[0]), 1), "y": round(float(c[1]), 1),
                                  "yaw": round(yaw_deg % 360.0, 2), "sx": round(sx, 3), "block": block,
                                  "cpd": [round(shade + warm, 3), round(shade, 3), round(shade - warm, 3),
                                          round(self.rng.uniform(0.8, 1.3), 3)]})

    def wall_run(self, p0, p1, height, block, gaps=(), pier_start=False, breaks=0.0, arch_p=0.5):
        """garden wall p0 -> p1, pieces stretched to fit whole 4 m slots; `gaps` = slot indices left open (gates); each
        other slot is missing with probability `breaks` (shell damage). r7: a gate slot becomes a garden archway with
        probability arch_p (the arch carries its own piers)."""
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        L = float(np.linalg.norm(p1 - p0))
        if L < 150.0:
            return 0
        n = max(1, int(round(L / GARDEN_RUN)))
        slot = L / n
        sx = slot / GARDEN_RUN
        t = (p1 - p0) / L
        yaw = math.degrees(math.atan2(t[1], t[0]))
        gates = set(gaps)
        arches = {k for k in gates if 0 < k < n - 1 and self.rng.random() < arch_p}
        gaps = gates | {k for k in range(n) if self.rng.random() < breaks}
        count = 0
        if pier_start:
            self.wall_piece("Pier_" + height, p0, yaw, block)
        k = 0
        while k < n:
            if k in arches:
                self.arch(p0 + t * slot * (k + 0.5), t, block)
                k += 1
                continue
            if k in gaps:
                if k + 1 < n and (k + 1) not in gaps:
                    self.wall_piece("Pier_" + height, p0 + t * slot * (k + 1), yaw, block)
                k += 1
                continue
            if k + 1 < n and (k + 1) not in gaps and self.rng.random() < 0.55:
                self.wall_piece(height + "Long_A", p0 + t * slot * (k + 1), yaw, block, sx)
                k += 2
            else:
                self.wall_piece("%s_%s" % (height, "B" if self.rng.random() < 0.3 else "A"), p0 + t * slot * (k + 0.5),
                                yaw, block, sx)
                k += 1
            count += 1
        return count

    # ---------------------------------------------------------------------------------------------- block
    DEPTH = {"BPLOT": 2 * PLOT_RECT, "BSTUB": 1280.0, "E3": 1478.0, "B7": 1280.0, "E5": 1060.0 * 1.15,
             "E7": 660.0 * 1.15, "E6": 960.0, "E4": 950.0 * 1.15, "GAP": 600.0}
    SCALED = ("E5", "E7", "E4")          # shells that grow in plan (sx = sy = frontage scale)
    END_SLACK = 700.0                    # r7: open street frontage allowed at the ends of a terrace (cm, both ends)

    def fill_span(self, S, rough, allow_e3, dmax=None):
        """r7: row items with a 4 m alley between neighbours. Frontages scale 1.0-1.15 (the kit never goes below 1);
        what is left (<= END_SLACK) stays open at the two ends. Returns ([(item, width, scale)], slack)."""
        if rough:
            menu = [("E4", 1056.0, 3.0), ("E6", 1060.0, 1.2), ("BSTUB", 900.0, 2.0), ("BPLOT", 1200.0, 2.0),
                    ("E7", 850.0, 1.0), ("GAP", 600.0, 1.0), ("E5", 1260.0, 1.5)]
        else:
            menu = [("BPLOT", 1200.0, 4.0), ("E5", 1260.0, 3.5), ("E7", 850.0, 1.0), ("B7", 1600.0, 0.2),
                    ("E6", 1060.0, 0.2), ("E4", 1056.0, 0.4)]
            if allow_e3:
                menu.append(("E3", 3000.0, 0.6))
        if dmax is not None:
            menu = [m for m in menu if self.DEPTH[m[0]] <= dmax]
        best = []
        for _ in range(500):
            seq, tot, tries = [], 0.0, 0
            while tries < 30:
                tries += 1
                gap = ALLEY if seq else 0.0
                names = [m for m in menu if tot + gap + m[1] <= S + 1.0]
                if not names:
                    break
                m = self.rng.choices(names, [m[2] for m in names])[0]
                if seq and seq[-1][0] == m[0] and m[0] in ("GAP", "E6", "E3"):
                    continue
                seq.append(m)
                tot += gap + m[1]
            if not seq:
                continue
            n_alley = len(seq) - 1
            raw = sum(m[1] for m in seq)
            sc = min(1.15, max(1.0, (S - ALLEY * n_alley) / raw))
            slack = S - ALLEY * n_alley - raw * sc
            # what scaling cannot take widens the alleys (up to ALLEY_MAX), the rest stays open at the two ends
            widen = min(ALLEY_MAX - ALLEY, slack / n_alley) if n_alley else 0.0
            slack -= widen * n_alley
            if 0.0 <= slack <= self.END_SLACK:
                score = slack / 1000.0 + widen / 2000.0 + (0.3 if seq[0][0] == "GAP" or seq[-1][0] == "GAP" else 0.0)                     - 0.03 * len(seq)
                best.append((score, [(m[0], m[1] * sc, sc) for m in seq], slack, ALLEY + widen))
        if not best:
            return None, 0.0, ALLEY
        best.sort(key=lambda b: b[0])
        pick = self.rng.choice(best[:6])
        return pick[1], pick[2], pick[3]

    def block(self, reg):
        bid, kind = reg["id"], reg["kind"]
        self.rng = random.Random("%s/%d" % (bid, self.seed))      # r7: one stream per block
        rough = kind == "rough"
        P = np.asarray(reg["points"], float)
        cen = P.mean(axis=0)
        n = len(P)
        edges = []
        for i in range(n):
            a, b = P[i], P[(i + 1) % n]
            t = (b - a) / np.linalg.norm(b - a)
            nrm = np.array([t[1], -t[0]])
            if nrm @ ((a + b) / 2 - cen) < 0:
                nrm = -nrm
            edges.append(dict(a=a, b=b, t=t, n=nrm, L=float(np.linalg.norm(b - a)), i=i))
        lens = [e["L"] for e in edges]
        long_i = 0 if lens[0] + lens[2] >= lens[1] + lens[3] else 1
        longs = [edges[long_i], edges[long_i + 2]]
        shorts = [edges[1 - long_i], edges[3 - long_i]]
        rec = {"id": bid, "kind": kind, "rows": [], "gardens": 0, "walls": 0, "skipped": 0}
        self.hrects = []
        # ---- corners: (corner point, edge with X front, edge with Y front)
        corner_len = {}            # (edge index, end 'a'/'b') -> extent taken along that edge from its end
        corner_depth = {}
        e1_left = 0 if rough else (1 if self.rng.random() < 0.6 else 0)
        for i in range(n):
            ea, eb = edges[i - 1], edges[i]                 # corner P[i] joins edge i-1 (end b) and edge i (end a)
            pc = P[i]
            roll = self.rng.random()
            if rough and roll < 0.45 or (not rough and roll < 0.12):
                continue                                    # bombed corner: open (heap placed later maybe)
            piece = "E1_CornerTower" if e1_left > 0 and min(ea["L"], eb["L"]) > 3200 and self.rng.random() < 0.5 \
                else "B5_CornerL"
            if piece == "B5_CornerL" and self.rng.random() < CORNER_SHELL_P:
                piece = "E5_Shell1St_" + ("A" if self.rng.random() < 0.5 else "B")
            C = CORNERS[piece]
            # local X -> one edge normal, local Y -> sy * other normal: choose the proper rotation
            for n1, n2 in ((ea, eb), (eb, ea)):
                X = n1["n"]
                Yr = np.array([-X[1], X[0]])                 # rot90(X) = world dir of local +Y
                if np.allclose(Yr, C["sy"] * n2["n"], atol=0.25):
                    break
            else:
                continue
            Y = Yr
            yaw = math.atan2(X[1], X[0])
            fx = C["x"][1]
            fy = C["y"][1] if C["sy"] > 0 else -C["y"][0]
            c = pc - n1["n"] * (INSET + fx) - n2["n"] * (INSET + fy)
            # along edge n1 (X front) the piece spans local y (toward the other end of n1's edge)
            ext_n1 = (C["y"][1] - C["y"][0])
            ext_n2 = (C["x"][1] - C["x"][0])
            pts = self.rect_pts(c, X, Y, C["x"][0], C["x"][1], C["y"][0], C["y"][1])
            if not self.footprint_ok(pts):
                rec["skipped"] += 1
                continue
            if piece == "E1_CornerTower":
                e1_left -= 1
            self.ruin(piece, c, yaw, bid, feet=C["feet"])
            self.house(bid, c, X, Y, C["x"][0], C["x"][1], C["y"][0], C["y"][1],
                       "trace" if piece.startswith("E5") else "slab")
            end1 = "b" if n1 is ea else "a"
            end2 = "b" if n2 is ea else "a"
            corner_len[(n1["i"], end1)] = ext_n1 + INSET
            corner_len[(n2["i"], end2)] = ext_n2 + INSET
            corner_depth[(n1["i"], end1)] = ext_n2 + INSET
            corner_depth[(n2["i"], end2)] = ext_n1 + INSET
        # ---- mode: two terraces back to back, or one terrace with its gardens walled to the other street
        W = float(abs((longs[1]["a"] - longs[0]["a"]) @ longs[0]["n"]))
        # Berlin perimeter blocks: houses on both long streets wherever two rows still leave >= 7 m of back yard
        # r7: double terraces only where both rows still leave 11 m of garden; otherwise mostly one terrace
        dmax = (W - 2.0 * INSET - 1100.0) / 2.0
        single = dmax < 900.0 or self.rng.random() < (0.8 if not rough else 0.85)
        if single and self.rng.random() < 0.5:
            longs = [longs[1], longs[0]]
        rec["mode"] = "single" if single else "double"
        # ---- long rows
        backs = []
        row_items = []
        allow_e3 = [self.rng.random() < 0.55, False]
        if allow_e3[0] and self.rng.random() < 0.5:
            allow_e3 = [False, True]
        for k, e in enumerate(longs):
            # r7: an alley (with maybe an arch) between a corner house and the terrace too
            has_a, has_b = (e["i"], "a") in corner_len, (e["i"], "b") in corner_len
            u0 = corner_len.get((e["i"], "a"), INSET) + (ALLEY if has_a else 20.0)
            u1 = e["L"] - corner_len.get((e["i"], "b"), INSET) - (ALLEY if has_b else 20.0)
            if u1 - u0 < 1250.0 and not (single and k == 1):
                # too short for a house between the corner alleys: the terrace runs up to the corners as in r6
                has_a = has_b = False
                u0 = corner_len.get((e["i"], "a"), INSET) + 20.0
                u1 = e["L"] - corner_len.get((e["i"], "b"), INSET) - 20.0
            S = u1 - u0
            if single and k == 1:
                # the garden street front: a wall on the building line, a gate per two or three gardens
                p0 = e["a"] + e["t"] * u0 - e["n"] * INSET
                p1 = e["a"] + e["t"] * u1 - e["n"] * INSET
                nslot = max(1, int(round(S / GARDEN_RUN)))
                # one 4 m gate slot per two or three gardens (a garden is ~6-8 m of frontage)
                gates = set(range(self.rng.choice([1, 2]), nslot - 1, self.rng.choice([4, 5]))) if nslot > 3 else {nslot // 2}
                rec["walls"] += self.clipped_run(p0, p1, "Med" if (not rough and self.rng.random() < 0.65) else "Low",
                                                 bid, gaps=gates, pier_start=True, breaks=0.05 if not rough else 0.15)
                backs.append((e, [(u0, u1, 0.0)]))
                rec["rows"].append(["street wall"])
                continue
            seq, slack, alley = self.fill_span(S, rough, allow_e3[k], None if single else dmax) if S > 800                 else (None, 0.0, ALLEY)
            back = []
            if seq is None:
                rec["skipped"] += 1
                backs.append((e, [(u0, u1, 900.0)]))
                continue
            X = e["n"]
            Y = np.array([-X[1], X[0]])
            yaw = math.atan2(X[1], X[0])
            sgnY = 1.0 if Y @ e["t"] > 0 else -1.0
            u = u0 + slack * self.rng.uniform(0.25, 0.75)
            items = []
            for name, w, sc in seq:
                mid = u + w / 2.0
                line_pt = e["a"] + e["t"] * mid - e["n"] * INSET
                items.append([name, u, u + w, sc, line_pt])
                u += w + alley
            prev_tall = None
            for j, (name, ua, ub, sc, lp) in enumerate(items):
                if name == "BPLOT":
                    top = self.rng.choice([2, 3, 3]) if not rough else self.rng.choice([1, 2])
                    c = lp - X * PLOT_RECT
                    pts = self.rect_pts(c, X, Y, -PLOT_RECT, PLOT_RECT, -600 * sc, 600 * sc)
                    if not self.footprint_ok(pts):
                        rec["skipped"] += 1
                        back.append((ua, ub, 300.0))
                        continue
                    tag = self.bplot(c, X, Y, yaw, bid, top, sc)
                    self.house(bid, c, X, Y, -PLOT_RECT, PLOT_RECT, -600 * sc, 600 * sc,
                               "trace" if self.last_open else "slab")
                    depth = 2 * PLOT_RECT
                    items[j].append(tag)
                elif name == "BSTUB":
                    c = lp - X * 640.0
                    pts = self.rect_pts(c, X, Y, -640, 640, -450 * sc, 450 * sc)
                    if not self.footprint_ok(pts):
                        rec["skipped"] += 1
                        back.append((ua, ub, 300.0))
                        continue
                    self.bplot(c, X, Y, yaw, bid, 1, sc * 0.75)
                    self.house(bid, c, X, Y, -640, 640, -450 * sc, 450 * sc, "trace")
                    depth = 1280.0
                    items[j].append("BPLOT")
                elif name == "GAP":
                    c = lp - X * 500.0
                    pts = self.rect_pts(c, X, Y, -450, 450, -300 * sc, 300 * sc)
                    if self.footprint_ok(pts) and self.rng.random() < 0.6:
                        self.out["props"].append({"bp": HEAP_BP + self.rng.choice(["Brick", "Collapse_S", "Block"]),
                                                  "x": round(float(c[0]), 1), "y": round(float(c[1]), 1),
                                                  "yaw": round(self.rng.uniform(0, 360), 1),
                                                  "s": round(self.rng.uniform(0.8, 1.05), 2), "block": bid,
                                                  "kind": "heap"})
                    depth = 600.0
                    items[j].append("GAP")
                else:
                    piece = {"E3": "E3_CoreRow", "B7": "B7_WallCore"}.get(name)
                    if piece is None:
                        piece = {"E5": "E5_Shell1St_", "E7": "E7_HalfHouse_", "E4": "E4_StubRing_",
                                 "E6": "E6_HeapFin_"}[name] + ("A" if self.rng.random() < 0.5 else "B")
                    D = PIECES[piece]
                    sx = sc if name in self.SCALED else 1.0          # r7: shells grow in plan, not only along the street
                    c = lp - X * D["x"][1] * sx
                    # frontage centre: the mesh's y range is not centred on its pivot for some pieces
                    c = c - Y * ((D["y"][0] + D["y"][1]) / 2.0) * sc
                    pts = self.rect_pts(c, X, Y, D["x"][0] * sx, D["x"][1] * sx, D["y"][0] * sc, D["y"][1] * sc)
                    if not self.footprint_ok(pts):
                        rec["skipped"] += 1
                        back.append((ua, ub, 300.0))
                        continue
                    self.ruin(piece, c, yaw, bid, sc, feet=D["feet"], sx=sx)
                    self.house(bid, c, X, Y, D["x"][0] * sx, D["x"][1] * sx, D["y"][0] * sc, D["y"][1] * sc,
                               "trace" if name in ("E5", "E4") else "slab")
                    depth = (D["x"][1] - D["x"][0]) * sx
                    items[j].append(piece)
                back.append((ua, ub, depth))
            # firewalls: a tall house beside a gap keeps its party wall standing
            for j, it in enumerate(items):
                if len(it) < 6 or it[5] not in ("GAP",) and not it[5].startswith("E6"):
                    continue
                for nb, side in ((j - 1, "a"), (j + 1, "b")):
                    if 0 <= nb < len(items) and len(items[nb]) >= 6 and items[nb][5] in TALL:
                        ub_ = items[j][1] if side == "a" else items[j][2]
                        p = e["a"] + e["t"] * ub_ - e["n"] * (INSET + 650.0)
                        self.ruin("B4_Firewall", p, math.atan2(e["t"][1], e["t"][0]) + (math.pi if side == "b" else 0.0),
                                  bid)
                        break
            # r7: alley mouths on the street line: a garden archway (60 %) or open
            placed = [(it[1], it[2]) for it in items if len(it) >= 6]
            mouths = [(ub_ + ua_) / 2.0 for (_, ub_), (ua_, _) in zip(placed[:-1], placed[1:]) if ua_ - ub_ > ALLEY - 50.0]     # skipped houses leave no mouth
            if placed and has_a:
                mouths.append(placed[0][0] - ALLEY / 2.0)
            if placed and has_b:
                mouths.append(placed[-1][1] + ALLEY / 2.0)
            for um in mouths:
                if self.rng.random() < 0.6:
                    q = e["a"] + e["t"] * um - e["n"] * INSET
                    if self.footprint_ok(np.array([q - e["t"] * 200.0, q, q + e["t"] * 200.0])):
                        self.arch(q, e["t"], bid)
                        rec["arches"] = rec.get("arches", 0) + 1
            backs.append((e, back))
            row_items.append(items)
            rec["rows"].append([s[0] for s in seq])
        # ---- gardens: between the two long rows' back lines
        self.gardens(bid, longs, shorts, backs, corner_len, rough, rec)
        self.out["blocks"].append(rec)

    def gardens(self, bid, longs, shorts, backs, corner_len, rough, rec):
        eA, eB = longs
        W = float(abs((eB["a"] - eA["a"]) @ eA["n"]))       # block depth (between the long edges)
        if len(backs) < 2:
            return
        dA = max(d for _, _, d in backs[0][1]) + INSET
        dB = max(d for _, _, d in backs[1][1]) + INSET
        D = W - dA - dB - 100.0
        if D < 450.0:
            return
        X = eA["n"]                                          # outward from A; gardens run -X from A's back line
        height_side = "Med" if not rough else "Low"
        # interior along-edge range (A's coordinate): between the short edges' building lines, minus corner depth
        LA = eA["L"]
        backA = eA["a"] - X * dA                            # point on A's back line at u = 0
        single = all(d == 0.0 for _, _, d in backs[1][1])
        spine = D >= 800.0 and not single
        split = dA + D / 2.0 if spine else dA + D
        # back lines (low walls) of row A and row B: the gardens' house side stays open (houses close it)
        # side-street walls along the short edges, on the street line, between the corner pieces' depths
        for se in shorts:
            # the short edge runs across the depth; its interior part spans from dA to W - dB (from A)
            # find which end of the short edge touches A
            a, b = se["a"], se["b"]
            if abs((a - eA["a"]) @ X) < abs((b - eA["a"]) @ X):
                p_from_A = lambda s: a + (b - a) / se["L"] * s
                endA, endB = "a", "b"
            else:
                p_from_A = lambda s: b + (a - b) / se["L"] * s
                endA, endB = "b", "a"
            s0 = max(dA, corner_len.get((se["i"], endA), 0.0)) + 20.0
            s1 = W - max(dB, corner_len.get((se["i"], endB), 0.0)) - 20.0
            if s1 - s0 < 300.0:
                continue
            p0 = p_from_A(s0) - se["n"] * INSET
            p1 = p_from_A(s1) - se["n"] * INSET
            pts = np.array([p0 + (p1 - p0) * f for f in np.linspace(0, 1, 6)])
            if not self.footprint_ok(pts):
                continue
            n = max(1, int(round(np.linalg.norm(p1 - p0) / GARDEN_RUN)))
            gate = {self.rng.randrange(n)} if n >= 2 else set()
            rec["walls"] += self.clipped_run(p0, p1, height_side, bid, gaps=gate, pier_start=True,
                                             breaks=0.05 if not rough else 0.15)
        # dividers on row A's party lines and row B's party lines, from each back line to the split
        for (e, back), dback, to in ((backs[0], dA, split), (backs[1], dB, W - split)):
            Xe = e["n"]
            # r7: the party line is the alley's centre line; a divider on every other one (two plots share a garden)
            party = [((ub + ua2) / 2.0, max(d, d2)) for (ua, ub, d), (ua2, ub2, d2) in zip(back[:-1], back[1:])]
            phase = self.rng.randrange(2)
            party = [pl for k_, pl in enumerate(party) if k_ % 2 == phase]
            # the corner houses' party walls continue as garden walls too
            if back and back[0][2] > 0.0 and corner_len.get((e["i"], "a"), 0.0) > INSET + 50.0:
                party.insert(0, (back[0][0], back[0][2]))
            if back and back[-1][2] > 0.0 and corner_len.get((e["i"], "b"), 0.0) > INSET + 50.0:
                party.append((back[-1][1], back[-1][2]))
            for u, dmax in party:
                if self.rng.random() < (0.12 if rough else 0.05):
                    continue
                p0 = e["a"] + e["t"] * u - Xe * (dmax + INSET + 40.0)
                reach = (W - INSET - 25.0) if (single and e is eA) else ((split if e is eA else W - split) - 30.0)
                p1 = e["a"] + e["t"] * u - Xe * reach
                if (p1 - p0) @ (-Xe) < 250.0:
                    continue
                rec["walls"] += self.clipped_run(p0, p1, "Low", bid, breaks=0.05 if not rough else 0.12)
            # contents per strip
            for (ua, ub, d) in back:
                wdt = ub - ua
                if wdt < 500.0:
                    continue
                d0 = d + INSET + 40.0
                depth_strip = (split if e is eA else W - split) - d0
                if depth_strip < 400.0:
                    continue
                mid = e["a"] + e["t"] * ((ua + ub) / 2.0) - Xe * (d0 + depth_strip / 2.0)
                if not self.clip(mid - e["t"] * 50.0, mid + e["t"] * 50.0, min_len=60.0):
                    continue
                q = mid + e["t"] * self.rng.uniform(-0.25, 0.25) * wdt + Xe * self.rng.uniform(-0.2, 0.2) * depth_strip
                r = self.rng.random()
                if r < 0.5:
                    s = self.rng.uniform(0.85, 1.2)
                    self.out["props"].append({"bp": TREE_BP + ("Willow" if self.rng.random() < 0.25 else "Tree"),
                                              "x": round(float(q[0]), 1), "y": round(float(q[1]), 1),
                                              "yaw": round(self.rng.uniform(0, 360), 1), "s": round(s, 2), "block": bid,
                                              "kind": "tree"})
                elif r < 0.65:
                    self.out["props"].append({"bp": HEAP_BP + self.rng.choice(["Brick", "Concrete_A", "Block"]),
                                              "x": round(float(q[0]), 1), "y": round(float(q[1]), 1),
                                              "yaw": round(self.rng.uniform(0, 360), 1),
                                              "s": round(self.rng.uniform(0.6, 0.85), 2), "block": bid, "kind": "heap"})
                rec["gardens"] += 1
        if spine:
            p0 = eA["a"] + eA["t"] * (INSET + 300.0) - X * split
            p1 = eA["a"] + eA["t"] * (LA - INSET - 300.0) - X * split
            rec["walls"] += self.clipped_run(p0, p1, "Low" if self.rng.random() < 0.6 else "Med", bid,
                                             breaks=0.1 if not rough else 0.3)

    # ---------------------------------------------------------------------------------------------- removal
    def removal(self, regs):
        def inside(poly, x, y, grow):
            P = np.asarray(poly, float)
            c = P.mean(axis=0)
            Q = c + (P - c) * (1.0 + grow / max(1.0, float(np.linalg.norm(P - c, axis=1).min())))
            inside_ = False
            for i in range(len(Q)):
                (x1, y1), (x2, y2) = Q[i], Q[(i + 1) % len(Q)]
                if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
                    inside_ = not inside_
            return inside_
        trees = []
        for e in self.dump:
            lab = e["label"]
            x, y = e["loc"][0], e["loc"][1]
            for r in regs:
                if lab.startswith(("BKU_Ruin_", "BKU_Dress_Heap", "BKU_Dress_Cover", "BKU_Dress_Tree")) and \
                        "Backdrop" not in lab and inside(r["points"], x, y, 300.0):
                    self.out["remove_actors"].append(lab)
                    if lab.startswith("BKU_Dress_Tree"):
                        trees.append((x, y))
                    break
                if lab.startswith("BKU_Foot_"):
                    for inst in e.get("inst", []):
                        for k, it in enumerate(inst["items"]):
                            if inside(r["points"], it[0], it[1], 300.0):
                                self.out["remove_feet"].append([lab, inst["comp"], it[0], it[1]])
        for e in self.dump:
            if e["class"] == "RTS_BP_NavBlocker_CharOnly_C":
                if any(math.hypot(e["loc"][0] - x, e["loc"][1] - y) < 300.0 for x, y in trees):
                    self.out["remove_actors"].append(e["label"])
        # unique
        self.out["remove_actors"] = sorted(set(self.out["remove_actors"]))
        seen, feet = set(), []
        for f in self.out["remove_feet"]:
            k = (f[0], f[1], round(f[2]), round(f[3]))
            if k not in seen:
                seen.add(k)
                feet.append(f)
        self.out["remove_feet"] = feet


# ---------------------------------------------------------------------------------------------- footprint decals
# Field_DesertFelsentor pass 8 atlas (Docs/Environment/FootprintDecals.md) with map-local Berlin-toned MIs
# (bku_r7.make_foot_mis). Image right = bearing yaw, image down = yaw + 90; su along right, sv along down.
FOOT_MI = "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_BerlinKanal/Footprint/MI_BKU_Foot_"
FOOT_KEYS = {"slab": "A0_FoundationSlab", "trace": "B1_FloorPlanTrace", "soot": "B0_WallBaseSoot",
             "apron": "B3_GritApron"}
FOOT_SORT = {"slab": 2, "trace": 2, "soot": 6, "apron": 7}
SLAB_MARGIN = 330.0         # slab past the walls (skirt margin + the kerb lip outside the rubble), as in the desert map
TRACE_MARGIN = 25.0         # footings under the shell walls


def foot_decals(decals, seed):
    rng = random.Random(seed * 31 + 5)
    out = []

    def add(key, c, right, su, sv, mirror=None, g=None):
        if mirror is None:
            mirror = key in ("slab", "trace", "soot") and rng.random() < 0.5
        out.append({"key": key, "mat": FOOT_MI + FOOT_KEYS[key], "x": round(float(c[0]), 1), "y": round(float(c[1]), 1),
                    "yaw": round(math.degrees(math.atan2(right[1], right[0])) % 360.0, 2), "su": round(su),
                    "sv": round(sv), "sort": FOOT_SORT[key], "mirror": bool(mirror),
                    "g": round(rng.uniform(0.5, 1.0) if g is None else g, 2), "a": 1.0})

    for d in decals:
        c = np.array([d["x"], d["y"]])
        t = math.radians(d["yaw"])
        X = np.array([math.cos(t), math.sin(t)])           # out of the house front (street side)
        Y = np.array([-X[1], X[0]])
        key = d["kind"]
        inset, margin, max_aspect = (0.075, SLAB_MARGIN, 1.5) if key == "slab" else (0.11, TRACE_MARGIN, 2.2)
        dep = (d["depth"] + 2 * margin) / (1 - 2 * inset)
        fro = (d["front"] + 2 * margin) / (1 - 2 * inset)
        # long rects are tiled along their long axis so no cell stretches past max_aspect
        long_axis, lng, shrt = (Y, fro, dep) if fro >= dep else (X, dep, fro)
        n = max(1, int(math.ceil(lng / shrt / max_aspect)))
        for k in range(n):
            cc = c + long_axis * (lng * ((k + 0.5) / n - 0.5))
            q = rng.randrange(4)
            right = [long_axis, np.array([-long_axis[1], long_axis[0]])][q % 2] * (1 if q < 2 else -1)
            along = lng / n if q % 2 == 0 else shrt
            across = shrt if q % 2 == 0 else lng / n
            add(key, cc, right, along, across)
        if key == "slab":
            # soot strip on the street face: image top = the wall, so image down points out of the house (+X)
            down = X
            right = np.array([down[1], -down[0]])
            sv = 1000.0
            line_v = 0.30
            cs = c + X * (d["depth"] / 2.0 + 150.0 + (0.5 - line_v) * sv)
            add("soot", cs, right, d["front"] + 200.0, sv)
    return out


RUB = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/MI_BerlinRubbleDecal_"


def rubble_decals(decals, seed):
    """Berlin rubble decals (bku_polish_gen convention: half = 200 * s, color (1, g, mirror ? 0 : 1, a), sort 3) for the
    rebuilt houses: brick spill fans at the street front and in the alleys, ash and soot on open shell floors.
    Fan yaw: a fan whose wall lies at bearing B takes yaw B + 90 (berlin-rubble-decals)."""
    rng = random.Random(seed * 17 + 3)
    out = []

    def add(cell, q, yaw, s_):
        mirror = rng.random() < 0.5
        out.append({"mat": RUB + cell, "x": round(float(q[0]), 1), "y": round(float(q[1]), 1),
                    "yaw": round(yaw % 360.0, 2), "half": round(200.0 * s_, 1), "depth": 180.0,
                    "color": [1.0, round(rng.uniform(0.82, 1.0), 3), 0.0 if mirror else 1.0, round(rng.uniform(0.85, 1.0), 3)],
                    "sort": 3, "kind": "rubble_" + cell[3:]})

    for d in decals:
        c = np.array([d["x"], d["y"]])
        t = math.radians(d["yaw"])
        X = np.array([math.cos(t), math.sin(t)])
        Y = np.array([-X[1], X[0]])
        th = math.degrees(t)
        # street front: the wall is behind the fan (bearing th + 180)
        for _ in range(rng.choice([1, 1, 2])):
            q = c + X * (d["depth"] / 2.0 + 220.0) + Y * rng.uniform(-0.35, 0.35) * d["front"]
            add(rng.choice(["00_BrickSpillFan", "00_BrickSpillFan", "06_RoofTiles", "10_GlassShards"]), q,
                th + 180.0 + 90.0 + rng.uniform(-12, 12), rng.uniform(0.9, 1.3))
        # one side toward an alley
        side = rng.choice([-1.0, 1.0])
        q = c + Y * side * (d["front"] / 2.0 + 150.0) + X * rng.uniform(-0.3, 0.3) * d["depth"]
        add("00_BrickSpillFan", q, th + (90.0 if side > 0 else -90.0) + 180.0 + 90.0 + rng.uniform(-12, 12),
            rng.uniform(0.7, 1.0))
        if d["kind"] == "trace":
            q = c + X * rng.uniform(-0.2, 0.2) * d["depth"] + Y * rng.uniform(-0.2, 0.2) * d["front"]
            add(rng.choice(["09_AshSoot", "08_CharredTimber", "04_PlasterDust"]), q, rng.uniform(0, 360),
                rng.uniform(1.1, 1.6))
    return out


FIRE_COUNT = 18
FIRE_SPACING = 3600.0       # cm between fires
SOUND_SPACING = 7500.0      # the BusFire loop: full volume within 30 m of the ear, silent at 70 m (Att_BerlinSpot)


def fires(decals, seed, keep):
    """burning ruins like Ger_Berlin's east (NS_BerlinAtmo_Fire_Ruin + flame light + S_BerlinSpot_BusFire): inside open
    shells and plots against the back wall, a few in front of solid houses' street faces. One sound loop per
    SOUND_SPACING so no two identical loops share an ear."""
    rng = random.Random(seed * 13 + 11)
    cands = []
    for d in decals:
        c = np.array([d["x"], d["y"]])
        t = math.radians(d["yaw"])
        X = np.array([math.cos(t), math.sin(t)])
        Y = np.array([-X[1], X[0]])
        if d["kind"] == "trace":
            q = c - X * max(0.0, d["depth"] / 2.0 - 230.0) + Y * rng.uniform(-0.3, 0.3) * d["front"]
            cands.append((q, "ruin", 1.0))
        elif rng.random() < 0.25:
            q = c + X * (d["depth"] / 2.0 - 120.0) + Y * rng.uniform(-0.3, 0.3) * d["front"]
            cands.append((q, "ruin", 0.75))
    rng.shuffle(cands)
    cands.sort(key=lambda e: -e[2])
    out = []
    for q, kind, scale in cands:
        if len(out) >= FIRE_COUNT:
            break
        if any(math.hypot(q[0] - f["x"], q[1] - f["y"]) < FIRE_SPACING for f in out):
            continue
        if any(math.hypot(q[0] - k[0][0], q[1] - k[0][1]) < k[1] * 0.5 for k in keep):
            continue
        out.append({"x": round(float(q[0]), 1), "y": round(float(q[1]), 1), "kind": kind,
                    "scale": round(scale * rng.uniform(0.85, 1.15), 2), "phase": rng.randrange(6), "sound": False})
    for f in out:
        if all(math.hypot(f["x"] - g["x"], f["y"] - g["y"]) >= SOUND_SPACING for g in out if g["sound"]):
            f["sound"] = True
    return out


SKIP_BLOCKS = {"blk_9", "blk_31", "blk_36", "blk_37"}       # depot props, radio post, church + graveyard


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dump")
    ap.add_argument("tag")
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--blocks_from", default="r3", help="rows tag whose block list is rebuilt (keeps POI blocks out)")
    a = ap.parse_args()
    g = Gen(a.dump, a.seed)
    want = [b["id"] for b in json.load(open(R6 + "rows_%s.json" % a.blocks_from))["blocks"]]
    regs = [r for r in g.L["regions"] if r["id"] in want]
    assert sorted(r["id"] for r in regs) == sorted(want), "block list differs from rows_%s" % a.blocks_from
    g.removal(regs)
    for r in regs:
        g.block(r)
    g.out["foot_decals"] = foot_decals(g.out["decals"], a.seed)
    g.out["rubble_decals"] = rubble_decals(g.out["decals"], a.seed)
    g.out["fires"] = fires(g.out["decals"], a.seed, g.keep)
    print("fires %d, with sound %d" % (len(g.out["fires"]), sum(f["sound"] for f in g.out["fires"])))
    json.dump(g.out, open(R6 + "rows_%s.json" % a.tag, "w"), indent=0)
    print("blocks %d, ruins %d, feet %d, walls %d, arches %d, props %d, decals %d, remove actors %d, remove feet %d" % (
        len(g.out["blocks"]), len(g.out["ruins"]), len(g.out["feet"]), len(g.out["walls"]), len(g.out["arches"]),
        len(g.out["props"]), len(g.out["foot_decals"]), len(g.out["remove_actors"]), len(g.out["remove_feet"])))
    for b in g.out["blocks"]:
        print(b["id"], b["kind"], b.get("mode"), b["rows"], "gardens", b["gardens"], "walls", b["walls"],
              "arches", b.get("arches", 0), "skipped", b["skipped"])


if __name__ == "__main__":
    main()
