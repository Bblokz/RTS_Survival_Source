"""Field_DesertFelsentor round 6+: every new zone in one place (cm, +X north, +Y east).

Read by dfs_r6_terrain.py (pads, hills, plateau, craters, paint) and dfs_r6_dress.py (actors), so the two agree.
Round tweaks go here; ROUND selects later fixes (each round only adds/adjusts, never stacks terrain: the terrain
always starts from pre_r6).
"""
import math

ROUND = 7

# ------------------------------------------------------------------------------------------------ hills
# axis_deg = crest direction (0 = along +X); scarp_sign +1 puts the steep face on the +v side (v = left of the crest
# direction, i.e. +Y for axis 0, -X for axis 90).
HILLS = [
    # Ostkuppe: east of the start, steep west face toward Oasenweiler, long tail to the east edge
    {"id": "Ostkuppe", "x": -10000.0, "y": 30500.0, "axis_deg": 0.0, "len": 9000.0, "scarp_sign": -1,
     "scarp_w": 3800.0, "tail_w": 6000.0, "height": 1300.0, "seed": 11,
     "knolls": [(-14500.0, 33500.0, 1800.0, 700.0)]},
    # Schleifenhuegel: inside the north road loop, scarp to the south-west (toward the ridge)
    {"id": "Schleifenhuegel", "x": 19500.0, "y": 12500.0, "axis_deg": 135.0, "len": 7600.0, "scarp_sign": 1,
     "scarp_w": 3400.0, "tail_w": 5200.0, "height": 1150.0, "seed": 23,
     "knolls": [(23500.0, 9000.0, 1500.0, 550.0)]},
    # Torhuegel: between the ridge and the burnt city, scarp facing south (the goat-slot side)
    {"id": "Torhuegel", "x": 10500.0, "y": -29000.0, "axis_deg": 90.0, "len": 6800.0, "scarp_sign": 1,
     "scarp_w": 3100.0, "tail_w": 4200.0, "height": 1000.0, "seed": 37, "knolls": []},
    # round 3: the south had no relief. Suedkamm: low ridge on the dry lake's east rim, scarp toward the lake (west)
    {"id": "Suedkamm", "x": -29500.0, "y": -7000.0, "axis_deg": 90.0, "len": 6000.0, "scarp_sign": 1,
     "scarp_w": 2800.0, "tail_w": 3600.0, "height": 850.0, "seed": 41, "knolls": []},
    # Oasenkamm: south-east corner, scarp facing north-west toward the oasis
    {"id": "Oasenkamm", "x": -28000.0, "y": 30000.0, "axis_deg": 45.0, "len": 5600.0, "scarp_sign": 1,
     "scarp_w": 2800.0, "tail_w": 3800.0, "height": 900.0, "seed": 53,
     "knolls": [(-30500.0, 26500.0, 1500.0, 450.0)]},
]

# sand banks (x, y, rx, ry, height): the NE dune spilling into Duenendorf, drifts against Westweiler
DRIFTS = [
    (20800.0, 32500.0, 2600.0, 1700.0, 380.0),
    (21800.0, 28500.0, 1900.0, 1300.0, 260.0),
    (-12500.0, -31500.0, 1500.0, 2200.0, 220.0),
    (27000.0, -24200.0, 2200.0, 1400.0, 240.0),     # dune foot creeping into the city's east blocks
]

# ------------------------------------------------------------------------------------------------ scorched city
# Brandstadt: NW corner. Local frame: u along the rotated +X (north), v along rotated +Y (east).
CITY = {"id": "Brandstadt", "x": 24000.0, "y": -28300.0, "hx": 8800.0, "hy": 4600.0, "yaw": 6.0, "blend": 2500.0,
        "tilt_x": 0.004, "tilt_y": -0.003}


def city_to_world(u, v):
    a = math.radians(CITY["yaw"])
    return (CITY["x"] + u * math.cos(a) - v * math.sin(a), CITY["y"] + u * math.sin(a) + v * math.cos(a))


AVENUE_V = -600.0
SIDE_V = 2600.0
CROSS_U = [-5000.0, -500.0, 4000.0]


def city_streets():
    out = [{"id": "avenue", "w": 1200.0, "pts": [city_to_world(u, AVENUE_V) for u in (-10500.0, 0.0, 9300.0)]},
           {"id": "side", "w": 800.0, "pts": [city_to_world(u, SIDE_V) for u in (-8800.0, 0.0, 8000.0)]}]
    for k, u in enumerate(CROSS_U):
        out.append({"id": "cross%d" % k, "w": 900.0, "pts": [city_to_world(u, v) for v in (-4700.0, 0.0, 4700.0)]})
    return out


SC = "/Game/RTS_Survival/Meshes/Debris/ScorchedCity/"
SCB = SC + "Buildings/BP_Scorch_building"
PA = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/PostApo/BP_Dest_PostApo_"
IND = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Industrial/"

# (bp, u, v, yaw offset): street-aligned. Blocks: v [-4600,-1200] west of avenue, [0,2200] middle, [3000,4600] east
CITY_BUILDINGS = [
    # west blocks (big ones; tall b7 as the landmark)
    (SCB + "4", -7300.0, -2900.0, 0.0),
    (SCB + "7", -2700.0, -3000.0, 90.0),
    (SCB + "5", 1700.0, -2900.0, 180.0),
    (SCB + "11", 6000.0, -3000.0, 90.0),
    # middle blocks
    (SCB + "10", -7400.0, 1100.0, 90.0),
    (SCB + "12", -2600.0, 1100.0, 0.0),
    (PA + "HighRise1", 2000.0, 1500.0, 0.0),
    (PA + "HighRise2", 2000.0, 500.0, 180.0),
    (SCB + "3", 6200.0, 1100.0, 90.0),
    (SCB + "8", 8300.0, 1200.0, 0.0),
    # east strip (low ruins against the dune)
    (SCB + "6", -7000.0, 3800.0, 0.0),
    (SCB + "1", -2400.0, 3800.0, 90.0),
    (PA + "Construction", 1800.0, 3800.0, 0.0),
    (SCB + "2", 6200.0, 3700.0, 0.0),
]
# Tanklager district at the south end of the city (u < -9000 is outside the rect: south apron)
CITY_INDUSTRY = [
    (PA + "Silo", -9700.0, -3000.0, 0.0),
    (PA + "Silo2", -9900.0, -1900.0, 0.0),
    (IND + "BP_Industrial_Dest_OilTank1", -9300.0, 2400.0, 30.0),
    (PA + "Crane", -8600.0, 600.0, 75.0),
    (PA + "Container", -10200.0, 1200.0, 8.0),
    (PA + "ContainerBox1", -10400.0, 3000.0, 80.0),
]

# ------------------------------------------------------------------------------------------------ villages
SH = "/Game/RTS_Survival/Blueprints/Environment/Desert/SandedHouses/BP_SandedHouse_"
HOUSE_R = {"Wehe": (1500.0, 2300.0), "Sattelbruch": (950.0, 1600.0), "Gerippe": (1100.0, 1750.0),
           "Schieflage": (1100.0, 1750.0), "Mauergarten": (1000.0, 1650.0), "Kakteenhaus": (1050.0, 1700.0)}

VILLAGES = [
    # round 2: compact clusters (houses 3.5 m apart footprint to footprint, ~30-45 m across) instead of farms
    {"id": "Duenendorf", "x": 17500.0, "y": 30500.0, "r": 3600.0, "lane_yaw": 50.0,
     "houses": [("Wehe", 0.0, 0.0, 87.0), ("Gerippe", 1400.0, -2600.0, 107.0), ("Kakteenhaus", -2800.0, -800.0, 21.0),
                ("Schieflage", 3000.0, 400.0, 93.0), ("Sattelbruch", -2200.0, 1800.0, 47.0),
                ("Mauergarten", -4400.0, 1000.0, 259.0)]},
    {"id": "Oasenweiler", "x": -12500.0, "y": 24000.0, "r": 3300.0, "lane_yaw": -10.0,
     "houses": [("Kakteenhaus", 0.0, 0.0, 270.0), ("Schieflage", -1200.0, 2200.0, 117.0),
                ("Gerippe", -2000.0, -1600.0, 137.0), ("Mauergarten", 400.0, -2400.0, 278.0),
                ("Wehe", 2000.0, 2200.0, 221.0), ("Sattelbruch", -3000.0, 600.0, 90.0)]},
    {"id": "Westweiler", "x": -9500.0, "y": -26500.0, "r": 3300.0, "lane_yaw": 75.0,
     "houses": [("Wehe", 0.0, 0.0, 101.0), ("Kakteenhaus", -800.0, -2800.0, 263.0), ("Gerippe", 1000.0, 2800.0, 347.0),
                ("Mauergarten", -2400.0, 1600.0, 315.0), ("Schieflage", -2800.0, -1000.0, 290.0),
                ("Sattelbruch", 2800.0, 200.0, 286.0)]},
    {"id": "Sandhof", "x": 15500.0, "y": 3000.0, "r": 2600.0, "lane_yaw": 20.0,
     "houses": [("Schieflage", 0.0, 0.0, 91.0), ("Mauergarten", 600.0, 2400.0, 267.0),
                ("Kakteenhaus", -1200.0, -2200.0, 153.0)]},
]


def houses():
    out = []
    for v in VILLAGES:
        for k, (name, dx, dy, yaw) in enumerate(v["houses"]):
            out.append({"id": "%s_%s" % (v["id"], name), "village": v["id"], "name": name, "bp": SH + name,
                        "x": v["x"] + dx, "y": v["y"] + dy, "yaw": yaw})
    return out


# ------------------------------------------------------------------------------------------------ POIs
POIS = {
    "Beobachtungsposten": (20300.0, 11900.0),     # on the Schleifenhuegel peak (flattened terrace)
    "Feldlager": (-3200.0, 31800.0),              # abandoned camp at the Ostkuppe north foot
    "Panzerfriedhof": (6800.0, -24600.0),         # sand-buried tanks between ridge and Torhuegel
    "Friedhof": (-6200.0, -24000.0),              # Westweiler graveyard
    "Wasserturm": (-9800.0, 23700.0),             # Oasenweiler water tower
    "Wrackkolonne": (17800.0, -20500.0),          # burnt cars on the city access track
    "Ziegelei": (27000.0, -12000.0),              # round 2: brickworks ruin on the plateau north of the ridge
    "Funkstation": (-29500.0, -7000.0),           # round 3: radio post on the Suedkamm crest
}


def pads():
    out = []
    for h in houses():
        r_in, r_out = HOUSE_R[h["name"]]
        out.append({"id": h["id"], "x": h["x"], "y": h["y"], "r_in": r_in, "r_out": r_out})
    for bp, u, v, yaw in CITY_INDUSTRY:
        x, y = city_to_world(u, v)
        r_in = 1300.0 if bp.endswith("PostApo_Silo") else 900.0       # round 3: the 5 m silo hung over its pad
        out.append({"id": "ind_" + bp.split("_")[-1], "x": x, "y": y, "r_in": r_in, "r_out": r_in + 700.0})
    x, y = POIS["Feldlager"]
    out.append({"id": "Feldlager", "x": x, "y": y, "r_in": 1300.0, "r_out": 2200.0})
    x, y = POIS["Friedhof"]
    out.append({"id": "Friedhof", "x": x, "y": y, "r_in": 1000.0, "r_out": 1700.0})
    x, y = POIS["Ziegelei"]
    out.append({"id": "Ziegelei", "x": x, "y": y, "r_in": 1800.0, "r_out": 3000.0})
    x, y = POIS["Funkstation"]
    out.append({"id": "Funkstation", "x": x, "y": y, "r_in": 900.0, "r_out": 1600.0, "keep_top": True})
    x, y = POIS["Beobachtungsposten"]
    out.append({"id": "Beobachtungsposten", "x": x, "y": y, "r_in": 900.0, "r_out": 1500.0, "keep_top": True})
    return out


def tracks():
    """painted gravel two-track bands to each settlement (cm)."""
    return [
        {"id": "city_access", "w": 500.0, "pts": [(16500.0, -14500.0), (17500.0, -19000.0), (18200.0, -22500.0),
                                                  city_to_world(-9000.0, AVENUE_V), city_to_world(-7000.0, AVENUE_V)]},
        {"id": "duenendorf", "w": 450.0, "pts": [(14500.0, 24500.0), (15800.0, 27500.0), (17500.0, 30500.0)]},
        {"id": "oasenweiler", "w": 450.0, "pts": [(-6500.0, 21500.0), (-9500.0, 23000.0), (-12500.0, 24000.0),
                                                  (-15500.0, 23000.0)]},
        {"id": "westweiler", "w": 450.0, "pts": [(-9000.0, -20500.0), (-9300.0, -23500.0), (-9500.0, -26500.0),
                                                 (-7500.0, -27800.0)]},
        {"id": "ziegelei", "w": 450.0, "pts": [(16500.0, -14500.0), (21500.0, -13600.0), (25500.0, -12400.0)]},
        {"id": "sandhof", "w": 400.0, "pts": [(9800.0, 2000.0), (12500.0, 2600.0), (15500.0, 3000.0)]},
    ]


def craters():
    """(x, y, radius, depth, rim) cm."""
    out = []
    for u, v, r in ((-4800.0, -600.0, 450.0), (-600.0, 2500.0, 380.0), (3900.0, -700.0, 520.0),
                    (7200.0, 2600.0, 400.0), (-8800.0, 1800.0, 350.0), (500.0, -4100.0, 420.0),
                    (-6000.0, 4300.0, 330.0), (8500.0, -1500.0, 360.0), (-2000.0, -600.0, 300.0),
                    (5200.0, 4200.0, 340.0)):
        x, y = city_to_world(u, v)
        out.append((x, y, r, r * 0.28, r * 0.07))
    for x, y, r in ((19500.0, 27600.0, 320.0), (-14800.0, 25800.0, 300.0), (-7600.0, -24200.0, 280.0),
                    (6000.0, -26500.0, 450.0), (8200.0, -23300.0, 380.0)):
        out.append((x, y, r, r * 0.28, r * 0.07))
    return out
