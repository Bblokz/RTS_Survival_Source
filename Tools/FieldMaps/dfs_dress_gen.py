"""Dressing list for Field_DesertFelsentor (convoy field map, Desert, owner pick C "Felsentor").

Reads the design spec (MapDesigner/ConvoyMaps/Desert/MapC/convoy_desert_C_final.layout.json) and the terrain generator
output (MapDesigner/ConvoyMaps/Desert/MapC/mapc_terrain_gen.py -> Saved/FieldMaps/DesertFelsentor/terrain) and writes
terrain/DFS_dress.json for dfs_map_build.step_dress():
  "ism":    rock-kit meshes as instances without collision (ridge crest, faces, cut linings): pure look, the terrain itself
            already blocks (faces 50 deg, jagged crest);
  "actors": Blueprints (destructible rocks as cover, cacti, wrecks, checkpoint, oasis ruins, yard props, radio post);
  "meshes": plain static meshes (weighbridge deck, flagpole).
Every collidable piece keeps ROAD_CLEAR from the main road centre line (flank escorts drive 9 m off it, squads 14 m).

    python Source/Tools/FieldMaps/dfs_dress_gen.py
"""
import json
import math
import os
import random

import numpy as np

ROOT = "D:/UE5Projects/RTS_Survival/"
SPEC = ROOT + "MapDesigner/ConvoyMaps/Desert/MapC/convoy_desert_C_final.layout.json"
TERRAIN = ROOT + "Saved/FieldMaps/DesertFelsentor/terrain/"
OUT = TERRAIN + "DFS_dress.json"
SIZE, Q, V = 88200.0, 100.0, 883

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
ROCKS = ENV + "Desert/DesertRocks/"
ROCK_MESH = ROCKS + "Meshes/SM_DesertRock_"
ROCK_BP = ROCKS + "Blueprints/BP_DesertRock_"
L_KINDS = ["L1_Block", "L2_Cracked", "L3_Tumbled", "L4_Pillar", "L5_Pile", "L6_Wedge", "L7_Slab", "L8_Leaning"]
M_KINDS = ["M1_Block", "M2_Slab", "M3_Tilted", "M4_Cracked", "M5_Pair", "M6_Cube", "M7_Long", "M8_Wedge"]
CACTUS = ENV + "DestructableEnvActor/Desert/BP_Desert_Dest_Cactus"
BUSH = ENV + "DestructableEnvActor/NaturalCover/Cactus/BP_Cover_CactusBush_"
BUSH_KINDS = ["Large_Green_01", "Large_Green_02", "Medium_Blue_01", "Medium_Blue_02", "Large_Blue_01", "Medium_Blue_03"]
SANDBAGS = ENV + "DestructableEnvActor/NaturalCover/SandBagWalls/BP_Cover_RusSandbags"
SANDED = ENV + "Desert/SandedHouses/BP_SandedHouse_"
WB = ENV + "OreMountains/Sites/Weighbridge/"
BURIED = ENV + "OreMountains/BuriedArmour/"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/"
WRECK_BP = {"BP_BuriedArmour_PzIV_F1_Assault": BURIED + "BP_BuriedArmour_PzIV_F1_Assault",
            "BP_BuriedArmour_Wespe": BURIED + "BP_BuriedArmour_Wespe",
            "BP_BuriedArmour_StuGIII": BURIED + "BP_BuriedArmour_StuGIII",
            "BP_BuriedArmour_FlakLuchs": BURIED + "BP_BuriedArmour_FlakLuchs",
            "Env_Dest_Zil_Ammo": VEH + "ZilCargo/Env_Dest_Zil_Ammo",
            "Env_Dest_ZilTroops": VEH + "ZilTroops/Env_Dest_ZilTroops"}
CRATES = ENV + "DestructableEnvActor/Airport/BP_Airport_Dest_CrateStack01"
FUEL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/FuelStorage/BP_Dest_RusFuel1"
RADIO = ENV + "OreMountains/Sites/RadioOutpost/BP_OreRadio_Funkbude"

ROAD_CLEAR = 1450.0      # cm from the main road centre line for anything that blocks
TRACK_CLEAR = 450.0

rng = random.Random(1945)
spec = json.load(open(SPEC, encoding="utf-8"))
Z = np.load(TERRAIN + "DF_height_cm.npy")


def gz(x, y):
    r = (SIZE / 2.0 - x) / Q
    c = (y + SIZE / 2.0) / Q
    r0, c0 = int(min(V - 2, max(0, math.floor(r)))), int(min(V - 2, max(0, math.floor(c))))
    tr, tc = r - r0, c - c0
    return float(Z[r0, c0] * (1 - tr) * (1 - tc) + Z[r0 + 1, c0] * tr * (1 - tc) + Z[r0, c0 + 1] * (1 - tr) * tc +
                 Z[r0 + 1, c0 + 1] * tr * tc)


def slope_deg(x, y, d=150.0):
    gx = (gz(x + d, y) - gz(x - d, y)) / (2 * d)
    gy = (gz(x, y + d) - gz(x, y - d)) / (2 * d)
    return math.degrees(math.atan(math.hypot(gx, gy)))


def dist_poly(x, y, pts):
    best = 1e12
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-9)))
        best = min(best, math.hypot(x - ax - t * dx, y - ay - t * dy))
    return best


def resample(pts, step):
    out, s = [], 0.0
    cum = [0.0]
    for a, b in zip(pts, pts[1:]):
        cum.append(cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    while s <= cum[-1]:
        for i in range(len(pts) - 1):
            if cum[i + 1] >= s:
                t = (s - cum[i]) / max(1e-6, cum[i + 1] - cum[i])
                a, b = pts[i], pts[i + 1]
                out.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), math.atan2(b[1] - a[1], b[0] - a[0])))
                break
        s += step
    return out


def feat(fid):
    return next(f for f in spec["features"] if f["id"] == fid)


def fpt(fid):
    return feat(fid)["at"]


def path(pid):
    return next(p for p in spec["paths"] if p["id"] == pid)


def region(rid):
    return next(r for r in spec["regions"] if r["id"] == rid)


def blob_poly(b, n=72):
    """MapDesigner blob outline (same formula as mapdesigner.spec.blob_outline, without its wobble noise)."""
    cx, cy = b["at"]
    out = []
    for k in range(n):
        a = 2 * math.pi * k / n
        brg = math.degrees(a) % 360
        r = b["r"]
        for lb, wd, push in b.get("lobes", []):
            d = abs((brg - lb + 180) % 360 - 180)
            if d < wd:
                r += push * 0.5 * (1 + math.cos(math.pi * d / wd))
        out.append((cx + math.cos(a) * r, cy + math.sin(a) * r))
    return out


def in_poly(x, y, poly):
    inside = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi + 1e-12) + xi:
            inside = not inside
        j = i
    return inside


ROAD = [tuple(p) for p in path("main_road")["points"]]
TRACKS = [[tuple(p) for p in path(pid)["points"]] for pid in ("track_pass", "track_lake", "track_goat")]
RIDGE = [tuple(p) for p in region("ridge")["line"]]
CUTS = {}
for fid in ("canyon", "pass_east", "slot_goat", "ramp_horst"):
    f = feat(fid)
    CUTS[fid] = ([tuple(p) for p in (f.get("path") or f.get("ends"))], f["width"] / 2.0)
HORST = blob_poly(region("adlerhorst")["blob"])
HALF = spec["bounds"]["half_size"]


def near_cut(x, y, pad):
    return any(dist_poly(x, y, line) < half + pad for line, half in CUTS.values())


def clear_ground(x, y, road=ROAD_CLEAR, track=TRACK_CLEAR):
    if dist_poly(x, y, ROAD) < road:
        return False
    return all(dist_poly(x, y, t) >= track for t in TRACKS)


ism, actors, meshes = [], [], []


def add_ism(kind, x, y, yaw, scale, sink=40.0):
    ism.append({"mesh": ROCK_MESH + kind, "x": round(x), "y": round(y), "z": round(gz(x, y) - sink * scale),
                "yaw": round(yaw, 1), "scale": round(scale, 2)})


def add_actor(bp, label, folder, x, y, yaw, scale=1.0, sink=0.0, owner=None, tilt=None, **flags):
    e = {"bp": bp, "label": label, "folder": folder, "x": round(x), "y": round(y), "z": round(gz(x, y) - sink),
         "yaw": round(yaw % 360, 1), "scale": [scale, scale, scale]}
    if tilt:
        e["tilt"] = [round(tilt[0], 1), round(tilt[1], 1)]            # pitch, roll in degrees
    e.update(flags)
    if owner is not None:
        e["owner"] = owner
    actors.append(e)


def scatter(poly_or_test, count, min_gap, tries=4000, bbox=None):
    """Points inside a polygon (or a test function within bbox) at least min_gap apart."""
    pts = []
    if callable(poly_or_test):
        test = poly_or_test
    else:
        poly = poly_or_test
        xs, ys = [p[0] for p in poly], [p[1] for p in poly]
        bbox = (min(xs), max(xs), min(ys), max(ys))
        test = lambda x, y: in_poly(x, y, poly)  # noqa: E731
    for _ in range(tries):
        if len(pts) >= count:
            break
        x, y = rng.uniform(bbox[0], bbox[1]), rng.uniform(bbox[2], bbox[3])
        if not test(x, y) or any(math.hypot(x - a, y - b) < min_gap for a, b in pts):
            continue
        pts.append((x, y))
    return pts


# ---- 1. ridge: crest rocks, face rocks, cut linings (instances, no collision) ------------------------------------
lim = SIZE / 2.0 - 500.0
for x, y, ang in resample(RIDGE, 1400.0):          # polish r3: half the crest pieces
    if abs(y) > lim:
        continue
    nx, ny = -math.sin(ang), math.cos(ang)
    for _ in range(1):                                   # crest (polish r2): one big sunk block per station
        off = rng.uniform(-1200.0, 1200.0)
        px, py = x + nx * off, y + ny * off
        if near_cut(px, py, 700.0) or in_poly(px, py, HORST) or dist_poly(px, py, [tuple(p) for p in HORST + [HORST[0]]]) < 600.0:
            continue
        add_ism(rng.choice(L_KINDS), px, py, rng.uniform(0, 360), rng.uniform(1.4, 2.2), sink=120.0)
for x, y, ang in resample(RIDGE, 820.0):                 # faces (polish r2): fewer, bigger blocks sunk into the face
    if abs(y) > lim:
        continue
    nx, ny = -math.sin(ang), math.cos(ang)
    for side in (-1, 1):
        for band, kinds_, sc in ((rng.uniform(2050.0, 2350.0), L_KINDS, (1.9, 2.9)),      # polish r3: -35 %, three sizes
                                 (rng.uniform(2550.0, 2850.0), M_KINDS, (1.4, 2.0)),
                                 (rng.uniform(2900.0, 3400.0), M_KINDS, (0.8, 1.3))):     # scree on the apron
            off = side * band
            px, py = x + nx * off, y + ny * off
            if near_cut(px, py, 400.0) or dist_poly(px, py, ROAD) < ROAD_CLEAR:
                continue
            add_ism(rng.choice(kinds_), px, py, math.degrees(ang) + rng.uniform(-35, 35), rng.uniform(*sc), sink=130.0)
for fid, kinds_ in (("canyon", L_KINDS[3:4] + L_KINDS[6:7]), ("pass_east", L_KINDS), ("slot_goat", M_KINDS)):
    line, half = CUTS[fid]
    for x, y, ang in resample(line, 600.0):
        nx, ny = -math.sin(ang), math.cos(ang)
        for side in (-1, 1):
            off = side * (half + rng.uniform(550.0, 800.0))     # polish r3: a rock-free strip along the canyon kerbs
            px, py = x + nx * off, y + ny * off
            if gz(px, py) < 600.0:                     # only where the cut has a wall (inside the ridge)
                continue
            add_ism(rng.choice(kinds_), px, py, math.degrees(ang) + rng.uniform(-20, 20), rng.uniform(1.4, 2.0), sink=90.0)
            if rng.random() < 0.6:                                     # final: medium pieces on the wall face itself
                off2 = side * (half + rng.uniform(150.0, 350.0))
                qx, qy = x + nx * off2, y + ny * off2
                if gz(qx, qy) > 250.0 and dist_poly(qx, qy, ROAD) > 1200.0:
                    add_ism(rng.choice(M_KINDS), qx, qy, math.degrees(ang) + rng.uniform(-25, 25), rng.uniform(1.0, 1.4),
                            sink=60.0)
    for ex, ey in (line[0], line[-1]):                 # polish r3: one anchor block either side of each gap mouth
        (ax_, ay_), (bx_, by_) = line[0], line[-1]
        ln = math.hypot(bx_ - ax_, by_ - ay_) or 1.0
        nx, ny = -(by_ - ay_) / ln, (bx_ - ax_) / ln
        ux_, uy_ = (bx_ - ax_) / ln, (by_ - ay_) / ln
        for side in (-1, 1):
            along_ = rng.uniform(-600.0, 600.0)                       # final: no symmetric gateposts
            px, py = ex + nx * side * (half + 900.0) + ux_ * along_, ey + ny * side * (half + 900.0) + uy_ * along_
            if dist_poly(px, py, ROAD) < ROAD_CLEAR + 300.0 or any(dist_poly(px, py, t) < 900.0 for t in TRACKS):
                continue                                               # final: never on (or beside) the road
            add_ism(rng.choice(L_KINDS[:3]), px, py, rng.uniform(0, 360), 2.3, sink=140.0)
            for _k in range(3):                         # scree round the anchor
                qx, qy = px + rng.uniform(-900, 900), py + rng.uniform(-900, 900)
                if dist_poly(qx, qy, ROAD) > ROAD_CLEAR and not near_cut(qx, qy, 150.0):
                    add_ism(rng.choice(M_KINDS), qx, qy, rng.uniform(0, 360), rng.uniform(0.7, 1.1), sink=60.0)

# ---- 2. cover rocks (destructible Blueprints) --------------------------------------------------------------------
def rock_cover(rid, count, gap, kinds_, folder):
    poly = blob_poly(region(rid)["blob"]) if "blob" in region(rid) else None
    if poly is None:                                     # line regions: a band round the line
        line = [tuple(p) for p in region(rid)["line"]]
        half = region(rid)["width"] / 2.0
        xs, ys = [p[0] for p in line], [p[1] for p in line]
        test = lambda x, y: dist_poly(x, y, line) < half  # noqa: E731
        pts = scatter(lambda x, y: test(x, y) and clear_ground(x, y) and slope_deg(x, y) < 30.0 and not near_cut(x, y, 500.0),
                      count, gap, bbox=(min(xs) - half, max(xs) + half, min(ys) - half, max(ys) + half))
    else:
        pts = scatter(lambda x, y: in_poly(x, y, poly) and clear_ground(x, y) and not near_cut(x, y, 500.0), count, gap,
                      bbox=(min(p[0] for p in poly), max(p[0] for p in poly), min(p[1] for p in poly), max(p[1] for p in poly)))
    for k, (x, y) in enumerate(pts):
        kind = rng.choice(kinds_)
        add_actor(ROCK_BP + kind, "Rock_%s_%02d" % (rid, k), "Rocks/" + rid, x, y, rng.uniform(0, 360), sink=20.0)
    return len(pts)


counts = {}
counts["pass_mouth_garden"] = rock_cover("pass_mouth_garden", 14, 600.0, M_KINDS, "Rocks")
counts["scree_s"] = rock_cover("scree_s", 20, 900.0, M_KINDS, "Rocks")
counts["scree_s2"] = rock_cover("scree_s2", 16, 900.0, M_KINDS, "Rocks")
for rid in ("rocks_n", "rocks_s", "rocks_lake"):
    counts[rid] = rock_cover(rid, 6, 800.0, L_KINDS, "Rocks")

# ambush spots: two medium rocks and a sandbag wall each, between the spot and the road
for f in spec["features"]:
    if "ambush_rank" not in f:
        continue
    x, y = f["at"]
    if gz(x, y) > 600.0:          # the Adlerhorst gets sandbags on its rim instead (below)
        continue
    k = 0
    for _ in range(40):
        if k >= 3:
            break
        a = rng.uniform(0, 2 * math.pi)
        r = rng.uniform(400.0, 900.0)
        px, py = x + math.cos(a) * r, y + math.sin(a) * r
        if not clear_ground(px, py) or near_cut(px, py, 300.0):
            continue
        if k < 2:
            add_actor(ROCK_BP + rng.choice(M_KINDS), "Ambush_%s_Rock%d" % (f["id"], k), "Ambush", px, py, rng.uniform(0, 360), sink=20.0)
        else:
            add_actor(SANDBAGS + str(rng.randint(0, 2)), "Ambush_%s_Sandbags" % f["id"], "Ambush", px, py,
                      rng.uniform(0, 360))
        k += 1

# Adlerhorst: sandbag walls on the rim facing the canyon and the north-face road, radio hut (owner 2)
hx, hy = region("adlerhorst")["blob"]["at"]
for k, brg in enumerate((300.0, 345.0, 25.0)):
    a = math.radians(brg)
    px, py = hx + math.cos(a) * 1700.0, hy + math.sin(a) * 1700.0
    add_actor(SANDBAGS + str(k % 3), "Horst_Sandbags_%d" % k, "Adlerhorst", px, py, brg + 90.0)
rx, ry = fpt("radio_post")
add_actor(RADIO, "Radio_Funkbude", "Adlerhorst", rx, ry, 200.0, owner=2)

# ---- 3. cacti on open sand, bushes at the oasis --------------------------------------------------------------------
def open_sand(x, y):
    if abs(x) > HALF - 800 or abs(y) > HALF - 800:
        return False
    if not clear_ground(x, y, 1600.0, 600.0) or near_cut(x, y, 800.0):
        return False
    if dist_poly(x, y, RIDGE) < 3600.0 or in_poly(x, y, HORST):
        return False
    for rid in ("start_pan", "dry_lake", "rocks_n", "rocks_s", "rocks_lake", "oasis"):
        r = region(rid)
        if "blob" in r and in_poly(x, y, blob_poly(r["blob"])):
            return False
    for fid in ("hq", "director", "poi_check"):
        if math.hypot(x - fpt(fid)[0], y - fpt(fid)[1]) < 3500.0:
            return False
    return slope_deg(x, y) < 18.0


cacti = scatter(open_sand, 90, 1500.0, tries=20000, bbox=(-HALF, HALF, -HALF, HALF))
for k, (x, y) in enumerate(cacti):
    add_actor(CACTUS, "Cactus_%03d" % k, "Cacti", x, y, rng.uniform(0, 360), scale=round(rng.uniform(0.8, 1.25), 2))
opoly = blob_poly(region("oasis")["blob"])
bushes = scatter(lambda x, y: in_poly(x, y, opoly) and clear_ground(x, y), 22, 500.0,
                 bbox=(min(p[0] for p in opoly), max(p[0] for p in opoly), min(p[1] for p in opoly), max(p[1] for p in opoly)))
for k, (x, y) in enumerate(bushes):
    add_actor(BUSH + rng.choice(BUSH_KINDS), "Oasis_Bush_%02d" % k, "Oasis", x, y, rng.uniform(0, 360))
ox, oy = fpt("poi_oasis")
add_actor(SANDED + "Kakteenhaus", "Oasis_Kakteenhaus", "Oasis", ox + 900.0, oy - 600.0, 35.0)
add_actor(SANDED + "Mauergarten", "Oasis_Mauergarten", "Oasis", ox - 1100.0, oy + 700.0, 200.0)

# ---- 4. wrecks -----------------------------------------------------------------------------------------------------
for f in spec["features"]:
    if f["kind"] != "wreck":
        continue
    bp = WRECK_BP[f["label"].split(" ")[0]]
    x, y = f["at"]
    add_actor(bp, "Wreck_" + f["id"], "Wrecks", x, y, rng.uniform(0, 360), sink=30.0 if "BuriedArmour" in bp else 0.0,
              tilt=None if "BuriedArmour" in bp else (rng.uniform(-4, 4), rng.uniform(-4, 4)))

# ---- 5. checkpoint at the stop: weighbridge deck in the road, booth, boom 15 m off, guard house, sandbags ------------
sx, sy = fpt("stop")
best = min(range(len(ROAD) - 1), key=lambda i: dist_poly(sx, sy, ROAD[i:i + 2]))
a, b = ROAD[best], ROAD[best + 1]
ang = math.atan2(b[1] - a[1], b[0] - a[0])
yaw = math.degrees(ang)
nx, ny = -math.sin(ang), math.cos(ang)          # right of travel
side = -1.0                                      # the yard side (spec: yard at at_s(s_check, -28))
DEST = ENV + "DestructableEnvActor/"
MIL = DEST + "Military/"
POSTAPO = DEST + "PostApo/"


def local(sx_, sy_, off, along):
    return sx_ + nx * off + math.cos(ang) * along, sy_ + ny * off + math.sin(ang) * along


# polish r1: Soviet field props instead of the half-timbered house and the red-roof booth (off-setting in the desert)
# polish r3: the boom lowered across the inbound (far) carriageway: the column drives the median, so nothing drives
# through the arm; the build step turns the arm toward the median and switches its collision + nav off
px, py = local(sx, sy, -side * 1250.0, -900.0)
add_actor(WB + "BP_OreWB_BoomBarrier", "Check_BoomBarrier", "Checkpoint", px, py, yaw, boom_toward=[round(sx), round(sy)])

for k, (off, along, extra) in enumerate(((2400.0, 600.0, 90.0), (2700.0, -1400.0, 0.0))):
    px, py = local(sx, sy, side * off, along)
    add_actor(DEST + "Industrial/BP_Industrial_Dest_Container", "Check_Container_%d" % k, "Checkpoint", px, py, yaw + extra)
px, py = local(sx, sy, side * 2500.0, 1800.0)
add_actor(MIL + "BP_Military_Dest_Camonet_2", "Check_Camonet", "Checkpoint", px, py, yaw)
px, py = local(sx, sy, side * 1900.0, 1300.0)
meshes.append({"mesh": WB + "Meshes/SM_OreWB_Flagpole", "label": "Check_Flagpole", "folder": "Checkpoint",
               "x": round(px), "y": round(py), "z": round(gz(px, py)), "yaw": 0.0, "collision": True})
for k, (off, along) in enumerate(((1600.0, 1800.0), (1600.0, -1700.0), (-1600.0, 1200.0), (-1700.0, -1500.0))):
    px, py = local(sx, sy, off, along)
    add_actor(SANDBAGS + str(k % 3), "Check_Sandbags_%d" % k, "Checkpoint", px, py, yaw)
for k, along in enumerate((-3200.0, -2600.0, 2700.0, 3300.0)):          # hedgehogs funnel the road into the gate
    for sd in (-1, 1):
        px, py = local(sx, sy, sd * 1700.0, along)
        if not clear_ground(px, py):
            continue
        add_actor(MIL + "Barricades/BP_Military_Dest_Hedgehog4", "Check_Hedgehog_%d_%d" % (k, sd > 0), "Checkpoint",
                  px, py, rng.uniform(0, 90))
WIRE_STEP = 380.0                                                                    # polish r3: one unbroken line
for k in range(int(5600.0 / WIRE_STEP) + 1):
    along = -2800.0 + k * WIRE_STEP
    if abs(along) < 1500.0:                                                          # the booth stands in the gap
        continue
    turn = 0.0 if abs(along) < 2300.0 else (25.0 if along > 0 else -25.0)          # ends angled toward the road
    off = -side * max(1500.0, 2200.0 - max(0.0, abs(along) - 2300.0) * 1.4)
    px, py = local(sx, sy, off, along)
    if clear_ground(px, py):
        add_actor(MIL + "Barricades/BP_Military_Dest_BarbedWire", "Check_Wire_%02d" % k, "Checkpoint", px, py, yaw + turn)

# ---- 6. the director's yard (where the column forms): containers, camo net, crates, barrels, fuel -----------------
dx_, dy_ = fpt("director")
for k, (bp, lx, ly, yw) in enumerate(((CRATES, 1800.0, -2400.0, 0.0), (DEST + "Industrial/BP_Industrial_Dest_Container", 2600.0, -900.0, 30.0),
                                      (DEST + "Airport/BP_Airport_Dest_CrateStack02", -1900.0, -2600.0, 80.0),
                                      (DEST + "Industrial/BP_Industrial_Dest_Container", -2400.0, 1800.0, 10.0),
                                      (MIL + "BP_Military_Dest_Camonet", -600.0, -3300.0, 20.0),
                                      (DEST + "Airport/BP_Airport_Dest_BarrelStack", 900.0, 2600.0, 0.0),
                                      (POSTAPO + "BP_Dest_PostApo_WaterTank", -3400.0, -1400.0, 0.0))):
    if clear_ground(dx_ + lx, dy_ + ly):
        add_actor(bp, "Yard_%d" % k, "EnemyYard", dx_ + lx, dy_ + ly, yw)
if clear_ground(dx_ - 2800.0, dy_ - 600.0):
    add_actor(FUEL, "Yard_Fuel", "EnemyYard", dx_ - 2800.0, dy_ - 600.0, 0.0)

# ---- 7. POIs from existing objects (polish r1) ---------------------------------------------------------------------
TANKS = DEST + "Military/DestTanks/"
pois = []
# a) an earlier convoy that never made it: two burnt Soviet tanks + craters by the lake-shore bend (ambush 5 cover)
lx_, ly_ = fpt("ambush_lake")
for k, (bp, ox, oy, yw) in enumerate(((TANKS + "BP_Env_DestroyedT34", -1400.0, 900.0, 130.0),
                                      (TANKS + "BP_Env_Destroyed_IS_3", 1600.0, -1800.0, 205.0))):
    px, py = lx_ + ox, ly_ + oy
    if clear_ground(px, py):
        add_actor(bp, "POI_LakeWreck_%d" % k, "POI/LakeConvoy", px, py, yw)
        pois.append((px, py))
# b) a wrecked T-34 east of the start and a KV in the north dunes (landmarks, cover on the flank)
for k, (bp, fid, ox, oy, yw) in enumerate(((TANKS + "BP_Env_DestroyedT34", "hq", 2600.0, 3600.0, 40.0),
                                           (TANKS + "BP_Env_Destroyed_KV1E", "wreck_4", 1800.0, 1500.0, 300.0))):
    bx, by = fpt(fid)
    if clear_ground(bx + ox, by + oy):
        add_actor(bp, "POI_Wreck_%d" % k, "POI/Wrecks", bx + ox, by + oy, yw)
        pois.append((bx + ox, by + oy))
# c) power line along the north leg (FirstMission's poles), 24 m off the road on the dune side
poles = []
for x, y, a_ in resample(ROAD, 4500.0):
    if x < 0 or abs(y) > HALF - 1500 or abs(x) > HALF - 1500:
        continue
    px, py = x + math.sin(a_) * 2400.0, y - math.cos(a_) * 2400.0
    if not clear_ground(px, py) or near_cut(px, py, 600.0) or dist_poly(px, py, RIDGE) < 3600.0:
        continue
    poles.append((px, py, math.degrees(a_)))
for k, (px, py, yw) in enumerate(poles):
    add_actor(DEST + "Industrial/Electricity/BP_Electricity_SinglePole" + ("1" if k % 5 else "2"), "Pole_%02d" % k,
              "POI/PowerLine", px, py, yw + rng.uniform(-6, 6))
# d) pipeline (FirstMission's crushable Rus pipes) from the oasis north-east toward the pass track: cover on the flank
PIPE = DEST + "Industrial/Pipes/BP_Dest_Crushable_RusPipes"
pipe_line = [(10600.0, -1500.0), (10700.0, 6000.0), (10900.0, 13000.0), (11300.0, 18000.0)]
# SM_RusFuelPipe_2 is a straight 7.3 m run along its local -Y from the pivot: yaw + 90 lays it along the line
chains = [{"label": "Pipe", "folder": "POI/Pipeline", "bps": [PIPE + "2"], "line": pipe_line, "length": 725.0,
           "yaw_offset": 90.0, "break_at": 0.55, "bent": PIPE + "1"}]
for k, (bp, ox, oy, yw) in enumerate(((DEST + "Airport/BP_Airport_Dest_BarrelStack", 0.0, -900.0, 10.0),
                                      (DEST + "Industrial/BP_Industrial_Dest_Container", 700.0, -1600.0, 80.0))):
    px, py = pipe_line[0][0] + ox, pipe_line[0][1] + oy
    if clear_ground(px, py):
        add_actor(bp, "PipeSource_%d" % k, "POI/Pipeline", px, py, yw)
# e) dead trees round the oasis and at the dunes' feet
dunes_poly = blob_poly(region("dunes_n")["blob"])
clumps = scatter(lambda x, y: open_sand(x, y) and math.hypot(x - fpt("poi_oasis")[0], y - fpt("poi_oasis")[1]) < 6000,
                 3, 3000.0, tries=8000, bbox=(-HALF, HALF, -HALF, HALF))
nt = 0
for cx, cy in clumps:                                  # polish r3: clumps, not singles
    for _ in range(rng.randint(3, 6)):
        x, y = cx + rng.uniform(-500, 500), cy + rng.uniform(-500, 500)
        if clear_ground(x, y):
            add_actor(DEST + "BP_Scorch_Dest_DeadTree", "DeadTree_%02d" % nt, "Trees", x, y, rng.uniform(0, 360),
                      scale=round(rng.uniform(0.8, 1.2), 2))
            nt += 1

# f) polish r3: the lake tell: a truck sunk to its axles on the bed, dead trees at the old shoreline
lp = blob_poly(region("dry_lake")["blob"])
lcx, lcy = region("dry_lake")["blob"]["at"]
add_actor(WRECK_BP["Env_Dest_Zil_Ammo"], "POI_LakeBed_Zil", "POI/LakeBed", lcx + 600.0, lcy - 900.0, 70.0, sink=110.0,
          tilt=(3.0, -7.0))
for k in (12, 14, 16, 50):
    x, y = lp[k]
    if clear_ground(x, y):
        add_actor(DEST + "BP_Scorch_Dest_DeadTree", "Lake_DeadTree_%d" % k, "POI/LakeBed", x, y, rng.uniform(0, 360))

# ---- 8. ground patches on the bare flats (FirstMission's desert ground actors) -----------------------------------
GROUND = ENV + "GroundEnvActors/Desert/BP_Desert_Ground_"
lake_poly = blob_poly(region("dry_lake")["blob"])
lake_bb = (min(p[0] for p in lake_poly), max(p[0] for p in lake_poly), min(p[1] for p in lake_poly), max(p[1] for p in lake_poly))
hq_ = fpt("hq")
centres = [tuple(fpt(f)) for f in ("ambush_pass", "ambush_mouth", "ambush_check", "ambush_lake", "dismount")]
spots = []
for cx, cy in centres:
    spots += scatter(lambda x, y: clear_ground(x, y) and not near_cut(x, y, 600.0) and gz(x, y) < 500.0
                     and math.hypot(x - hq_[0], y - hq_[1]) > 6000.0, 2, 1400.0, tries=400,
                     bbox=(cx - 2600, cx + 2600, cy - 2600, cy + 2600))
for k, (x, y) in enumerate(spots):
    kind = ("Dry" if in_poly(x, y, lake_poly) else rng.choice(("Stones", "Dry", "Stones"))) + str(rng.randint(1, 3))
    add_actor(GROUND + kind, "Ground_%03d" % k, "Ground", x, y, rng.uniform(0, 360), scale=round(rng.uniform(0.8, 1.1), 2),
              sink=60.0)

# polish r3: 7 groves of 8-15 (FirstMission's signature) at the ambush approaches, the lake shore and the start's edge
grove_at = []
for fid in ("ambush_mouth", "ambush_check", "ambush_lake", "ambush_pass", "dismount"):
    fx, fy = fpt(fid)
    for _ in range(200):
        a_ = rng.uniform(0, 2 * math.pi)
        gx_, gy_ = fx + math.cos(a_) * 2600.0, fy + math.sin(a_) * 2600.0
        if clear_ground(gx_, gy_, 2200.0, 800.0) and not near_cut(gx_, gy_, 900.0) and slope_deg(gx_, gy_) < 18.0 \
                and dist_poly(gx_, gy_, RIDGE) > 3600.0:
            grove_at.append((gx_, gy_))
            break
lp = blob_poly(region("dry_lake")["blob"])
for k in (5, 40):
    gx_, gy_ = lp[k]
    grove_at.append((gx_ + rng.uniform(-300, 300), gy_ + rng.uniform(-300, 300)))
clusters = grove_at
BUSH_ALL = ["Large_Green_01", "Large_Green_02", "Large_Green_03", "Medium_Green_01", "Medium_Green_02", "Medium_Green_03",
            "Small_Green_01", "Small_Green_02", "Large_Blue_02", "Medium_Blue_01", "Small_Blue_01"]
nb = 0
def grove_ok(x, y):
    return clear_ground(x, y, 1600.0, 500.0) and not near_cut(x, y, 600.0) and slope_deg(x, y) < 22.0 \
        and dist_poly(x, y, RIDGE) > 3000.0 and math.hypot(x - hq_[0], y - hq_[1]) > 4500.0


for gi, (cx, cy) in enumerate(clusters):
    for _ in range(rng.randint(8, 15)):
        r_, a_ = 1100.0 * math.sqrt(rng.random()), rng.uniform(0, 2 * math.pi)
        x, y = cx + math.cos(a_) * r_, cy + math.sin(a_) * r_
        if not grove_ok(x, y):
            continue
        if rng.random() < 0.55:
            add_actor(CACTUS, "Grove%d_Cactus_%03d" % (gi, nb), "Cacti/Groves", x, y, rng.uniform(0, 360),
                      scale=round(rng.uniform(0.65, 1.45), 2))
        else:
            add_actor(BUSH + rng.choice(BUSH_ALL), "Grove%d_Bush_%03d" % (gi, nb), "Cacti/Groves", x, y, rng.uniform(0, 360))
        nb += 1
# the start's first frame: two small groups and a rusted crate stack outside the build radius
for k, brg in enumerate((60.0, 210.0)):
    cx, cy = hq_[0] + math.cos(math.radians(brg)) * 5200.0, hq_[1] + math.sin(math.radians(brg)) * 5200.0
    for j in range(4):
        x, y = cx + rng.uniform(-500, 500), cy + rng.uniform(-500, 500)
        if clear_ground(x, y):
            add_actor(CACTUS, "Start_Cactus_%d_%d" % (k, j), "Cacti/Start", x, y, rng.uniform(0, 360), scale=round(rng.uniform(0.7, 1.2), 2))
x, y = hq_[0] + math.cos(math.radians(330.0)) * 5000.0, hq_[1] + math.sin(math.radians(330.0)) * 5000.0
if clear_ground(x, y):
    add_actor(DEST + "Airport/BP_Airport_Dest_BarrelStack", "Start_Barrels", "POI/Start", x, y, 20.0)

# ---- 8b. the east pass: an old Soviet roadblock; the goat slot: sandbag remains; the Adlerhorst: an occupied lookout ----
line, half = CUTS["pass_east"]
for k, (ex, ey) in enumerate((line[0], line[-1])):
    ox, oy = (line[-1][0] - line[0][0]), (line[-1][1] - line[0][1])
    n = math.hypot(ox, oy) or 1.0
    ux, uy = ox / n * (1 if k else -1), oy / n * (1 if k else -1)        # outward along the pass
    for sd in (-1, 1):
        px, py = ex + ux * 900.0 - uy * sd * 1100.0, ey + uy * 900.0 + ux * sd * 1100.0
        if not clear_ground(px, py):
            continue
        add_actor(DEST + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFence", "Pass_Fence_%d_%d" % (k, sd > 0), "POI/EastPass",
                  px, py, math.degrees(math.atan2(uy, ux)) + 90.0 + rng.uniform(-15, 15))
    px, py = ex + ux * 1700.0 + uy * 900.0, ey + uy * 1700.0 - ux * 900.0
    if clear_ground(px, py):
        add_actor(MIL + "Barricades/BP_Military_Dest_Hedgehog4", "Pass_Hedgehog_%d" % k, "POI/EastPass", px, py, rng.uniform(0, 90))
nxp = max(line, key=lambda p: p[0])                      # the pass's north mouth
for _ in range(300):
    px, py = nxp[0] + rng.uniform(1200.0, 3000.0), nxp[1] + rng.uniform(-2000.0, 2000.0)
    if clear_ground(px, py, track=650.0) and not near_cut(px, py, 400.0):
        add_actor(WRECK_BP["Env_Dest_ZilTroops"], "Pass_ZilWreck", "POI/EastPass", px, py, rng.uniform(0, 360),
                  tilt=(rng.uniform(-5, 5), rng.uniform(-6, 6)))
        break
line, half = CUTS["slot_goat"]
for ex, ey in (line[0], line[-1]):                          # polish r3: scree chokes the goat slot's mouths
    for _k in range(7):
        qx, qy = ex + rng.uniform(-1300, 1300), ey + rng.uniform(-1300, 1300)
        if not near_cut(qx, qy, 120.0) and clear_ground(qx, qy):
            add_ism(rng.choice(M_KINDS), qx, qy, rng.uniform(0, 360), rng.uniform(0.6, 1.1), sink=50.0)
for k, (ex, ey) in enumerate((line[0], line[-1])):
    ox, oy = (line[-1][0] - line[0][0]), (line[-1][1] - line[0][1])
    n = math.hypot(ox, oy) or 1.0
    ux, uy = ox / n * (1 if k else -1), oy / n * (1 if k else -1)
    px, py = ex + ux * 1200.0 - uy * 650.0, ey + uy * 1200.0 + ux * 650.0
    add_actor(SANDBAGS + str(k % 3), "Goat_Sandbags_%d" % k, "POI/GoatSlot", px, py, math.degrees(math.atan2(uy, ux)))
    px, py = ex + ux * 1500.0 + uy * 900.0, ey + uy * 1500.0 - ux * 900.0
    add_actor(DEST + "BP_Scorch_Dest_DeadTree", "Goat_DeadTree_%d" % k, "POI/GoatSlot", px, py, rng.uniform(0, 360))
hx, hy = region("adlerhorst")["blob"]["at"]
add_actor(MIL + "BP_Military_Dest_Camonet_2", "Horst_Camonet", "Adlerhorst", hx - 600.0, hy + 400.0, 30.0)
add_actor(DEST + "Airport/BP_Airport_Dest_CrateStack02", "Horst_Crates", "Adlerhorst", hx + 700.0, hy - 500.0, 15.0)

# ---- 9. decals: craters by the wrecks/ambush spots, debris at the checkpoint, cracks on the lake ------------------
DEC = "/Game/RTS_Survival/Materials/Decals/"
decals = []


def add_decal(mat, x, y, size, kind):
    decals.append({"mat": mat, "x": round(x), "y": round(y), "z": round(gz(x, y)), "yaw": round(rng.uniform(0, 360), 1),
                   "size": round(size), "kind": kind})


CRATERS = [DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d_Sandy" % i for i in (1, 2, 3, 4, 5, 6)]
for (x, y) in pois + [tuple(f["at"]) for f in spec["features"] if f["kind"] == "wreck"]:
    for _ in range(3):
        a_ = rng.uniform(0, 2 * math.pi)
        r_ = rng.uniform(500.0, 1500.0)
        px, py = x + math.cos(a_) * r_, y + math.sin(a_) * r_
        if dist_poly(px, py, ROAD) > 900.0:
            add_decal(rng.choice(CRATERS), px, py, rng.uniform(300.0, 1100.0), "crater")
for fid in ("ambush_mouth", "ambush_check", "ambush_pass", "ambush_lake"):
    x, y = fpt(fid)
    for _ in range(2):
        px, py = x + rng.uniform(-1500, 1500), y + rng.uniform(-1500, 1500)
        if dist_poly(px, py, ROAD) > 900.0:
            add_decal(rng.choice(CRATERS), px, py, rng.uniform(400.0, 800.0), "crater")
for _ in range(6):
    px, py = local(sx, sy, side * rng.uniform(1600.0, 3200.0), rng.uniform(-2500.0, 2500.0))
    add_decal(DEC + "Concrete/MI_RTS_Decal_Concrete_Debris_01_Sandy", px, py, rng.uniform(300.0, 600.0), "debris")

TRACKS_DEC = [DEC + "DirtTracks/MI_Decal_Dirt_TracksSandy_%02d" % i for i in (1, 2, 3, 4)]
for _ in range(7):                                                    # polish r3: a used yard
    px, py = local(sx, sy, side * rng.uniform(1500.0, 3000.0), rng.uniform(-2600.0, 2600.0))
    add_decal(rng.choice(TRACKS_DEC), px, py, rng.uniform(700.0, 1100.0), "tracks")
# ---- 10. horizon: FirstMission's Brushify desert mountains in a ring past the camera margin ------------------------
horizon = []
for k in range(14):
    a_ = 2 * math.pi * k / 14 + rng.uniform(-0.12, 0.12)
    r_ = rng.uniform(78000.0, 95000.0)
    m = (k % 4) + 1
    horizon.append({"mesh": "/Game/Brushify/DistanceMeshes/Desert_Mountain_0%d/S_Desert_Mountain_0%d" % (m, m),
                    "x": round(math.cos(a_) * r_), "y": round(math.sin(a_) * r_),
                    "yaw": round(math.degrees(a_) + 180 + rng.uniform(-30, 30), 1),
                    "height_cm": round(rng.uniform(5000.0, 11000.0)), "label": "Horizon_%02d" % k})

(ex_a, ey_a), (ex_b, ey_b) = ROAD[-2], ROAD[-1]
brg = math.atan2(ey_b - ey_a, ex_b - ex_a)
for k, d_ in enumerate((-0.18, 0.12)):
    horizon.append({"mesh": "/Game/Brushify/DistanceMeshes/Desert_Mountain_02/S_Desert_Mountain_02",
                    "x": round(math.cos(brg + d_) * 84000.0), "y": round(math.sin(brg + d_) * 84000.0),
                    "yaw": round(math.degrees(brg + d_) + 180.0, 1), "height_cm": 7000 + 1500 * k, "label": "Horizon_Exit_%d" % k})

# ---- report -------------------------------------------------------------------------------------------------------
bad = [e["label"] for e in actors if dist_poly(e["x"], e["y"], ROAD) < ROAD_CLEAR - 1.0 and not e["label"].startswith(("Radio", "Check_Boom", "Check_Booth"))]
json.dump({"ism": ism, "actors": actors, "meshes": meshes, "decals": decals, "horizon": horizon, "chains": chains},
          open(OUT, "w", encoding="utf-8"), indent=0)
print("ism %d, actors %d, meshes %d, decals %d, horizon %d, poles %d; cover rocks %s; cacti %d, oasis bushes %d; "
      "too close to the road: %s" % (len(ism), len(actors), len(meshes), len(decals), len(horizon), len(poles), counts,
                                     len(cacti), len(bushes), bad))
print(OUT)
