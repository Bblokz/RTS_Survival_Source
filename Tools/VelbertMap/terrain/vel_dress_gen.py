"""First dressing of Ger_Velbert that belongs to the terrain: edges of the roads, scree and blocks on the hills, growth past the play border, marks on the ground, resources.

    python Source/Tools/VelbertMap/terrain/vel_dress_gen.py      after vel_terrain_gen.py -> V:/RR_Velbert/terrain/gen/dress.json (read by vel_dress_place.py)

Not here, other packages: heather, grass, thorn, stumps, boulders, rock walls (Heath), rails (Workshop), poles, fences (Village, Guns), bridges, everything inside the rings (Decoy)."""
import json
import math
import os

import numpy as np
from scipy import ndimage

import vel_terrain_gen as tg
from vel_terrain_gen import BRG, fbm, noise, resample, smoothstep

from vel_forms import HOLLOWS

RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
HEATH = ()
HEATH_COVER, WIND = 0.42, 70.0                                                # share of the heath ground that carries closed stands; the way the dead grass lies
TRACKS = ["/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Decals/MI_Decal_Dirt_Tracks_%02d_BerlinFilm" % i for i in (1, 2, 3)]
RAD_SET = [("Radixite/Resource_Radixite_Crater0", 0, 0, 0), ("Radixite/Resource_Radixite_Crystal_Large", 950, -900, 25), ("Radixite/Resource_Radixite_Crystal_LargePoint", -800, 600, 0),
           ("Radixite/Resource_Radixite_Crystal", 750, 850, 40), ("Radixite/Resource_Radixite_Crystal", -850, -600, 160), ("Radixite/Resource_Radixite_Crystal", 0, 1150, 280),
           ("Radixite/Resource_Radixite_Crystal_SmallDecal", 1150, 150, 70), ("Radixite/Resource_Radixite_Crystal_SmallDecal", -1150, 50, 210)]
METAL_SET = [("Metal/Resource_Metal_Ruin1", 0, 0, 90), ("Metal/Resource_Metal_Rails", 950, 100, 90), ("Metal/Resource_Metal_Rails", 1350, 60, 92), ("Metal/Resource_Metal_Barrels", -1100, 300, 0)]
SINK = {"Resource_Metal_Ruin1": 60.0, "Resource_Metal_Barrels": 25.0, "Resource_Metal_Rails": 6.0}
# the same pieces, turned: no two fields show the same outline (critic, round 6)
TURN = {"radixite_2": 70.0, "radixite_3": 150.0}
FIELDS = {"radixite": RAD_SET, "radixite_2": RAD_SET, "radixite_3": RAD_SET, "metal": METAL_SET, "metal_2": METAL_SET}


VIL, HEA = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Blueprints/BP_VEL_", "/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/BP_VEL_"
YARD = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/Meshes/SM_VEL_Yard_"
# old things of 1 to 6 m in groups beside the ways, half sunk: (piece, along the road, away from it, yaw, pitch, roll, sunk, scale). Blueprints and meshes of the other packages, unchanged.
GROUPS = {"wall": [(VIL + "DryWall_Gap", -260, 60, 82, 0, 3, 22, 1.0), (HEA + "FieldWall_b", 330, -30, 14, 0, 0, 30, 0.85), (HEA + "Boulder_c", 40, -230, 40, 0, 0, 12, 0.9), (HEA + "Boulder_c", 190, -330, 160, 0, 0, 16, 0.6), (VIL + "Handcart_B", 60, 330, 200, 0, 12, 24, 1.0)],
          "mast": [(VIL + "Pole_Broken", -120, 0, 20, 0, 0, 20, 1.0), (VIL + "FenceRail_B", 330, -170, 64, 0, 14, 16, 0.9), (HEA + "Tree_Logs_a", 330, 190, 70, 0, 0, 10, 1.0), (HEA + "Boulder_b", -420, 200, 65, 0, 0, 14, 0.8)],
          "cart": [(VIL + "Handcart_A", -60, 60, 35, -14, 9, 26, 1.0), (VIL + "LorryLoad", 330, 230, 110, 0, 0, 14, 0.8), (HEA + "Tree_Stumps_e", -330, 220, 200, 0, 0, 6, 1.0), (HEA + "Boulder_c", 120, -250, 90, 0, 0, 12, 0.8)],
          "tree": [(HEA + "Tree_Root_a", -330, 120, 12, 0, 0, 24, 1.0), (HEA + "Block_c", 60, -190, 40, 0, 0, 14, 0.9), (HEA + "Tree_Stump_b", 330, 330, 0, 0, 0, 8, 1.0), (HEA + "Boulder_d", 420, -60, 130, 0, 0, 24, 0.75)],
          "logs": [(VIL + "LogPile", 0, 160, 86, 0, 0, 30, 0.75), (HEA + "Tree_Fallen_b", 420, -60, 150, 0, 0, 10, 1.0), (HEA + "Tree_Stump_a", -330, -130, 70, 0, 0, 5, 1.1), (HEA + "Tree_Stump_d", 230, 380, 170, 0, 0, 5, 1.0)]}
# what sticks out of the scrap (critic, round 6: wheel, girder, plate): round the big piece, no collision, so harvesting stays as it is
SCRAP_IRON = {"SM_VEL_ScrapPlates": "MI_VEL_IronPile", "SM_ParisTower_GirderA": "MI_VEL_IronGirders"}      # mesh: material from Terrain/Scrap
SCRAP_PARTS = [(YARD + "Wheels", -560, -250, 25, 22, 10, 26, 1.25), ("/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/Mesh/SM_ParisTower_GirderA", 40, 600, 250, 16, 20, 50, 0.72), ("/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain/Meshes/SM_VEL_ScrapPlates", -430, 430, 70, 0, 0, 12, 1.1)]      # a scale below 0: the longest side in cm


def film_edges():
    """(side, from, to, how far past the border) that the films of `cinema` see."""
    try:
        with open("V:/RR_Velbert/cinema/edges.json") as handle:
            data = json.load(handle)
    except OSError:
        return []
    return [(e["side"], min(e["from_to"]), max(e["from_to"]), float(e["beyond"])) for e in data]


class Dress:
    def __init__(self):
        self.rng = np.random.default_rng(1945)
        self.g = g = tg.Gen()
        g.build_heights()
        g.build_layers()
        self.stones, self.growth, self.decals, self.res = [], [], [], []
        shut = np.zeros(tg.SHAPE, dtype=bool)                                  # nothing of mine on these
        for s, v, half in g.frames.values():
            shut |= (np.abs(s) < half + 900.0) & (np.abs(v) < 1100.0)
        shut |= g.dist_hq < 6100.0
        for (cx, cy), (hx, hy), yaw, _ in tg.LEVEL:
            shut |= np.hypot(g.X - cx, g.Y - cy) < max(hx, hy) + 300.0 if max(hx, hy) < 3000 else (np.abs(g.X - cx) < hx) & (np.abs(g.Y - cy) < hy)
        for p in tg.PURPLE_DEATH:
            shut |= g.dist_point(p) < 2600.0
        for (cx, cy), (hx, hy) in tg.LIES:
            shut |= np.hypot((g.X - cx) / hx, (g.Y - cy) / hy) < 1.12
        for f in g.spec.features:
            if f.kind == "resource":
                shut |= g.dist_point(f.points[0]) < 1900.0
        shut |= (g.ways < 330.0) | (g.rail_out < 250.0)
        shut |= g.corridor
        self.shut = shut
        self.wall = g.lip

    def free(self, x, y, wall=430.0):
        return not self.g.at(self.shut, x, y) and self.g.at(self.wall, x, y) > wall

    def z(self, x, y):
        g = self.g
        fr, fc = (tg.SIZE_X / 2.0 - x) / 100.0, (y + tg.SIZE_Y / 2.0) / 100.0
        r, c = min(max(int(fr), 0), tg.VX - 2), min(max(int(fc), 0), tg.VY - 2)
        a, b, Z = fr - r, fc - c, g.Z
        return float(Z[r, c] * (1 - a) * (1 - b) + Z[r + 1, c] * a * (1 - b) + Z[r, c + 1] * (1 - a) * b + Z[r + 1, c + 1] * a * b)

    def put(self, name, x, y, yaw, scale=1.0, sink=0.0, tilt=True):
        """Seated on the ground's own slope."""
        dx, dy = (self.z(x + 80, y) - self.z(x - 80, y)) / 160.0, (self.z(x, y + 80) - self.z(x, y - 80)) / 160.0
        a = math.radians(yaw)
        along, across = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)
        pitch, roll = (math.degrees(math.atan(along)), -math.degrees(math.atan(across))) if tilt else (0.0, 0.0)
        self.stones.append([name, round(x), round(y), round(self.z(x, y) - sink, 1), round(yaw % 360.0, 1), round(pitch, 1), round(roll, 1), round(scale, 3)])

    def roads(self):
        """Old edging in broken rows, stones that rolled off it, guard stones on the outside of bends and at the bridges, a milestone, the road mender's heaps."""
        rng = self.rng
        gaps = fbm(301, 16.0, 3)
        holes = np.asarray(tg.BREAKS)
        run = {-1.0: [True, 0.0], 1.0: [False, 0.0]}                             # stones stand or are gone in stretches of 5 to 20 m, about half and half
        for rid in ("high_road", "north_road"):
            pts = resample(self.g.roads[rid][0], 400.0)
            for k, (p, u) in enumerate(pts):
                n = np.array([-u[1], u[0]])
                yaw = math.degrees(math.atan2(u[1], u[0]))
                if max(abs(p[0]) - self.g.spec.xmax, abs(p[1]) - self.g.spec.ymax) > 5500.0:
                    continue
                for side in (-1.0, 1.0):
                    q = p + n * side * 455.0
                    if run[side][1] <= 0.0:
                        run[side] = [not run[side][0], rng.uniform(500.0, 2000.0)]
                    run[side][1] -= 400.0
                    if run[side][0] and np.hypot(*(holes - q).T).min() > 720.0 and self.free(*q):
                        v = float(self.g.at(gaps, *q)) + rng.normal(0.0, 0.18) + (0.15 if side > 0 else 0.0)
                        if v > -0.95:
                            self.put("Kerb_A" if v > 0.42 else "Kerb_B" if v > 0.02 else "Kerb_C", *q, yaw + rng.normal(0.0, 1.5) + (180.0 if rng.random() < 0.5 else 0.0), 1.0, 2.0)
                    if rng.random() < 0.34:
                        q = p + u * rng.uniform(-200, 200) + n * side * rng.uniform(490.0, 800.0)
                        if self.free(*q):
                            self.put("Verge_A" if rng.random() < 0.6 else "Verge_B", *q, yaw + rng.normal(0.0, 18.0), rng.uniform(0.75, 1.2), 3.0)
                    if (k + (3 if side > 0 else 0)) % 6 == 0:
                        q = p + n * side * 540.0
                        if self.free(*q) and rng.random() < 0.8:
                            self.put("GuardStone", *q, rng.uniform(0, 360), rng.uniform(0.9, 1.15), 4.0, False)
                if k % 23 == 9 or (k % 23 == 11 and rng.random() < 0.6):
                    side = 1.0 if rng.random() < 0.5 else -1.0
                    q = p + n * side * 830.0
                    if self.free(*q):
                        self.put("StoneHeap", *q, yaw + rng.normal(0.0, 8.0), rng.uniform(0.85, 1.1), 6.0)
                if k % 125 == 30:
                    q = p + n * 600.0
                    if self.free(*q):
                        self.put("Milestone", *q, yaw + 90.0, 1.0, 3.0, False)

    def hills(self):
        """The line where hill 1 joins the closed stump hill: fallen blocks, so that the end of the ground one can walk on is seen. Scree on the stump hill and under the ridge outside."""
        g, rng = self.g, self.rng
        top = (g.high > 0.98) & (g.lip > 500.0)
        d = np.abs(g.massif)
        cells = np.argwhere(top & (d < 90.0) & g.inside)
        rng.shuffle(cells)
        kept, seen = [], 0
        for r, c in cells:
            x, y = g.X[r, c] + rng.uniform(-60, 60), g.Y[r, c] + rng.uniform(-60, 60)
            if any((x - a) ** 2 + (y - b) ** 2 < 240.0 ** 2 for a, b in kept):
                continue
            kept.append((x, y))
            k = rng.random()
            self.put("Block_A" if k < 0.34 else "Block_B" if k < 0.60 else "Scree_B", x, y, rng.uniform(0, 360), rng.uniform(0.7, 1.15), 18.0)
            seen += 1
        self.line = kept
        ribs = (g.W["VelSlate"] > 90) & (g.massif < -300.0) & (g.high > 0.98) & (g.lip > 500.0) & g.inside
        cells = np.argwhere(ribs)
        rng.shuffle(cells)
        spots = []
        for r, c in cells:
            x, y = g.X[r, c], g.Y[r, c]
            if len(spots) >= 170:
                break
            if any((x - a) ** 2 + (y - b) ** 2 < 420.0 ** 2 for a, b in spots) or g.at(self.shut, x, y):
                continue
            spots.append((x, y))
            k = rng.random()
            self.put("Scree_A" if k < 0.45 else "Scree_B" if k < 0.8 else "Block_A", x, y, rng.uniform(0, 360), rng.uniform(0.6, 1.2), 12.0)
        print("hill 1 end line %d, stump hill %d" % (seen, len(spots)))

    def border(self):
        """Growth and stones from the play border out to 70 m: thick thorn, reeds in the ravines' mouths, dead grass, so that films and the player's edge views never see a bare plate."""
        g, rng = self.g, self.rng
        thick = fbm(302, 26.0, 3)
        out = np.maximum(np.abs(g.X) - g.spec.xmax, np.abs(g.Y) - g.spec.ymax)
        # rock falls close the mouths of the ravines at the border: big blocks low down, scree between them
        mouth = (out > 1200.0) & (out < 6200.0) & (g.deep > 0.06) & (g.deep < 0.97)
        spots = []
        cells = np.argwhere(mouth)
        for r, c in cells[rng.permutation(len(cells))]:
            x, y = g.X[r, c], g.Y[r, c]
            if len(spots) >= 240:
                break
            if any((x - a) ** 2 + (y - b) ** 2 < 330.0 ** 2 for a, b in spots):
                continue
            spots.append((x, y))
            k = rng.random()
            self.put("Block_A" if k < 0.30 else "Block_B" if k < 0.60 else "Scree_B" if k < 0.85 else "Scree_A", x, y, rng.uniform(0, 360), rng.uniform(1.0, 2.1), 25.0)
        print("rock falls at the border:", len(spots))
        area = (out > 150.0) & (out < 7600.0) & (np.minimum(g.road_d["high_road"], g.road_d["north_road"]) > 700.0) & (g.road_d["rail"] > 500.0) & (g.lip > 350.0) & (g.deep < 0.5) & ~g.corridor
        seen = np.zeros(tg.SHAPE, dtype=bool)                                  # what the films see past the border
        self.haze = []
        for side, lo, hi, beyond in film_edges():
            a, b, sign = {"north": (g.Y, g.X - g.spec.xmax, 1), "south": (g.Y, -g.X - g.spec.xmax, -1), "east": (g.X, g.Y - g.spec.ymax, 1), "west": (g.X, -g.Y - g.spec.ymax, -1)}[side]
            seen |= (a > lo - 600.0) & (a < hi + 600.0) & (b > 0.0) & (b < beyond + 1200.0)
            for q in np.arange(lo, hi + 1.0, 9000.0):
                d = min(beyond + 2600.0, 9500.0)
                x, y = (sign * (g.spec.xmax + d), q) if side in ("north", "south") else (q, sign * (g.spec.ymax + d))
                if all(math.hypot(x - h[0], y - h[1]) > 6000.0 for h in self.haze):
                    self.haze.append([round(x), round(y), round(self.z(x, y) + 380.0)])
        cells = np.argwhere(area)
        cells = cells[rng.permutation(len(cells))]
        extra = np.argwhere(area & seen)
        extra = extra[rng.permutation(len(extra))][:3500]
        for r, c in np.vstack([cells[:9500], extra]):
            x, y = float(g.X[r, c] + rng.uniform(-50, 50)), float(g.Y[r, c] + rng.uniform(-50, 50))
            near = 1.0 - 0.55 * float(smoothstep(2500.0, 7000.0, out[r, c]))
            v = thick[r, c] + rng.normal(0.0, 0.22)
            if rng.random() > (0.75 if seen[r, c] else 0.55 * near):
                continue
            if v > 0.42:
                if rng.random() < 0.45:                                          # fewer, in two sizes: old bushes and young ones between them
                    continue
                name, s, sink = "Blackthorn_A", rng.uniform(1.25, 1.75) if rng.random() < 0.35 else rng.uniform(0.40, 0.75), 10.0
                if 37000.0 < y < 41600.0 and -29600.0 < x < -18300.0:               # beside the bomb graveyard a cup-shaped bush reads as one more pit from above (main, round 7)
                    name, s, sink = ("Tussock_Low", "Fescue_ClumpB")[round(x) % 2], 0.95 + 0.35 * s, 4.0
            elif v > 0.05:
                name, s, sink = ("Tussock_Low", "TallGrass_A", "Wormwood_A", "Fescue_ClumpB")[rng.integers(4)], rng.uniform(0.9, 1.6), 4.0
            elif v > -0.45:
                name, s, sink = ("FeatherGrass_DriftB", "Fescue_Clump", "Tussock_Low", "MeadowGrass_Clump")[rng.integers(4)], rng.uniform(0.9, 1.5), 3.0
            else:
                if rng.random() < 0.10:
                    self.put("Scree_A" if rng.random() < 0.6 else "Block_B", x, y, rng.uniform(0, 360), rng.uniform(0.7, 1.4), 15.0)
                continue
            self.growth.append([name, round(x), round(y), round(self.z(x, y) - sink, 1), round(rng.uniform(0, 360), 1), round(s, 3)])

    def turn(self, name):
        """The dead grass lies in one direction, as the west wind left it; everything else stands anyhow."""
        return round((WIND + self.rng.uniform(-40.0, 40.0)) % 360.0 if name.startswith("Straw") else self.rng.uniform(0.0, 360.0), 1)

    def stand_of_heath(self, clump):
        """Closed heather (heath, round 6): 14 mats, 2.5 torn and 1.5 dead plants per 100 m2, a cover of about 58 %; over the last 1.5 m 5, 5 and 2."""
        rng, g = self.rng, self.g
        clump = ndimage.binary_opening(ndimage.binary_closing(clump, iterations=2), iterations=2) & clump
        depth = ndimage.distance_transform_edt(clump) + 0.5 * noise(330, 5.0)
        for inner, share in ((True, (14.0, 2.5, 1.5)), (False, (5.0, 5.0, 2.0))):
            cells = np.argwhere(clump & ((depth > 1.5) == inner))
            for per100, kinds in zip(share, (("Heath_MatA", "Heath_MatB", "Heath_MatC"), ("Heath_TornA", "Heath_TornB"), ("Heath_DeadA", "Heath_DeadB"))):
                for r, c in cells[rng.permutation(len(cells))[:int(len(cells) * per100 / 100.0)]]:
                    x, y = float(g.X[r, c] + rng.uniform(-50, 50)), float(g.Y[r, c] + rng.uniform(-50, 50))
                    self.plant.append([kinds[rng.integers(len(kinds))], round(x), round(y), round(self.z(x, y), 1), self.turn(""), round(rng.uniform(0.8, 1.25), 3)])
        print("heath stands: %d m2, %d plants" % (clump.sum(), len(self.plant)))

    def plants(self):
        """The plants of Heath (meshes SM_VEL_Veg_*, densities from V:/RR_Velbert/heath/for_others.md): clumps with bare ground between them."""
        g, rng = self.g, self.rng
        w = {n: g.W[n] / 255.0 for n in tg.LAYERS}
        out = np.maximum(np.abs(g.X) - g.spec.xmax, np.abs(g.Y) - g.spec.ymax)
        road = np.minimum(g.road_d["high_road"], g.road_d["north_road"])
        works = np.maximum(g.works, g.mill)
        base = (out < 0.0) & ~self.shut & (road > 560.0) & (g.lip > 330.0) & (g.deep < 0.05) & (works < 0.3) & (g.fields < 0.4)
        for (cx, cy), (hx, hy), _, _ in tg.LEVEL:
            base &= np.hypot(g.X - cx, g.Y - cy) > max(hx, hy) * (1.0 if max(hx, hy) > 3000 else 1.25)
        shore = base & (g.forms.water < 0.15) & (ndimage.maximum_filter(g.forms.water, 5) > 0.5)          # the two metres round the water: reeds in tufts, wet stones, open places between
        base &= g.forms.mud < 0.3                                                          # the wet middle of a hollow stays open, or nobody sees the water
        for bp, dx, dy, _ in METAL_SET:                                                  # the scrap field moved onto open ground
            mx, my = g.feature("metal").points[0]
            base &= np.hypot(g.X - mx - dx, g.Y - my - dy) > 750.0
        base &= ndimage.maximum_filter(g.yard, 5) < 0.05                                 # nothing grows in the workshop's yard
        for package in ("village", "camps", "guns", "decoy", "bridges", "death"):                 # no bush in a wall, a cart or a gun
            try:
                with open("V:/RR_Velbert/%s/placement.json" % package) as handle:
                    actors = json.load(handle)["actors"]
            except OSError:
                continue
            for a in actors:
                kind, (ax, ay) = a["class"].rsplit("BP_VEL_", 1)[-1], a["at"][:2]
                free = 900.0 if kind.startswith(("Farm", "Barn", "Kotten", "Inn", "Slate", "HayBarn", "HeadFrame", "Kiln", "CartShed")) else 330.0
                base &= np.hypot(g.X - ax, g.Y - ay) > free
        for dx, dy in ((3000.0, -1700.0), (900.0, -2800.0), (1700.0, 2400.0)):           # village's paths from the headquarters stay open, 2 m to each side
            t = np.clip(((g.X + 21000.0) * dx + (g.Y + 29600.0) * dy) / (dx * dx + dy * dy), 0.0, 1.0)
            base &= np.hypot(g.X + 21000.0 - t * dx, g.Y + 29600.0 - t * dy) > 230.0
        hem = np.minimum(g.lip, np.abs(g.massif)) < 1100.0
        bed = (out < 0.0) & (g.deep > 0.98) & (g.lip > 330.0) & (g.brook < 0.3)
        sets = [(base & g.forms.mask("heath"), 303, HEATH_COVER, -1.0, HEATH),                                        # closed stands, see stand_of_heath
                (base & (w["VelGrass"] > 0.40), 304, 0.22, 3.0, ("Straw_DriftA", "Straw_DriftB", "Straw_A", "Straw_B")),
                (base & (w["VelBurnt"] > 0.50), 305, 0.35, 4.0, ("Litter_A", "Litter_A", "Fern_Dead", "Bilberry_Mat", "Heath_DeadA")),
                (base & hem, 306, 0.28, 4.0, ("Fern_DriftA", "Fern_DriftB", "Fern_A", "Bramble_Low", "Broom_Young")),
                (bed, 307, 0.18, 2.0, ("Moss_A", "Moss_A", "Straw_C")),
                # the forms of vel_forms.py: tall growth where two kinds meet and on the baulks between the strips, bracken in its own stands, tussocks round the wet hollows
                (base & g.forms.edge, 308, 0.55, 14.0, ("Straw_A", "Straw_DriftA", "Fern_B", "Straw_C", "Heath_DeadB")),
                (base & (g.forms.baulk > 0.5), 309, 0.60, 7.0, ("Straw_A", "Straw_DriftB", "Broom_Young", "Straw_B")),
                (base & g.forms.mask("bracken") & (g.forms.grass > 0.2), 310, 0.40, 4.5, ("Fern_DriftA", "Fern_DriftB", "Fern_A", "Fern_B", "Fern_C", "Fern_Dead")),
                # plants of one kind stand in the other
                (base & g.forms.visitors("heath"), 312, 0.45, 6.0, ("Heath_DeadA", "Heath_TornA", "Heath_TornB", "Heath_MatB")),
                (base & g.forms.visitors("straw", "olive", "clover"), 313, 0.35, 5.0, ("Straw_B", "Straw_DriftA")),
                (base & g.forms.visitors("bracken"), 314, 0.35, 5.0, ("Fern_C", "Fern_Dead")),
                (base & (g.forms.hedge * g.relief_share > 0.6), 317, 0.62, 16.0, ("Broom_Young", "Bramble_Low", "Straw_A", "Straw_DriftB", "Fern_B")),      # what is left of the hedges
                (shore, 315, 0.50, 38.0, ("Straw_A", "Straw_C", "Straw_A", "Straw_B")),
                (base & (g.forms.reed > 0.5), 311, 0.70, 9.0, ("Straw_A", "Straw_DriftB", "Straw_C"))]
        self.plant = []
        for mask, seed, cover, per100, names in sets:
            f = fbm(seed, 11.0, 2) + 0.25 * fbm(seed + 20, 30.0, 2) if per100 > 0.0 else fbm(seed, 26.0, 3)
            if not mask.any():
                continue
            clump = mask & (f > np.quantile(f[mask], 1.0 - cover))
            if per100 < 0.0:
                self.stand_of_heath(clump)
                continue
            cells = np.argwhere(clump)
            n = int(len(cells) * per100 / 100.0)
            for r, c in cells[rng.permutation(len(cells))[:n]]:
                x, y = float(g.X[r, c] + rng.uniform(-50, 50)), float(g.Y[r, c] + rng.uniform(-50, 50))
                name = names[rng.integers(len(names))]
                self.plant.append([name, round(x), round(y), round(self.z(x, y), 1), self.turn(name), round(rng.uniform(0.8, 1.25), 3)])

        # stones on the rim of the wet hollows, washed out by cattle: no even ring
        rim = np.argwhere((g.forms.reed > 0.35) & (g.forms.reed < 0.95) & base & (np.minimum.reduce([np.hypot(g.X - h[0], g.Y - h[1]) for h in HOLLOWS]) < 2600.0))
        for r, c in rim[rng.permutation(len(rim))[:110]]:
            self.put("Scree_A" if rng.random() < 0.6 else "Scree_B", float(g.X[r, c]), float(g.Y[r, c]), rng.uniform(0, 360), rng.uniform(0.35, 0.75), 6.0)

        # wet stones half in the water, in groups of two to five
        edge = np.argwhere(shore & (fbm(316, 9.0, 2) > 0.1))
        for r, c in edge[rng.permutation(len(edge))[:45]]:
            for _ in range(rng.integers(2, 6)):
                self.put("Scree_A" if rng.random() < 0.5 else "Scree_B", float(g.X[r, c] + rng.normal(0, 70)), float(g.Y[r, c] + rng.normal(0, 70)), rng.uniform(0, 360), rng.uniform(0.3, 0.7), 8.0)

        # round the groups that Heath sets up inside the play area (V:/RR_Velbert/heath/round3.json): thick in the middle, thin at the edge
        try:
            with open("V:/RR_Velbert/heath/round3.json") as handle:
                centres = json.load(handle)["growth"]
        except OSError:
            centres = []
        near = ("Heath_MatA", "Heath_DeadA", "Fern_A", "Fern_DriftA", "Straw_DriftA", "Straw_B", "Bramble_Low", "Litter_A", "Bilberry_Mat")
        def stand(x, y, name, size):
            r, c = int(round((tg.SIZE_X / 2.0 - x) / 100.0)), int(round((y + tg.SIZE_Y / 2.0) / 100.0))
            if 0 <= r < tg.VX and 0 <= c < tg.VY and base[r, c]:
                self.plant.append([name, round(x), round(y), round(self.z(x, y), 1), self.turn(name), round(size, 3)])
        for cx, cy in centres:
            for _ in range(int(rng.uniform(18, 30))):
                stand(cx + rng.normal(0, 620.0), cy + rng.normal(0, 620.0), near[rng.integers(len(near))], rng.uniform(0.8, 1.3))
            for _ in range(int(rng.uniform(6, 10))):                                      # closed stands of one kind, 3 to 6 m wide, large plants in the middle: these read from 30 m up
                gx, gy, kind, wide = cx + rng.normal(0, 520.0), cy + rng.normal(0, 520.0), ("Heath_MatB", "Heath_TornA", "Fern_DriftB", "Fern_C", "Bramble_Low", "Straw_DriftB")[rng.integers(6)], rng.uniform(110.0, 210.0)
                for _ in range(int(rng.uniform(9, 16))):
                    a, b = rng.normal(0, 1.0), rng.normal(0, 1.0)
                    stand(gx + a * wide * 1.4, gy + b * wide, kind if rng.random() < 0.85 else "Litter_A", 1.45 - 0.25 * min(math.hypot(a, b), 2.2) + rng.uniform(-0.1, 0.1))

    def marks(self):
        """Wheel and track marks along the crews' ways and at the ramps."""
        rng = self.rng
        for line in self.g.way_lines:
            for k, (p, u) in enumerate(resample(line, 780.0)):
                if rng.random() < 0.75:
                    self.decals.append({"mat": TRACKS[rng.integers(3)], "x": round(p[0]), "y": round(p[1]), "z": round(self.z(*p)), "yaw": round(math.degrees(math.atan2(u[1], u[0])), 1), "long": 900.0, "wide": 420.0})
        for i in BRG.RAMPS:
            _, yaw, length = BRG.frame(i)
            for end in (-1, 1):
                p = BRG.at(i, end * (length / 2.0 + 7.0), rng.uniform(-1.5, 1.5))
                self.decals.append({"mat": TRACKS[rng.integers(3)], "x": round(p[0]), "y": round(p[1]), "z": round(self.z(*p)), "yaw": round(yaw + rng.normal(0, 6), 1), "long": 1200.0, "wide": 560.0})

    def resources(self):
        for fid, things in FIELDS.items():
            x0, y0 = self.g.feature(fid).points[0]
            turn = TURN.get(fid, 0.0)
            c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
            for k, (bp, dx, dy, yaw) in enumerate(things):
                name = bp.rsplit("/", 1)[1]
                x, y, yaw = round(x0 + c * dx - s * dy), round(y0 + s * dx + c * dy), (yaw + turn) % 360.0
                self.res.append({"label": "RES_%s_%d_%s" % (fid, k, name[9:]), "bp": RES + bp, "x": x, "y": y, "z": round(self.z(x, y) - float(self.g.at(self.g.scrap_earth, x, y)) - SINK.get(name, 0.0), 1), "yaw": yaw})      # the earth lies over the scrap, the scrap stays where it was

    def add(self, label, path, x, y, yaw, pitch, roll, sunk, scale):
        self.things.append({"label": label, "path": path, "x": round(x), "y": round(y), "z": round(self.z(x, y) - sunk, 1), "yaw": round(yaw % 360.0, 1), "pitch": pitch, "roll": roll, "scale": scale})

    def groups(self):
        """Ten groups of old things beside the ways, as far apart as they can stand, in open ground that has nothing else."""
        g = self.g
        self.things, sites = [], []
        spots = np.ones(tg.SHAPE, dtype=bool)
        for package in ("village", "camps", "guns", "death", "decoy", "bridges", "workshop", "heath", "living"):
            with open("V:/RR_Velbert/%s/%s.json" % (package, "placed" if package == "living" else "placement"), encoding="utf-8-sig") as handle:
                data = json.load(handle)
            for a in data.get("actors") or data.get("placed"):
                if not any(k in a["label"] for k in ("Foil", "Drift", "FlareChute", "Veg_", "WarmSteam")):
                    spots[g.rc(*a["at"][:2])] = False
        near = ndimage.distance_transform_edt(spots)                                # m to the next thing of another package
        lanes = np.full(tg.SHAPE, 1e9)
        for p in g.spec.paths:
            if p.kind == "lane" and not p.id.startswith("flight"):
                lanes = np.minimum(lanes, g.dist_line(p.pts, 2500.0))
        for rid in ("high_road", "north_road"):
            for p, u in resample(g.roads[rid][0], 500.0):
                for side, off in ((-1.0, 1150.0), (1.0, 1150.0), (-1.0, 1600.0), (1.0, 1600.0), (-1.0, 2100.0), (1.0, 2100.0)):
                    n = np.array([-u[1], u[0]]) * side
                    q = p + n * off
                    if abs(q[0]) > g.spec.xmax - 1200.0 or abs(q[1]) > g.spec.ymax - 1200.0 or not self.free(*q, 800.0) or g.at(near, *q) < 9.0 or g.at(lanes, *q) < 1100.0 or g.at(g.deep, *q) > 0.02:
                        continue
                    if min(math.hypot(q[0] - x, q[1] - y) for x, y in tg.BREAKS) < 1800.0 or g.at(g.ways, *q) < 700.0 or g.at(g.forms.mud, *q) > 0.05 or g.at(g.yard, *q) > 0.05:
                        continue
                    sites.append((q, u, n))
        assert len(sites) >= 10, len(sites)
        spots = np.array([s[0] for s in sites])
        taken = [int(np.argmin(np.hypot(*(spots - (-14700.0, -20700.0)).T)))]            # the first is seen soon after the start
        while len(taken) < 10:
            d = np.min([np.hypot(*(spots - spots[t]).T) for t in taken], axis=0)
            taken.append(int(np.argmax(d)))
        print("groups: %d places to choose from, nearest two %.0f m apart" % (len(sites), min(np.hypot(*(spots[a] - spots[b])) for a in taken for b in taken if a != b) / 100.0))
        names = list(GROUPS)
        for k, t in enumerate(taken):
            q, u, n = sites[t]
            flip, road_yaw = 1.0 if k < 5 else -1.0, math.degrees(math.atan2(u[1], u[0]))
            for i, (path, along, away, yaw, pitch, roll, sunk, scale) in enumerate(GROUPS[names[k % 5]]):
                at = q + u * along * flip + n * away
                self.add("WAY_%02d_%d" % (k, i), path, at[0], at[1], road_yaw + yaw * flip + 37.0 * (k // 5), pitch, roll, sunk, scale)
            print("group", names[k % 5], [round(v) for v in q])
        for fid in ("metal", "metal_2"):
            x0, y0 = g.feature(fid).points[0]
            c, s = (1.0, 0.0) if fid == "metal" else (-0.5, 0.866)
            for i, (path, dx, dy, yaw, pitch, roll, sunk, scale) in enumerate(SCRAP_PARTS):
                self.add("SCRAP_%s_%d" % (fid, i), path, x0 + c * dx - s * dy, y0 + s * dx + c * dy, yaw + math.degrees(math.atan2(s, c)), pitch, roll, sunk, scale)
                iron = SCRAP_IRON.get(path.rsplit("/", 1)[1])
                if iron:
                    self.things[-1]["material"] = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain/Scrap/" + iron

    def dry(self):
        """Nothing grows in the water (critic, round 6)."""
        wet = self.g.forms.water > 0.25
        for x, y, rad in self.g.pools:
            wet |= self.g.dist_point((x, y)) < 0.42 * rad
        wet = ndimage.binary_dilation(wet)
        before = len(self.plant)
        self.plant = [e for e in self.plant if not self.g.at(wet, e[1], e[2])]
        print("taken out of the water:", before - len(self.plant))

    def write(self):
        with open(tg.OUT + "/" + os.environ.get("VELBERT_DRESS", "dress.json"), "w") as handle:
            json.dump({"stones": self.stones, "growth": self.growth, "decals": self.decals, "resources": self.res, "plants": self.plant, "things": self.things, "haze": self.haze}, handle)
        n = {}
        for e in self.stones + self.growth + self.plant:
            n[e[0]] = n.get(e[0], 0) + 1
        print("dress", n, "decals", len(self.decals), "resources", len(self.res))


if __name__ == "__main__":
    d = Dress()
    d.roads()
    d.hills()
    d.border()
    d.plants()
    d.groups()
    d.dry()
    d.resources()
    d.write()
