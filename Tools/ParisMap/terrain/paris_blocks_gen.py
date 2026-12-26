"""Round 5 preparation: closed Haussmann blocks instead of ruins scattered over open ground.  Trial only, never writes gen_r4.

    python Source/Tools/ParisMap/terrain/paris_blocks_gen.py           -> Saved/Paris/terrain/gen_r5t/ (preview_dress.png, numbers)

Puts block outlines on the land that is free of squares, bases, crowns, fields and lanes, turned to their nearest road, with streets of
at least 9 m between them, and closes each outline with fronts that touch.  Every block keeps an opening in two opposite sides.
"""
import math
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
os.environ.setdefault("PARIS_GEN_OUT", os.path.join(ROOT, "Saved", "Paris", "terrain", "gen_r5t"))
import numpy as np
from scipy import ndimage

import paris_dress_gen as pdg
import paris_roads_gen
import paris_terrain_gen as tg
from paris_dress_gen import HAUS_PIECES, KIT, resample
from paris_terrain_gen import SHAPE

paris_roads_gen.OUT = os.path.join(ROOT, "Saved", "Paris", "terrain", "roads_r5t")
SIZES = ((5200, 3600), (4200, 3200), (3400, 2800), (2600, 2400), (2000, 2000))        # along the road, away from it
STREET_WIDTH = 900.0                                                      # between two blocks: a heavy tank passes with room to spare
FRONTS = {"H_F1_FacadeWhole16": 1.3, "H_F3_Facade20": 1.3, "H_F2_Facade12": 1.2, "H_F4_Facade8": 0.7, "H_B1_BurnedShell": 0.5, "H_F6_Gateway16": 0.5,
          "H_F5_FacadeLow12": 0.6, "H_F8_Stub14": 0.45, "H_F7_Stub8": 0.4, "H_P2_PartyWallLow": 0.2}
TWIN = (4000.0, 2600.0, 1700.0)                                          # preferred, then second and last choice of the distance to a twin


class BlockDress(pdg.Dress):
    def outlines(self):
        g = self.g
        line = [(at, t, p.width) for p in g.spec.paths if p.kind == "road" for at, t in resample(p.pts, 400.0)]
        at, tan = np.array([l[0] for l in line]), np.array([l[1] for l in line])
        park = pdg.soft(g.masks["champ_de_mars"], 4) > 0.05
        closed = self.keep | park | ~self.play
        taken, out = np.zeros(SHAPE, dtype=bool), []
        spots = []
        for x in np.arange(-22000.0, 22001.0, 200.0):
            for y in np.arange(-34500.0, 34501.0, 200.0):
                if not closed[self.rc(x, y)]:
                    d = np.hypot(at[:, 0] - x, at[:, 1] - y)
                    i = int(d.argmin())
                    spots.append((float(d[i]), x, y, tan[i]))
        spots.sort(key=lambda s: s[0])
        for length, depth in SIZES:                                      # the large blocks first, near the roads first
            for _, x, y, t in spots:
                if taken[self.rc(x, y)]:
                    continue
                yaw = math.degrees(math.atan2(t[1], t[0]))
                sl, m = self.cells(x, y, length / 2.0, depth / 2.0, yaw, 20.0)
                if (closed[sl] & m).sum() > 0.08 * m.sum():               # a lamp or a corner in the way does not cost the whole block
                    continue
                sl, m = self.cells(x, y, length / 2.0, depth / 2.0, yaw, STREET_WIDTH)
                if (taken[sl] & m).any():
                    continue
                sl, m = self.cells(x, y, length / 2.0, depth / 2.0, yaw)
                taken[sl] |= m
                out.append((np.array([x, y]), np.array(t), length / 2.0, depth / 2.0))
        self.block_land = taken
        return out

    def closed_blocks(self):
        rng, made, self.outline = self.rng, 0, self.outlines()
        names = list(FRONTS)
        for c, t, hl, hd in self.outline:
            n = np.array([-t[1], t[0]])
            for k, (along, normal, half, reach) in enumerate(((t, n, hl, hd), (n, -t, hd, hl), (-t, -n, hl, hd), (-n, t, hd, hl))):
                yaw = math.degrees(math.atan2(normal[1], normal[0]))
                gap = float(rng.uniform(-0.45, 0.45)) * half if k % 2 == 0 else None         # the two long sides have an opening of 7 m
                s = -half + 20.0
                while s < half - 350.0:
                    if gap is not None and s <= gap < s + 700.0:
                        s, gap = s + 700.0, None
                        continue
                    done = False
                    for far in TWIN:
                        for i in np.argsort(-np.array([FRONTS[a] for a in names]) * rng.random(len(names))):
                            hx, hy = KIT[names[i]]
                            q = c + along * (s + hy) + normal * (reach - hx)
                            if s + 2.0 * hy > half + 60.0 or self.same_near(names[i], q[0], q[1], far) or not self.free(q[0], q[1], hx, hy, yaw, -45.0):
                                continue
                            self.ruin(names[i], q[0], q[1], yaw)
                            self.fronts.append((q + normal * hx, normal, along, yaw, hy, HAUS_PIECES[names[i]]["ruin_grade"]))
                            s, done, made = s + 2.0 * hy + 10.0, True, made + 1
                            break
                        if done:
                            break
                    if not done:
                        s += 150.0
            for _ in range(5):                                           # the court: rubble and one low remnant
                q = c + t * float(rng.uniform(-0.5, 0.5)) * hl + n * float(rng.uniform(-0.4, 0.4)) * hd
                if self.free(q[0], q[1], 430, 460, 0.0, 10.0):
                    self.heap(q[0], q[1], rng.random() < 0.5)
        return made

    def city(self):
        """The blocks take the place of the loose plots and are there already (avenues); only the hard blocks stay as they were."""
        for rid, poly in self.polygons("ruin_hard"):
            self.hard_block(poly)
        return 0

    def avenues(self):
        first = super().avenues()                                         # the long street walls first, the blocks close up behind them
        return "%d, block walls %d" % (first, self.closed_blocks())

    def report(self):
        near = ndimage.distance_transform_edt(~self.ruin_mask) * 100.0
        land = self.play & (self.g.river_dist > 4300.0)
        print("blocks %d, block land %.0f%% of the land; land over 15 m from a ruin %.0f%%, over 30 m %.0f%%" % (
            len(self.outline), 100 * (self.block_land & land).sum() / land.sum(), 100 * (land & (near > 1500)).sum() / land.sum(), 100 * (land & (near > 3000)).sum() / land.sum()))


if __name__ == "__main__":
    write = BlockDress.review
    BlockDress.review = lambda self: (write(self), self.report())
    pdg.Dress = BlockDress
    os.makedirs(tg.OUT, exist_ok=True)
    pdg.main()
