"""SK_Wrack outside the hull: hills, two-track paths, radixite craters and points of interest built from existing
Blueprints (owner goal 2026-12-12: "the outside is way too cluttered and misses hills and POIs made with existing
objects. Make high quality paths. Add some craters with radixite in it too").

Called by wr_terrain_gen.Gen:
    relief(g, Z)      in build_heights, before Zpads: low swells, hills, path beds, crater dishes
    build(g)          after build_gameplay: props (Blueprints), splines, decals, debris fans, extra probes
    paint(g, W, lay)  in build_layers, after the region looks: hill slopes, path shoulders, crater floors, yards

Only the SOUTH copy is authored here; the north twin mirrors x -> -x (a yaw t becomes 180 - t). Every list draws from
its own random.Random seed, so an edit in one never re-rolls another.
"""
import math
import random

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DEA = ENV + "DestructableEnvActor/"
ROCK = ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_"
HOUSE = ENV + "Desert/SandedHouses/BP_SandedHouse_"
PAB = DEA + "PostApo/BP_Dest_PostApo_"
AIR = DEA + "Airport/BP_Airport_Dest_"
BAGS = DEA + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags"
CARS = ENV + "Props/OldCars/Cover/BP_Cover_OldCar_"
TANKS = DEA + "Military/DestTanks/BP_Env_Destroyed"
BURIED = ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_"
TENT = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Tent/"
TOWER = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/GuardTower/BP_Obstacle_GuardTower_Destroyed"
POWER = DEA + "BP_Scorch_Dest_Powerline_1"
POOL = ENV + "RadixitePools/BP_RadixitePool_"
PATHS_ROOT = ENV + "Splines/GroundPath/"
DEC_CRATER = "/Game/RTS_Survival/Materials/Decals/CraterDirt/MI_Decal_Crater_Dirt_"
DEC_RDX = "/Game/RTS_Survival/Materials/Decals/Radixite/"
DEC_CRACK = "/Game/RTS_Survival/Materials/Decals/RadixiteCracks/MI_RTS_Decal_RadixiteCrack"
DEC_SCORCH = "/Game/RTS_Survival/Blueprints/Resources/Crystals/RadixiteDecals/MI_RTS_Decal_Scorch_0"
DEC_PATH = PATHS_ROOT + "Decals/MI_PathDecal_"
DEC_RDX_SCATTER = DEC_RDX + "MI_RTS_Decal_Crater_Scorched_Radixite_Scatter"
GIFT = "/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Giftschimmer/Meshes/SM_GF_Gift_"
ROCK_MI = "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack/MI_WR_DesertRock_Dusty"     # wr_map_build.rock_mi
DEC_TRACKS = "/Game/RTS_Survival/Materials/Decals/DirtTracks/MI_Decal_Dirt_TracksSandy_0"

# ---- the site plan (south copy, cm) ------------------------------------------------------------------------------
# hills: centre, half axes (a along yaw, b across), crest height, share of the radius that is a flat top, rocky
# (2026-12-12 b, owner: "they are quite small and could not host a defensive position") bigger footprints with a
# genuinely flat top: d < top is a level plateau (no noise, no scarp tilt, no swells); the posts sit on its outer half
HILLS = [
    dict(id="Westduene", c=(-27400.0, -14600.0), a=8200.0, b=4800.0, yaw=95.0, h=950.0, top=0.52, rocks=3),
    dict(id="Walbuckel", c=(-27300.0, 25200.0), a=7600.0, b=5200.0, yaw=70.0, h=1050.0, top=0.55, rocks=4),
    dict(id="Ankerduene", c=(-12000.0, -23500.0), a=5600.0, b=4000.0, yaw=120.0, h=600.0, top=0.5, rocks=0),
    dict(id="Kielbank", c=(-24500.0, 15000.0), a=5800.0, b=3600.0, yaw=60.0, h=650.0, top=0.5, rocks=1),
]
# the rich radixite crater of each side: a Trichterkette pool (spawns and regrows its own ~30 crystals) in a dug dish
POOLS = [dict(id="Trichter", bp=POOL + "Trichterkette", c=(-14600.0, 23600.0), yaw=62.0, dig=(2500.0, 1650.0), depth=95.0)]
# the near radixite fields sit in impact craters: crater centre = node 0 + offset, radius, depth
# old radixite impact craters with no field left in them (decor only: Giftschimmer glow, scorched glaze, cracks)
# (id, centre, dish radius, dish depth, bare pool mesh of the RadixitePools kit, yaw, scale): the kit's crater + molten
# liquid meshes without the pool Blueprint, so no crystals spawn (no economy change), only the glow
GLOW_CRATERS = [("Glutkrater", (-15600.0, -17200.0), 1450.0, 35.0, "Siedetopf", 20.0, 0.95),
                ("Splitterkrater", (-16600.0, 14700.0), 1500.0, 30.0, "Spaltquelle", 32.0, 0.82)]
POOL_MESH = ENV + "RadixitePools/Meshes/SM_RadixitePool_"
POOL_DECAL = ENV + "RadixitePools/Materials/MI_RadixitePool_Decal_"
FIELD_CRATERS = [("village_rdx_s", (430.0, 330.0), 1600.0, 120.0), ("whale_rdx_s", (430.0, -330.0), 1600.0, 120.0)]
# paths: two-track (vehicles) and footpaths (infantry); points are smoothed (Catmull-Rom) and resampled
PATHS = [
    dict(id="Trk_W", kind="track", w=720.0, pts=[(-20000.0, -1700.0), (-16700.0, -5800.0), (-13600.0, -8500.0),
                                                 (-10900.0, -9900.0), (-8600.0, -10500.0)]),
    dict(id="Trk_E", kind="track", w=720.0, pts=[(-20000.0, 1700.0), (-16700.0, 5800.0), (-13600.0, 8500.0),
                                                 (-10900.0, 9900.0), (-8600.0, 10500.0)]),
    dict(id="Trk_Village", kind="track", w=620.0, pts=[(-17300.0, -5150.0), (-18600.0, -9500.0), (-19300.0, -14200.0),
                                                       (-19900.0, -18200.0), (-20900.0, -20600.0), (-22300.0, -21700.0)]),
    dict(id="Trk_Whale", kind="track", w=620.0, pts=[(-17300.0, 5150.0), (-19000.0, 9800.0), (-20300.0, 14000.0),
                                                     (-20900.0, 17600.0), (-21100.0, 20600.0)]),
    dict(id="Trk_Pool", kind="track", w=620.0, pts=[(-12500.0, 8950.0), (-13300.0, 12800.0), (-13800.0, 16600.0),
                                                    (-14000.0, 19800.0)]),
    dict(id="Foot_Tower", kind="foot", w=300.0, pts=[(-21300.0, -26300.0), (-18900.0, -28200.0), (-16200.0, -29350.0),
                                                     (-12200.0, -29600.0), (-7700.0, -29600.0)]),
    dict(id="Foot_Mast", kind="foot", w=300.0, pts=[(-21100.0, 20600.0), (-19500.0, 24600.0), (-16200.0, 28600.0),
                                                    (-11400.0, 29700.0), (-7100.0, 29990.0)]),
    dict(id="Foot_Lookout", kind="foot", w=260.0, pts=[(-21100.0, 20600.0), (-23300.0, 22600.0), (-25100.0, 23900.0),
                                                       (-26400.0, 24900.0), (-26650.0, 26100.0)]),
    dict(id="Foot_Radio", kind="foot", w=260.0, pts=[(-19300.0, -11800.0), (-22200.0, -12600.0), (-24600.0, -13500.0),
                                                     (-26000.0, -14300.0), (-26300.0, -15300.0)]),
    # (2026-12-12 b) the two big plateaus get a vehicle track up their long, gentle axis from the base side
    dict(id="Trk_Westduene", kind="track", w=620.0, pts=[(-24500.0, -2800.0), (-26800.0, -5200.0), (-27900.0, -8000.0),
                                                         (-27800.0, -10800.0), (-27600.0, -12600.0)]),
    dict(id="Trk_Walbuckel", kind="track", w=620.0, pts=[(-26500.0, 9500.0), (-28200.0, 14000.0), (-29300.0, 18000.0),
                                                         (-28800.0, 21300.0), (-27900.0, 23400.0)]),
]
SPLINE_BP = {"track": ("BP_GroundPathSpline_TwoTrack", "MI_GroundPath_TwoTrack_Desert"),
             # map-local child of MI_GroundPath_Footpath with the desert fix of the two-track (wr_map_build.footpath_mi)
             "foot": ("BP_GroundPathSpline_Footpath", "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack/MI_WR_GroundPath_Footpath_Desert")}
# debris fans spilling out of the hull: apex (at the hull side), direction (deg), length, spread (deg), count
FANS = [((-8400.0, -11200.0), 200.0, 2600.0, 55.0, 16), ((-8400.0, 10600.0), 160.0, 2400.0, 50.0, 14),
        ((-8200.0, -3800.0), 185.0, 1700.0, 40.0, 8), ((-7600.0, 17600.0), 215.0, 1800.0, 45.0, 9),
        ((-6600.0, -22600.0), 235.0, 2200.0, 50.0, 10)]

PROTECT_HULL = 2200.0          # no relief this close to the hull, the break lanes or the bow / stern set pieces
START_FLAT = 9600.0            # flat ground round each HQ (the AI builds out to START_CLEAR = 90 m)


def mirror(x, y):
    return -x, y


NOISE = None                   # wr_terrain_gen.fbm (seed, wavelength, octaves) -> 0..1 field on the vertex grid


def fbm(_x, _y, seed, wavelength, octaves=3):
    return NOISE(seed, wavelength, octaves)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def both(items, key="c"):
    """south copies and their north twins: (side, item, (x, y), yaw)."""
    out = []
    for it in items:
        x, y = it[key]
        out.append(("s", it, (x, y), it.get("yaw", 0.0)))
        mx, my = mirror(x, y)
        out.append(("n", it, (mx, my), 180.0 - it.get("yaw", 0.0)))
    return out


def catmull(pts, step=200.0):
    """a smooth curve through the points (centripetal-ish Catmull-Rom, ends clamped), sampled about `step` apart."""
    p = [pts[0]] + list(pts) + [pts[-1]]
    out = []
    for i in range(1, len(p) - 2):
        p0, p1, p2, p3 = (np.array(q, float) for q in (p[i - 1], p[i], p[i + 1], p[i + 2]))
        n = max(2, int(np.linalg.norm(p2 - p1) / step))
        for k in range(n):
            t = k / n
            t2, t3 = t * t, t * t * t
            q = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3)
            out.append((float(q[0]), float(q[1])))
    out.append(tuple(map(float, pts[-1])))
    return out


def resample(pts, step):
    line = LineString(pts)
    n = max(1, int(round(line.length / step)))
    return [(line.interpolate(line.length * k / n).x, line.interpolate(line.length * k / n).y) for k in range(n + 1)]


def all_paths():
    out = []
    for p in PATHS:
        curve = catmull(p["pts"])
        out.append(dict(p, id=p["id"] + "_s", curve=curve))
        out.append(dict(p, id=p["id"] + "_n", curve=[mirror(x, y) for x, y in curve]))
    return out


# ---- relief ------------------------------------------------------------------------------------------------------
def protect_distance(g):
    """distance (cm) from every vertex to what relief must leave alone: the hull and its lanes, the starts' build
    ground, resource nodes, captures, the bow dune / tower and the stern pool. Computed on the 1 m vertex grid."""
    hard = g.mask(g.hull.buffer(PROTECT_HULL))
    for r in g.spec["regions"]:
        if r.get("look") in ("break_w", "break_e", "dune", "brine", "jetty", "anchor") or r["id"].startswith("lane_"):
            hard |= g.mask(Polygon(r["polygon"]).buffer(600.0))
    hard |= g.mask(g.tower1.buffer(1500.0))
    d = ndimage.distance_transform_edt(~hard) * 100.0
    for f in g.spec["features"]:
        if f["kind"] == "player_start":
            x, y = f["at"]
            d = np.minimum(d, np.hypot(g.X - x, g.Y - y) - START_FLAT)
        elif f["kind"] in ("resource", "capture"):
            x, y = f["at"]
            d = np.minimum(d, np.hypot(g.X - x, g.Y - y) - 1300.0)
    return d


def path_field(g, curves):
    """per vertex: distance to the nearest path centre and the index of that centre sample (for the bed height)."""
    pts, owner = [], []
    for k, c in enumerate(curves):
        dense = resample(c, 100.0)
        pts += dense
        owner += [(k, i) for i in range(len(dense))]
    tree = cKDTree(np.array(pts))
    q = np.stack([g.X.ravel(), g.Y.ravel()], axis=1)
    dist, idx = tree.query(q, distance_upper_bound=2500.0)
    return dist.reshape(g.X.shape), idx.reshape(g.X.shape), pts, owner


def relief(g, Z):
    g.outside = {}
    keep = smoothstep(0.0, 1800.0, protect_distance(g))
    g.relief_keep = keep
    # 1. low swells over the whole open sea floor (wind-shaped, long in the east-west direction), none on a plateau
    sw = fbm(g.X, g.Y * 0.55, 61, 5200.0, 3) - 0.5
    add = np.zeros_like(Z)
    # 2. hills: a level plateau (d < top), flanks with noise and a steeper scarp on one long side
    hill_mask = np.zeros_like(Z)
    core_all = np.zeros_like(Z)
    g.hill_cores = []
    for side, h, (cx, cy), yaw in both(HILLS):
        a = math.radians(yaw)
        u = (g.X - cx) * math.cos(a) + (g.Y - cy) * math.sin(a)
        v = -(g.X - cx) * math.sin(a) + (g.Y - cy) * math.cos(a)
        d = np.sqrt((u / h["a"]) ** 2 + (v / h["b"]) ** 2)
        d = d * (1.0 + 0.22 * (fbm(g.X, g.Y, 70 + len(h["id"]), 2600.0, 2) - 0.5))
        shape = 1.0 - smoothstep(h["top"], 1.0, d)
        flank = smoothstep(h["top"], h["top"] + 0.18, d)            # 0 on the plateau, 1 down the flanks
        lee = 1.0 + 0.18 * np.clip(u / h["a"], -1.0, 1.0) * flank  # a steeper scarp on one long side
        hz = h["h"] * shape * lee * (1.0 + flank * 0.16 * (fbm(g.X, g.Y, 90 + len(h["id"]), 900.0, 2) - 0.5))
        add += hz * np.maximum(keep, 0.0)
        hill_mask = np.maximum(hill_mask, shape)
        core = 1.0 - smoothstep(h["top"] - 0.04, h["top"] + 0.02, d)
        core_all = np.maximum(core_all, core)
        if side == "s":
            g.hill_cores.append((h["id"], core))
    add += 150.0 * sw * keep * (1.0 - core_all)
    # an exact mirror (fair 1v1): the north rows take the south rows' relief (row r <-> x = SIZE/2 - r * 100 cm)
    c = Z.shape[0] // 2
    add[:c] = add[::-1][:c]
    hill_mask[:c] = hill_mask[::-1][:c]
    keep[:c] = keep[::-1][:c]
    Z += add
    # level the plateaus exactly (the sea floor under them is not flat): the south top height, copied to the north
    for hid, core in g.hill_cores:
        sel = core > 0.5
        target = float(np.median(Z[sel]))
        Z[:] = Z + np.maximum(target - Z, 0.0) * core      # raise only: a neighbour's higher flank stays
        cn = core[::-1][:c]                       # the north copy of this plateau (rows mirrored)
        Z[:c] = Z[:c] + np.maximum(target - Z[:c], 0.0) * cn
        g.outside.setdefault("plateau_z", {})[hid] = round(target, 1)
    g.hill_mask = hill_mask
    g.hill_hi = Z.copy()
    pw, pt = np.zeros_like(Z), np.zeros_like(Z)          # plateau weight and its level, both halves
    for hid, core in g.hill_cores:
        target = g.outside["plateau_z"][hid]
        for cm in (core, core[::-1]):
            sel = cm > pw
            pw[sel], pt[sel] = cm[sel], target
    g.plateau_w, g.plateau_t = pw, pt
    # 3. crater dishes: the radixite pools and the near radixite fields
    dish_all = np.zeros_like(Z)
    g.craters = []
    for side, p, (cx, cy), yaw in both(POOLS):
        a = math.radians(yaw)
        u = (g.X - cx) * math.cos(a) + (g.Y - cy) * math.sin(a)
        v = -(g.X - cx) * math.sin(a) + (g.Y - cy) * math.cos(a)
        d = np.sqrt((u / p["dig"][0]) ** 2 + (v / p["dig"][1]) ** 2)
        base = float(np.median(Z[d < 1.0]))
        dish = 1.0 - smoothstep(0.55, 1.0, d)
        rim = np.exp(-((d - 1.12) / 0.12) ** 2) * 45.0
        Z[:] = np.where(d < 1.5, Z + (base - p["depth"] - Z) * dish + rim * (1.0 - dish), Z)
        dish_all = np.maximum(dish_all, dish)
        g.craters.append(dict(kind="pool", id="%s_%s" % (p["id"], side), x=cx, y=cy, yaw=yaw, a=p["dig"][0],
                              b=p["dig"][1], floor=base - p["depth"]))
    for fid, (ox, oy), r, depth in FIELD_CRATERS:
        f = g.features[fid]
        for side in ("s", "n"):
            x0, y0 = f["at"]
            cx, cy = x0 + ox, y0 + oy
            if side == "n":
                cx, cy = mirror(cx, cy)
            d = np.hypot(g.X - cx, g.Y - cy) / r
            d = d * (1.0 + 0.12 * (fbm(g.X, g.Y, 120 + len(fid), 700.0, 2) - 0.5))
            base = float(np.median(Z[d < 1.0]))
            dish = 1.0 - smoothstep(0.35, 1.0, d)
            rim = np.exp(-((d - 1.1) / 0.14) ** 2) * 55.0
            Z[:] = np.where(d < 1.6, Z + (base - depth - Z) * dish + rim * (1.0 - dish), Z)
            dish_all = np.maximum(dish_all, dish)
            g.craters.append(dict(kind="field", id=fid.replace("_s", "") + "_" + side, x=cx, y=cy, yaw=0.0, a=r, b=r,
                                  floor=base - depth))
    for gid, (gx, gy), r, depth, kitname, kyaw, kscale in GLOW_CRATERS:
        for side in ("s", "n"):
            cx, cy = (gx, gy) if side == "s" else mirror(gx, gy)
            d = np.hypot(g.X - cx, g.Y - cy) / r
            d = d * (1.0 + 0.16 * (fbm(g.X, g.Y, 130 + len(gid), 600.0, 2) - 0.5))
            base = float(np.median(Z[d < 1.0]))
            dish = 1.0 - smoothstep(0.3, 1.0, d)
            rim = np.exp(-((d - 1.08) / 0.13) ** 2) * 70.0
            Z[:] = np.where(d < 1.6, Z + (base - depth - Z) * dish + rim * (1.0 - dish), Z)
            dish_all = np.maximum(dish_all, dish)
            g.craters.append(dict(kind="glow", id="%s_%s" % (gid, side), x=cx, y=cy, yaw=_yaw(kyaw, side), a=r, b=r,
                                  floor=base - depth, kit=kitname, scale=kscale))
    g.dish = dish_all
    # 4. path beds: vehicles and men drive a graded bed (smoothed along the path), feathered into the ground beside it
    curves = all_paths()
    dist, idx, pts, owner = path_field(g, [c["curve"] for c in curves])
    prof = {}
    for k, c in enumerate(curves):
        dense = resample(c["curve"], 100.0)
        zs = np.array([g.z(x, y, Z) for x, y in dense])
        pr = ndimage.gaussian_filter1d(zs, 14.0, mode="nearest")
        # over a level top the path keeps the top's height (the smoothing would sag it toward the rim)
        w = np.array([g.z(x, y, g.plateau_w) for x, y in dense])
        t = np.array([g.z(x, y, g.plateau_t) for x, y in dense])
        pr = np.where(w > 0.0, pr + (np.maximum(t, pr) - pr) * np.clip(w * 1.5, 0.0, 1.0), pr)
        # and it climbs onto a top as a ramp of at most 12 (track) / 18 (foot) degrees: no step at the rim
        on = w > 0.5
        if on.any():
            grade = math.tan(math.radians(12.0 if c["kind"] == "track" else 18.0)) * 100.0   # cm per 100 cm sample
            idx_on = np.where(on)[0]
            ii = np.arange(len(pr))
            ramp = np.max(t[idx_on][None, :] - grade * np.abs(ii[:, None] - idx_on[None, :]), axis=1)
            pr = np.maximum(pr, ramp)
        prof[k] = pr
    width = np.array([c["w"] for c in curves])
    bed = np.zeros_like(Z)
    tz = np.zeros_like(Z)
    ok = np.isfinite(dist)
    flat_i = np.where(ok.ravel())[0]
    own = np.array([owner[i] for i in idx.ravel()[flat_i]])
    hw = width[own[:, 0]] / 2.0
    dd = dist.ravel()[flat_i]
    zt = np.array([prof[k][i] for k, i in own])
    # the bank feathers out further where the bed cuts deep or rides high (no cut banks steeper than ~25 degrees)
    cut = np.abs(zt - Z.ravel()[flat_i])
    w_bed = 1.0 - smoothstep(hw + 80.0, hw + 80.0 + np.maximum(570.0, 2.2 * cut), dd)
    bed.ravel()[flat_i] = w_bed
    tz.ravel()[flat_i] = zt
    Z[:] = Z + (tz - Z) * bed * (1.0 - 0.9 * dish_all)
    # the path profiles are smoothed over ~14 m and sag at the plateau rims: level the tops once more
    for hid, core in g.hill_cores:
        target = g.outside["plateau_z"][hid]
        hc = Z.shape[0] // 2
        hi = g.hill_hi                            # the hills alone (no path cut): never fill above them
        Z[:] = Z + (np.minimum(target, hi) - Z) * core
        Z[:hc] = Z[:hc] + (np.minimum(target, hi[:hc]) - Z[:hc]) * core[::-1][:hc]
    g.path_bed, g.path_curves = bed, curves


# ---- props, splines, decals --------------------------------------------------------------------------------------
class Props:
    def __init__(self, g):
        self.g = g
        self.items, self.decals, self.solid = [], [], []
        self.count = {}

    def ground(self, x, y, r):
        zs = [self.g.z(x + dx * r, y + dy * r) for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (0.7, 0.7),
                                                             (-0.7, 0.7), (0.7, -0.7), (-0.7, -0.7))]
        return min(zs), zs[0]

    def tilt(self, x, y, yaw, r, f=0.7):
        """pitch / roll (deg) that lay a piece on the slope under it."""
        if r < 50.0:
            return 0.0, 0.0
        zx = (self.g.z(x + r, y) - self.g.z(x - r, y)) / (2 * r)
        zy = (self.g.z(x, y + r) - self.g.z(x, y - r)) / (2 * r)
        a = math.radians(yaw)
        along = zx * math.cos(a) + zy * math.sin(a)
        across = -zx * math.sin(a) + zy * math.cos(a)
        return math.degrees(math.atan(along)) * f, -math.degrees(math.atan(across)) * f

    def free(self, x, y, r):
        if any(math.hypot(x - sx, y - sy) < r + sr for sx, sy, sr, _ in self.solid):
            return False
        return self.g.free(x, y, r)

    def add(self, path, group, name, x, y, yaw=0.0, r=200.0, sink=0.0, lay=0.0, dz=0.0, scale=1.0, solid=True,
            block=0.7, pitch=None, roll=None, folder=None, mat=None):
        k = "%s_%s" % (group, name)
        self.count[k] = self.count.get(k, 0) + 1
        low, mid = self.ground(x, y, max(60.0, r * 0.45))
        z = (low if lay == 0.0 else mid) - sink + dz
        p, rl = self.tilt(x, y, yaw, r * 0.6, lay) if lay else (0.0, 0.0)
        e = dict(bp=path, label="Out_%s_%s_%02d" % (group, name, self.count[k]), folder="Outside/" + (folder or group),
                 x=round(x, 1), y=round(y, 1), z=round(z, 1), yaw=round(yaw % 360.0, 2),
                 pitch=round(p if pitch is None else pitch, 2), roll=round(rl if roll is None else roll, 2),
                 scale=[scale, scale, scale], r=r, solid=solid)
        if mat:
            e["mat"] = mat
        self.items.append(e)
        if solid:
            self.solid.append((x, y, r, e["label"]))
        return e

    def decal(self, mat, x, y, half, yaw=None, depth=250.0, rng=None):
        z = self.g.z(x, y)
        self.decals.append(dict(mat=mat, x=round(x, 1), y=round(y, 1), z=round(z, 1), half=half, depth=depth,
                                yaw=round((rng or random).uniform(0, 360) if yaw is None else yaw, 1)))


def _pt(c, side):
    return mirror(*c) if side == "n" else c


def _yaw(y, side):
    return 180.0 - y if side == "n" else y


def build(g):
    P = Props(g)
    g.props_obj = P
    # the pools (crystals are the pool's own: it spawns and regrows them at BeginPlay)
    for c in g.craters:
        if c["kind"] == "pool":
            P.add(POOLS[0]["bp"], "Pool", c["id"], c["x"], c["y"], yaw=c["yaw"], r=1700.0, sink=0.0, dz=0.0,
                  solid=False)
            P.items[-1]["z"] = round(c["floor"] + 5.0, 1)
    for side in ("s", "n"):
        poi_village(P, side)
        poi_radio(P, side)
        poi_lookout(P, side)
        poi_graveyard(P, side)
        poi_camp(P, side)
        poi_wrecks(P, side)
        hill_rocks(P, side)
        crater_decals(P, side)
    g.props, g.decals = P.items, P.decals
    # blocked footprints for the offline reach check (the editor probe checks the real navmesh)
    for x, y, r, lab in P.solid:
        g.areas.append(Point(x, y).buffer(r * 0.62, 12))
    # splines: resampled about one ribbon tile apart (owner rule: even points, about one mesh length)
    g.splines = []
    for c in g.path_curves:
        bp, mi = SPLINE_BP[c["kind"]]
        step = 1500.0 if c["kind"] == "track" else 900.0
        g.splines.append(dict(id=c["id"], bp=bp, mi=mi, width=c["w"], pts=[[round(x, 1), round(y, 1)]
                                                                         for x, y in resample(c["curve"], step)]))
    path_decals(P, g)
    g.decals = P.decals
    # reach probes for the pools (harvesters, every class) and the hill-top POIs (men at least)
    g.extra_probes = []
    for c in g.craters:
        if c["kind"] == "pool":
            g.extra_probes.append(dict(name="pool " + c["id"], at=[c["x"], c["y"]], tol=2200.0,
                                       want={"hq_s": "1111", "hq_n": "1111"}))
        elif c["kind"] == "glow":                  # the kit crater rim has collision: men reach its lip
            g.extra_probes.append(dict(name="glow " + c["id"], at=[c["x"], c["y"]], tol=1900.0,
                                       want={"hq_s": "1111", "hq_n": "1111"}))
    for side in ("s", "n"):                   # the free end of each plateau: every class drives up there
        for h in HILLS:
            x, y = _pt(plateau_spot(h, -0.45 * (1 if POST_FRAC.get(h["id"], -1.0) > 0 else -1)), side)
            g.extra_probes.append(dict(name="plateau %s_%s" % (h["id"], side), at=[x, y], tol=500.0,
                                       want={"hq_s": "1111", "hq_n": "1111"}))
    for side in ("s", "n"):                   # the open crest where the footpath reaches each hill-top post
        for hid, pid in (("Walbuckel", "Foot_Lookout"), ("Westduene", "Foot_Radio")):
            x, y = _pt(next(p for p in PATHS if p["id"] == pid)["pts"][-1], side)
            g.extra_probes.append(dict(name="hilltop %s_%s" % (hid, side), at=[x, y], tol=500.0,
                                       want={"hq_s": "1111", "hq_n": "1111"}))


def poi_village(P, side):
    """Fischerdorf: the stranded fishing village, two sanded ruins, a water tower and its tank by the jetty."""
    g = P.g
    rng = random.Random("wr:village:" + side)
    for name, (x, y), yaw, r in (("Schieflage", (-24300.0, -22300.0), 105.0, 1100.0),
                                 ("Gerippe", (-22400.0, -25900.0), 18.0, 1100.0)):
        x, y = _pt((x, y), side)
        P.add(HOUSE + name, "Fischerdorf", name, x, y, yaw=_yaw(yaw, side), r=r, sink=8.0)
    x, y = _pt((-25600.0, -25200.0), side)
    P.add(PAB + "WaterTower", "Fischerdorf", "WaterTower", x, y, yaw=_yaw(25.0, side), r=260.0, sink=10.0)
    x, y = _pt((-24900.0, -26400.0), side)
    P.add(PAB + "WaterTank", "Fischerdorf", "WaterTank", x, y, yaw=_yaw(70.0, side), r=240.0, sink=5.0)
    for k, (dx, dy) in enumerate(((-21700.0, -23500.0), (-23300.0, -20600.0))):
        x, y = _pt((dx, dy), side)
        P.add(AIR + ("CrateStack01", "BarrelStack2")[k], "Fischerdorf", "Stores", x, y, yaw=rng.uniform(0, 360),
              r=200.0, sink=4.0)
    x, y = _pt((-23000.0, -24000.0), side)
    P.decal(DEC_CRATER + "03_Sandy", x, y, 520.0, rng=rng)


def plateau_spot(h, frac):
    """a point on the hill's long axis, frac of the plateau's half-length from the centre (south frame)."""
    a = math.radians(h["yaw"])
    r = frac * h["a"] * h["top"]
    return (h["c"][0] + r * math.cos(a), h["c"][1] + r * math.sin(a))


# the posts stand on one end of their plateau; the other end stays free (room for a defensive position)
POST_FRAC = {"Westduene": -0.55, "Walbuckel": 0.55}


def hill_local(h, u, v):
    """south-frame point at u along the hill's long axis and v across it (+v = left of the yaw direction)."""
    a = math.radians(h["yaw"])
    return (h["c"][0] + u * math.cos(a) - v * math.sin(a), h["c"][1] + u * math.sin(a) + v * math.cos(a))


def poi_radio(P, side):
    """Funkstation on the Westduene crest: tower ruin, hut, a leaning mast pole, a sandbag arc, a van below."""
    rng = random.Random("wr:radio:" + side)
    h = HILLS[0]
    cx, cy = _pt(plateau_spot(h, POST_FRAC[h["id"]]), side)
    face = _yaw(0.0, side)                       # looks north toward the wreck
    sg = 1.0 if side == "s" else -1.0
    P.add(PAB + "PwrStation5", "Funkstation", "Yard", cx, cy, yaw=face + 90.0, r=650.0, sink=10.0, lay=0.4)
    a = math.radians(face + sg * 90.0)
    P.add(PAB + "House", "Funkstation", "Hut", cx + 1050.0 * math.cos(a), cy + 1050.0 * math.sin(a), yaw=face + 90.0,
          r=300.0, sink=15.0)
    a = math.radians(face + sg * 160.0)
    P.add(POWER, "Funkstation", "Mast", cx + 820.0 * math.cos(a), cy + 820.0 * math.sin(a), yaw=face, r=90.0, dz=-30.0,
          pitch=14.0, roll=0.0)
    for k, off in enumerate((-30.0, -75.0, -120.0)):      # arc on the side away from the footpath's arrival
        off *= sg
        a = math.radians(face + off)
        P.add(BAGS + str(k % 3), "Funkstation", "Sandbags", cx + 860.0 * math.cos(a), cy + 860.0 * math.sin(a),
              yaw=face + off + 90.0, r=200.0, sink=8.0, lay=0.6)
    x, y = _pt((-26200.0, -12600.0), side)              # parked on the plateau where the track arrives
    P.add(CARS + "PanelVan", "Funkstation", "Van", x, y, yaw=_yaw(rng.uniform(70, 110), side), r=300.0, sink=12.0, lay=0.7)
    P.decal(DEC_SCORCH + "1", x, y, 420.0, rng=rng)


def poi_lookout(P, side):
    """Beobachtungsposten on the Walbuckel crest: the battleship's searchlight dragged up the mesa and set in a sandbag
    horseshoe facing the wreck, a container shelter under a camo net behind it, crates, a dug fire scar."""
    g = P.g
    rng = random.Random("wr:lookout:" + side)
    h = HILLS[1]
    cx, cy = _pt(plateau_spot(h, POST_FRAC[h["id"]]), side)
    face = _yaw(10.0, side)                      # looks north-east toward the stern
    sg = 1.0 if side == "s" else -1.0
    g.add("Searchlight", cx, cy, face, sx=1.35, sy=1.35, sz=1.35, dz=-12.0)
    P.solid.append((cx, cy, 260.0, "Out_Beobachtungsposten_Searchlight"))
    for k, off in enumerate((-70.0, -25.0, 25.0, 70.0)):
        off *= sg
        a = math.radians(face + off)
        P.add(BAGS + str((k + 1) % 3), "Beobachtungsposten", "Sandbags", cx + 470.0 * math.cos(a),
              cy + 470.0 * math.sin(a), yaw=face + off + 90.0, r=200.0, sink=8.0, lay=0.6)
    a = math.radians(face + sg * 180.0)
    sx, sy = cx + 1100.0 * math.cos(a), cy + 1100.0 * math.sin(a)
    P.add(PAB + "Container", "Beobachtungsposten", "Shelter", sx, sy, yaw=face + 90.0, r=420.0, sink=10.0, lay=0.5)
    a = math.radians(face + sg * 140.0)
    P.add(AIR + "CrateStack02", "Beobachtungsposten", "Crates", cx + 820.0 * math.cos(a), cy + 820.0 * math.sin(a),
          yaw=rng.uniform(0, 360), r=180.0, sink=5.0)
    a = math.radians(face + sg * 215.0)
    P.decal(DEC_SCORCH + "1", cx + 900.0 * math.cos(a), cy + 900.0 * math.sin(a), 260.0, rng=rng)


def poi_graveyard(P, side):
    """Panzerfriedhof on the Ankerduene: two half-buried assault guns and a burnt-out T-34 at the dune foot."""
    rng = random.Random("wr:grave:" + side)
    h = HILLS[2]
    # (2026-12-12 b) the dune is bigger with a level top: the guns sit in its flanks, the top stays free
    for name, (du, dv), yaw in (("StuGIII", (-1800.0, 1900.0), 140.0), ("PzIV_F1_Assault", (1600.0, -1900.0), 205.0)):
        x, y = _pt(hill_local(h, du, dv), side)
        P.add(BURIED + name, "Panzerfriedhof", name, x, y, yaw=_yaw(yaw, side), r=520.0, sink=0.0, lay=0.5)
    # the salvagers dragged the other hulls into a loose row at the dune's lee foot (towing scars behind them)
    for name, (du, dv), yaw, r in (("T34", (2500.0, 3300.0), 20.0, 420.0), ("_KV1E", (800.0, 3400.0), 32.0, 420.0),
                                   ("PzII", (-900.0, 3300.0), 8.0, 320.0), ("Pz38T", (-2600.0, 3400.0), 45.0, 360.0)):
        x, y = _pt(hill_local(h, du, dv), side)
        P.add(TANKS + name, "Panzerfriedhof", name.strip("_"), x, y, yaw=_yaw(yaw, side), r=r, sink=10.0, lay=0.7)
        if name in ("T34", "PzII"):
            P.decal(DEC_SCORCH + "1", x, y, r * 0.75, rng=rng)
        P.decal(DEC_TRACKS + str(1 + int(rng.random() * 3)), x - 500.0, y, 620.0, yaw=_yaw(yaw, side), rng=rng)


def poi_camp(P, side):
    """the salvagers' camp between the hangar door and the east break: tent, stores, a container and a camo net."""
    rng = random.Random("wr:camp:" + side)
    for path, name, (x, y), yaw, r, solid in (
            (TENT + "BP_Dest_RusSmallTent1", "Tent", (-12100.0, 3300.0), 95.0, 430.0, True),
            (PAB + "ContainerBox1", "Container", (-13000.0, 5200.0), 12.0, 380.0, True),
            (AIR + "CrateStack01", "Crates", (-11100.0, 3900.0), 40.0, 190.0, True),
            (AIR + "BarrelStack", "Barrels", (-11300.0, 5100.0), 0.0, 170.0, True),
            (DEA + "Military/BP_Military_Dest_Camonet_2", "Camonet", (-11800.0, 4700.0), 100.0, 320.0, False),
            (PAB + "Crane", "Crane", (-12700.0, 7300.0), 215.0, 480.0, True),
            (TANKS + "_IS_3", "IS3", (-13800.0, 6300.0), 150.0, 560.0, True),
            (PAB + "Engine", "Engine", (-11000.0, 1900.0), 70.0, 300.0, True),
            (PAB + "ContainerBox2", "Container", (-12500.0, 6100.0), 80.0, 220.0, True)):
        x, y = _pt((x, y), side)
        P.add(path, "Bergungslager", name, x, y, yaw=_yaw(yaw, side) if name != "Crates" else rng.uniform(0, 360),
              r=r, sink=5.0)
    x, y = _pt((-11500.0, 4300.0), side)
    P.decal(DEC_TRACKS + "2", x, y, 700.0, yaw=_yaw(95.0, side), rng=rng)
    for (x, y), half in (((-13700.0, 6500.0), 380.0), ((-11100.0, 2100.0), 300.0)):   # oil and soot round the lift
        x, y = _pt((x, y), side)
        P.decal(DEC_SCORCH + "2", x, y, half, rng=rng)
    x, y = _pt((-14600.0, 5600.0), side)
    P.decal(DEC_TRACKS + "1", x, y, 800.0, yaw=_yaw(150.0, side), rng=rng)


def poi_wrecks(P, side):
    """a stranded salvage column on the whale track and a Panzer III wreck at the west break's mouth."""
    rng = random.Random("wr:wrecks:" + side)
    for car, (x, y), yaw in (("Pickup", (-18100.0, 12300.0), 75.0), ("PanelVan", (-21600.0, 15400.0), 120.0)):
        x, y = _pt((x, y), side)
        P.add(CARS + car, "Wrackkolonne", car, x, y, yaw=_yaw(yaw, side), r=300.0, sink=12.0, lay=0.7)
        P.decal(DEC_SCORCH + str(1 + int(rng.random() * 2)), x, y, 380.0, rng=rng)
    x, y = _pt((-14300.0, -12400.0), side)
    P.add(TANKS + "PzIII", "Breschenwrack", "PzIII", x, y, yaw=_yaw(330.0, side), r=420.0, sink=10.0, lay=0.7)
    P.decal(DEC_SCORCH + "2", x, y, 500.0, rng=rng)


def hill_rocks(P, side):
    """outcrops on the hills: a large rock half sunk in the flank, ringed by two or three medium ones, never on a path.
    One roll for both sides, so the north outcrops mirror the south ones."""
    g = P.g
    rng = random.Random("wr:rocks")
    for h in HILLS:
        placed = 0
        for _ in range(600):
            if placed >= h["rocks"]:
                break
            ang = rng.uniform(0, 2 * math.pi)
            d = rng.uniform(h["top"] + 0.12, 0.92)      # on the flanks, never on the level plateau
            a = math.radians(h["yaw"])
            u, v = h["a"] * d * math.cos(ang), h["b"] * d * math.sin(ang)
            sx, sy = h["c"][0] + u * math.cos(a) - v * math.sin(a), h["c"][1] + u * math.sin(a) + v * math.cos(a)
            x, y = _pt((sx, sy), side)
            if not P.free(x, y, 1100.0) or near_path(g, x, y, 1100.0) or relief_keep_at(g, x, y) < 0.95:
                continue
            big = rng.choice(("L1_Block", "L2_Cracked", "L3_Tumbled", "L5_Pile", "L8_Leaning"))
            yaw = rng.uniform(0, 360)
            P.add(ROCK + big, "Fels_" + h["id"], big, x, y, yaw=_yaw(yaw, side), r=430.0, sink=80.0, lay=0.5,
                  folder="Rocks", mat=ROCK_MI)
            for k in range(rng.randint(2, 3)):
                a2 = rng.uniform(0, 2 * math.pi)
                dd = rng.uniform(520.0, 760.0)
                mx, my = _pt((sx + dd * math.cos(a2), sy + dd * math.sin(a2)), side)
                if not P.free(mx, my, 160.0) or near_path(g, mx, my, 300.0):
                    continue
                m = rng.choice(("M1_Block", "M2_Slab", "M3_Tilted", "M4_Cracked", "M7_Long", "M8_Wedge"))
                P.add(ROCK + m, "Fels_" + h["id"], m, mx, my, yaw=_yaw(rng.uniform(0, 360), side), r=180.0, sink=45.0,
                      lay=0.6, folder="Rocks", mat=ROCK_MI)
            placed += 1


def gift_ring(P, cx, cy, ra, rb, yaw, n, rng, side, inner=0.45, outer=1.05, hole=0.0):
    """Giftschimmer (glowing radixite weeds) on a crater floor and rim: clumps of 3-6 around a few seed points, the
    rosettes and grass low, mugwort and fireweed taller. Instances, no collision. Mirrored roll (rng shared by sides)."""
    g = P.g
    out = []
    seeds = []
    while len(seeds) < max(3, n // 5):
        t = rng.uniform(0, 2 * math.pi)
        d = math.sqrt(rng.uniform(inner * inner, outer * outer))
        seeds.append((t, d))
    a = math.radians(_yaw(yaw, side))          # rolled in the south frame, x offsets mirrored for the north copy
    sg = 1.0 if side == "s" else -1.0
    for t, d in seeds:
        for _ in range(rng.randint(3, 6)):
            tt = t + rng.gauss(0, 0.16)
            dd = max(hole, d + rng.gauss(0, 0.06))
            u, v = ra * dd * math.cos(tt), rb * dd * math.sin(tt)
            x, y = cx + sg * (u * math.cos(a) - v * math.sin(a)), cy + u * math.sin(a) + v * math.cos(a)
            kind = rng.choices(("Rosette", "Grass", "Mugwort", "Fireweed"), (3, 4, 2, 1))[0]
            sc = rng.uniform(1.1, 1.7) * (1.25 if kind in ("Rosette", "Grass") else 1.0)
            yw = rng.uniform(0, 360)
            out.append((kind, x, y, yw, sc))
    for kind, x, y, yw, sc in out:
        if near_path(g, x, y, 250.0):
            continue
        g.inst.append({"mesh": GIFT + kind, "x": round(x, 1), "y": round(y, 1), "z": round(g.z(x, y) - 4.0, 1),
                       "yaw": round(yw % 360.0, 2), "pitch": 0.0, "roll": 0.0, "s": [round(sc, 3)] * 3,
                       "collision": False})
        g.counts["Gift_" + kind] = g.counts.get("Gift_" + kind, 0) + 1


def crater_decals(P, side):
    """radixite glaze, green glints and cracks in the radixite craters, Giftschimmer on their floors and rims, a dirt
    ring on each empty design crater. Decor rolls are mirrored between the sides (same seed, mirrored centres)."""
    g = P.g
    rng = random.Random("wr:cdecal:" + side)
    for c in g.craters:
        if not c["id"].endswith("_" + side):
            continue
        frng = random.Random("wr:gift:" + c["id"][:-2])
        cx, cy = c["x"], c["y"]
        sg = 1.0 if side == "s" else -1.0
        if c["kind"] == "field":
            P.decal(DEC_RDX_SCATTER, cx, cy, c["a"] * 0.85, rng=rng, depth=300.0)
            gift_ring(P, cx, cy, c["a"], c["a"], 0.0, 34, frng, side, inner=0.55, outer=1.1)
        elif c["kind"] == "glow":
            sc = c["scale"]
            for part, col in (("", True), ("_Liquid", False)):
                g.inst.append({"mesh": POOL_MESH + c["kit"] + part, "x": round(cx, 1), "y": round(cy, 1),
                               "z": round(c["floor"] + 8.0, 1), "yaw": round(c["yaw"] % 360.0, 2), "pitch": 0.0,
                               "roll": 0.0, "s": [sc, sc, sc], "collision": col})
                g.counts["Pool_" + c["kit"] + part] = g.counts.get("Pool_" + c["kit"] + part, 0) + 1
            P.decal(POOL_DECAL + c["kit"], cx, cy, 2400.0 * sc, yaw=c["yaw"], depth=300.0)
            P.solid.append((cx, cy, 1300.0 * sc, "Pool_" + c["kit"]))
            # the bare kit meshes bring no navigation blocking (the pool Blueprint has its own nav boxes): block the
            # boiling pot / the molten crack so nobody paths through the liquid
            z0, z1 = c["floor"] - 60.0, c["floor"] + 420.0
            if c["kit"] == "Siedetopf":
                for k in range(3):
                    t = math.radians(c["yaw"] + 60.0 * k)
                    L = 640.0 * sc
                    g.navbox(cx - L * math.cos(t), cy - L * math.sin(t), cx + L * math.cos(t), cy + L * math.sin(t),
                             330.0 * sc, z0, z1)
            else:
                t = math.radians(c["yaw"])
                L, hw = 1380.0 * sc, 400.0 * sc
                g.navbox(cx - L * math.cos(t), cy - L * math.sin(t), cx + L * math.cos(t), cy + L * math.sin(t), hw,
                         z0, z1)
            P.decal(DEC_RDX_SCATTER + "_2", cx, cy, c["a"] * 1.25, rng=rng, depth=300.0)
            gift_ring(P, cx, cy, c["a"], c["a"], 0.0, 36, frng, side, inner=0.95, outer=1.35)
        elif c["kind"] == "pool":
            P.decal(DEC_RDX_SCATTER, cx, cy, c["a"] * 1.15, yaw=c["yaw"], rng=rng, depth=300.0)
            gift_ring(P, cx, cy, c["a"], c["b"], c["yaw"], 24, frng, side, inner=1.02, outer=1.28)
        else:
            continue
        for k in range(2 if c["kind"] != "glow" else 3):
            a = frng.uniform(0, 2 * math.pi)
            rr = c["a"] * {"field": 0.45, "pool": 1.15, "glow": 1.1}[c["kind"]]
            P.decal(DEC_CRACK + rng.choice("13456"), cx + sg * rr * math.cos(a), cy + rr * math.sin(a),
                    420.0, rng=rng, depth=300.0)
    for r in g.spec["regions"]:
        if r.get("look") == "crater" and r["id"].endswith("_" + side):
            p = Polygon(r["polygon"])
            P.decal(DEC_CRATER + rng.choice(("01_Sandy", "02_Sandy", "04_SandyRock", "05_Sandy")), p.centroid.x,
                    p.centroid.y, math.sqrt(p.area) * 0.55, rng=rng)


def path_decals(P, g):
    """rut junctions where a branch leaves a two-track, a footpath-to-two-track blend where a footpath meets one."""
    tracks = [c for c in g.path_curves if c["kind"] == "track"]
    for c in g.path_curves:
        x, y = c["curve"][0]
        best = None
        for t in tracks:
            if t is c:
                continue
            line = LineString(t["curve"])
            d = line.distance(Point(x, y))
            if d < 600.0 and (best is None or d < best[0]):
                best = (d, line)
        if best is None:
            continue
        x2, y2 = c["curve"][min(6, len(c["curve"]) - 1)]
        heading = math.degrees(math.atan2(y2 - y, x2 - x))
        mat = DEC_PATH + ("RutJunction" if c["kind"] == "track" else "FootpathToTwoTrack")
        P.decal(mat, x, y, 600.0 if c["kind"] == "track" else 420.0, yaw=heading - 90.0, depth=200.0)


def near_path(g, x, y, d):
    return any(LineString(c["curve"]).distance(Point(x, y)) < d + c["w"] / 2.0 for c in g.path_curves)


def debris_fans(g, add):
    """the belt's scrap: spilled out of the hull in a few fans instead of an even scatter (declutter, 2026-12-12)."""
    for side in ("s", "n"):
        rng = random.Random("wr:fans:" + side)
        for (ax, ay), ang, ln, spread, n in FANS:
            if side == "n":
                ax, ay = mirror(ax, ay)
                ang = 180.0 - ang
            for k in range(n):
                t = rng.random() ** 1.6                       # denser near the hull
                a = math.radians(ang + rng.uniform(-spread / 2, spread / 2) * (0.4 + 0.6 * t))
                x, y = ax + ln * t * math.cos(a), ay + ln * t * math.sin(a)
                if not g.free(x, y, 150.0) or near_path(g, x, y, 250.0):
                    continue
                if any(math.hypot(x - sx, y - sy) < sr + 150.0 for sx, sy, sr, _ in g.props_obj.solid):
                    continue
                s = rng.uniform(0.7, 1.3) * (1.25 - 0.5 * t)
                add(rng.choice(("Debris_A", "Debris_B", "Debris_C")), x, y, rng.uniform(0, 360), sx=s, sy=s,
                    dz=-6.0, collision=False)


# ---- paint -------------------------------------------------------------------------------------------------------
def paint(g, W):
    """called after the region looks: slopes, crests, crater floors, path shoulders and POI yards."""
    def wlay(w, weights):
        w = np.clip(w, 0.0, 1.0)
        for k in W:
            W[k] *= (1.0 - w)
        for k, v in weights.items():
            W[k] += w * v

    gy_, gx_ = np.gradient(g.Z, 100.0)
    slope = np.degrees(np.arctan(np.hypot(gx_, gy_)))
    keep = g.relief_keep
    n1 = fbm(g.X, g.Y, 131, 1400.0, 3)
    # hill flanks: dark rock and gravel scree on the steep faces, pale sand and salt pebble on the crests
    wlay(smoothstep(6.0, 16.0, slope) * keep * (0.75 + 0.5 * (n1 - 0.5)),
         {"DesertRockDark": 0.5, "DesertGravel": 0.35, "Sand": 0.15})
    wlay(smoothstep(0.55, 0.95, g.hill_mask) * smoothstep(9.0, 3.0, slope) * 0.85,
         {"ScorchSandyStone": 0.5, "Sand": 0.35, "DesertGravel": 0.15})
    # crater floors: cracked dried mud and dark ground (the radixite decals glaze the field craters)
    wlay(g.dish * 1.2, {"Weedy": 0.45, "DesertRockDark": 0.4, "ScorchSandyStone": 0.15})
    # path beds: compacted gravel with a sandy fringe (the spline ribbon carries the ruts)
    wlay(g.path_bed * 0.85 * (0.8 + 0.4 * (n1 - 0.5)), {"DesertGravel": 0.55, "ScorchSandyStone": 0.3, "Sand": 0.15})
    # POI yards: trampled gravel under the camp, the radio post, the village
    for e in g.props:
        if e["r"] >= 400.0 and "Rocks" not in e["folder"] and "Pool" not in e["label"]:
            d = np.hypot(g.X - e["x"], g.Y - e["y"])
            wlay((1.0 - smoothstep(e["r"] * 1.1, e["r"] * 2.6, d)) * 0.55,
                 {"DesertGravel": 0.5, "ScorchConcrete": 0.2, "Sand": 0.3})


def validate(g):
    """solid props too close to nodes, captures, walls, path centres or each other: printed as warnings."""
    out = []
    for e in g.props:
        if not e["solid"]:
            continue
        x, y, r = e["x"], e["y"], e["r"]
        for n in g.nodes:
            if math.hypot(n["x"] - x, n["y"] - y) < r + 700.0:
                out.append("%s within %.0f of node %s" % (e["label"], math.hypot(n["x"] - x, n["y"] - y), n["label"]))
        for c in g.captures:
            if math.hypot(c["x"] - x, c["y"] - y) < r + 900.0:
                out.append("%s near capture %s" % (e["label"], c["label"]))
        if g.wall_lines.distance(Point(x, y)) < r + 300.0:
            out.append("%s near a wall" % e["label"])
        if near_path(g, x, y, r * 0.8):
            out.append("%s on a path" % e["label"])
        if g.hull.buffer(300.0).contains(Point(x, y)):
            out.append("%s inside the hull" % e["label"])
        for f in g.spec["features"]:
            if f["kind"] == "player_start" and math.hypot(f["at"][0] - x, f["at"][1] - y) < 9000.0 + r:
                out.append("%s inside the AI build ground of %s" % (e["label"], f["id"]))
    for i, a in enumerate(g.props):
        for b in g.props[i + 1:]:
            if a["solid"] and b["solid"] and math.hypot(a["x"] - b["x"], a["y"] - b["y"]) < (a["r"] + b["r"]) * 0.8:
                out.append("%s overlaps %s" % (a["label"], b["label"]))
    return out


def relief_keep_at(g, x, y):
    c, r = g.vpx(x, y)
    return float(g.relief_keep[int(min(g.relief_keep.shape[0] - 1, max(0, r))), int(min(g.relief_keep.shape[1] - 1, max(0, c)))])
