"""Field_DesertFelsentor round 6+: offline terrain patch (hills, village pads, scorched-city plateau, craters, paint).

Starts from pre_r6 every run (never stacks). Writes terrain/DF_height.raw + terrain/DF_layer_*.raw (the files the
landscape reimport reads) and r6/terrain_info.json. Zones come from dfs_r6_zones.py (shared with the dressing
generator, so pads and buildings agree).

    python dfs_r6_terrain.py
"""
import json
import math

import numpy as np
from scipy.ndimage import gaussian_filter

import dfs_r6_common as C
import dfs_r6_zones as Z
import dfs_r10_ground as G10

RNG = np.random.default_rng(6061)


def smooth_noise(sigma_m, seed):
    r = np.random.default_rng(seed).standard_normal((C.N, C.N))
    n = gaussian_filter(r, sigma_m)          # 1 vertex = 1 m
    return n / (n.std() + 1e-9)


def hill_field(h):
    """asymmetric hill: rotated frame (u along the crest, v across), scarp side steep, tail side long; ragged by
    noise; optional second knoll. Returns height delta (cm)."""
    ang = math.radians(h["axis_deg"])
    cu, su = math.cos(ang), math.sin(ang)
    dx, dy = C.GX - h["x"], C.GY - h["y"]
    u = dx * cu + dy * su
    v = -dx * su + dy * cu
    n = smooth_noise(9.0, h["seed"])
    n2 = smooth_noise(3.0, h["seed"] + 1)
    half_len = h["len"] / 2.0
    # across-profile: scarp on +v if scarp_sign > 0
    side = np.where(v * h["scarp_sign"] > 0, h["scarp_w"], h["tail_w"])
    rv = np.abs(v) / side
    ru = np.maximum(np.abs(u) - half_len * 0.25, 0.0) / (half_len * 0.75 + 1500.0)
    r = np.sqrt(rv ** 2 + ru ** 2) * (1.0 + 0.16 * n)
    prof = np.clip(1.0 - r, 0.0, 1.0)
    prof = prof * prof * (3 - 2 * prof)                  # smoothstep: rounded crest, concave toe (max slope 1.5x avg)
    # crest height varies along u
    crest = 1.0 + 0.12 * np.sin(u / h["len"] * 6.0 + h["seed"]) + 0.06 * n
    dz = h["height"] * prof * crest
    for k in h.get("knolls", []):
        kd = np.hypot(C.GX - k[0], C.GY - k[1]) / k[2]
        dz = np.maximum(dz, k[3] * np.clip(1 - kd, 0, 1) ** 1.5 * (1 + 0.1 * n))
    # small gullies cut into the scarp side
    gul = np.clip(np.sin(u / 900.0 + h["seed"]) * np.sin(u / 2300.0), 0, 1) ** 6
    dz -= gul * prof * (v * h["scarp_sign"] > 0) * 120.0
    dz += n2 * 25.0 * prof
    return dz


def pad_flatten(z, cx, cy, r_in, r_out, zs):
    """flatten to the locally smoothed ground (zs, a 25 m gaussian of z) inside r_in, blended out to r_out + 8 m:
    a pad never steps more than the local relief, so it leaves no visible disc."""
    d = np.hypot(C.GX - cx, C.GY - cy)
    j, i = int(round((cy - C.CORNER) / C.Q)), int(round((cx - C.CORNER) / C.Q))
    t = float(zs[j, i])
    w = 1.0 - C.smoothstep(r_in, r_out + 800.0, d)
    return t, w


def rect_weight(cx, cy, hx, hy, yaw_deg, blend):
    a = math.radians(yaw_deg)
    dx, dy = C.GX - cx, C.GY - cy
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    ex = np.maximum(np.abs(u) - hx, 0.0)
    ey = np.maximum(np.abs(v) - hy, 0.0)
    d = np.hypot(ex, ey)
    return 1.0 - C.smoothstep(0.0, blend, d)


def crater(cx, cy, r, depth, rim):
    d = np.hypot(C.GX - cx, C.GY - cy) / r
    bowl = -depth * np.clip(1 - d * d, 0, 1)
    ring = rim * np.exp(-((d - 1.05) / 0.28) ** 2)
    return bowl + ring


def build():
    lay = C.layout()
    z0 = C.load_height()
    keep, hard = C.keepout_distance(lay)
    # free weight: 0 inside keep-outs, 1 from 30 m away
    free = C.smoothstep(0.0, 3000.0, keep)
    z = z0.copy()
    info = {"hills": [], "pads": [], "city": None}

    # ---------------------------------------------------------------- hills (additive, faded by keep-out)
    dz_hills = np.zeros_like(z)
    for h in Z.HILLS:
        f = hill_field(h)
        dz_hills = np.maximum(dz_hills, f)
        info["hills"].append({"id": h["id"], "peak_cm": float(f.max())})
    # ---------------------------------------------------------------- dunes around the dune village (sand banks)
    for d in Z.DRIFTS:
        dd = np.hypot((C.GX - d[0]) / d[2], (C.GY - d[1]) / d[3])
        dz_hills = np.maximum(dz_hills, d[4] * np.clip(1 - dd, 0, 1) ** 2 * (3 - 2 * np.clip(1 - dd, 0, 1)))
    z = z + dz_hills * free
    # ---------------------------------------------------------------- round 10: open-ground relief (swells, ridges,
    # pans, knolls, washes); before the plateau and pads, so those still flatten on top
    g10 = G10.Ground(keep)
    z = z + g10.heights(z)

    # ---------------------------------------------------------------- city plateau: a gentle plane
    c = Z.CITY
    wc = rect_weight(c["x"], c["y"], c["hx"], c["hy"], c["yaw"], c["blend"]) * C.smoothstep(-500.0, 1500.0, keep + 0.0)
    inner = rect_weight(c["x"], c["y"], c["hx"], c["hy"], c["yaw"], 1.0) > 0.99
    zc = float(np.median(z[inner]))
    plane = zc + (C.GX - c["x"]) * c["tilt_x"] + (C.GY - c["y"]) * c["tilt_y"]
    plane = plane + smooth_noise(14.0, 77) * 18.0          # never billiard-flat
    z = z * (1 - wc) + plane * wc
    info["city"] = {"z": zc}

    # ---------------------------------------------------------------- village / POI pads: each building on a flat disc
    zs = gaussian_filter(z, 25.0)
    for p in Z.pads():
        t, w = pad_flatten(z, p["x"], p["y"], p["r_in"], p["r_out"], (z - 100.0) if p.get("keep_top") else zs)
        w = w * C.smoothstep(-500.0, 1000.0, keep)
        if p.get("keep_top"):
            z = np.minimum(z, z * (1 - w) + t * w)        # a crest terrace only cuts: never lifts the scarp
        else:
            z = z * (1 - w) + t * w
        info["pads"].append({"id": p["id"], "z": t})

    # ---------------------------------------------------------------- craters (city, villages, open ground)
    dz_cr = np.zeros_like(z)
    for cr in Z.craters():
        dz_cr += crater(cr[0], cr[1], cr[2], cr[3], cr[4])
    z = z + dz_cr * C.smoothstep(0.0, 1500.0, keep)

    # untouched where hard keep-out
    z = np.where(hard, z0, z)
    C.save_height(z, C.TERRAIN + "DF_height.raw")

    # ---------------------------------------------------------------- paint
    W = {n: C.load_layer(n) for n in C.LAYERS}

    def paint(layer, a):
        a = np.clip(a, 0, 1)
        for n in C.LAYERS:
            W[n] = W[n] * (1 - a) + (255.0 * a if n == layer else 0.0)

    gy, gx = np.gradient(z, C.Q)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    hillmask = C.smoothstep(150.0, 500.0, dz_hills * free)
    n1 = smooth_noise(4.0, 11)
    n2 = smooth_noise(7.0, 12)
    # round 10: open-ground patches first, so the feature paint below keeps priority
    g10.paint(paint, z)
    # hills: rock on steep faces, sandy stone crest and gravel aprons
    paint("ScorchSandyStone", hillmask * C.smoothstep(0.2, 1.2, n2) * 0.8)
    paint("DesertGravel", C.smoothstep(40.0, 150.0, dz_hills * free) * (1 - hillmask) * C.smoothstep(-0.3, 0.8, n1) * 0.7)
    paint("DesertRockDark", C.smoothstep(22.0, 34.0, slope) * hillmask)
    # city: scorch concrete over the plateau, broken by sand drifts; sandy stone rubble patches
    cityw = rect_weight(c["x"], c["y"], c["hx"] + 600, c["hy"] + 600, c["yaw"], 1500.0)
    paint("ScorchConcrete", cityw * C.smoothstep(-0.6, 0.4, n1) * 0.95)
    paint("ScorchSandyStone", cityw * C.smoothstep(0.9, 1.6, n2) * 0.7)
    for s in Z.city_streets():
        dd = C.dist_polyline_grid(s["pts"])
        paint("ScorchConcrete", (1 - C.smoothstep(s["w"] * 0.5, s["w"] * 0.5 + 250.0, dd)) * 0.95)
    # sand drifts blown into the city from the dune side
    paint("Sand", cityw * C.smoothstep(1.0, 2.2, smooth_noise(10.0, 13)) * 0.85)
    # villages: gravel yards, weedy gardens
    for v in Z.VILLAGES:
        d = np.hypot(C.GX - v["x"], C.GY - v["y"])
        paint("DesertGravel", (1 - C.smoothstep(v["r"] * 0.55, v["r"] * 1.05, d)) * C.smoothstep(-0.5, 0.6, n1) * 0.75)
        paint("Weedy", (1 - C.smoothstep(v["r"] * 0.3, v["r"] * 0.8, d)) * C.smoothstep(1.0, 1.8, n2) * 0.6)
    # tracks to villages / city (gravel two-track look as painted bands)
    for t in Z.tracks():
        dd = C.dist_polyline_grid(t["pts"])
        paint("DesertGravel", (1 - C.smoothstep(t["w"] * 0.5, t["w"] * 0.5 + 200.0, dd)) * 0.8)
    # craters: scorch
    for cr in Z.craters():
        d = np.hypot(C.GX - cr[0], C.GY - cr[1]) / cr[2]
        paint("ScorchSandyStone", (1 - C.smoothstep(0.6, 1.3, d)) * 0.8)
    # keep the hard zones' paint exactly
    for n in C.LAYERS:
        W[n] = np.where(hard, C.load_layer(n), W[n])
    tot = sum(W.values())
    for n in C.LAYERS:
        C.save_layer(W[n] * 255.0 / np.maximum(tot, 1.0), n)
    # report: max slope in new hills, changed area
    changed = np.abs(z - z0) > 5.0
    info["changed_vertices"] = int(changed.sum())
    info["max_slope_hills_deg"] = float(slope[hillmask > 0.5].max()) if (hillmask > 0.5).any() else 0.0
    info["slope_over_40_in_hills"] = int(((slope > 40) & (hillmask > 0.3)).sum())
    info.update(g10.report(z0, z, W))
    json.dump(info, open(C.R6 + "terrain_info.json", "w"), indent=1)
    print(json.dumps(info, indent=1)[:1500])
    return z


if __name__ == "__main__":
    build()
