"""Field_DesertFelsentor round 10 (owner 2026-12-09): the open ground was flat and one colour (87 % Sand, 43 % of
the map under 1.5 deg). This stage adds, outside every keep-out:

  heights  - long swells (+-1 m over ~100 m), a mid ripple, wind-aligned sand ridges, shallow dry washes (wadis),
             dry pans (hollows) and low rocky knolls. Called by dfs_r6_terrain.build() BEFORE the city plateau and
             the pads, so those still flatten on top; faded by the r6 keep-out (roads, tracks, gameplay points, ridge).
  paint    - full-weight patches (not washes) at three scales: gravel plains, pale pebble (ScorchSandyStone) fields,
             cracked mud (Weedy) in pans and wash beds, dark rock on knolls and steeper new faces, bright sand on
             ridge crests. Called BEFORE the r6 feature paint, so hills / city / villages / tracks keep priority.
  decals   - ground decals for the open ground (r10/ground_decals.json), placed by dfs_r6.ground_decals() with the
             foot-decal depth rule (box = local relief + 80 cm) and kept clear of every placed actor.

    python dfs_r6_terrain.py      (runs this stage)
    python dfs_r10_ground.py      (decals only; needs terrain/DF_height.raw from the run above)
"""
import json
import math
import os

import numpy as np
from scipy.ndimage import gaussian_filter

import dfs_r6_common as C
import dfs_r6_zones as Z

R10 = C.SAVED + "r10/"
os.makedirs(R10, exist_ok=True)


def _noise(sigma_m, seed):
    r = np.random.default_rng(seed).standard_normal((C.N, C.N))
    n = gaussian_filter(r, sigma_m, mode="wrap")
    return n / (n.std() + 1e-9)


def _warp(seed, sigma=40.0, amp=2500.0):
    return _noise(sigma, seed) * amp, _noise(sigma, seed + 1) * amp


# ------------------------------------------------------------------------------------------------ features
WADIS = [
    # dry washes: polyline (cm), width cm, depth cm. Run from the hill toes across open ground; the keep-out fades
    # them out before any road / track, so they end in a gravel fan there.
    {"id": "wadi_ost", "w": 1300.0, "d": 90.0,
     "pts": [(-4000.0, 27000.0), (-1500.0, 22500.0), (1500.0, 19500.0), (3500.0, 15500.0)]},
    {"id": "wadi_schleife", "w": 1100.0, "d": 80.0,
     "pts": [(15500.0, 15500.0), (13000.0, 19000.0), (9500.0, 21500.0), (6500.0, 25500.0)]},
    {"id": "wadi_sued", "w": 1400.0, "d": 100.0,
     "pts": [(-25500.0, -3500.0), (-21000.0, 1500.0), (-17500.0, 4500.0), (-13500.0, 9000.0)]},
    {"id": "wadi_west", "w": 1000.0, "d": 70.0,
     "pts": [(-6000.0, -32000.0), (-9000.0, -27000.0), (-14000.0, -24000.0), (-19500.0, -22500.0)]},
    {"id": "wadi_tor", "w": 1000.0, "d": 70.0,
     "pts": [(6500.0, -27000.0), (3500.0, -22500.0), (2500.0, -17500.0)]},
    {"id": "wadi_oase", "w": 1200.0, "d": 80.0,
     "pts": [(-24000.0, 26500.0), (-20000.0, 22000.0), (-17500.0, 17000.0), (-19000.0, 12000.0)]},
]


def _rand_sites(n, seed, min_keep, avoid, spacing):
    rng = np.random.default_rng(seed)
    out = []
    tries = 0
    while len(out) < n and tries < 20000:
        tries += 1
        x, y = rng.uniform(-32000, 32000, 2)
        j, i = int((y - C.CORNER) / C.Q), int((x - C.CORNER) / C.Q)
        if avoid[j, i] < min_keep:
            continue
        if any(math.hypot(x - a, y - b) < spacing for a, b, *_ in out):
            continue
        out.append((x, y, rng.uniform(0, 1), rng.uniform(0, 1)))
    return out


def _zone_dist():
    """distance (cm) to the nearest r6 village / POI / city / pad (things that sit on prepared ground)."""
    d = np.full((C.N, C.N), 1e12)
    for p in Z.pads():
        d = np.minimum(d, np.hypot(C.GX - p["x"], C.GY - p["y"]) - p["r_out"])
    for v in Z.VILLAGES:
        d = np.minimum(d, np.hypot(C.GX - v["x"], C.GY - v["y"]) - v["r"])
    c = Z.CITY
    a = math.radians(c["yaw"])
    dx, dy = C.GX - c["x"], C.GY - c["y"]
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    dc = np.hypot(np.maximum(np.abs(u) - c["hx"], 0), np.maximum(np.abs(v) - c["hy"], 0)) - c["blend"]
    return np.minimum(d, dc)


class Ground:
    """built once per terrain run; heights() then paint() share the masks."""

    def __init__(self, keep):
        self.keep = keep
        self.zone = _zone_dist()
        # free for relief: 0 in keep-outs, full from 25 m off; half strength next to villages / city
        self.free = C.smoothstep(0.0, 2500.0, keep) * (0.45 + 0.55 * C.smoothstep(0.0, 2500.0, self.zone))
        # the play-area border: fade in over 45 m instead of the keep-out's hard 15 m line (no visible box)
        self.edge = C.smoothstep(1500.0, 6000.0, 35000.0 - np.maximum(np.abs(C.GX), np.abs(C.GY)))
        self.free = self.free * self.edge
        self.pans = _rand_sites(14, 1001, 3500.0, np.minimum(keep, self.zone), 6000.0)
        self.knolls = _rand_sites(16, 1002, 3000.0, np.minimum(keep, self.zone), 5000.0)
        self.wadi_d = [C.dist_polyline_grid(self._wobble(w["pts"], k)) for k, w in enumerate(WADIS)]

    @staticmethod
    def _wobble(pts, seed):
        """densify a polyline every 6 m and meander it sideways (sine + noise), so washes never run straight."""
        rng = np.random.default_rng(500 + seed)
        out = []
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            n = max(2, int(L / 600.0))
            nx, ny = -(by - ay) / L, (bx - ax) / L
            ph = rng.uniform(0, 6.28)
            for s in range(n):
                t = s / n
                off = math.sin(t * math.pi * 2.2 + ph) * 900.0 * math.sin(t * math.pi) + rng.normal(0, 60.0)
                out.append((ax + (bx - ax) * t + nx * off, ay + (by - ay) * t + ny * off))
        out.append(pts[-1])
        return out

    # -------------------------------------------------------------------------------------------- heights
    def heights(self, z0=None):
        wx, wy = _warp(301)
        # long swells and a mid ripple
        dz = _noise(55.0, 302) * 95.0 + _noise(18.0, 303) * 32.0 + _noise(6.0, 304) * 7.0
        # wind ridges: sand waves across the prevailing wind (from the west-south-west), 40 m apart, warped
        wind = math.radians(20.0)
        s = ((C.GX + wx) * math.cos(wind) + (C.GY + wy) * math.sin(wind)) / 4000.0 * 2 * math.pi
        ridge = (np.abs(np.sin(s / 2.0)) ** 0.6 - 0.7) * 2.0          # sharp-ish crests, broad troughs
        self.sandmask = C.smoothstep(-0.2, 0.8, _noise(70.0, 305))   # where the sand sea lies
        dz += ridge * 34.0 * self.sandmask
        # dry pans (hollows)
        self.pan_w = np.zeros((C.N, C.N))
        for x, y, a, b in self.pans:
            r = 1500.0 + a * 1800.0
            ang = b * math.pi
            dx, dy = C.GX - x, C.GY - y
            u = (dx * math.cos(ang) + dy * math.sin(ang)) / (r * 1.4)
            v = (-dx * math.sin(ang) + dy * math.cos(ang)) / r
            d = np.sqrt(u * u + v * v) * (1 + 0.15 * _noise(5.0, int(x) & 0xffff))
            w = np.clip(1 - d, 0, 1)
            w = w * w * (3 - 2 * w)
            dz -= w * (55.0 + 35.0 * a)
            self.pan_w = np.maximum(self.pan_w, C.smoothstep(0.15, 0.5, w))
        # low rocky knolls
        self.knoll_w = np.zeros((C.N, C.N))
        for x, y, a, b in self.knolls:
            r = 1100.0 + a * 1100.0
            d = np.hypot(C.GX - x, C.GY - y) / r * (1 + 0.22 * _noise(3.0, int(y) & 0xffff))
            w = np.clip(1 - d, 0, 1) ** 1.6
            dz += w * (120.0 + 130.0 * b)
            self.knoll_w = np.maximum(self.knoll_w, C.smoothstep(0.05, 0.45, w))
        # dry washes: a flat-bottomed channel with soft banks
        self.wadi_bed = np.zeros((C.N, C.N))
        self.wadi_bank = np.zeros((C.N, C.N))
        for w, d in zip(WADIS, self.wadi_d):
            hw = w["w"] * 0.5
            prof = 1 - C.smoothstep(hw * 0.45, hw * 1.6, d)
            dz -= prof * w["d"]
            self.wadi_bed = np.maximum(self.wadi_bed, 1 - C.smoothstep(hw * 0.35, hw * 0.9, d))
            self.wadi_bank = np.maximum(self.wadi_bank, (1 - C.smoothstep(hw * 0.9, hw * 2.2, d)) * C.smoothstep(hw * 0.4, hw * 0.9, d))
        f = self.free
        if z0 is not None:      # leave existing cliffs and steep faces alone (only the open ground gets relief)
            gy, gx = np.gradient(gaussian_filter(z0, 1.0), C.Q)
            f = f * (1 - C.smoothstep(14.0, 24.0, np.degrees(np.arctan(np.hypot(gx, gy)))))
        self.dz = dz * f
        return self.dz

    # -------------------------------------------------------------------------------------------- paint
    def paint(self, paint, z):
        """paint(layer, alpha) lerps every weight toward one layer. Full-weight patches with broken edges."""
        f = C.smoothstep(0.0, 1200.0, self.keep) * self.edge   # paint reaches closer to roads than relief does
        A = _noise(45.0, 401)                              # ~100 m regions
        B = _noise(14.0, 402)                              # ~20-30 m patches
        S = _noise(1.6, 403)                               # ~3 m speckle
        edge = 0.35 * B + 0.18 * S
        zs = gaussian_filter(z, 12.0)
        rel = z - zs                                       # + on crests, - in hollows
        gy, gx = np.gradient(z, C.Q)
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        # 1 gravel plains (grey slate gravel): broad regions, ~25 %
        paint("DesertGravel", C.smoothstep(0.45, 0.75, A + edge) * f)
        # 2 pale pebble fields inside the sand, ~10 %
        paint("ScorchSandyStone", C.smoothstep(1.3, 1.6, B + 0.25 * S - 0.3 * A) * f * 0.9)
        # 3 bright sand on ridge crests and in the sand sea, overrides the gravel there
        paint("Sand", C.smoothstep(12.0, 30.0, rel) * self.sandmask * f)
        # 4 cracked mud in pans and hollows
        paint("Weedy", np.maximum(self.pan_w * C.smoothstep(-0.6, 0.2, S + 0.5),
                                  C.smoothstep(-25.0, -45.0, rel) * C.smoothstep(0.3, 0.9, B) * 0.85) * f)
        # 5 wash beds: gravel bed, cracked-mud pools, rock on the cut banks
        paint("DesertGravel", self.wadi_bed * C.smoothstep(-0.8, 0.0, S) * f)
        paint("Weedy", self.wadi_bed * C.smoothstep(0.9, 1.5, B + 0.4 * S) * f)
        paint("DesertRockDark", self.wadi_bank * C.smoothstep(0.2, 0.9, S + 0.6 * B) * f * 0.8)
        # 6 dark rock: knoll tops, every new face over 9 deg, scattered stones in the gravel plains
        paint("DesertRockDark", self.knoll_w * C.smoothstep(-0.5, 0.4, S + 0.4 * B) * f)
        paint("DesertRockDark", C.smoothstep(9.0, 15.0, slope) * C.smoothstep(0.3, 1.0, self.free) * 0.9)
        paint("DesertRockDark", C.smoothstep(2.0, 2.6, S) * C.smoothstep(0.4, 0.7, A) * f * 0.8)

    def report(self, z0, z, W):
        ch = np.abs(z - z0) > 5.0
        gy, gx = np.gradient(z, C.Q)
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        tot = sum(W.values())
        cov = {n: round(float((W[n] / np.maximum(tot, 1) > 0.5).mean()), 3) for n in W}
        return {"ground_changed_vertices": int(ch.sum()),
                "ground_dz_cm_p1_p99": [round(float(np.percentile(self.dz, 1))), round(float(np.percentile(self.dz, 99)))],
                "ground_max_slope_free_deg": round(float(slope[(self.free > 0.5) & (self.knoll_w < 0.05)].max()), 1),
                "flat_under_1p5deg": round(float((slope < 1.5).mean()), 3),
                "dominant_layer_cover": cov}


# ------------------------------------------------------------------------------------------------ decals
DT = "/Game/RTS_Survival/Materials/Decals/DirtTracks/"
CD = "/Game/RTS_Survival/Materials/Decals/CraterDirt/"
CS = "/Game/RTS_Survival/Blueprints/Environment/OreMountains/CliffKit/Decals/CliffStones/"
RX = "/Game/RTS_Survival/Blueprints/Resources/Crystals/RadixiteDecals/"
AP = "/Game/RTS_Survival/FactionSelection/AbilityPreview/"


def _obstacles():
    """(x, y, r) of everything already standing: r6 actors and the base dressing."""
    out = []
    r6 = json.load(open(C.R6 + "DFS_r6.json"))
    for a in r6["actors"]:
        out.append((a["x"], a["y"], float(a.get("r", 500)) + 200.0))
    base = json.load(open(C.TERRAIN + "DFS_dress.json"))
    for a in base["actors"]:
        out.append((a["x"], a["y"], 600.0 * max(a["scale"]) if isinstance(a["scale"], list) else 600.0))
    for a in base["ism"]:
        out.append((a["x"], a["y"], 300.0 * a.get("scale", 1.0)))
    for a in base["meshes"]:
        out.append((a["x"], a["y"], 400.0))
    return np.array(out)


def decals():
    rng = np.random.default_rng(1010)
    lay = C.layout()
    keep, hard = C.keepout_distance(lay)
    g = Ground(keep)
    g.heights()
    z = C.load_height(C.TERRAIN + "DF_height.raw")
    W = {n: C.load_layer(n, C.TERRAIN) for n in C.LAYERS}
    tot = np.maximum(sum(W.values()), 1.0)
    dom = {n: W[n] / tot for n in W}
    gy, gx = np.gradient(z, C.Q)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    obs = _obstacles()
    zone = g.zone
    out = []

    def ok(x, y, r):
        j, i = int((y - C.CORNER) / C.Q), int((x - C.CORNER) / C.Q)
        if not (0 <= i < C.N and 0 <= j < C.N):
            return False
        if keep[j, i] < 300.0 + r * 0.5 or zone[j, i] < 0.0 or hard[j, i]:
            return False
        d = np.hypot(obs[:, 0] - x, obs[:, 1] - y) - obs[:, 2]
        if (d < r * 0.55).any():
            return False
        return all(math.hypot(x - o["x"], y - o["y"]) > (r + o["size"]) * 0.4 for o in out[-400:])

    def add(kind, mat, x, y, size, yaw, w=None, a=1.0):
        out.append({"kind": kind, "mat": mat, "x": round(x, 1), "y": round(y, 1), "yaw": round(yaw % 360, 1),
                    "size": round(size), "w": round(w if w else size), "a": a})

    def scatter(kind, mats, n, size_rng, weight, tries=40000):
        """n decals where weight(j, i) is high (rejection sampled)."""
        k = t = 0
        while k < n and t < tries:
            t += 1
            x, y = rng.uniform(-33000, 33000, 2)
            j, i = int((y - C.CORNER) / C.Q), int((x - C.CORNER) / C.Q)
            if rng.uniform() > weight(j, i):
                continue
            s = rng.uniform(*size_rng)
            if not ok(x, y, s):
                continue
            add(kind, mats[int(rng.integers(len(mats)))], x, y, s, rng.uniform(0, 360))
            k += 1
        return k

    counts = {}
    # erosion channels down the wash beds, aligned with the wash
    for w, d in zip(WADIS, g.wadi_d):
        pts = g._wobble(w["pts"], WADIS.index(w))
        for k in range(2, len(pts) - 2, 3):
            (ax, ay), (bx, by) = pts[k - 1], pts[k + 1]
            x, y = pts[k]
            yaw = math.degrees(math.atan2(by - ay, bx - ax))
            if ok(x, y, 700.0):
                add("ground_wash", DT + "MI_Decal_Erosion_Channel_0%d" % rng.integers(1, 6), x, y, 900.0, yaw,
                    w=w["w"] * 1.1)
    counts["wash"] = len(out)
    # banks / sand spills on the flanks of the new relief and r6 hills
    counts["bank"] = scatter("ground_bank", [DT + "MI_Decal_Bank_01", DT + "MI_Decal_Bank_02", DT + "MI_Decal_Bank_03"],
                             60, (700.0, 1300.0), lambda j, i: C.smoothstep(4.0, 10.0, slope[j, i]))
    # stone scatter on knolls and dark-rock ground
    counts["stones"] = scatter("ground_stones",
                               [CS + "MI_CliffStoneDecal_ChipScatter", CS + "MI_CliffStoneDecal_FineGravel",
                                CS + "MI_CliffStoneDecal_ScreeFan", CS + "MI_CliffStoneDecal_HalfBuriedSlab",
                                CS + "MI_CliffStoneDecal_RubbleStrip"],
                               90, (450.0, 900.0), lambda j, i: max(g.knoll_w[j, i], dom["DesertRockDark"][j, i]))
    # dirt patches / scatter in the gravel plains and pebble fields
    counts["dirt"] = scatter("ground_dirt", [DT + "MI_Decal_Dirt_01", DT + "MI_Decal_Dirt_02", DT + "MI_Decal_Dirt_03",
                                             DT + "MI_Decal_Dirt_04", RX + "MI_RTS_Decal_Dirt_Scatter_04",
                                             RX + "MI_RTS_Decal_Dirt_Debris_01", RX + "MI_RTS_Decal_Dirt_Debris_02"],
                             120, (500.0, 1100.0),
                             lambda j, i: 0.25 + 0.75 * max(dom["DesertGravel"][j, i], dom["ScorchSandyStone"][j, i]))
    # old shell holes in the open (sandy variants), sparse
    counts["crater"] = scatter("ground_crater", [CD + "MI_Decal_Crater_Dirt_0%d_Sandy" % k for k in range(1, 7)] +
                               [CD + "MI_Decal_Crater_Dirt_04_SandyRock"], 45, (350.0, 750.0), lambda j, i: 0.5)
    # old vehicle tracks crossing the open ground (sandy), aligned along the long axis
    counts["tracks"] = scatter("ground_tracks", [DT + "MI_Decal_Dirt_TracksSandy_0%d" % k for k in range(1, 5)],
                               40, (900.0, 1500.0), lambda j, i: dom["Sand"][j, i])
    json.dump({"decals": out, "counts": counts}, open(R10 + "ground_decals.json", "w"), indent=0)
    print("ground decals", len(out), counts)
    return out


if __name__ == "__main__":
    decals()
