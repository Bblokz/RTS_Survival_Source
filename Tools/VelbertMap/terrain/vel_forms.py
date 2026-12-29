"""Large readable forms on the open ground of Ger_Velbert, 15 to 60 m in size: old field strips, meadow, heath, bare earth, stony ground, wet hollows, foot paths and the worn
camp place at the start. Layers (vel_terrain_gen.py), tone map (vel_tone.py) and plants (vel_dress_gen.py) all read the same forms, so an edge is an edge of growth and not only
a tint. `relief` (cm) is what the old fields still have of banks, ditches and furrows; vel_terrain_gen.py decides where it may stand."""
import math

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

# kind: weights of grass, heath, field, gravel (the rest is burnt soil); brightness; warm (0 cold, 1 warm); share of the fine detail; mowing or plough lines
KINDS = {"straw":   (0.93, 0.00, 0.00, 0.00, 1.42, 0.72, 0.60, 0.00),
         "olive":   (0.95, 0.00, 0.00, 0.00, 0.78, 0.34, 0.60, 0.00),
         "bare":    (0.00, 0.00, 0.00, 0.08, 0.62, 0.62, 0.56, 0.00),
         "heath":   (0.22, 0.50, 0.00, 0.00, 0.76, 0.42, 0.66, 0.00),
         "stony":   (0.10, 0.00, 0.00, 0.34, 1.24, 0.38, 0.54, 0.00),
         "bracken": (0.40, 0.00, 0.00, 0.00, 0.80, 0.80, 0.62, 0.00),
         "stubble": (0.05, 0.00, 0.92, 0.00, 1.44, 0.72, 0.58, 0.13),
         "plough":  (0.00, 0.00, 0.92, 0.00, 0.58, 0.56, 0.60, 0.20),
         "clover":  (0.95, 0.00, 0.00, 0.00, 0.64, 0.22, 0.56, 0.07)}
NAMES = list(KINDS)
# strips: centre x, y, half length along the strips, half width of the whole group, yaw of the strips (cm, degrees), seed. The first three lie on the layout's fields.
STRIPS = [(16600.0, -12600.0, 3300.0, 6300.0, 2.0, 1), (-16400.0, 11300.0, 4700.0, 5300.0, -2.0, 2), (-13000.0, 30800.0, 4200.0, 4300.0, 1.0, 3),
          (-25000.0, -16800.0, 3700.0, 4300.0, 6.0, 4), (26600.0, 6000.0, 2500.0, 3700.0, -5.0, 5), (-26000.0, 10800.0, 2900.0, 4600.0, -8.0, 6),
          (17000.0, 7200.0, 2100.0, 2300.0, 7.0, 7), (-700.0, -30300.0, 4600.0, 1900.0, 92.0, 8)]
HOLLOWS = [(-25800.0, -22300.0, 1500.0), (-2600.0, -22900.0, 1300.0), (1700.0, -25100.0, 1000.0), (27400.0, -16000.0, 1600.0), (27800.0, -6200.0, 1200.0), 
           (-22700.0, 5400.0, 1300.0), (-21400.0, 25700.0, 1500.0), (-28200.0, 27800.0, 1300.0), (22300.0, 28900.0, 900.0), (-27900.0, -36000.0, 1200.0), (-17600.0, -21300.0, 1400.0)]
# foot paths, a metre wide
PATHS = [[(-21000, -29600), (-19000, -25500), (-17600, -21000), (-15800, -17000)], [(-21000, -29600), (-23200, -32500), (-24500, -36800)], [(-21000, -29600), (-24300, -26500), (-25200, -21600), (-22800, -14500), (-16500, -11200)],
         [(-13800, -8000), (-18500, -8800), (-24000, -6200), (-28500, -5200)], [(-11400, -20200), (-6500, -22500), (-1500, -24800), (2600, -27200)], [(-13800, 5200), (-18200, 5200), (-22500, 8200), (-29000, 8800)],
         [(20800, 5200), (17600, 4600), (14600, 9000), (13800, 14600)], [(22800, 8800), (26500, 9900), (29500, 12800)], [(22500, -11500), (26000, -14500), (29500, -16200)], [(24200, 25200), (27000, 28800), (29300, 33500)],
         [(-14500, 25600), (-19000, 27600), (-23500, 31000)], [(12500, -20400), (12300, -13800), (12700, -6500)], [(21800, -20500), (24800, -20800), (27200, -25000)]]


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


class Forms:
    def __init__(self, g, tg):
        self.g, self.tg = g, tg
        X, Y, shape = g.X, g.Y, tg.SHAPE
        rng = np.random.default_rng(411)
        far, mid, fine, grit = tg.fbm(412, 26.0, 2), tg.fbm(413, 9.0, 2), tg.noise(414, 4.0), tg.noise(415, 2.2)
        clumps = tg.noise(416, 6.5)
        ragged = 95.0 * fine + 60.0 * grit                                     # an edge of growth: teeth of 1 to 2 m, no blur
        loose = smooth(-0.2, 0.3, tg.fbm(417, 31.0, 2))                         # here an edge is a line, there two kinds grow into each other in clumps
        # parcels of 25 to 60 m over everything; two neighbours of one kind make one large form
        step = 3700.0
        ax, ay = np.meshgrid(np.arange(-52000.0, 52001.0, step), np.arange(-52000.0, 52001.0, step), indexing="ij")
        sites = np.stack([ax + rng.uniform(-0.42, 0.42, ax.shape) * step, ay + rng.uniform(-0.42, 0.42, ay.shape) * step], -1).reshape(-1, 2)
        sites = sites[rng.random(len(sites)) > 0.38]                             # gaps: some parcels are small, some 60 m wide
        kinds = np.zeros(len(sites), int)
        # one leading kind for each place of about 130 m, a second and an accent: 60, 30 and 10 of 100 parcels. The place decides: camp, hill top, brink and foot of a wall, wet ground, open valley
        gx, gy = np.meshgrid(np.arange(-52000.0, 52001.0, 13000.0), np.arange(-52000.0, 52001.0, 13000.0), indexing="ij")
        heads = np.stack([gx + rng.uniform(-0.3, 0.3, gx.shape) * 13000.0, gy + rng.uniform(-0.3, 0.3, gy.shape) * 13000.0], -1).reshape(-1, 2)
        turn = rng.random(len(heads))
        head_of = cKDTree(heads).query(sites)[1]
        wet_at = np.array([h[:2] for h in HOLLOWS])
        for i, (x, y) in enumerate(sites):
            r, c = int(np.clip((tg.SIZE_X / 2.0 - x) / 100.0, 0, tg.VX - 1)), int(np.clip((y + tg.SIZE_Y / 2.0) / 100.0, 0, tg.VY - 1))
            t = turn[head_of[i]]
            if g.dist_hq[r, c] < 7500.0:
                lead = ("olive", "straw", "bracken")
            elif g.high[r, c] > 0.5:                                         # hill tops: heath on the poor ground, dry grass on the rest, bare rock ground at the brink
                lead = ("straw", "heath", "stony") if t < 0.5 else ("heath", "straw", "bare")
                if g.lip[r, c] < 1500.0:
                    lead = ("straw", "stony", "bare")
            elif np.hypot(*(wet_at - (x, y)).T).min() < 3600.0:              # wet ground: green
                lead = ("olive", "olive", "straw")
            elif g.lip[r, c] < 1800.0:                                       # foot of the walls and brink of the ravines: bracken and scree
                lead = ("bracken", "bare", "stony")
            else:
                lead = ("olive", "straw", "bare") if t < 0.42 else ("bare", "bracken", "straw") if t < 0.72 else ("straw", "olive", "bracken")
            u = rng.random()
            kinds[i] = NAMES.index(lead[0] if u < 0.60 else lead[1] if u < 0.90 else lead[2])
        px, py = X + 850.0 * far + 330.0 * mid + 360.0 * clumps * (0.35 + 0.65 * loose) + ragged, Y + 850.0 * np.roll(far, 211, 1) + 330.0 * np.roll(mid, 97, 0) + 360.0 * np.roll(clumps, 71, 1) * (0.35 + 0.65 * loose) + np.roll(ragged, 53, 1)
        d, near = cKDTree(sites).query(np.stack([px, py], -1).reshape(-1, 2), k=5)
        d, near = d.reshape(shape + (5,)), near.reshape(shape + (5,))
        kind = kinds[near[..., 0]]
        other, gap, beside = kind.copy(), np.full(shape, 1e6), near[..., 0].copy()              # the nearest parcel of another kind, and how far its edge is (cm)
        for k in range(4, 0, -1):
            m = kinds[near[..., k]] != kind
            other, gap, beside = np.where(m, kinds[near[..., k]], other), np.where(m, 0.5 * (d[..., k] - d[..., 0]), gap), np.where(m, near[..., k], beside)
        # some edges have a cause and stay a line: a ditch, a path. All others dissolve over 3 to 8 m, in tongues and islands
        low, high_ = np.minimum(near[..., 0], beside), np.maximum(near[..., 0], beside)
        cause = (low * 7919 + high_ * 104729) % 11
        ditch, lane = (cause < 2) & (gap < 1e5), (cause == 2) & (gap < 1e5)
        reach = 300.0 + 500.0 * loose
        blot = 0.62 * tg.noise(419, 5.0) + 0.42 * tg.noise(420, 2.6) + 0.30 * tg.noise(421, 11.0)
        rank = np.interp(blot, np.quantile(blot, np.linspace(0, 1, 201)), np.linspace(0, 1, 201))      # evenly 0 .. 1
        cross = (rank < 0.5 * np.clip(1.0 - gap / reach, 0.0, 1.0)) & ~ditch & ~lane
        self.guest = np.where((gap < 900.0) & ~cross, other, -1)                                       # single plants of the neighbour stand here
        kind = np.where(cross, other, kind)
        self.ditch_line, self.lane_line = ditch * smooth(120.0, 60.0, gap), lane * smooth(110.0, 60.0, gap)
        line, baulk = np.zeros(shape), np.zeros(shape)
        self.relief, self.strip, self.hedge = np.zeros(shape), np.zeros(shape), np.zeros(shape)
        bend = 430.0 * tg.fbm(430, 13.0, 2) + 260.0 * tg.fbm(429, 34.0, 2)                                    # no border runs straight for more than 15 m
        self.hard_d, self.hard_w, self.hard_bank = np.full(shape, 1e5), np.zeros(shape), np.zeros(shape)      # borders with a real edge: signed distance (cm), strength, 1 bank or 0 ditch
        for cx, cy, long, wide, yaw, seed in STRIPS:                           # each strip its own growth, a grassy baulk between two of them, ragged ends
            r = np.random.default_rng(500 + seed)
            a = math.radians(yaw)
            u, v = (X - cx) * math.cos(a) + (Y - cy) * math.sin(a), -(X - cx) * math.sin(a) + (Y - cy) * math.cos(a)
            rows = v + 35.0 * mid                                                # the furrows run on straight, only the edge of a strip frays
            u = u + 170.0 * clumps + 150.0 * mid
            v = v + bend + 110.0 * mid + 130.0 * clumps + 0.8 * ragged
            at, last, count, pale = -wide, None, 0, bool(seed % 2)
            wild = r.integers(1, 4)                                              # one strip of every group has gone wild
            while at < wide - 500.0:
                w = min(r.uniform(850.0, 1900.0), wide - at)
                name = r.choice(("stubble", "stubble", "straw") if pale else ("plough", "plough", "clover", "olive"))      # pale and dark take turns: a border is seen by its brightness
                name = "bracken" if count == wild else name
                last, pale = name, not pale
                e0, e1 = -long + r.uniform(-500.0, 700.0), long - r.uniform(-500.0, 700.0)
                m = (v >= at) & (v < at + w) & (u + ragged > e0) & (u + ragged < e1)
                kind = np.where(m, NAMES.index(name), kind)
                side = np.minimum(np.abs(v - at), np.abs(v - at - w))
                line = np.where(m, np.cos(rows * 2.0 * math.pi / 330.0), line)
                self.strip = np.where(m, 1.0, self.strip)
                self.relief = np.where(m, {"plough": 9.0, "stubble": 4.0}.get(name, 0.0) * line * smooth(40.0, 200.0, side), self.relief)
                if count % 2 == 0 and count > 0:                                 # every second border: a bank with a hedge's remains, or a silted ditch
                    ends = smooth(-200.0, 500.0, u - e0) * smooth(-200.0, 500.0, e1 - u) * smooth(-0.55, -0.1, tg.fbm(431 + seed, 18.0, 2) + 0.35)
                    ridge = np.exp(-((v - at) / 105.0) ** 2) * ends
                    m2 = (np.abs(v - at) < np.abs(self.hard_d)) & (np.abs(v - at) < 600.0) & (ends > 0.0)
                    self.hard_d, self.hard_w, self.hard_bank = np.where(m2, v - at, self.hard_d), np.where(m2, smooth(0.10, 0.35, ends), self.hard_w), np.where(m2, float((count // 2) % 2), self.hard_bank)
                    if (count // 2) % 2:
                        self.bank_line = np.maximum(getattr(self, "bank_line", 0.0), ridge)
                        self.hedge = np.maximum(self.hedge, (np.abs(v - at) < 130.0) & (ends > 0.6))
                    else:
                        self.furrow_ditch = np.maximum(getattr(self, "furrow_ditch", 0.0), ridge)
                count += 1
                if name in ("stubble", "plough"):                            # five years without a plough: weeds in patches of 3 to 12 m, most of them from the edges inwards
                    weed = m & (np.roll(rank, 173, 0) < 0.13 + 0.30 * np.clip(1.0 - side / 420.0, 0.0, 1.0))
                    kind, line = np.where(weed, NAMES.index("straw" if seed % 2 else "olive"), kind), np.where(weed, 0.0, line)
                b = (side < 75.0 + 25.0 * fine) & (u > e0) & (u < e1) & (np.roll(rank, 59, 1) > 0.40)      # the grass between two strips, with gaps
                baulk = np.where(m, 0.0, baulk)
                self.ditch_line, self.lane_line = np.where(m, 0.0, self.ditch_line), np.where(m, 0.0, self.lane_line)
                self.guest = np.where(m, -1, self.guest)
                baulk = np.maximum(baulk, b)
                at += w
        self.relief += 48.0 * self.bank_line - 42.0 * self.furrow_ditch
        self.kind = kind
        table = np.array([KINDS[n] for n in NAMES])
        look = table[kind]
        self.grass, self.heath, self.field, self.gravel, self.light, self.warm, self.calm = [look[..., i].copy() for i in range(7)]
        self.light *= 1.0 + look[..., 7] * line
        inner = tg.fbm(418, 13.0, 3)                                            # no parcel is one even colour: thin and thick places, 3 to 13 m
        self.light *= np.exp(0.20 * inner + 0.09 * clumps)
        self.warm = np.clip(self.warm + 0.30 * np.roll(inner, 131, 0) + 0.12 * fine, 0.0, 1.0)
        thin = smooth(0.25, 0.55, np.roll(inner, 57, 1) + 0.25 * fine)          # bare soil shows through
        self.grass, self.heath = self.grass * (1.0 - 0.55 * thin), self.heath * (1.0 - 0.6 * thin)
        self.light *= 1.0 - 0.13 * smooth(8500.0, 6000.0, g.dist_hq)              # the start is mostly meadow, the lightest kind
        baulk = baulk * (1.0 - self.hard_w * (np.abs(self.hard_d) < 220.0))
        self.baulk = baulk
        self.hard_look = []                                                     # light and warmth on both sides of such a border, each without the other's
        for field in (self.light, self.warm):
            for on in (self.hard_d <= 0.0, self.hard_d > 0.0):
                few = (on & (np.abs(self.hard_d) < 600.0)).astype(float)
                self.hard_look.append(ndimage.gaussian_filter(field * few, 1.8) / np.maximum(ndimage.gaussian_filter(few, 1.8), 1e-3))
        self.grass = np.maximum(self.grass, 0.9 * baulk)
        self.heath, self.field = self.heath * (1.0 - baulk), self.field * (1.0 - baulk)
        self.light = self.light * (1.0 - baulk) + 0.74 * baulk
        self.warm = self.warm * (1.0 - baulk) + 0.40 * baulk
        k = np.clip(1.3 * self.bank_line, 0.0, 1.0)                             # the bank: pale dry grass on top; its side away from the moon lies in its own shadow
        self.grass, self.heath, self.field = np.maximum(self.grass, 0.9 * k), self.heath * (1.0 - k), self.field * (1.0 - k)
        self.light, self.warm = self.light * (1.0 - k) + 1.30 * k, self.warm * (1.0 - k) + 0.66 * k
        self.ditch_line = np.maximum(self.ditch_line, np.clip(1.3 * self.furrow_ditch, 0.0, 1.0))
        k = self.ditch_line                                                     # a grown-over ditch: dark, green, with reeds
        self.grass, self.heath, self.field = np.maximum(self.grass, 0.9 * k), self.heath * (1.0 - k), self.field * (1.0 - k)
        self.light, self.warm = self.light * (1.0 - k) + 0.62 * k, self.warm * (1.0 - k) + 0.22 * k
        k = self.lane_line                                                      # a field path
        self.grass, self.heath, self.field = self.grass * (1.0 - 0.9 * k), self.heath * (1.0 - k), self.field * (1.0 - k)
        self.light, self.warm = self.light * (1.0 - k) + 1.28 * k, self.warm * (1.0 - k) + 0.62 * k
        self.light, self.warm = ndimage.gaussian_filter(self.light, 0.8), ndimage.gaussian_filter(self.warm, 1.2)
        # wet hollows: black mud in the middle, a green rim, dry ground outside
        self.reed, self.mud, self.water = self.ditch_line.copy(), np.zeros(shape), np.zeros(shape)
        for cx, cy, rad in HOLLOWS:
            t = 0.0007 * rad + cx
            q = np.hypot(((X - cx) * math.cos(t) + (Y - cy) * math.sin(t)) * 1.7, (-(X - cx) * math.sin(t) + (Y - cy) * math.cos(t)) * 0.9) / rad + 0.75 * far + 0.62 * mid + 0.42 * clumps + 0.20 * fine
            # the mud dissolves over 5 to 8 m into tufts and puddles, the green rim over 4 m into the meadow: no line anywhere
            mud = smooth(-0.07, 0.07, 1.16 * np.clip((1.02 - q) / 0.62, 0.0, 1.0) - 0.08 - np.roll(rank, 37, 0))      # 0 and nothing less far away
            rim = smooth(-0.10, 0.10, 1.22 * np.clip((1.45 - q) / 0.40, 0.0, 1.0) - 0.11 - np.roll(rank, 91, 1))
            rim = np.maximum(rim, mud)
            for name, inner, outer in (("grass", 0.10, 0.95), ("heath", 0.0, 0.0), ("field", 0.0, 0.0), ("gravel", 0.0, 0.0), ("light", 0.64, 0.85), ("warm", 0.36, 0.14), ("calm", 0.45, 0.60)):
                now = getattr(self, name)
                setattr(self, name, (now * (1.0 - rim) + outer * rim) * (1.0 - mud) + inner * mud)
            still = np.hypot(((X - cx) * math.cos(t) + (Y - cy) * math.sin(t)) * 1.7, (-(X - cx) * math.sin(t) + (Y - cy) * math.cos(t)) * 0.9) / rad + 0.45 * far + 0.38 * mid + 0.24 * clumps + 0.10 * fine      # one pool with bays and tongues, no flecks
            self.water = np.maximum(self.water, smooth(0.52, 0.38, still) * smooth(0.5, 0.9, ndimage.gaussian_filter(mud, 1.5)))
            self.reed, self.mud = np.maximum(self.reed, rim * (1.0 - mud)), np.maximum(self.mud, mud)      # the ground material lays water where it is dark and cold
        # the camp place: trodden pale earth round the headquarters, a cart loop round it, scuffed grass beyond
        hx, hy = g.hq
        q = np.hypot(X - hx, (Y - hy) * 0.86) + 420.0 * far + 170.0 * mid + ragged
        camp, scuffed = smooth(1750.0, 1450.0, q), smooth(3000.0, 1700.0, q) * smooth(-0.15, 0.2, mid + 0.5 * fine)
        loop = np.abs(np.hypot(X - hx, (Y - hy) * 0.86) + 260.0 * far - 2450.0)
        cart = smooth(230.0, 150.0, loop + 0.5 * ragged)
        for m, light, warm in ((0.75 * scuffed, 1.00, 0.66), (camp, 1.40 + 0.14 * mid + 0.10 * clumps, 0.68), (cart, 1.28, 0.62)):
            self.grass, self.heath, self.field = self.grass * (1.0 - 0.92 * m), self.heath * (1.0 - m), self.field * (1.0 - m)
            self.gravel = self.gravel * (1.0 - m) + 0.22 * m
            self.light, self.warm, self.calm = self.light * (1.0 - m) + light * m, self.warm * (1.0 - m) + warm * m, self.calm * (1.0 - m) + 0.50 * m
        self.light *= 1.0 - 0.30 * cart * np.exp(-((loop - 75.0) / 45.0) ** 2)
        # foot paths
        d = np.minimum.reduce([g.dist_line(tg.curve([np.asarray(p, float) for p in q], 200.0, 3), 900.0) for q in PATHS]) + 45.0 * mid + 0.25 * ragged
        path = smooth(115.0, 65.0, d) * (1.0 - g.deep)
        self.path = path
        self.grass, self.heath, self.field = self.grass * (1.0 - 0.9 * path), self.heath * (1.0 - path), self.field * (1.0 - path)
        self.light = (self.light * (1.0 - 0.18 * smooth(260.0, 120.0, d) * (1.0 - path))) * (1.0 - path) + 1.36 * path
        self.warm = self.warm * (1.0 - path) + 0.60 * path
        # where two kinds meet: here stand the tall plants
        edge = np.zeros(shape, bool)
        edge[1:, :] |= kind[1:, :] != kind[:-1, :]
        edge[:, 1:] |= kind[:, 1:] != kind[:, :-1]
        self.edge = edge & (camp < 0.1) & (path < 0.1)

    def mask(self, name):
        return self.kind == NAMES.index(name)

    def visitors(self, *names):
        """Within 9 m of a parcel of one of these kinds, on ground of another kind."""
        return np.isin(self.guest, [NAMES.index(n) for n in names])
