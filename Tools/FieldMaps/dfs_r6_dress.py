"""Field_DesertFelsentor round 6+: offline dressing list for the new zones (dfs_r6_zones.py) on the new terrain
(terrain/DF_height.raw from dfs_r6_terrain.py). Writes r6/DFS_r6.json, read in the editor by dfs_r6.py.

Entry: {kind, type: bp|mesh, path, label, folder, x, y, dz, yaw, pitch, roll, scale, seat: pivot|vertex, sink,
        collision, hide_decals, r}. Decals: {mat, x, y, yaw, size, kind}.
Checks printed at the end: keep-out clearance (road, tracks, gameplay points, ridge...), overlaps of solid pieces.

    python dfs_r6_dress.py
"""
import json
import math
import random

import numpy as np

import dfs_r6_common as C
import dfs_r6_zones as Z

R = random.Random(6062)
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DEA = ENV + "DestructableEnvActor/"
SC = Z.SC
ROCKS = ENV + "Desert/DesertRocks/Blueprints/BP_DesertRock_"
CACTUS = DEA + "Desert/BP_Desert_Dest_Cactus"
BUSH = DEA + "NaturalCover/Cactus/BP_Cover_CactusBush_%s_%s_0%d"
DEADTREE = DEA + "BP_Scorch_Dest_DeadTree"
WILLOW = DEA + "BP_Scorch_Dest_DeadWillow"
POWER = DEA + "BP_Scorch_Dest_Powerline_1"
PAB = DEA + "PostApo/BP_Dest_PostApo_"
CARS = ENV + "Props/OldCars/Cover/BP_Cover_OldCar_"
TANKS = DEA + "Military/DestTanks/BP_Env_Destroyed"
GW = ENV + "Berlin/GardenWalls/BP_BerlinGarden_"
CH = ENV + "Berlin/Church/"
BA = ENV + "OreMountains/BuriedArmour/BP_BuriedArmour_"
DEC_SCORCH = "/Game/Crater_Decals/Decals/Scorched/"
DEC_DIRT = "/Game/RTS_Survival/Materials/Decals/CraterDirt/"
DEC_TRACKS = "/Game/RTS_Survival/Materials/Decals/DirtTracks/"
BARR = DEA + "Military/Barricades/BP_Military_Dest_"

H = C.load_height(C.TERRAIN + "DF_height.raw")
GY_, GX_ = np.gradient(H, C.Q)       # d/dy (rows), d/dx (cols)
KEEP, HARD = C.keepout_distance()
ACT, DEC = [], []
FDEC = []          # footprint decals (pass 8): oriented, stretched, sorted; see foot_decals()
SOLID = []          # (x, y, r, label) of every piece something else must not overlap
COUNT = {}


def gi(x, y):
    return (min(C.N - 1, max(0, int(round((y - C.CORNER) / C.Q)))),
            min(C.N - 1, max(0, int(round((x - C.CORNER) / C.Q)))))


def zat(x, y):
    fx, fy = (x - C.CORNER) / C.Q, (y - C.CORNER) / C.Q
    i, j = int(fx), int(fy)
    tx, ty = fx - i, fy - j
    return (H[j, i] * (1 - tx) * (1 - ty) + H[j, i + 1] * tx * (1 - ty) + H[j + 1, i] * (1 - tx) * ty +
            H[j + 1, i + 1] * tx * ty)


def slope_deg(x, y):
    j, i = gi(x, y)
    return math.degrees(math.atan(math.hypot(GX_[j, i], GY_[j, i])))


def keep(x, y):
    j, i = gi(x, y)
    return float(KEEP[j, i])


def tilt(x, y, yaw, f=0.7):
    """pitch/roll that lay a piece of heading yaw onto the local slope (f = share of the slope taken)."""
    j, i = gi(x, y)
    gx, gy = GX_[j, i], GY_[j, i]
    a = math.radians(yaw)
    fwd = gx * math.cos(a) + gy * math.sin(a)
    right = -gx * math.sin(a) + gy * math.cos(a)
    return math.degrees(math.atan(fwd)) * f, -math.degrees(math.atan(right)) * f


def free_spot(x, y, r):
    for sx, sy, sr, _ in SOLID:
        if math.hypot(x - sx, y - sy) < r + sr:
            return False
    return True


def add(kind, typ, path, group, name, x, y, yaw=0.0, dz=0.0, pitch=0.0, roll=0.0, scale=(1.0, 1.0, 1.0),
        seat="pivot", sink=0.0, collision=True, hide_decals=False, r=150.0, solid=True, folder=None):
    k = "%s_%s" % (group, name)
    COUNT[k] = COUNT.get(k, 0) + 1
    label = "R6_%s_%s_%02d" % (group, name, COUNT[k])
    e = {"kind": kind, "type": typ, "path": path, "label": label, "folder": folder or "R6/" + group,
         "x": round(x, 1), "y": round(y, 1), "dz": round(dz, 1), "yaw": round(yaw % 360.0, 2),
         "pitch": round(pitch, 2), "roll": round(roll, 2), "scale": [round(s, 3) for s in scale], "seat": seat,
         "sink": sink, "collision": collision, "hide_decals": hide_decals, "r": r}
    ACT.append(e)
    if solid:
        SOLID.append((x, y, r, label))
    return e


def decal(mat, x, y, size, kind, yaw=None):
    DEC.append({"mat": mat, "x": round(x, 1), "y": round(y, 1), "yaw": round(R.uniform(0, 360) if yaw is None else yaw, 1),
                "size": round(size), "kind": kind})


def city_yaw(off):
    return Z.CITY["yaw"] + off


# ================================================================================================ scorched city
def city():
    for bp, u, v, yo in Z.CITY_BUILDINGS:
        x, y = Z.city_to_world(u, v)
        name = bp.split("/")[-1].replace("BP_Scorch_building", "B").replace("BP_Dest_PostApo_", "")
        r = {"B4": 1500, "B5": 1400, "B7": 1250, "B11": 1150, "B3": 1000, "B12": 1050, "B10": 950, "B8": 850,
             "B6": 900, "B1": 800, "B2": 300, "HighRise1": 350, "HighRise2": 350, "Construction": 500}.get(name, 800)
        add("city", "bp", bp, "City", name, x, y, yaw=city_yaw(yo + R.uniform(-2, 2)), dz=-10.0, r=r)
    for bp, u, v, yo in Z.CITY_INDUSTRY:
        x, y = Z.city_to_world(u, v)
        name = bp.split("/")[-1].replace("BP_Dest_PostApo_", "").replace("BP_Industrial_Dest_", "")
        r = {"Silo": 600, "Silo2": 300, "OilTank1": 300, "Crane": 500, "Container": 420, "ContainerBox1": 160}.get(name, 400)
        add("city", "bp", bp, "Tanklager", name, x, y, yaw=city_yaw(yo), dz=-5.0, r=r)
    # round 2: the BP_Scorch_Ground* rubble carpets rendered as beige domes / pancakes: gone. Infill ruins + shells.
    city_infill()
    facades()
    # pillars: an arcade along the avenue's west side, broken bases, fallen shafts
    for u in (-4200.0, -3300.0, -1700.0, 300.0, 1200.0, 3200.0):
        x, y = Z.city_to_world(u, -1450.0)
        if R.random() < 0.7:
            add("city", "mesh", SC + "Pillars/SM_Scorch_pillar2", "CityPillar", "Pillar2", x, y,
                yaw=city_yaw(R.uniform(0, 360)), roll=R.uniform(-3, 3), sink=5.0, seat="vertex", r=60)
        else:
            add("city", "mesh", SC + "Pillars/SM_Scorch_pillar%d" % R.choice((3, 4, 5)), "CityPillar", "Base", x, y,
                yaw=R.uniform(0, 360), sink=8.0, seat="vertex", r=120)
    for u, v in ((-2400.0, -1000.0), (2300.0, -1100.0), (5200.0, 2300.0), (-6000.0, 2300.0)):
        x, y = Z.city_to_world(u, v)
        add("city", "mesh", SC + "Pillars/SM_Scorch_Scorch_pillar1", "CityPillar", "Fallen", x, y,
            yaw=city_yaw(R.uniform(-30, 30)), sink=10.0, seat="vertex", r=200)
    # debris heaps: building feet + a few in the streets
    deb = [("Debris1", SC + "SM_Scorch_debris1", 190), ("Debris2", SC + "SM_Scorch_debris2", 290),
           ("Debris3", SC + "SM_Scorch_debris3_2", 280), ("BrokenConcrete1", SC + "SM_Scorch_broken_concrete1", 270),
           ("BrokenConcrete2", SC + "SM_Scorch_broken_concrete2", 300), ("Concrete1", SC + "SM_Scorch_concrete1", 210),
           ("Piece1", SC + "SM_Scorch_concrete_piece1", 60), ("Piece2", SC + "SM_Scorch_concrete_piece2", 130),
           ("Piece3", SC + "SM_Scorch_concrete_piece3", 60)]
    for bp, u, v, yo in Z.CITY_BUILDINGS:
        bx, by = Z.city_to_world(u, v)
        for k in range(R.randint(2, 4)):
            for _ in range(20):
                a = R.uniform(0, 2 * math.pi)
                d = R.uniform(800, 1500)
                x, y = bx + d * math.cos(a), by + d * math.sin(a)
                name, path, r = R.choice(deb[:6]) if k < 2 else R.choice(deb)
                if free_spot(x, y, r * 0.7) and keep(x, y) > r:
                    add("city", "mesh", path, "CityDebris", name, x, y, yaw=R.uniform(0, 360), sink=12.0,
                        seat="vertex", r=r * 0.8, collision=r > 150)
                    break
    for k in range(10):
        u, v = R.uniform(-8500, 8500), AVENUE_EDGE[R.randint(0, 1)] if False else R.uniform(-1100, -100)
        x, y = Z.city_to_world(u, v)
        name, path, r = R.choice(deb[6:])
        if free_spot(x, y, r):
            add("city", "mesh", path, "CityDebris", name, x, y, yaw=R.uniform(0, 360), sink=6.0, seat="vertex",
                r=r, collision=False)
    # cracked asphalt remnants on the avenue (sunk, broken by sand)
    for u in (-7600.0, -6400.0, -1400.0, 2700.0, 5600.0, 7100.0):
        x, y = Z.city_to_world(u + R.uniform(-300, 300), Z.AVENUE_V + R.uniform(-150, 150))
        add("city", "mesh", SC + "SM_Scorch_cracked_asphalt", "CityAsphalt", "Cracked", x, y,
            yaw=city_yaw(R.choice((0, 180)) + R.uniform(-4, 4)), sink=14.0, seat="vertex", collision=False,
            solid=False, r=500)
    # burnt power poles along the avenue's east kerb: upright, leaning, one down
    for k, u in enumerate(range(-8400, 8800, 2400)):
        x, y = Z.city_to_world(float(u), 200.0)
        state = R.random()
        if state < 0.55:
            add("city", "bp", POWER, "CityPole", "Upright", x, y, yaw=city_yaw(90), pitch=R.uniform(-3, 3),
                roll=R.uniform(-3, 3), dz=-20.0, r=60)
        elif state < 0.9:
            add("city", "bp", POWER, "CityPole", "Leaning", x, y, yaw=city_yaw(90 + R.uniform(-20, 20)),
                pitch=R.uniform(10, 22) * R.choice((-1, 1)), dz=-40.0, r=60)
        else:
            add("city", "mesh", SC + "PolesAndMetal/SM_Scorch_SiglePost", "CityPole", "Fallen", x, y,
                yaw=city_yaw(R.uniform(60, 120)), pitch=-88.0, sink=10.0, seat="vertex", collision=False, r=150)
    # burnt avenue trees
    for u in (-7900.0, -5800.0, -3600.0, -1000.0, 2400.0, 4700.0, 7800.0):
        x, y = Z.city_to_world(u, R.choice((-1500.0, 300.0)))
        if free_spot(x, y, 150):
            add("city", "bp", DEADTREE, "CityTree", "Burnt", x, y, yaw=R.uniform(0, 360), dz=-10.0, r=120)
    # wrecks in the streets: the battle that burnt it
    for name, path, u, v, yo in (("Bus", DEA + "Civilian/BP_Civilian_Dest_Bus", -3600.0, -700.0, 14.0),
                                 ("PzIII", TANKS + "PzIII", 3300.0, -400.0, 200.0),
                                 ("Pz38T", TANKS + "Pz38T", -6100.0, 2600.0, 80.0),
                                 ("Sedan", CARS + "Sedan", 5000.0, 300.0, 170.0),
                                 ("PanelVan", CARS + "PanelVan", -500.0, 2700.0, 95.0),
                                 ("Pickup", CARS + "Pickup", 7600.0, -900.0, 8.0)):
        x, y = Z.city_to_world(u, v)
        add("city", "bp", path, "CityWreck", name, x, y, yaw=city_yaw(yo), sink=6.0, seat="vertex",
            hide_decals=True, r=450 if name == "Bus" else 320)
    # decals: scorched craters + burn marks on streets and plots
    for cx, cy, r, d, rim in Z.craters()[:10]:
        decal(DEC_SCORCH + "MI_Decal_Crater_Scorched_Dirt_0%d" % R.randint(1, 5), cx, cy, r * 2.6, "city_crater")
    for k in range(24):
        u, v = R.uniform(-9000, 8800), R.uniform(-4400, 4400)
        x, y = Z.city_to_world(u, v)
        decal(DEC_SCORCH + R.choice(("MI_Decal_Scorch_01", "MI_Decal_Scorch_02", "MI_Decal_Scorch_03",
                                     "MI_Decal_Scorch_04", "MI_Decal_Scorched_Dirt_Debris_01",
                                     "MI_Decal_Scorched_Dirt_Debris_02", "MI_Decal_Scorched_Dirt_Debris_03")),
              x, y, R.uniform(500, 1100), "city_scorch")
    city_feet_and_lots()
    city_footprint_decals()


AVENUE_EDGE = (-1350.0, 150.0)


def in_street(u, v, pad=0.0):
    if abs(v - Z.AVENUE_V) < 600.0 + pad or abs(v - Z.SIDE_V) < 400.0 + pad:
        return True
    return any(abs(u - cu) < 450.0 + pad for cu in Z.CROSS_U)


def city_infill():
    """round 2: more gutted blocks in the empty plots (street-aligned, kept off the streets)."""
    pool = [(Z.SCB + "1", 800), (Z.SCB + "3", 1000), (Z.SCB + "6", 900), (Z.SCB + "8", 850), (Z.SCB + "10", 950),
            (Z.SCB + "12", 1050), (Z.SCB + "2", 300), (Z.SCB + "8", 850)]
    rng = random.Random(62)
    cands = [(u, v) for u in range(-8400, 8401, 400) for v in range(-4200, 4201, 400)]
    rng.shuffle(cands)
    placed = 0
    for bp, r in pool:
        for u, v in cands:
            if in_street(u, v, r * 0.55) or abs(u) > 8800 - r * 0.6 or abs(v) > 4600 - r * 0.6:
                continue
            x, y = Z.city_to_world(u, v)
            if free_spot(x, y, r * 0.85) and keep(x, y) > r * 0.6:
                name = bp.split("/")[-1].replace("BP_Scorch_building", "B")
                add("city", "bp", bp, "CityInfill", name, x, y, yaw=city_yaw(rng.choice((0, 90, 180, 270)) +
                    rng.uniform(-2, 2)), dz=-10.0, r=r)
                placed += 1
                break
    return placed


def shell(u, v, nu, nv, group="CityShell"):
    """a gutted one-storey shell: nu x nv bays of 2.1 m around a rectangle centred at (u, v) (city frame), ~25 %
    bays missing, a debris heap inside. Panels X runs along their side."""
    pieces = (["SM_Scorch_wall1", "SM_Scorch_wall2"] * 2 + ["SM_Scorch_window%d" % i for i in (1, 2, 5, 6)] +
              ["SM_Scorch_broken_wall%d" % i for i in (1, 2, 5, 6)])
    low = ["SM_Scorch_broken_wall3", "SM_Scorch_broken_wall7", "SM_Scorch_window4", "SM_Scorch_window8"]
    hu, hv = nu * 105.0, nv * 105.0
    if not free_spot(*Z.city_to_world(u, v), max(hu, hv) * 0.8):
        return 0
    n = 0
    sides = [((u - hu + 105.0 + 210.0 * k, v - hv), 0) for k in range(nu)] + \
            [((u - hu + 105.0 + 210.0 * k, v + hv), 0) for k in range(nu)] + \
            [((u - hu, v - hv + 105.0 + 210.0 * k), 90) for k in range(nv)] + \
            [((u + hu, v - hv + 105.0 + 210.0 * k), 90) for k in range(nv)]
    for (pu, pv), ang in sides:
        r = R.random()
        if r < 0.22:
            continue
        p = R.choice(low) if r < 0.4 else R.choice(pieces)
        x, y = Z.city_to_world(pu, pv)
        add("city", "mesh", SC + "WallWindow/" + p, group, p[9:], x, y, yaw=city_yaw(ang + R.choice((0, 180))),
            roll=R.uniform(-2, 2), sink=10.0, seat="vertex", r=105, solid=False)
        n += 1
    for k in range(R.randint(1, 2)):
        pu, pv = u + R.uniform(-hu * 0.5, hu * 0.5), v + R.uniform(-hv * 0.5, hv * 0.5)
        x, y = Z.city_to_world(pu, pv)
        path = SC + R.choice(("SM_Scorch_debris2", "SM_Scorch_debris3_2", "SM_Scorch_broken_concrete1"))
        add("city", "mesh", path, group, "Heap", x, y, yaw=R.uniform(0, 360), sink=15.0, seat="vertex",
            r=min(hu, hv) * 0.6, solid=False, collision=True)
    SOLID.append((*Z.city_to_world(u, v), max(hu, hv), "shell"))
    SHELLS.append((u, v, hu, hv))
    return n


def facades():
    """round 2: closed shells (gutted houses) in the gaps along the street fronts, not flat runs."""
    shells = [(-2700.0, -1800.0, 6, 3), (-650.0, -1900.0, 4, 4), (4200.0, -1800.0, 5, 3), (-3100.0, 1750.0, 5, 3),
              (-3700.0, 4100.0, 4, 3), (-100.0, 4000.0, 5, 3), (3500.0, 4100.0, 6, 3), (7700.0, 4000.0, 5, 3),
              (4900.0, 1000.0, 3, 4), (-5200.0, -1900.0, 4, 3), (8000.0, -1900.0, 4, 4), (-8300.0, 2900.0, 4, 3)]
    done = 0
    for u, v, nu, nv in shells:
        if shell(u, v, nu, nv):
            done += 1
    print("shells", done, "of", len(shells))


# ---------------------------------------------------------------------------- footprints + fenced lots (pass 7)
SHELLS = []
CR = random.Random(7071)        # own stream for footprints and lots
# whole-building extents in the actor frame (u min, u max, v min, v max) incl. the BP's child wall stacks, measured
# from mesh vertices in the editor 2026-12-09 (r6/city_feet.json)
CITY_FOOT = {"B1": (-354, 556, -572, 553), "B2": (-942, 867, -770, 729), "B3": (-538, 559, -694, 666),
             "B4": (-1067, 926, -1053, 925), "B5": (-1166, 915, -797, 699), "B6": (-1277, 1064, -824, 996),
             "B7": (-717, 809, -740, 765), "B8": (-467, 591, -562, 442), "B10": (-1222, 812, -780, 598),
             "B11": (-543, 580, -916, 901), "B12": (-576, 1018, -500, 764), "HighRise1": (-331, 331, -119, 119),
             "HighRise2": (-331, 331, -119, 119), "Construction": (-454, 448, -241, 241)}
TANKLAGER_FOOT = {"Silo": (-531, 536, -625, 448), "Silo2": (-182, 285, -182, 183), "OilTank1": (-204, 123, -133, 364),
                  "Container": (-396, 396, -129, 129), "ContainerBox1": (-160, 160, -160, 160)}
FOOTKIT = ENV + "Berlin/RuinKit/Footprints/SM_BerlinFoot_"
FOOT_MAT = ENV + "Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble_Foot"
# skirt meshes (Berlin "Schuttschuerze" footprints) and their bounds (x0, x1, y0, y1)
FOOT_MESH = {"SlabPlot_A": (-820, 723, -894, 996), "SlabPlot_B": (-848, 732, -906, 895),
             "StubHeap": (-834, 671, -847, 923), "Shell_A": (-823, 706, -910, 1022)}
# CPD 0-2 tint, 3 soot, 4 desaturation: sooty grey concrete rubble (the Berlin tints are brick-warm)
FOOT_CPD = ((0.78, 0.77, 0.76, 0.95, 0.60), (0.70, 0.70, 0.70, 1.00, 0.70), (0.84, 0.82, 0.80, 0.85, 0.55))
FENCES = {
    # kind: [(blueprint, length along its run, local run axis "x"/"y", centre offset along the run)]
    "concrete": [(DEA + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFenceLong", 1020.0, "y", 0.0),
                 (DEA + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFence", 340.0, "y", 0.0)],
    "wire": [(DEA + "Airport/BP_Airport_Dest_FenceWire", 376.0, "x", 6.0)],
    "garden": [(GW + "LowLong_A", 840.0, "x", 0.0), (GW + "Low_A", 440.0, "x", 0.0), (GW + "Low_B", 440.0, "x", 0.0)],
    "industrial": [(DEA + "Industrial/BP_Industrial_Dest_FenceWire", 365.0, "y", 7.5)],
}
LOTS = []           # (u0, u1, v0, v1) city frame
_CRATERS = Z.craters()


def world_to_city(x, y):
    a = math.radians(Z.CITY["yaw"])
    dx, dy = x - Z.CITY["x"], y - Z.CITY["y"]
    return dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)


def _city_rect(e, ext):
    """actor-frame extents -> city-frame rect (u0, u1, v0, v1); the city pieces are placed at city yaw + k*90."""
    k = int(round(((e["yaw"] - Z.CITY["yaw"]) % 360.0) / 90.0)) % 4
    u0, u1, v0, v1 = ext
    r = [(u0, u1, v0, v1), (-v1, -v0, u0, u1), (-u1, -u0, -v1, -v0), (v0, v1, -u1, -u0)][k]
    bu, bv = world_to_city(e["x"], e["y"])
    return (bu + r[0], bu + r[1], bv + r[2], bv + r[3])


def _city_key(e):
    n = e["path"].split("/")[-1]
    return n.replace("BP_Scorch_building", "B").replace("BP_Dest_PostApo_", "").replace("BP_Industrial_Dest_", "")


def skirt(rect, group, margin=180.0):
    """a Berlin footprint skirt stretched under a city-frame rect: the ruin stands in its own rubble."""
    name = CR.choice(list(FOOT_MESH))
    mx0, mx1, my0, my1 = FOOT_MESH[name]
    u0, u1, v0, v1 = rect
    flip = CR.choice((0.0, 180.0))
    sx = (u1 - u0 + 2 * margin) / (mx1 - mx0)
    sy = (v1 - v0 + 2 * margin) / (my1 - my0)
    mcx, mcy = (mx0 + mx1) / 2.0 * sx, (my0 + my1) / 2.0 * sy
    if flip:
        mcx, mcy = -mcx, -mcy
    cu, cv = (u0 + u1) / 2.0 - mcx, (v0 + v1) / 2.0 - mcy
    x, y = Z.city_to_world(cu, cv)
    pitch, roll = tilt(x, y, city_yaw(flip), f=1.0)      # the city pad blends into slopes at its edges
    e = add("foot", "mesh", FOOTKIT + name, group, "Foot" + name.split("_")[0], x, y, yaw=city_yaw(flip),
            pitch=pitch, roll=roll, seat="vertex", sink=6.0,
            scale=(round(sx, 3), round(sy, 3), round(CR.uniform(0.85, 1.0), 3)), collision=False, solid=False, r=50)
    e["material"] = FOOT_MAT
    e["cpd"] = list(CR.choice(FOOT_CPD))
    e["no_decals"] = True
    return e


def _rects_hit(u, v, rects, pad):
    return any(r[0] - pad < u < r[1] + pad and r[2] - pad < v < r[3] + pad for r in rects)


def _fence_ok(u, v, own, rects, pad):
    if in_street(u, v, 120.0) or abs(u) > Z.CITY["hx"] + 1500.0 or abs(v) > Z.CITY["hy"] + 1500.0:
        return False
    if _rects_hit(u, v, [r for r in rects if r is not own], pad) or _rects_hit(u, v, LOTS, 150.0):
        return False
    x, y = Z.city_to_world(u, v)
    if keep(x, y) < 100.0 or slope_deg(x, y) > 15.0:
        return False
    if any(math.hypot(x - cx, y - cy) < r * 1.15 for cx, cy, r, _d, _rim in _CRATERS):
        return False
    for sx, sy, sr, lab in SOLID:
        if sr <= 700.0 and math.hypot(x - sx, y - sy) < sr * 0.7 + 50.0:
            return False
    return True


def fence_lot(rect, kind, group, own, rects, pad=250.0, gate_side=None, min_keep=0.6):
    """fence a city-frame rect with one fence kind: pieces laid end to end along each side, a gate opening on
    gate_side (concrete: the gate BP, garden walls: two piers), pieces that would stand in a street, on another
    building or lot, or on rubble left out; some more missing (ruin). Returns the number of pieces or 0 when less
    than min_keep of the run survives."""
    u0, u1, v0, v1 = rect
    sides = {"s": ((u0, v0), (u1, v0)), "e": ((u1, v0), (u1, v1)), "n": ((u1, v1), (u0, v1)), "w": ((u0, v1), (u0, v0))}
    plan, total, kept = [], 0.0, 0.0
    for sname, (p, q) in sides.items():
        L = math.dist(p, q)
        du, dv = (q[0] - p[0]) / L, (q[1] - p[1]) / L
        gate = (L / 2.0 - 220.0, L / 2.0 + 220.0) if sname == gate_side else None
        t = 0.0
        while t < L - 150.0:
            if gate and gate[0] - 10.0 <= t < gate[1]:
                if t < gate[0]:
                    t = gate[0]
                plan.append(("gate", sname, p[0] + du * t, p[1] + dv * t, du, dv))
                t = gate[1]
                continue
            room = (gate[0] - t) if gate and t < gate[0] else (L - t)
            pieces = FENCES[kind]
            bp, plen, axis, off = next((pc for pc in pieces if pc[1] <= room + 60.0), pieces[-1])
            if plen > room + 60.0:
                t = (gate[1] if gate and t < gate[0] else L)
                continue
            mid = t + plen / 2.0
            cu, cv = p[0] + du * mid, p[1] + dv * mid
            samples = [(p[0] + du * (t + f * plen), p[1] + dv * (t + f * plen)) for f in (0.0, 0.25, 0.5, 0.75, 1.0)]
            if any(in_street(su, sv, 120.0) for su, sv in samples):
                t += plen           # a street front: the facade is the boundary there, no fence and no penalty
                continue
            total += plen
            ok = all(_fence_ok(su, sv, own, rects, pad) for su, sv in samples)
            if ok and CR.random() > 0.1:
                plan.append(("piece", bp, cu - du * off, cv - dv * off, du, dv, axis, plen))
                kept += plen
            t += plen
    if total <= 0.0 or kept / total < min_keep:
        return 0
    n = 0
    for item in plan:
        if item[0] == "gate":
            _, sname, gu, gv, du, dv = item
            phi = math.degrees(math.atan2(dv, du))
            if not all(_fence_ok(gu + du * f, gv + dv * f, own, rects, pad) for f in (0.0, 220.0, 440.0)):
                continue
            if kind == "concrete":
                x, y = Z.city_to_world(gu + du * 50.0, gv + dv * 50.0)
                add("lot", "bp", DEA + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFenceGate", group, "Gate", x, y,
                    yaw=city_yaw(phi - 90.0 + CR.choice((0.0, 8.0, -12.0))), seat="vertex", sink=4.0, r=60, solid=False)
            elif kind == "garden":
                for f in (0.0, 440.0):
                    x, y = Z.city_to_world(gu + du * f, gv + dv * f)
                    add("lot", "bp", GW + "Pier_Low", group, "Pier", x, y, yaw=city_yaw(phi), dz=-15.0, r=60, solid=False)
            continue
        _, bp, cu, cv, du, dv, axis, plen = item
        phi = math.degrees(math.atan2(dv, du))
        yaw = phi if axis == "x" else phi - 90.0
        x, y = Z.city_to_world(cu, cv)
        lean = CR.uniform(-6, 6) if kind in ("wire", "industrial") and CR.random() < 0.3 else CR.uniform(-1.5, 1.5)
        add("lot", "bp", bp, group, kind.capitalize() + "Fence", x, y, yaw=city_yaw(yaw + CR.choice((0.0, 180.0))),
            roll=lean if axis == "x" else 0.0, pitch=lean if axis == "y" else 0.0, seat="vertex", sink=4.0,
            dz=-15.0 if kind == "garden" else 0.0, r=60, solid=False)
        for f in (0.0, 0.5, 1.0):
            SOLID.append((*Z.city_to_world(cu - du * plen * (0.5 - f), cv - dv * plen * (0.5 - f)), 60.0, "lotfence"))
        n += 1
    LOTS.append(rect)
    return n


def city_feet_and_lots():
    """pass 7 (owner, 2026-12-09): every scorch building and gutted shell stands on a footprint skirt; the buildings
    get fenced lots in three fence kinds (concrete panels with a gate, wire mesh, low garden walls), the Tanklager a
    tall industrial wire compound."""
    blds = [e for e in ACT if e["kind"] == "city" and e["label"].split("_")[1] in ("City", "CityInfill")
            and _city_key(e) in CITY_FOOT]
    rects = [_city_rect(e, CITY_FOOT[_city_key(e)]) for e in blds]
    for u, v, hu, hv in SHELLS:
        rects.append((u - hu, u + hu, v - hv, v + hv))
    feet = 0
    for k, rect in enumerate(rects):
        skirt(rect, "CityFoot", margin=180.0 if k < len(blds) else 140.0)
        feet += 1
    # the Tanklager compound
    tl = [e for e in ACT if e["label"].startswith("R6_Tanklager_") and _city_key(e) in TANKLAGER_FOOT]
    tr = [_city_rect(e, TANKLAGER_FOOT[_city_key(e)]) for e in tl]
    stats = {"feet": feet, "lots": 0, "pieces": 0, "none": []}
    # the Tanklager pieces are strung along the west end across both streets: one yard per cluster (gap < 15 m)
    clusters = []
    for r in sorted(tr, key=lambda r: r[2]):
        if clusters and r[2] - clusters[-1][3] < 1500.0:
            c = clusters[-1]
            clusters[-1] = (min(c[0], r[0]), max(c[1], r[1]), min(c[2], r[2]), max(c[3], r[3]))
        else:
            clusters.append(r)
    stats["tanklager"] = []
    for c in clusters:
        n = 0
        for m in (600.0, 450.0, 300.0):
            n = fence_lot((c[0] - m, c[1] + m, c[2] - m, c[3] + m), "industrial", "CityLotTanklager", c, rects,
                          pad=200.0, gate_side="e", min_keep=0.4)
            if n:
                break
        stats["tanklager"].append(n)
    kinds = ["concrete", "wire", "garden"]
    order = list(range(len(blds)))
    CR.shuffle(order)
    for i in order:
        e, rect = blds[i], rects[i]
        kind = kinds[i % 3]
        bu, bv = (rect[0] + rect[1]) / 2.0, (rect[2] + rect[3]) / 2.0
        # the gate faces the nearest street; the yard opens away from it
        dav = Z.AVENUE_V - bv
        dsv = Z.SIDE_V - bv
        dv = dav if abs(dav) < abs(dsv) else dsv
        du = min((cu - bu for cu in Z.CROSS_U), key=abs)
        if abs(du) < abs(dv):
            gate = "e" if du > 0 else "w"
            yard = "w" if du > 0 else "e"
        else:
            gate = "n" if dv > 0 else "s"
            yard = "s" if dv > 0 else "n"
        done = 0
        for depth, m, keep_min in ((1000.0, 400.0, 0.65), (600.0, 300.0, 0.65), (300.0, 250.0, 0.6),
                                   (0.0, 250.0, 0.55), (0.0, 250.0, 0.45), (0.0, 250.0, 0.3)):
            u0, u1, v0, v1 = rect[0] - m, rect[1] + m, rect[2] - m, rect[3] + m
            if yard == "w":
                u0 -= depth
            elif yard == "e":
                u1 += depth
            elif yard == "s":
                v0 -= depth
            else:
                v1 += depth
            done = fence_lot((u0, u1, v0, v1), kind, "CityLot" + kind.capitalize(), rect, rects, gate_side=gate,
                             min_keep=keep_min)
            if done:
                break
        if done:
            stats["lots"] += 1
            stats["pieces"] += done
        else:
            stats["none"].append(e["label"])
    print("city feet + lots", stats)


# ---------------------------------------------------------------------------- footprint decals (pass 8)
# M_RTS_FootprintDecal atlases (Source/Tools/FieldMaps/footdecals/foot_atlas.py): every ruin stands on a plot slab with
# a kerb lip, soot along its wall bases and grit at its corners; the fenced lots get kerb outlines and paved yards;
# gutted shells stand on a floor-plan trace (footings under the walls, so missing bays still read); a few empty plots
# show the trace of a building that is gone; broken burnt slabs in yards.
FD = "/Game/RTS_Survival/Materials/Decals/Footprint/MI_RTS_FootprintDecal_"
FDM = {"slab": FD + "A0_FoundationSlab", "kerb": FD + "A1_KerbStrip", "corner": FD + "A2_KerbCorner",
       "yard": FD + "A3_PavedYard", "soot": FD + "B0_WallBaseSoot", "trace": FD + "B1_FloorPlanTrace",
       "broken": FD + "B2_BrokenBurntSlab", "apron": FD + "B3_GritApron"}
FDSORT = {"yard": 1, "slab": 2, "trace": 2, "kerb": 3, "corner": 4, "broken": 5, "soot": 6, "apron": 7}
FDR = random.Random(8081)       # own stream: the rest of the map is not reshuffled
SIDES = {"s": (0.0, -1.0), "n": (0.0, 1.0), "w": (-1.0, 0.0), "e": (1.0, 0.0)}


def fdecal(key, cu, cv, right_deg, su, sv, mirror=None, g=None, a=1.0):
    """one footprint decal in the city frame: image right along city angle right_deg (image down = right + 90),
    su x sv cm (along image right x along image down)."""
    if mirror is None:
        mirror = key in ("slab", "yard", "trace", "broken", "kerb", "soot") and FDR.random() < 0.5
    x, y = Z.city_to_world(cu, cv)
    FDEC.append({"key": key, "mat": FDM[key], "x": round(x, 1), "y": round(y, 1), "yaw": round(city_yaw(right_deg) % 360, 2),
                 "su": round(su), "sv": round(sv), "sort": FDSORT[key], "mirror": bool(mirror),
                 "g": round(FDR.uniform(0.45, 1.0) if g is None else g, 2), "a": round(a, 2)})


def _right_of(d):
    """image right for image down = d (down = right rotated +90)."""
    return (d[1], -d[0])


def _ang(d):
    return math.degrees(math.atan2(d[1], d[0]))


def _fd_rect(key, rect, inset, max_aspect=1.5, rot=None):
    """a cell whose content spans [inset, 1 - inset] stretched over a city rect, at a random quarter turn."""
    u0, u1, v0, v1 = rect
    W, H = (u1 - u0) / (1 - 2 * inset), (v1 - v0) / (1 - 2 * inset)
    k = FDR.randrange(4) if rot is None else rot
    su, sv = (W, H) if k % 2 == 0 else (H, W)
    if max(su, sv) / min(su, sv) > max_aspect:
        if su < sv:
            su = sv / max_aspect
        else:
            sv = su / max_aspect
    fdecal(key, (u0 + u1) / 2.0, (v0 + v1) / 2.0, 90.0 * k, su, sv)


def _side_line(rect, side):
    u0, u1, v0, v1 = rect
    return {"s": ((u0, v0), (u1, v0)), "n": ((u0, v1), (u1, v1)), "w": ((u0, v0), (u0, v1)),
            "e": ((u1, v0), (u1, v1))}[side]


def _strip(key, rect, side, nominal, line_v, piece_max, skip=None, lo=0.75, hi=1.3):
    """strip cells laid end to end along one side of a city rect, image top towards the inside. line_v = where the
    strip's line (kerb lip / wall line) lies in the cell, from the top."""
    d = SIDES[side]
    (pu, pv), (qu, qv) = _side_line(rect, side)
    L = math.hypot(qu - pu, qv - pv)
    if L < 200.0:
        return 0
    n = max(1, int(math.ceil(L / piece_max)))
    seg = L / n
    tu, tv = (qu - pu) / L, (qv - pv) / L
    right = _right_of(d)
    n_ok = 0
    for k in range(n):
        t = seg * (k + 0.5)
        su = seg + 60.0
        sv = min(max(su, nominal * lo), nominal * hi)
        off = (0.5 - line_v) * sv
        cu, cv = pu + tu * t + d[0] * off, pv + tv * t + d[1] * off
        if skip and skip(pu + tu * t, pv + tv * t):
            continue
        fdecal(key, cu, cv, _ang(right), su, sv)
        n_ok += 1
    return n_ok


def _corner(key, cu, cv, d1, d2, size, at):
    """a corner cell: its top-left corner region faces the inside; d1, d2 = the two outward directions. at = where
    the corner point lies in the cell from the top-left (fraction)."""
    # image right and down both point outward: right = one of d1/d2, down = right + 90
    for right, down in ((d1, d2), (d2, d1)):
        if abs(_right_of(down)[0] - right[0]) < 1e-6 and abs(_right_of(down)[1] - right[1]) < 1e-6:
            off = (0.5 - at) * size
            fdecal(key, cu + (right[0] + down[0]) * off, cv + (right[1] + down[1]) * off, _ang(right), size, size,
                   mirror=False)
            return True
    return False


def _clamp_out_of_streets(rect):
    """moves each side of a lot inward until its line is out of the streets (the kerb runs at the street edge)."""
    u0, u1, v0, v1 = rect
    for _ in range(40):
        moved = False
        if in_street((u0 + u1) / 2.0, v0) and v1 - v0 > 600.0:
            v0 += 50.0; moved = True
        if in_street((u0 + u1) / 2.0, v1) and v1 - v0 > 600.0:
            v1 -= 50.0; moved = True
        if in_street(u0, (v0 + v1) / 2.0) and u1 - u0 > 600.0:
            u0 += 50.0; moved = True
        if in_street(u1, (v0 + v1) / 2.0) and u1 - u0 > 600.0:
            u1 -= 50.0; moved = True
        if not moved:
            break
    return (u0, u1, v0, v1)


def city_footprint_decals():
    """pass 8 (owner, 2026-12-09): decals that establish the ruins' footprints (see the FD comment above)."""
    blds = [e for e in ACT if e["kind"] == "city" and e["label"].split("_")[1] in ("City", "CityInfill")
            and _city_key(e) in CITY_FOOT]
    brects = [_city_rect(e, CITY_FOOT[_city_key(e)]) for e in blds]
    tl = [e for e in ACT if e["label"].startswith("R6_Tanklager_") and _city_key(e) in TANKLAGER_FOOT]
    trects = [_city_rect(e, TANKLAGER_FOOT[_city_key(e)]) for e in tl]
    srects = [(u - hu, u + hu, v - hv, v + hv) for u, v, hu, hv in SHELLS]
    allr = brects + trects + srects
    st = {k: 0 for k in FDM}

    def bump(k, n=1):
        st[k] += n

    M = 330.0       # slab margin past the walls (skirt margin 180 + the lip outside the rubble)
    for r in brects + trects:
        sr = (r[0] - M, r[1] + M, r[2] - M, r[3] + M)
        _fd_rect("slab", sr, 0.075)
        bump("slab")
        # soot along two or three wall bases
        sides = list(SIDES)
        FDR.shuffle(sides)
        # the soot starts at the skirt edge (the skirt takes no decals and covers the first 1.8 m)
        so = 150.0
        for side in sides[:FDR.choice((2, 3, 3))]:
            bump("soot", _strip("soot", (r[0] - so, r[1] + so, r[2] - so, r[3] + so), side, 1000.0, 0.30, 1150.0))
        # grit aprons at two slab corners, spreading outward
        cs = [("s", "w"), ("s", "e"), ("n", "w"), ("n", "e")]
        FDR.shuffle(cs)
        for a, b in cs[:2]:
            cu = sr[0] if "w" in (a, b) else sr[1]
            cv = sr[2] if "s" in (a, b) else sr[3]
            size = FDR.uniform(600.0, 900.0)
            if not in_street(cu, cv, 0.0):
                bump("apron", _corner("apron", cu, cv, SIDES[a], SIDES[b], size, 0.12))
    for r in srects:
        # the footings run under the shell walls: missing bays still show the line
        g = 25.0
        _fd_rect("trace", (r[0] - g, r[1] + g, r[2] - g, r[3] + g), 0.11, max_aspect=2.2)
        bump("trace")
        sides = list(SIDES)
        FDR.shuffle(sides)
        for side in sides[:2]:
            bump("soot", _strip("soot", (r[0] - 110.0, r[1] + 110.0, r[2] - 110.0, r[3] + 110.0), side, 900.0, 0.30,
                                1050.0))
    # lots: kerb outline at the street edge, corners, a paved yard
    for lot in LOTS:
        lr = _clamp_out_of_streets(lot)

        def skip(u, v):
            return in_street(u, v, 0.0) or _rects_hit(u, v, allr, 150.0)
        for side in SIDES:
            bump("kerb", _strip("kerb", lr, side, 1200.0, 0.44, 1100.0, skip=skip))
        for a, b in (("s", "w"), ("s", "e"), ("n", "w"), ("n", "e")):
            cu = lr[0] if "w" in (a, b) else lr[1]
            cv = lr[2] if "s" in (a, b) else lr[3]
            if not in_street(cu, cv, 0.0):
                bump("corner", _corner("corner", cu, cv, SIDES[a], SIDES[b], 800.0, 0.44))
        # yard: the biggest band of the lot that is not under a slab
        inner = [r for r in allr if lr[0] < (r[0] + r[1]) / 2 < lr[1] and lr[2] < (r[2] + r[3]) / 2 < lr[3]]
        if inner:
            b0 = (min(r[0] for r in inner) - M, max(r[1] for r in inner) + M,
                  min(r[2] for r in inner) - M, max(r[3] for r in inner) + M)
            bands = [(lr[0], b0[0], lr[2], lr[3]), (b0[1], lr[1], lr[2], lr[3]),
                     (lr[0], lr[1], lr[2], b0[2]), (lr[0], lr[1], b0[3], lr[3])]
            bands = [b for b in bands if b[1] - b[0] > 350.0 and b[3] - b[2] > 350.0]
            if bands:
                b = max(bands, key=lambda b: (b[1] - b[0]) * (b[3] - b[2]))
                W, H = b[1] - b[0], b[3] - b[2]
                n = max(1, int(math.ceil(max(W, H) / min(W, H) / 1.4)))
                for k in range(n):
                    if W >= H:
                        pr = (b[0] + W * k / n, b[0] + W * (k + 1) / n, b[2], b[3])
                    else:
                        pr = (b[0], b[1], b[2] + H * k / n, b[2] + H * (k + 1) / n)
                    _fd_rect("yard", pr, 0.06)
                    bump("yard")
                if FDR.random() < 0.6:
                    cu, cv = FDR.uniform(b[0], b[1]), FDR.uniform(b[2], b[3])
                    fdecal("broken", cu, cv, FDR.choice((0, 90, 180, 270)) + FDR.uniform(-8, 8),
                           *([FDR.uniform(550.0, 800.0)] * 2))
                    bump("broken")
    # empty plots: traces of buildings that are gone, broken burnt slabs
    cands = [(u, v) for u in range(-8600, 8601, 300) for v in range(-4400, 4401, 300)]
    FDR.shuffle(cands)
    taken = []
    for key, want in (("trace", 7), ("broken", 9)):
        got = 0
        for u, v in cands:
            if got >= want:
                break
            if key == "trace":
                hu, hv = FDR.uniform(330.0, 560.0), FDR.uniform(300.0, 480.0)
            else:
                hu = hv = 380.0
            pts = [(u + hu * fu, v + hv * fv) for fu in (-1, 0, 1) for fv in (-1, 0, 1)]
            if any(in_street(pu, pv, 60.0) or _rects_hit(pu, pv, allr + LOTS + taken, 120.0) for pu, pv in pts):
                continue
            x, y = Z.city_to_world(u, v)
            rad = max(hu, hv)
            if not free_spot(x, y, rad * 0.6) or keep(x, y) < rad or slope_deg(x, y) > 8.0:
                continue
            if any(math.hypot(x - cx, y - cy) < cr + rad * 0.5 for cx, cy, cr, _d, _rim in _CRATERS):
                continue
            if key == "trace":
                _fd_rect("trace", (u - hu, u + hu, v - hv, v + hv), 0.10, max_aspect=1.6)
                # rubble lumps of the vanished walls: two small concrete heaps on the footing line
                for _ in range(FDR.randint(1, 2)):
                    side = FDR.choice(list(SIDES))
                    (pu, pv), (qu, qv) = _side_line((u - hu, u + hu, v - hv, v + hv), side)
                    f = FDR.uniform(0.2, 0.8)
                    hx, hy = Z.city_to_world(pu + (qu - pu) * f, pv + (qv - pv) * f)
                    add("city", "mesh", SC + FDR.choice(("SM_Scorch_concrete_piece1", "SM_Scorch_concrete_piece2",
                                                         "SM_Scorch_broken_concrete2")),
                        "CityTrace", "Lump", hx, hy, yaw=FDR.uniform(0, 360), sink=8.0, seat="vertex", r=90,
                        solid=False, collision=False)
                taken.append((u - hu - 200, u + hu + 200, v - hv - 200, v + hv + 200))
            else:
                s_ = FDR.uniform(600.0, 900.0)
                fdecal("broken", u, v, FDR.choice((0, 90, 180, 270)) + FDR.uniform(-10, 10), s_, s_)
                taken.append((u - s_ / 2, u + s_ / 2, v - s_ / 2, v + s_ / 2))
            st[key] += 1
            got += 1
    print("footprint decals", len(FDEC), st)


# ================================================================================================ villages
def villages():
    houses = Z.houses()
    for h in houses:
        r = Z.HOUSE_R[h["name"]][0]
        add("house", "bp", h["bp"], h["village"], h["name"], h["x"], h["y"], yaw=h["yaw"], dz=-8.0, r=r)
    for v in Z.VILLAGES:
        vid, cx, cy = v["id"], v["x"], v["y"]
        own = [h for h in houses if h["village"] == vid]
        # round 6 (owner, 2026-12-09): fenced gardens instead of the L-shaped stone wall bits
        for h in own:
            garden(h, cx, cy, houses)
        # well, wreck, trees, bushes
        if vid in ("Duenendorf", "Westweiler", "Sandhof"):
            x, y = cx + R.uniform(-500, 500), cy + R.uniform(-500, 500)
            for _ in range(30):
                if free_spot(x, y, 300):
                    break
                x, y = cx + R.uniform(-1500, 1500), cy + R.uniform(-1500, 1500)
            add("prop", "bp", ENV + "Prypyat/Village/Blueprints/BP_PolesieSweepWell", vid, "Well", x, y,
                yaw=R.uniform(0, 360), dz=-5.0, r=250)
        car = {"Duenendorf": "Pickup", "Oasenweiler": "Sedan", "Westweiler": "PanelVan", "Sandhof": None}[vid]
        if car:
            for _ in range(40):
                a = R.uniform(0, 2 * math.pi)
                x, y = cx + v["r"] * 0.55 * math.cos(a), cy + v["r"] * 0.55 * math.sin(a)
                if free_spot(x, y, 320):
                    add("prop", "bp", CARS + car, vid, "Car" + car, x, y, yaw=R.uniform(0, 360), sink=12.0,
                        seat="vertex", pitch=R.uniform(-3, 3), roll=R.uniform(-4, 4), r=300)
                    break
        if vid in ("Sandhof", "Oasenweiler"):
            tr = "S65" if vid == "Sandhof" else "STZ1"
            for _ in range(40):
                a = R.uniform(0, 2 * math.pi)
                x, y = cx + v["r"] * 0.7 * math.cos(a), cy + v["r"] * 0.7 * math.sin(a)
                if free_spot(x, y, 260):
                    add("prop", "bp", DEA + "NaturalCover/Tractors/BP_Cover_Tractor_" + tr, vid, "Tractor" + tr, x, y,
                        yaw=R.uniform(0, 360), sink=10.0, seat="vertex", r=240)
                    break
        for k in range(3 if v["r"] > 3000 else 2):
            for _ in range(40):
                a = R.uniform(0, 2 * math.pi)
                d = R.uniform(0.5, 1.15) * v["r"]
                x, y = cx + d * math.cos(a), cy + d * math.sin(a)
                if free_spot(x, y, 350) and keep(x, y) > 300:
                    add("tree", "bp", R.choice((DEADTREE, DEADTREE, WILLOW)), vid, "DeadTree", x, y,
                        yaw=R.uniform(0, 360), seat="vertex", sink=15.0, r=250)
                    break
        bushes(cx, cy, v["r"] * 1.25, 10 if v["r"] > 3000 else 6, vid)
        # round 4: clutter by the doors
        # (round 5: the TracksSandy lane decals read as doughnut swirls from above; dropped)
        clutter = [(ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_30_BarrelAndCrates", "BarrelsCrates", 160),
                   (ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_32_HandCart", "HandCart", 170),
                   (DEA + "Airport/BP_Airport_Dest_BarrelStack", "BarrelStack", 150),
                   (DEA + "Airport/BP_Airport_Dest_CrateStack02", "CrateStack", 160)]
        for k, h in enumerate(own[:4]):
            path, name, r = clutter[k % len(clutter)]
            for _ in range(30):
                a = R.uniform(0, 2 * math.pi)
                d = Z.HOUSE_R[h["name"]][0] * 0.8 + R.uniform(150, 400)
                x, y = h["x"] + d * math.cos(a), h["y"] + d * math.sin(a)
                if free_spot(x, y, r) and keep(x, y) > 200 and slope_deg(x, y) < 15:
                    add("prop", "bp", path, vid, name, x, y, yaw=R.uniform(0, 360), seat="vertex", sink=5.0, r=r)
                    break
        # craters in the village (sandy decals)
        decal(DEC_DIRT + "MI_Decal_Crater_Dirt_0%d_Sandy" % R.randint(1, 6), cx + R.uniform(-1500, 1500),
              cy + R.uniform(-1500, 1500), R.uniform(450, 700), "village_crater")


# ---------------------------------------------------------------------------------------------- fenced gardens
FENCE = ENV + "CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence"
FENCE_STEP = 255.0          # SM_FarmFence_Piece is 2.55 m long: one spline point per piece
# wall footprint of each sanded house in its own frame (u min, u max, v min, v max): the "House" mesh component,
# measured from its vertices in the editor (2026-12-09). The "Sand" skirt around it (up to 42 x 32 m and 5.6 m high on
# Wehe) is left out: fences may cross a neighbour's skirt; the editor rides them over it and buries pieces in it.
HOUSE_FOOT = {"Kakteenhaus": (-589, 589, -463, 494), "Mauergarten": (-557, 557, -407, 407),
              "Wehe": (-589, 589, -463, 463), "Gerippe": (-570, 570, -445, 445),
              "Schieflage": (-967, 561, -447, 866), "Sattelbruch": (-589, 589, -463, 463)}
G = random.Random(6061)         # own stream: garden tweaks do not reshuffle the rest of the map
GARDENS = []                # (centre x, y, half u, half v, yaw) of every garden rect already fenced


def _frame(h):
    a = math.radians(h["yaw"])
    return math.cos(a), math.sin(a), -math.sin(a), math.cos(a)


def _local(h, x, y):
    ux, uy, vx, vy = _frame(h)
    dx, dy = x - h["x"], y - h["y"]
    return dx * ux + dy * uy, dx * vx + dy * vy


def _in_house(h, x, y, pad):
    u, v = _local(h, x, y)
    u0, u1, v0, v1 = HOUSE_FOOT[h["name"]]
    return u0 - pad < u < u1 + pad and v0 - pad < v < v1 + pad


def _in_garden(x, y, pad):
    for gx, gy, hu, hv, yaw in GARDENS:
        a = math.radians(yaw)
        dx, dy = x - gx, y - gy
        u = dx * math.cos(a) + dy * math.sin(a)
        v = -dx * math.sin(a) + dy * math.cos(a)
        if abs(u) < hu + pad and abs(v) < hv + pad:
            return True
    return False


def _seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / max(1e-6, dx * dx + dy * dy)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


_TRACKS = None


def _near_track(x, y, d):
    global _TRACKS
    if _TRACKS is None:
        _TRACKS = [t["pts"] for t in Z.tracks()]
    for pts in _TRACKS:
        for a, b in zip(pts, pts[1:]):
            if _seg_dist(x, y, a[0], a[1], b[0], b[1]) < d:
                return True
    return False


def _near_poi(x, y, d=1600.0):
    return any(math.hypot(x - px, y - py) < d for px, py in Z.POIS.values())


def _densify(path):
    pts = []
    for p, q in zip(path, path[1:]):
        n = max(1, int(math.ceil(math.dist(p, q) / FENCE_STEP)))
        for k in range(n):
            t = k / n
            pts.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    pts.append(path[-1])
    return pts


def garden(h, cx, cy, houses):
    """a back garden on the house side facing away from the village centre: a fence U from one house wall out and
    around to the other wall (flush with the house), a gate in the far side between two stone piers, sometimes one
    piece missing. Falls back to the other sides / shallower gardens when the fence would cut another house, an
    earlier garden, a track, a keep-out or a steep slope."""
    if h["name"] == "Mauergarten":          # this ruin brings its own walled garden
        return False
    u0, u1, v0, v1 = HOUSE_FOOT[h["name"]]
    ux, uy, vx, vy = _frame(h)
    out_x, out_y = h["x"] - cx, h["y"] - cy
    sides = []          # (score, normal axis, sign)
    for axis, sign in (("u", 1), ("u", -1), ("v", 1), ("v", -1)):
        nx, ny = (ux, uy) if axis == "u" else (vx, vy)
        sides.append((sign * (nx * out_x + ny * out_y) + G.uniform(0, 300), axis, sign))
    sides.sort(reverse=True)
    others = [o for o in houses if o is not h]

    def to_world(axis, sign, p, q):
        lu, lv = (sign * p, q) if axis == "u" else (q, sign * p)
        return h["x"] + lu * ux + lv * vx, h["y"] + lu * uy + lv * vy

    for partial, depth in [(0, d) for d in (1600.0, 1400.0, 1150.0, 900.0, 700.0, 500.0)] +                           [(1, d) for d in (1150.0, 900.0, 700.0, 500.0)] + [(2, d) for d in (900.0, 700.0, 500.0, 350.0)]:
        for _, axis, sign in sides:
            if axis == "u":
                w = u1 if sign > 0 else -u0
                q0, q1 = v0, v1
            else:
                w = v1 if sign > 0 else -v0
                q0, q1 = u0, u1
            for m in (350.0, 250.0, 150.0):
                loc = [(w - 80.0, q0 + 40.0), (w - 80.0, q0 - m), (w + depth, q0 - m), (w + depth, q1 + m),
                       (w - 80.0, q1 + m), (w - 80.0, q1 - 40.0)]
                path = [to_world(axis, sign, p, q) for p, q in loc]
                pts = _densify(path)
                bad = set()
                for k, (a, b) in enumerate(zip(pts, pts[1:])):
                    for t in (0.0, 0.25, 0.5, 0.75, 1.0):
                        x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                        if (any(_in_house(o, x, y, 250.0) for o in others) or _in_garden(x, y, 120.0)
                                or keep(x, y) < 150 or slope_deg(x, y) > 20 or _near_track(x, y, 250.0)
                                or _near_poi(x, y)):
                            bad.add(k)
                            break
                # second pass for the boxed-in centre houses: a broken fence, the pieces that would cut a neighbour
                # or a track left out (at least 2/3 of it and 6 pieces standing)
                lim = {0: 0.0, 1: 1.0 / 3.0, 2: 0.5}[partial]
                if bad and (len(bad) > (len(pts) - 1) * lim or len(pts) - 1 - len(bad) < 5):
                    continue
                # gate: the pieces of the far side within 2.1 m of its middle; one more random piece missing (50 %)
                gm = to_world(axis, sign, w + depth, (q0 + q1) / 2.0)
                segs = list(zip(pts, pts[1:]))
                drop = set(k for k, (a, b) in enumerate(segs)
                           if math.hypot((a[0] + b[0]) / 2 - gm[0], (a[1] + b[1]) / 2 - gm[1]) < 210.0)
                if not drop or drop & bad:
                    continue
                gate = set(drop)
                drop |= bad
                if not bad and G.random() < 0.5:
                    cand = [k for k in range(2, len(segs) - 2) if k not in drop and k - 1 not in drop and k + 1 not in drop]
                    if cand:
                        drop.add(G.choice(cand))
                runs, cur = [], []
                for k, (a, b) in enumerate(segs):
                    if k in drop:
                        if cur:
                            runs.append(cur)
                        cur = []
                        continue
                    if not cur:
                        cur = [a]
                    cur.append(b)
                if cur:
                    runs.append(cur)
                for run in runs:
                    e = add("fence", "spline", FENCE, h["village"], "Fence" + h["name"], run[0][0], run[0][1],
                            dz=-10.0, r=90.0, solid=False)
                    e["pts"] = [[round(x, 1), round(y, 1)] for x, y in run]
                    for x, y in run:
                        SOLID.append((x, y, 90.0, e["label"]))
                # stone piers either side of the gate
                gk = sorted(gate)
                fyaw = math.degrees(math.atan2(segs[gk[0]][1][1] - segs[gk[0]][0][1], segs[gk[0]][1][0] - segs[gk[0]][0][0]))
                for x, y in (segs[gk[0]][0], segs[gk[-1]][1]):
                    add("prop", "bp", GW + "Pier_Low", h["village"], "GatePier", x, y, yaw=fyaw, dz=-20.0,
                        r=60.0, solid=False)
                c = to_world(axis, sign, w + depth / 2.0, (q0 + q1) / 2.0)
                hu, hv = (depth / 2.0 + 40.0, (q1 - q0) / 2.0 + m)
                gyaw = h["yaw"] if axis == "u" else h["yaw"] + 90.0
                GARDENS.append((c[0], c[1], hu, hv, gyaw))
                # the house footprint itself counts as taken for later gardens too
                GARDENS.append((h["x"] + (u0 + u1) / 2 * ux + (v0 + v1) / 2 * vx,
                                h["y"] + (u0 + u1) / 2 * uy + (v0 + v1) / 2 * vy, (u1 - u0) / 2, (v1 - v0) / 2, h["yaw"]))
                garden_contents(h, lambda p, q: to_world(axis, sign, p, q), w, depth, q0, q1)
                print("garden", h["id"], axis, sign, "depth", depth, "margin", m, "partial", len(bad), "runs", len(runs), "pieces",
                      sum(len(r) - 1 for r in runs))
                return True
    return property_lines(h, others, to_world, u0, u1, v0, v1)


def garden_contents(h, tw, w, depth, q0, q1):
    """what is left of the garden: a dead tree or a saguaro, two or three cactus bushes, sometimes a barrel/cart.
    Kept 3.5 m off the house wall (its sand skirt) and 1.5 m off the fence."""
    vid = h["village"]

    def spot(r):
        for _ in range(40):
            p = G.uniform(w + 350.0, w + depth - 150.0)
            q = G.uniform(q0 + 80.0, q1 - 80.0)
            x, y = tw(p, q)
            if free_spot(x, y, r) and slope_deg(x, y) < 20:
                return x, y
        return None

    s = spot(260.0)
    if s:
        if G.random() < 0.55:
            add("tree", "bp", G.choice((DEADTREE, WILLOW)), vid, "GardenTree", s[0], s[1], yaw=G.uniform(0, 360),
                seat="vertex", sink=15.0, r=220.0)
        else:
            sc = G.uniform(1.8, 2.3)
            add("cactus", "bp", CACTUS, vid, "GardenSaguaro", s[0], s[1], yaw=G.uniform(0, 360), seat="vertex",
                sink=25.0, scale=(sc, sc, sc), pitch=G.uniform(-3, 3), roll=G.uniform(-3, 3), r=170.0)
    for _ in range(G.randint(2, 3)):
        s = spot(120.0)
        if s:
            size = G.choice(("Small", "Medium", "Medium"))
            add("cactus", "bp", BUSH % (size, G.choice(("Green", "Blue")), G.randint(1, 3)), vid, "GardenBush" + size,
                s[0], s[1], yaw=G.uniform(0, 360), seat="vertex", sink=6.0, r={"Small": 100, "Medium": 140}[size])
    if G.random() < 0.4:
        path, name = G.choice(((DEA + "Airport/BP_Airport_Dest_BarrelStack", "GardenBarrels"),
                               (ENV + "Berlin/Furniture/Blueprints/BP_BerlinFurn_32_HandCart", "GardenCart")))
        s = spot(170.0)
        if s:
            add("prop", "bp", path, vid, name, s[0], s[1], yaw=G.uniform(0, 360), seat="vertex", sink=5.0, r=160.0)


def property_lines(h, others, to_world, u0, u1, v0, v1):
    """boxed-in centre houses (neighbours 3-8 m away on every side): straight fences halfway across the gaps to the
    neighbours, parallel to the walls, one piece left out in the middle as a walk-through. Up to 3 sides."""
    done = []
    for axis, sign in (("u", 1), ("u", -1), ("v", 1), ("v", -1)):
        if axis == "u":
            w = u1 if sign > 0 else -u0
            q0, q1 = v0, v1
        else:
            w = v1 if sign > 0 else -v0
            q0, q1 = u0, u1
        gap = None
        for step in range(2, 45):
            p = w + step * 20.0
            if any(_in_house(o, *to_world(axis, sign, p, q), 0.0) for o in others
                   for q in [q0 + (q1 - q0) * k / 10.0 for k in range(11)]):
                gap = p - w
                break
        if gap is None or gap < 200.0:
            continue
        pl = w + gap / 2.0
        pts = _densify([to_world(axis, sign, pl, q0 - 150.0), to_world(axis, sign, pl, q1 + 150.0)])
        segs = list(zip(pts, pts[1:]))
        bad = set()
        for k, (a, b) in enumerate(segs):
            for t in (0.0, 0.25, 0.5, 0.75, 1.0):
                x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                if (any(_in_house(o, x, y, 40.0) for o in others) or _in_garden(x, y, 60.0) or keep(x, y) < 150
                        or slope_deg(x, y) > 20 or _near_track(x, y, 200.0) or _near_poi(x, y)):
                    bad.add(k)
                    break
        bad.add(len(segs) // 2)         # walk-through
        if len(segs) - len(bad) < 3:
            continue
        done.append((len(segs) - len(bad), axis, sign, segs, bad))
    done.sort(key=lambda d: -d[0])
    for n, axis, sign, segs, bad in done[:3]:
        runs, cur = [], []
        for k, (a, b) in enumerate(segs):
            if k in bad:
                if len(cur) >= 2:
                    runs.append(cur)
                cur = []
                continue
            if not cur:
                cur = [a]
            cur.append(b)
        if len(cur) >= 2:
            runs.append(cur)
        for run in runs:
            e = add("fence", "spline", FENCE, h["village"], "Fence" + h["name"], run[0][0], run[0][1],
                    dz=-10.0, r=90.0, solid=False)
            e["pts"] = [[round(x, 1), round(y, 1)] for x, y in run]
            for x, y in run:
                SOLID.append((x, y, 90.0, e["label"]))
        print("garden", h["id"], "property line", axis, sign, "pieces", sum(len(r) - 1 for r in runs))
    if not done:
        print("garden", h["id"], "NO FIT")
    return bool(done)


def bushes(cx, cy, rad, n, group):
    for _ in range(n):
        for _ in range(40):
            a = R.uniform(0, 2 * math.pi)
            d = rad * math.sqrt(R.uniform(0.15, 1.0))
            x, y = cx + d * math.cos(a), cy + d * math.sin(a)
            if free_spot(x, y, 180) and keep(x, y) > 200 and slope_deg(x, y) < 28:
                size = R.choice(("Small", "Medium", "Medium", "Large"))
                path = BUSH % (size, R.choice(("Green", "Blue")), R.randint(1, 3))
                add("cactus", "bp", path, group, "Bush" + size, x, y, yaw=R.uniform(0, 360), seat="vertex", sink=6.0,
                    r={"Small": 100, "Medium": 150, "Large": 200}[size])
                break


def saguaros(cx, cy, rad, n, group, max_slope=28.0):
    placed = 0
    for _ in range(n * 8):
        if placed >= n:
            break
        a = R.uniform(0, 2 * math.pi)
        d = rad * math.sqrt(R.random())
        x, y = cx + d * math.cos(a), cy + d * math.sin(a)
        if not free_spot(x, y, 130) or keep(x, y) < 300 or slope_deg(x, y) > max_slope or HARD[gi(x, y)]:
            continue
        s = R.uniform(1.9, 2.7)          # round 3: the meshes are ~2 m x 25 cm: x2.4 = a 5 m saguaro, not a pole
        add("cactus", "bp", CACTUS, group, "Saguaro", x, y, yaw=R.uniform(0, 360), seat="vertex", sink=25.0,
            pitch=R.uniform(-4, 4), roll=R.uniform(-4, 4), scale=(s, s, s * R.uniform(0.95, 1.1)), r=170)
        placed += 1
        if R.random() < 0.6:
            a2 = R.uniform(0, 2 * math.pi)
            bx, by = x + 160 * math.cos(a2), y + 160 * math.sin(a2)
            add("cactus", "bp", BUSH % (R.choice(("Small", "Medium")), R.choice(("Green", "Blue")), R.randint(1, 3)),
                group, "FootBush", bx, by, yaw=R.uniform(0, 360), seat="vertex", sink=6.0, r=90, solid=False)
    return placed


# ================================================================================================ hills, POIs, cacti
def hill_peak(h):
    best = (-1e9, h["x"], h["y"])
    for dx in range(-3000, 3001, 200):
        for dy in range(-3000, 3001, 200):
            x, y = h["x"] + dx, h["y"] + dy
            z = zat(x, y)
            if z > best[0]:
                best = (z, x, y)
    return best


def hills():
    for h in Z.HILLS:
        z, px, py = hill_peak(h)
        # rocks on the crest and the scarp shoulder, laid on the slope
        for k in range(5):
            for _ in range(40):
                a = R.uniform(0, 2 * math.pi)
                d = R.uniform(300, 2200)
                x, y = px + d * math.cos(a), py + d * math.sin(a)
                if free_spot(x, y, 260) and 6 < slope_deg(x, y) < 32 and keep(x, y) > 500:
                    rock = R.choice(("M1_Block", "M2_Slab", "M3_Tilted", "M4_Cracked", "M5_Pair", "M8_Wedge"))
                    yaw = R.uniform(0, 360)
                    p, r = tilt(x, y, yaw, 0.6)
                    add("rock", "bp", ROCKS + rock, "Hill" + h["id"], rock, x, y, yaw=yaw, pitch=p, roll=r,
                        seat="vertex", sink=25.0, r=220)
                    break
        big = 0
        for _ in range(200):
            if big >= 3:
                break
            a = R.uniform(0, 2 * math.pi)
            d = R.uniform(900, 3000)
            x, y = px + d * math.cos(a), py + d * math.sin(a)
            if free_spot(x, y, 500) and 8 < slope_deg(x, y) < 30 and keep(x, y) > 800 and not HARD[gi(x, y)]:
                rock = R.choice(("L1_Block", "L2_Cracked", "L3_Tumbled", "L5_Pile", "L7_Slab", "L8_Leaning"))
                yaw = R.uniform(0, 360)
                p, r = tilt(x, y, yaw, 0.5)
                add("rock", "bp", ROCKS + rock, "Hill" + h["id"], rock, x, y, yaw=yaw, pitch=p, roll=r,
                    seat="vertex", sink=45.0, r=450)
                big += 1
        if h["id"] == "Ostkuppe":
            for _ in range(40):
                a = R.uniform(0, 2 * math.pi)
                x, y = px + 1500 * math.cos(a), py + 1500 * math.sin(a)
                if free_spot(x, y, 420) and slope_deg(x, y) < 30:
                    yaw = R.uniform(0, 360)
                    p, r = tilt(x, y, yaw, 0.5)
                    add("rock", "bp", ROCKS + "L6_Wedge", "Hill" + h["id"], "L6_Wedge", x, y, yaw=yaw, pitch=p, roll=r,
                        dz=-60.0, r=420)
                    break
        # round 3: two rock outcrops (an L rock ringed by M rocks) on the crest / scarp shoulder
        for oc in range(2):
            for _ in range(200):
                a = R.uniform(0, 2 * math.pi)
                d = R.uniform(400, 2200)
                x, y = px + d * math.cos(a), py + d * math.sin(a)
                if free_spot(x, y, 700) and 5 < slope_deg(x, y) < 28 and keep(x, y) > 900 and not HARD[gi(x, y)]:
                    rock = R.choice(("L2_Cracked", "L3_Tumbled", "L5_Pile", "L8_Leaning", "L1_Block"))
                    yaw = R.uniform(0, 360)
                    p, r = tilt(x, y, yaw, 0.5)
                    add("rock", "bp", ROCKS + rock, "Hill" + h["id"], "Outcrop" + rock, x, y, yaw=yaw, pitch=p, roll=r,
                        seat="vertex", sink=50.0, r=480)
                    for m in range(R.randint(3, 5)):
                        a2 = R.uniform(0, 2 * math.pi)
                        mx, my = x + R.uniform(450, 750) * math.cos(a2), y + R.uniform(450, 750) * math.sin(a2)
                        if free_spot(mx, my, 150):
                            mr = R.choice(("M1_Block", "M2_Slab", "M3_Tilted", "M4_Cracked", "M7_Long", "M8_Wedge"))
                            myaw = R.uniform(0, 360)
                            mp, mrl = tilt(mx, my, myaw, 0.6)
                            add("rock", "bp", ROCKS + mr, "Hill" + h["id"], "Outcrop" + mr, mx, my, yaw=myaw,
                                pitch=mp, roll=mrl, seat="vertex", sink=25.0, r=170)
                    break
        n = saguaros(h["x"], h["y"], 5200.0, 12, "Hill" + h["id"])
        bushes(h["x"], h["y"], 5200.0, 16, "Hill" + h["id"])
        if h["id"] == "Schleifenhuegel":
            observation_post(*Z.POIS["Beobachtungsposten"])
        if h["id"] == "Suedkamm":
            funkstation(*Z.POIS["Funkstation"])


def observation_post(px, py):
    yaw = 225.0           # looking south-west over the ridge
    add("poi", "bp", "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/GuardTower/"
        "BP_Obstacle_GuardTower_Destroyed", "Beobachtungsposten", "Tower", px, py, yaw=yaw, dz=-20.0, r=320)
    for k, a in enumerate((-60.0, 0.0, 60.0)):
        ang = math.radians(yaw + a)
        x, y = px + 480 * math.cos(ang), py + 480 * math.sin(ang)
        add("poi", "bp", DEA + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags%d" % (k % 3), "Beobachtungsposten",
            "Sandbags", x, y, yaw=yaw + a + 90, seat="vertex", sink=8.0, r=200)
    for k, a in enumerate((150.0, 210.0)):
        ang = math.radians(yaw + a)
        x, y = px + 520 * math.cos(ang), py + 520 * math.sin(ang)
        add("poi", "bp", DEA + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags%d" % ((k + 1) % 3),
            "Beobachtungsposten", "Sandbags", x, y, yaw=yaw + a + 90, seat="vertex", sink=8.0, r=200)
    x, y = px + 380 * math.cos(math.radians(yaw + 100)), py + 380 * math.sin(math.radians(yaw + 100))
    add("poi", "bp", DEA + "Airport/BP_Airport_Dest_CrateStack01", "Beobachtungsposten", "Crates", x, y,
        yaw=yaw, seat="vertex", sink=5.0, r=150)


def funkstation(px, py):
    """round 3: radio post on the Suedkamm crest: tower ruin, hut, mast pole, sandbag arc, a truck wreck below."""
    yaw = 180.0          # looking south over the dry lake
    add("poi", "bp", "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/GuardTower/"
        "BP_Obstacle_GuardTower_Destroyed", "Funkstation", "Tower", px, py, yaw=yaw, dz=-20.0, r=320)
    x, y = px + 600 * math.cos(math.radians(yaw + 90)), py + 600 * math.sin(math.radians(yaw + 90))
    add("poi", "bp", PAB + "House", "Funkstation", "Hut", x, y, yaw=yaw + 90, seat="vertex", sink=15.0, r=260)
    x, y = px + 450 * math.cos(math.radians(yaw - 90)), py + 450 * math.sin(math.radians(yaw - 90))
    add("poi", "bp", POWER, "Funkstation", "Mast", x, y, yaw=yaw, dz=-30.0, r=80)
    for k, a in enumerate((-40.0, 0.0, 40.0)):
        ang = math.radians(yaw + a)
        x, y = px + 520 * math.cos(ang), py + 520 * math.sin(ang)
        add("poi", "bp", DEA + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags%d" % (k % 3), "Funkstation",
            "Sandbags", x, y, yaw=yaw + a + 90, seat="vertex", sink=8.0, r=200)
    for _ in range(60):
        a = R.uniform(0, 2 * math.pi)
        x, y = px + 1600 * math.cos(a), py + 1600 * math.sin(a)
        if free_spot(x, y, 320) and slope_deg(x, y) < 14 and keep(x, y) > 400:
            add("poi", "bp", CARS + "PanelVan", "Funkstation", "Van", x, y, yaw=R.uniform(0, 360), sink=12.0,
                seat="vertex", pitch=R.uniform(-3, 3), roll=R.uniform(-4, 4), r=300)
            break


def pois():
    # Feldlager: abandoned Soviet camp
    cx, cy = Z.POIS["Feldlager"]
    BX = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Tent/"
    add("poi", "bp", BX + "BP_Dest_RusLargeTent", "Feldlager", "LargeTent", cx, cy, yaw=15.0, dz=-5.0, r=650)
    for k, (dx, dy, yaw) in enumerate(((900.0, 1000.0, 110.0), (-900.0, 900.0, 60.0))):
        add("poi", "bp", BX + "BP_Dest_RusSmallTent1", "Feldlager", "SmallTent", cx + dx, cy + dy, yaw=yaw, dz=-5.0, r=480)
    for k, (dx, dy) in enumerate(((-1000.0, -700.0), (300.0, -1100.0), (1100.0, -400.0))):
        path = DEA + "Airport/BP_Airport_Dest_" + ("CrateStack01", "BarrelStack", "CrateStack02")[k]
        add("poi", "bp", path, "Feldlager", path.split("_")[-1], cx + dx, cy + dy, yaw=R.uniform(0, 360), dz=-5.0, r=220)
    add("poi", "bp", DEA + "Military/BP_Military_Dest_Camonet", "Feldlager", "Camonet", cx - 300, cy - 200,
        yaw=30.0, dz=-5.0, r=300, solid=False)
    decal(DEC_DIRT + "MI_Decal_Crater_Dirt_03_Sandy", cx + 200, cy + 300, 380, "camp_fire")
    # Panzerfriedhof: three sand-buried hulls nose to tail, as if dug in and abandoned
    cx, cy = Z.POIS["Panzerfriedhof"]
    for k, (name, dx, dy, yaw) in enumerate((("PzIV_F1_Assault", -900.0, -1200.0, 160.0),
                                             ("StuGIII", 700.0, 0.0, 145.0),
                                             ("Sdkfz251_MortarTW", -300.0, 1400.0, 120.0))):
        add("poi", "bp", BA + name, "Panzerfriedhof", name, cx + dx, cy + dy, yaw=yaw, dz=0.0, r=700)
    # Wasserturm at Oasenweiler
    x, y = Z.POIS["Wasserturm"]
    add("poi", "bp", DEA + "PostApo/BP_Dest_PostApo_WaterTower", "Wasserturm", "Tower", x, y, yaw=20.0, dz=-10.0, r=250)
    add("poi", "bp", DEA + "PostApo/BP_Dest_PostApo_WaterTank", "Wasserturm", "Tank", x + 500, y - 400, yaw=70.0,
        dz=-5.0, r=230)
    # Friedhof at Westweiler: walled plot, 4 x 4 stones, some leaning / toppled
    cx, cy = Z.POIS["Friedhof"]
    yaw = 15.0
    a = math.radians(yaw)
    ux, uy, vx, vy = math.cos(a), math.sin(a), -math.sin(a), math.cos(a)
    for side, (du, dv, wy) in enumerate(((0.0, -650.0, 0.0), (0.0, 650.0, 180.0), (-650.0, 0.0, 90.0),
                                          (650.0, 0.0, 270.0))):
        for k, off in enumerate((-220.0, 220.0)):
            if side == 3 and k == 0:
                continue          # the gate gap
            along = (vx, vy) if side < 2 else (ux, uy)
            x = cx + du * ux + dv * vx + off * along[0]
            y = cy + du * uy + dv * vy + off * along[1]
            add("prop", "mesh", CH + "SM_Church_GraveWall_" + R.choice("AB"), "Friedhof", "Wall", x, y,
                yaw=yaw + wy + R.uniform(-3, 3), roll=R.uniform(-3, 3), sink=70.0,
                seat="vertex", r=230, solid=False)
    for i in range(4):
        for j in range(4):
            x = cx + (i - 1.5) * 280 * ux + (j - 1.5) * 260 * vx + R.uniform(-30, 30)
            y = cy + (i - 1.5) * 280 * uy + (j - 1.5) * 260 * vy + R.uniform(-30, 30)
            st = R.random()
            pitch = 0.0 if st < 0.6 else (R.uniform(8, 20) if st < 0.9 else 80.0)
            add("prop", "mesh", CH + "SM_Church_Gravestone_" + R.choice("ABBD"), "Friedhof", "Stone", x, y,
                yaw=yaw + 90 + R.uniform(-6, 6), pitch=pitch, roll=R.uniform(-4, 4), sink=12.0, seat="vertex",
                r=50, solid=False, collision=False)
    add("tree", "bp", WILLOW, "Friedhof", "Willow", cx + 900 * ux - 400 * vx, cy + 900 * uy - 400 * vy,
        yaw=R.uniform(0, 360), seat="vertex", sink=15.0, r=250)
    SOLID.append((cx, cy, 750.0, "Friedhof"))
    # Wrackkolonne: burnt cars along the city access track
    pts = [t for t in Z.tracks() if t["id"] == "city_access"][0]["pts"]
    for k, (s, car) in enumerate(((0.16, "Sedan"), (0.22, "PanelVan"), (0.28, "Pickup"), (0.34, "Sedan"),
                                  (0.41, "Coupe"), (0.47, "PanelVan"))):
        n = len(pts) - 1
        f = s * n
        i = int(f)
        t = f - i
        x = pts[i][0] + t * (pts[i + 1][0] - pts[i][0])
        y = pts[i][1] + t * (pts[i + 1][1] - pts[i][1])
        yaw = math.degrees(math.atan2(pts[i + 1][1] - pts[i][1], pts[i + 1][0] - pts[i][0])) + R.uniform(-25, 25)
        x += R.uniform(-200, 200)
        if not free_spot(x, y, 280):
            continue
        add("poi", "bp", CARS + car, "Wrackkolonne", car, x, y, yaw=yaw, sink=12.0, seat="vertex",
            pitch=R.uniform(-3, 3), roll=R.uniform(-5, 5), r=280)
        decal(DEC_SCORCH + "MI_Decal_Scorch_0%d" % R.randint(1, 4), x, y, 650, "wreck_burn")
    # broken power line from the city toward the ridge (the city's dead feeder)
    pts = [Z.city_to_world(-9600.0, -5200.0), (11500.0, -20000.0), (5600.0, -16500.0)]
    for k in range(7):
        f = k / 6.0 * 2
        i = min(1, int(f))
        t = f - i
        x = pts[i][0] + t * (pts[i + 1][0] - pts[i][0])
        y = pts[i][1] + t * (pts[i + 1][1] - pts[i][1])
        if keep(x, y) < 300 or not free_spot(x, y, 100):
            continue
        yaw = math.degrees(math.atan2(pts[i + 1][1] - pts[i][1], pts[i + 1][0] - pts[i][0]))
        lean = 0.0 if k % 3 else R.uniform(12, 25)
        add("poi", "bp", POWER, "Stromleitung", "Pole", x, y, yaw=yaw + 90, pitch=lean, dz=-30.0, r=80)


def city_barricades():
    """round 4: hedgehog / sandbag lines across both avenue ends, a 7 m lane left open in the middle."""
    for u in (-8900.0, 9000.0):
        for v in (Z.AVENUE_V - 1500.0, Z.AVENUE_V - 1050.0, Z.AVENUE_V - 600.0 - 350.0 - 250.0,
                  Z.AVENUE_V + 600.0, Z.AVENUE_V + 1050.0, Z.AVENUE_V + 1500.0):
            x, y = Z.city_to_world(u + R.uniform(-80, 80), v + R.uniform(-60, 60))
            if not free_spot(x, y, 130) or keep(x, y) < 200:
                continue
            add("city", "bp", BARR + R.choice(("Hedgehog", "Hedgehog", "Hedgehog4")), "CityBarricade", "Hedgehog",
                x, y, yaw=R.uniform(0, 360), seat="vertex", sink=10.0, r=130)
        for v, ay in ((Z.AVENUE_V - 1900.0, 0.0), (Z.AVENUE_V + 1900.0, 0.0)):
            x, y = Z.city_to_world(u + (250.0 if u > 0 else -250.0), v)
            if free_spot(x, y, 200) and keep(x, y) > 200:
                add("city", "bp", DEA + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags%d" % R.randint(0, 3),
                    "CityBarricade", "Sandbags", x, y, yaw=city_yaw(90 + ay), seat="vertex", sink=8.0, r=200)
        x, y = Z.city_to_world(u + (500.0 if u > 0 else -500.0), Z.AVENUE_V + 2300.0)
        if free_spot(x, y, 220) and keep(x, y) > 250:
            add("city", "bp", BARR + "ConcreteBarrier", "CityBarricade", "Concrete", x, y, yaw=city_yaw(90 + R.uniform(-8, 8)),
                seat="vertex", sink=5.0, r=220)


def tankstelle():
    """round 4: burnt fuel stop beside the city access track (first free spot 15-20 m off the track)."""
    pts = [t for t in Z.tracks() if t["id"] == "city_access"][0]["pts"]
    spot = None
    for f in [i / 20.0 for i in range(2, 9)]:
        n = len(pts) - 1
        i = min(n - 1, int(f * n))
        t = f * n - i
        x0 = pts[i][0] + t * (pts[i + 1][0] - pts[i][0])
        y0 = pts[i][1] + t * (pts[i + 1][1] - pts[i][1])
        dx, dy = pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]
        L = math.hypot(dx, dy)
        for side in (1, -1):
            x, y = x0 - side * dy / L * 1700.0, y0 + side * dx / L * 1700.0
            if keep(x, y) > 1300 and free_spot(x, y, 1300) and slope_deg(x, y) < 8 and not HARD[gi(x, y)]:
                spot = (x, y, math.degrees(math.atan2(dy, dx)), side)
                break
        if spot:
            break
    if not spot:
        print("tankstelle: no spot")
        return
    cx, cy, yaw, side = spot
    a = math.radians(yaw)
    ux, uy, vx, vy = math.cos(a), math.sin(a), -math.sin(a), math.cos(a)

    def at(du, dv):
        return cx + du * ux + side * dv * vx, cy + du * uy + side * dv * vy
    x, y = at(0.0, 400.0)
    add("poi", "bp", PAB + "House", "Tankstelle", "Hut", x, y, yaw=yaw + 180, seat="vertex", sink=15.0, r=260)
    x, y = at(700.0, 450.0)
    add("poi", "bp", DEA + "Industrial/BP_Industrial_Dest_OilTank1", "Tankstelle", "OilTank", x, y, yaw=yaw + 90,
        dz=-5.0, r=260)
    for k, (du, dv) in enumerate(((-600.0, 300.0), (300.0, -250.0), (1100.0, -100.0))):
        x, y = at(du, dv)
        path = DEA + ("Industrial/BP_Industrial_Dest_OilTankBarrels1", "Airport/BP_Airport_Dest_BarrelStack2",
                      "Airport/BP_Airport_Dest_BarrelStack3")[k]
        if free_spot(x, y, 150):
            add("poi", "bp", path, "Tankstelle", "Barrels", x, y, yaw=R.uniform(0, 360), seat="vertex", sink=5.0, r=150)
    x, y = at(-200.0, -550.0)
    add("poi", "bp", CARS + "Sedan", "Tankstelle", "Sedan", x, y, yaw=yaw + R.uniform(-30, 30), sink=12.0,
        seat="vertex", pitch=R.uniform(-3, 3), roll=R.uniform(-4, 4), hide_decals=False, r=300)
    x, y = at(-1000.0, -300.0)
    add("poi", "bp", POWER, "Tankstelle", "Pole", x, y, yaw=yaw + 90, pitch=18.0, dz=-40.0, r=80)
    for du, dv in ((0.0, 0.0), (800.0, 300.0)):
        x, y = at(du, dv)
        decal(DEC_SCORCH + "MI_Decal_Scorch_0%d" % R.randint(1, 4), x, y, 800, "tankstelle")
    SOLID.append((cx, cy, 1200.0, "Tankstelle"))
    return spot


def ziegelei():
    """round 2: brickworks ruin on the plateau: kiln hall (hangar), two chimneys (one broken), office house,
    a clay silo, wreck of a truck, brick-rubble heaps, a burnt tree."""
    cx, cy = Z.POIS["Ziegelei"]
    yaw = 20.0
    a = math.radians(yaw)
    ux, uy, vx, vy = math.cos(a), math.sin(a), -math.sin(a), math.cos(a)

    def at(du, dv):
        return cx + du * ux + dv * vx, cy + du * uy + dv * vy
    items = [(PAB + "Hangar1", "Kiln", 0.0, 0.0, 0.0, 700), (PAB + "Chimney", "Chimney", 900.0, -700.0, 0.0, 200),
             (PAB + "DestroyedChimney", "ChimneyBroken", -900.0, 750.0, 0.0, 220),
             (PAB + "House", "Office", -1300.0, -900.0, 90.0, 250), (PAB + "Silo2", "ClaySilo", 1100.0, 900.0, 0.0, 250),
             (PAB + "Container", "Container", -200.0, 1300.0, 85.0, 420)]
    for path, name, du, dv, ay, r in items:
        x, y = at(du, dv)
        add("poi", "bp", path, "Ziegelei", name, x, y, yaw=yaw + ay, dz=-10.0, r=r)
    for du, dv in ((600.0, 400.0), (-500.0, -500.0), (1300.0, -100.0), (-1500.0, 200.0), (200.0, -1300.0)):
        x, y = at(du + R.uniform(-150, 150), dv + R.uniform(-150, 150))
        path = SC + R.choice(("SM_Scorch_debris1", "SM_Scorch_debris2", "SM_Scorch_broken_concrete2"))
        if free_spot(x, y, 150):
            add("poi", "mesh", path, "Ziegelei", "Rubble", x, y, yaw=R.uniform(0, 360), sink=12.0, seat="vertex",
                r=200)
    x, y = at(-300.0, -1500.0)
    add("poi", "bp", TANKS + "Pz38T", "Ziegelei", "Pz38T", x, y, yaw=yaw + 130, sink=6.0, seat="vertex",
        hide_decals=True, r=320)
    x, y = at(1600.0, 1500.0)
    add("tree", "bp", DEADTREE, "Ziegelei", "DeadTree", x, y, yaw=R.uniform(0, 360), seat="vertex", sink=15.0, r=200)
    for du, dv in ((0.0, 0.0), (900.0, -700.0)):
        x, y = at(du, dv)
        decal(DEC_SCORCH + "MI_Decal_Scorched_Dirt_Debris_0%d" % R.randint(1, 3), x, y, 900, "ziegelei")
    saguaros(cx, cy, 3200.0, 6, "Ziegelei")
    SOLID.append((cx, cy, 1700.0, "Ziegelei"))


def open_cacti():
    """groves in the open sand (away from roads / gameplay points), plus scattered singles."""
    rng = np.random.default_rng(66)
    centres = []
    for _ in range(4000):
        x, y = rng.uniform(-32000, 32000), rng.uniform(-32000, 32000)
        if keep(x, y) < 2000 or HARD[gi(x, y)]:
            continue
        if any(math.hypot(x - a, y - b) < 9000 for a, b in centres):
            continue
        if not free_spot(x, y, 1200):
            continue
        centres.append((x, y))
        if len(centres) >= 9:
            break
    n = 0
    for k, (x, y) in enumerate(centres):
        n += saguaros(x, y, 1500.0, R.randint(2, 3), "Grove%d" % k)       # round 4: fewer lone columns
        bushes(x, y, 1800.0, 7, "Grove%d" % k)
    return centres


def report():
    bad = []
    for e in ACT:
        k = keep(e["x"], e["y"])
        if HARD[gi(e["x"], e["y"])] or k < e["r"] * 0.5 and e["kind"] in ("house", "city", "poi", "prop"):
            bad.append((e["label"], round(k), e["r"]))
    big = [e for e in ACT if e["kind"] in ("house", "city", "poi") and e["r"] >= 300]
    ov = []
    for a in range(len(big)):
        for b in range(a + 1, len(big)):
            ea, eb = big[a], big[b]
            d = math.hypot(ea["x"] - eb["x"], ea["y"] - eb["y"])
            if d < (ea["r"] + eb["r"]) * 0.8:
                ov.append((ea["label"], eb["label"], round(d), ea["r"] + eb["r"]))
    print("actors", len(ACT), "decals", len(DEC))
    kinds = {}
    for e in ACT:
        kinds[e["kind"]] = kinds.get(e["kind"], 0) + 1
    print("kinds", kinds)
    print("keep-out violations", len(bad), bad[:20])
    print("big overlaps", len(ov), ov[:20])


def main():
    city()
    villages()
    pois()
    ziegelei()
    city_barricades()
    ts = tankstelle()
    hills()
    centres = open_cacti()
    zones = {v["id"]: {"x": v["x"], "y": v["y"]} for v in Z.VILLAGES}
    zones["Brandstadt"] = {"x": Z.CITY["x"], "y": Z.CITY["y"]}
    for h in Z.HILLS:
        zones[h["id"]] = {"x": h["x"], "y": h["y"]}
    for k, v in Z.POIS.items():
        zones[k] = {"x": v[0], "y": v[1]}
    if ts:
        zones["Tankstelle"] = {"x": ts[0], "y": ts[1]}
    # site clearing for the editor: old actors under these discs / the city rect are removed
    clear = [{"x": e["x"], "y": e["y"], "r": e["r"] + 300.0} for e in ACT if e["kind"] in ("house", "city", "poi")
             and e["r"] >= 300]
    out = {"round": Z.ROUND, "actors": ACT, "decals": DEC, "foot_decals": FDEC, "zones": zones, "clear": clear,
           "city_rect": {k: Z.CITY[k] for k in ("x", "y", "hx", "hy", "yaw")}, "groves": centres}
    json.dump(out, open(C.R6 + "DFS_r6.json", "w"), indent=0)
    report()


if __name__ == "__main__":
    main()
