"""Round-4 sculpt + paint for Field_OreViadukt (data in ovk_r4_data.py), called by ovk_terrain_gen.Gen when R4 is on.

    path_dist(gen)          distance field to the round-4 paths (joins the generator's track field: flat bed + ruts)
    sculpt(gen, Z)          the five sites on top of the round-3 heights (inside the play area only)
    paint(gen, layers)      IronOxide + Ochre round the new metal and craters, rock on ridges/ribs/quarry, slate cut back

Every site keeps a flat buildable floor (relief removed); the slopes framing it stay under the 44 deg nav slope apart
from the deliberate rock ribs on the Rotkessel ridge and the quarry wall at the Steinbruch, which carry rock paint and
rockwork props.
"""
import math

import numpy as np

import ovk_r4_data as R


def _sm(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _local(gen, site):
    cx, cy = R.SITES[site]["c"]
    dx, dy = gen.X - cx, gen.Y - cy
    r = np.hypot(dx, dy)
    bearing = np.degrees(np.arctan2(dy, dx)) % 360.0
    return dx, dy, r, bearing


def _ang_diff(a, b):
    return np.abs((a - b + 180.0) % 360.0 - 180.0)


def _base(gen, Z, site, r_in):
    _, _, r, _ = _local(gen, site)
    return float(np.median(Z[r < r_in]))


def lines(gen):
    return {p["id"] if isinstance(p, dict) else p.id: (p["points"] if isinstance(p, dict) else p.pts)
            for p in gen.full.paths}


def paths(gen):
    return R.resolve_paths({k: [tuple(q) for q in v] for k, v in lines(gen).items()})


def path_dist(gen):
    """footpaths count 1.2 m further away, so their worn bed and pale ruts come out narrower than a two-track's."""
    d = np.full(gen.X.shape, 1e9)
    for _, kind, _, pts in paths(gen):
        d = np.minimum(d, gen.dist_line(np.asarray(pts, float)) + (120.0 if kind == "foot" else 0.0))
    return d


def _crater(gen, Z, x, y, depth=170.0, r_bowl=850.0, lip=55.0, r_lip=1300.0):
    """Bomb-crater bowl for Crater0 (mesh ~10 m across): a 1.7 m dish and a low earth lip."""
    r = np.hypot(gen.X - x, gen.Y - y)
    dish = -depth * (1.0 - _sm(0.0, r_bowl, r)) ** 1.2
    rim = lip * np.exp(-((r - r_bowl) / (0.35 * (r_lip - r_bowl) + 1.0)) ** 2)
    return Z + dish + rim


def _wobble(brg_deg, seed, harmonics=(2, 3, 5), amps=(0.5, 0.3, 0.2)):
    """Smooth -1..1 variation round a site (outline radius, crest height), periodic in the bearing."""
    rng = np.random.default_rng(seed)
    out = np.zeros_like(brg_deg, dtype=np.float64)
    for k, a in zip(harmonics, amps):
        out = out + a * np.sin(np.radians(brg_deg) * k + rng.uniform(0.0, 2.0 * math.pi))
    return out


def _flatten(Z, w, z_target):
    return Z * (1.0 - w) + z_target * w


def sculpt(gen, Z):
    from ovk_terrain_gen import noise, fbm  # noqa: late import (module cycle)
    n_r = noise(301, 9.0)            # radius wobble (+-1) on ~9 m
    n_c = fbm(302, 5.0, 2)           # crest roughness
    info = {}
    Z0 = Z.copy()

    # ---- A Rotkessel: floor 1.5 m under the plain, a broken ring ridge +3.8 m (height and radius vary round the
    #      ring) with three wide gaps and two rock ribs
    dx, dy, r, brg = _local(gen, "A")
    base = _base(gen, Z, "A", 4500.0)
    rr = r + 260.0 * n_r - 380.0 * _wobble(brg, 401)
    floor_z = base - 150.0
    gap = np.zeros_like(r)
    for b, half in R.A_GAPS:
        half_deg = math.degrees(half / R.A_RIDGE_R)
        gap = np.maximum(gap, 1.0 - _sm(half_deg * 0.75, half_deg * 1.35, _ang_diff(brg, b)))
    rib = np.zeros_like(r)
    for b, half in R.A_RIBS:
        rib = np.maximum(rib, 1.0 - _sm(half * 0.7, half, _ang_diff(brg, b)))
    crest = 380.0 + 120.0 * _wobble(brg, 402) + 70.0 * n_c + 170.0 * rib         # above the plain
    inner = _sm(R.A_FLOOR_R, R.A_RIDGE_R - 80.0 * (1.0 - rib) - 450.0 * rib, rr)     # floor -> crest
    outer = 1.0 - _sm(R.A_RIDGE_R + 150.0, R.A_RIDGE_R + 1100.0 - 450.0 * rib, rr)  # crest -> plain
    ridge_h = np.where(rr < R.A_RIDGE_R, floor_z + (crest + 150.0) * inner, base + crest * outer)
    gap_h = floor_z + 150.0 * _sm(R.A_FLOOR_R, R.A_RIDGE_R + 900.0, rr)          # gaps: ramp floor -> plain
    target = ridge_h * (1.0 - gap) + gap_h * gap + (Z - base) * 0.25 * (rr > R.A_FLOOR_R)
    w = 1.0 - _sm(R.A_RIDGE_R + 1000.0, R.A_RIDGE_R + 1600.0, rr)
    Z = Z * (1.0 - w) + target * w
    info["A"] = {"base": base, "floor": floor_z}

    # ---- B Haldenterrasse: terrace +4.5 m (top ~44 x 36 m, ragged), ramps N (road) and S (start); a rocky knob ESE
    #      (+5.5 m) with a flat top for the lookout tower and a lower shoulder
    dx, dy, r, brg = _local(gen, "B")
    base = _base(gen, Z, "B", 3000.0)
    re = np.hypot(dx / 2200.0, dy / 1800.0) * 2000.0 + 180.0 * n_r + 260.0 * _wobble(brg, 411)
    ramp = np.maximum(1.0 - _sm(20.0, 32.0, _ang_diff(brg, 0.0)), 1.0 - _sm(20.0, 32.0, _ang_diff(brg, 180.0)))
    run = 1250.0 + 2200.0 * ramp
    top = base + 450.0
    target = base + 450.0 * (1.0 - _sm(2000.0, 2000.0 + run, re))
    w = 1.0 - _sm(2000.0 + run, 2000.0 + run + 600.0, re)
    Z = Z * (1.0 - w) + target * w
    kx, ky = R.polar("B", 112.0, 3800.0)
    kdx, kdy = gen.X - kx, gen.Y - ky
    ka = math.radians(35.0)
    ku, kv = kdx * math.cos(ka) + kdy * math.sin(ka), -kdx * math.sin(ka) + kdy * math.cos(ka)
    kb = np.degrees(np.arctan2(kdy, kdx)) % 360.0
    rk = np.hypot(ku, kv / 1.3) + 330.0 * _wobble(kb, 412) * _sm(900.0, 1300.0, np.hypot(ku, kv / 1.3)) + 120.0 * n_r
    knob = 750.0 - 220.0 * _sm(1000.0, 1550.0, rk) - 530.0 * _sm(1550.0, 2900.0, rk)
    knob = np.where(rk > 2900.0, 0.0, knob) + 30.0 * n_c * (rk > 1000.0) * (rk < 2900.0)
    wk = 1.0 - _sm(2500.0, 2900.0, rk)                                  # blend into the plain at the foot (no step)
    Z = Z * (1.0 - wk) + np.maximum(Z, base + knob) * wk
    info["B"] = {"base": base, "top": top, "knob": base + 750.0}

    # ---- C Ostmulde: bowl -2.5 m, a rounded ridge (+5..8 m, wandering crest) on its E side, adit at its W foot
    dx, dy, r, brg = _local(gen, "C")
    base = _base(gen, Z, "C", 3000.0)
    rr = r + 220.0 * n_r + 260.0 * _wobble(brg, 421)
    bowl = -250.0 * (1.0 - _sm(2100.0, 3000.0, rr))
    Zc = _flatten(Z, 1.0 - _sm(2100.0, 3400.0, rr), base) + bowl
    crest_y = 4400.0 + 450.0 * np.sin(dx / 2600.0 + 0.7)
    H = 780.0 * (1.0 - _sm(2600.0, 6000.0, np.abs(dx + 400.0))) * (0.85 + 0.25 * np.sin(dx / 1700.0 + 1.9))
    sx = dy - crest_y + 150.0 * n_r
    prof = np.where(sx < 0.0, 1.0 - _sm(0.0, 1900.0, -sx), 1.0 - _sm(0.0, 2800.0, sx))
    hill = H * prof
    Z = Zc + hill + 45.0 * n_c * _sm(50.0, 200.0, hill)                  # added to the ground: no step at its foot
    info["C"] = {"base": base, "floor": base - 250.0}

    # ---- D Steinbruch: bench at base level, an arc of quarry face (4.8 m, steep) round its W side, hill behind
    dx, dy, r, brg = _local(gen, "D")
    base = _base(gen, Z, "D", 2400.0)
    rr = r + 160.0 * n_r
    r_w = 2500.0 + 220.0 * _wobble(brg, 431)
    br = 1.0 - _sm(55.0, 85.0, _ang_diff(brg, 278.0))            # the face spans W +- 55 deg, tapering ends
    Zd = _flatten(Z, 1.0 - _sm(2300.0, 3000.0, rr + 700.0 * br), base)
    lift = br * (480.0 * _sm(r_w - 60.0, r_w + 380.0, rr) + 260.0 * _sm(r_w + 380.0, r_w + 2600.0, rr))
    lift = lift * (1.0 - _sm(r_w + 2400.0, r_w + 3800.0, rr))              # the hill ends; never a wedge
    Z = Zd + lift + 35.0 * n_c * _sm(60.0, 300.0, lift)
    gen.r4_quarry = (r_w, br, rr)
    info["D"] = {"base": base}

    # ---- E Erzrolle: a lumpy spoil knoll +3.5 m, the chute station on its S foot
    dx, dy, r, brg = _local(gen, "E")
    base = _base(gen, Z, "E", 2000.0)
    rr = r + 200.0 * n_r + 220.0 * _wobble(brg, 441)
    knoll = 350.0 * (1.0 - _sm(300.0, 1500.0, rr)) + 30.0 * n_c * (rr < 1500.0)
    Z = Z + knoll
    info["E"] = {"base": base}

    # ---- craters (bowls under every Crater0) after the sites
    for kind, site, (x, y), _ in R.resource_points():
        if kind == "Crater0":
            Z = _crater(gen, Z, x, y)
    # ---- level pads under the POIs built for flat ground (the heap station's hopper and spoil apron)
    for label, key, site, b, r_poi, _, _ in R.POIS:
        if key not in ("heapstation", "nissen"):
            continue
        px, py = R.polar(site, b, r_poi)
        rp = np.hypot(gen.X - px, gen.Y - py)
        Z = _flatten(Z, 1.0 - _sm(800.0, 1700.0, rp), float(np.median(Z[rp < 800.0])))
    # guard: nothing of round 4 changes the main road bed or the round-3 tracks/ramps (the new paths join them)
    old_tracks = np.full(Z.shape, 1e9)
    for pid in ("ne_track", "sw_track", "trestle_track", "branch_track"):
        old_tracks = np.minimum(old_tracks, gen.dist_line(gen.path(pid).pts))
    keep = (1.0 - _sm(1400.0, 2600.0, gen.road_dist)) + (1.0 - _sm(700.0, 1500.0, old_tracks)) + gen.ramps
    Z = Z0 + (Z - Z0) * (1.0 - np.clip(keep, 0.0, 1.0))
    gen.r4_info = info
    return Z


def site_masks(gen):
    """0..1 masks used by the painter."""
    m = {}
    for s in R.SITES:
        _, _, r, brg = _local(gen, s)
        m[s] = (r, brg)
    return m


def paint(gen, L, broken, n_fine, n_micro, n_piece, grit, wander, streak_noise, crisp, soft):
    """L: dict of the painter's working layers (pale, rock, earth, slate, ochre, iron, scrub, dust); edited in place."""
    X, Y = gen.X, gen.Y
    for kind, site, (x, y), _ in R.resource_points():
        d = np.hypot(X - x, Y - y) + 1.6 * wander
        col = R.colour(kind)
        if col == "red":
            core = crisp(-d, -720.0, 90.0) * crisp(0.5 + 0.5 * n_piece + 0.15 * n_micro, 0.32, 0.08)
            L["iron"] = np.maximum(L["iron"], 0.92 * core)
            L["ochre"] = np.maximum(L["ochre"], 0.8 * crisp(-d, -1150.0, 120.0) * (1.0 - core))
        elif col == "yellow":
            core = crisp(-d, -850.0, 100.0) * crisp(0.5 + 0.5 * n_piece + 0.15 * n_micro, 0.28, 0.08)
            L["ochre"] = np.maximum(L["ochre"], 0.95 * core)
            L["iron"] = np.maximum(L["iron"], 0.55 * crisp(-d, -300.0, 60.0) * crisp(0.5 + 0.5 * n_micro, 0.6, 0.05))
        elif kind == "Crater0":
            glass = crisp(-d, -650.0, 80.0) * crisp(0.5 + 0.5 * n_piece + 0.2 * n_micro, 0.35, 0.08)
            L["iron"] = np.maximum(L["iron"], 0.85 * glass)
            ring = crisp(-d, -1200.0, 120.0) * (1.0 - crisp(-d, -650.0, 80.0))
            L["rock"] = np.maximum(L["rock"], 0.7 * ring * crisp(0.5 + 0.5 * n_fine, 0.45, 0.1))
            L["ochre"] = np.maximum(L["ochre"], 0.6 * ring * crisp(0.5 + 0.5 * n_micro, 0.55, 0.1))
        else:                                                   # crystals: a small red stain
            L["iron"] = np.maximum(L["iron"], 0.75 * crisp(-d, -380.0, 60.0) * crisp(0.5 + 0.5 * n_piece, 0.4, 0.08))
    # a broad ochre wash over each expansion floor, rust streaks on the slopes framing it
    for s, rad in (("A", 3400.0), ("B", 2600.0), ("C", 3000.0), ("D", 2600.0), ("E", 1800.0)):
        cx, cy = R.SITES[s]["c"]
        d = np.hypot(X - cx, Y - cy) + 2.0 * wander
        wash = crisp(-d, -rad, 250.0) * crisp(0.5 + 0.5 * streak_noise(310 + ord(s), 20.0, 5.0, 35.0) + 0.2 * grit, 0.55, 0.08)
        L["ochre"] = np.maximum(L["ochre"], 0.6 * wash)
        L["slate"] = L["slate"] * (1.0 - 0.8 * crisp(-d, -rad - 600.0, 300.0))
        L["pale"] = L["pale"] * (1.0 - 0.5 * crisp(-d, -rad, 300.0))
    # oxide patches under the mineral-tree groups: a broken core of the tree colour, a thin rim of the other
    for gid, gx, gy, col, _big in R.TREE_GROUPS:
        d = np.hypot(X - gx, Y - gy) + 2.2 * wander
        core = crisp(-d, -R.TREE_PATCH_R, 160.0) * crisp(0.5 + 0.5 * n_piece + 0.2 * n_micro, 0.3, 0.08)
        rim = crisp(-d, -R.TREE_PATCH_R - 450.0, 150.0) * (1.0 - core) * crisp(0.5 + 0.5 * n_micro, 0.5, 0.08)
        if col == "red":
            L["iron"] = np.maximum(L["iron"], 0.9 * core)
            L["ochre"] = np.maximum(L["ochre"], 0.65 * rim)
        else:
            L["ochre"] = np.maximum(L["ochre"], 0.95 * core)
            L["iron"] = np.maximum(L["iron"], 0.5 * rim * crisp(0.5 + 0.5 * n_piece, 0.55, 0.08))
        under = crisp(-d, -R.TREE_PATCH_R - 300.0, 250.0)
        L["slate"] = L["slate"] * (1.0 - 0.8 * under)
        L["pale"] = L["pale"] * (1.0 - 0.6 * under)
    # rock on the steep parts (ribs, quarry wall, knob, hill crest): slope-driven, broken
    sites_near = np.zeros(X.shape)
    for s in R.SITES:
        cx, cy = R.SITES[s]["c"]
        sites_near = np.maximum(sites_near, 1.0 - crisp(np.hypot(X - cx, Y - cy), 6500.0, 400.0))
    steep = crisp(gen.slope + 5.0 * n_fine, 24.0, 4.0) * sites_near
    L["rock"] = np.maximum(L["rock"], 0.9 * broken(steep, 0.4, 0.3))
    rust = steep * crisp(0.5 + 0.5 * streak_noise(330, 8.0, 1.6, 10.0) + 0.1 * n_micro, 0.78, 0.05)
    L["iron"] = np.maximum(L["iron"], 0.8 * rust)
    # quarry floor: pale fines and spalls along the foot of the face
    r_w, br, rr = gen.r4_quarry
    foot = crisp(-np.abs(rr - (r_w - 250.0)), -350.0, 100.0) * crisp(br, 0.5, 0.2)
    L["slate"] = np.maximum(L["slate"], 0.8 * foot * crisp(0.5 + 0.5 * n_piece, 0.4, 0.1))
    L["pale"] = np.maximum(L["pale"], 0.6 * foot * (1.0 - crisp(0.5 + 0.5 * n_piece, 0.4, 0.1)))
