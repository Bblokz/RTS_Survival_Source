"""Field_OreViadukt round 4 (owner 2026-12-08: "more sculpting; probable expansion areas with radixite craters and the
oxide and yellow oxide layers with their metal; a few more small paths that lead to POIs; it is still too empty").

Shared data for the generator (ovk_r4_terrain.py, called by ovk_terrain_gen.py) and the editor step (ovk_r4.py).
World cm, X north, Y east (the generator's frame). Angles in degrees, 0 = north (+X), 90 = east (+Y).

Sites (picked from a free-space scan of the layout plus the real actors, Saved/FieldMaps/OreViadukt/r4):
    A Rotkessel     contested basin on the SW plain (enemy side of the gorge), broken ridge ring with three gaps
    B Haldenterrasse the player's natural: a raised terrace (+4.5 m) 100 m N of the start, lookout tower on a knob
    C Ostmulde      bowl at the foot of a hill on the E side, an old ore loading station on the hill foot
    D Steinbruch    the enemy's natural: a bench under a quarry wall W of the trestle track, prospectors' shed
    E Erzrolle      small POI: a spoil knoll with the ore chute station on the NW plain, a little metal
"""
import math

SITES = {
    "A": {"name": "Rotkessel", "c": (-5500.0, -14800.0)},
    "B": {"name": "Haldenterrasse", "c": (20950.0, 16850.0)},
    "C": {"name": "Ostmulde", "c": (-4350.0, 25150.0)},
    "D": {"name": "Steinbruch", "c": (-13750.0, -27050.0)},
    "E": {"name": "Erzrolle", "c": (4950.0, -16550.0)},
}

# Rotkessel: floor + ring ridge with gaps (bearing deg, half width at the crest in cm) and steep rock ribs
A_FLOOR_R, A_RIDGE_R = 2600.0, 3700.0
A_GAPS = ((137.0, 1150.0), (224.0, 1000.0), (350.0, 1150.0))
A_RIBS = ((63.0, 30.0), (287.0, 22.0))            # (bearing, half angle): crest steeper than nav slope, rock


def polar(site, bearing_deg, r):
    cx, cy = SITES[site]["c"]
    a = math.radians(bearing_deg)
    return (cx + math.cos(a) * r, cy + math.sin(a) * r)


# Resources per site: (kind, site, bearing, r, yaw). kind: Crater0 / Crystal* (Radixite) or an Ore metal Blueprint name.
# Red ore (Glaskopf, Blutbarren) stands on IronOxide, yellow ore (Katzengold, Gelbguss) on Ochre; the crater gets a red
# glassy halo too (owner: red oxide reads as Radixite).
RESOURCES = [
    # A Rotkessel: the big contested field
    ("Crater0", "A", 200.0, 1250.0, 0.0),
    ("Crystal_Large", "A", 200.0, 2050.0, 30.0), ("Crystal", "A", 172.0, 1500.0, 110.0),
    ("Crystal", "A", 232.0, 1650.0, 250.0), ("Crystal_LargePoint", "A", 210.0, 450.0, 70.0),
    ("Glaskopf", "A", 30.0, 1600.0, 20.0), ("Blutbarren", "A", 60.0, 1900.0, 140.0), ("Glaskopf_Small", "A", 85.0, 1450.0, 300.0),
    ("Katzengold", "A", 300.0, 1700.0, 80.0), ("Gelbguss", "A", 325.0, 2050.0, 200.0), ("Katzengold_Small", "A", 272.0, 1350.0, 10.0),
    # B Haldenterrasse: the player's natural, smaller
    ("Crater0", "B", 205.0, 900.0, 0.0),
    ("Crystal", "B", 230.0, 1550.0, 40.0), ("Crystal_LargePoint", "B", 180.0, 1500.0, 160.0),
    ("Glaskopf_Small", "B", 300.0, 1300.0, 60.0), ("Blutbarren", "B", 335.0, 1600.0, 0.0),
    ("Katzengold_Small", "B", 40.0, 1250.0, 220.0), ("Gelbguss", "B", 75.0, 1450.0, 120.0),
    # C Ostmulde: yellow-rich bowl
    ("Crater0", "C", 160.0, 1000.0, 0.0),
    ("Crystal_Large", "C", 190.0, 1700.0, 300.0), ("Crystal", "C", 130.0, 1650.0, 15.0),
    ("Gelbguss", "C", 330.0, 1200.0, 90.0), ("Katzengold", "C", 300.0, 1700.0, 180.0), ("Katzengold_Smaller", "C", 0.0, 1500.0, 30.0),
    ("Glaskopf_Smaller", "C", 60.0, 1450.0, 250.0),
    # D Steinbruch: the enemy's natural, red under the quarry wall
    ("Crater0", "D", 110.0, 800.0, 0.0),
    ("Crystal", "D", 80.0, 1400.0, 75.0), ("Crystal", "D", 140.0, 1450.0, 200.0),
    ("Blutbarren", "D", 215.0, 1300.0, 60.0), ("Glaskopf_Small", "D", 250.0, 1350.0, 170.0),
    ("Gelbguss", "D", 330.0, 1300.0, 300.0),
    # E Erzrolle: a little ore by the chute
    ("Katzengold_Smaller", "E", 105.0, 1800.0, 40.0), ("Glaskopf_Smaller", "E", 255.0, 1800.0, 130.0),
]

RED = ("Glaskopf", "Blutbarren")
YELLOW = ("Katzengold", "Gelbguss")


def colour(kind):
    if kind.startswith(RED):
        return "red"
    if kind.startswith(YELLOW):
        return "yellow"
    return "radixite"


def resource_points():
    return [(kind, site, polar(site, b, r), yaw) for kind, site, b, r, yaw in RESOURCES]


# POI props on the sites: (label, asset key, site, bearing, r, yaw, dz)
POIS = [
    ("B_Lookout", "lookout", "B", 112.0, 3800.0, 0.0, 0.0),   # yaw 0: the model is built to face the RTS camera
    ("C_HeapStation", "heapstation", "C", 92.0, 3050.0, 270.0, -20.0),   # old ore loading station on the hill foot
    ("D_Shed", "nissen", "D", 5.0, 2350.0, 95.0, 0.0),
    ("E_Chute", "erzrolle", "E", 180.0, 700.0, 180.0, 0.0),
]

# Rockworks: (site, kind, bearing, r, yaw)
ROCKWORKS = [
    ("A", "R04_SplitTor", 55.0, 3750.0, 20.0), ("A", "R05_Rib", 75.0, 3700.0, 165.0), ("A", "R07_Tower", 40.0, 3800.0, 60.0),
    ("A", "R08_Spur", 290.0, 3700.0, 20.0), ("A", "R01_Outcrop", 275.0, 3800.0, 100.0), ("A", "R06_FallenBlock", 180.0, 3900.0, 45.0),
    ("B", "R02_Stack", 95.0, 3950.0, 10.0), ("B", "R06_FallenBlock", 140.0, 3900.0, 240.0),
    ("C", "R04_SplitTor", 70.0, 4300.0, 0.0), ("C", "R01_Outcrop", 115.0, 4100.0, 210.0), ("C", "R03_LeaningSlab", 98.0, 3900.0, 160.0),
    ("D", "R08_Spur", 255.0, 2900.0, 0.0), ("D", "R07_Tower", 290.0, 3000.0, 80.0),
    ("E", "R02_Stack", 20.0, 900.0, 0.0), ("E", "R01_Outcrop", 300.0, 1000.0, 120.0),
]

# Paths: (id, kind, width cm, points). "track" = two-track (vehicles), "foot" = footpath. Points from a road / track to
# a POI; the generator flattens a bed and paints ruts, the editor step lays the spline. "@road"/"@<path id>" as the first
# point = the nearest point of that line to the second point (resolved by resolve_paths).
PATHS = [
    ("A_road", "track", 460.0, ["@main_road", (-11500.0, -10500.0), polar("A", 137.0, 4300.0), polar("A", 137.0, 2300.0)]),
    ("A_trestle", "foot", 260.0, ["@trestle_track", (-10200.0, -19200.0), polar("A", 224.0, 4300.0), polar("A", 224.0, 2400.0)]),
    # both E paths meet at E_JOIN, 10 m in front of the chute; the A path runs on up to its drop-off point (3450, -16550)
    ("A_E", "track", 420.0, [polar("A", 350.0, 2400.0), polar("A", 350.0, 4400.0), (1500.0, -16300.0), (2400.0, -16550.0),
                             (3200.0, -16550.0)]),
    ("E_trestle", "foot", 260.0, ["@trestle_track", (6800.0, -22500.0), (3000.0, -17900.0), (2400.0, -16550.0)]),
    ("B_road", "track", 460.0, ["@main_road", (24800.0, 17600.0), polar("B", 0.0, 3200.0), polar("B", 0.0, 1500.0)]),
    ("B_hq", "foot", 260.0, [(13400.0, 16300.0), (15800.0, 17200.0), polar("B", 180.0, 3300.0), polar("B", 180.0, 2100.0)]),
    ("B_lookout", "foot", 240.0, [polar("B", 125.0, 1900.0), polar("B", 118.0, 2450.0), polar("B", 112.0, 2900.0)]),
    ("C_track", "track", 440.0, ["@ne_track", (-2600.0, 22300.0), polar("C", 275.0, 2300.0), polar("C", 250.0, 1300.0)]),
    # spur across the bowl floor (between the crater and the ore) to the heap station's drop-off point (-4456, 27398)
    ("C_station", "foot", 300.0, [polar("C", 250.0, 1300.0), (-4250.0, 25200.0), (-4400.0, 26600.0), (-4456.0, 27150.0)]),
    # past the floor's NE edge (10 m clear of the crystals) to the Nissen shed
    ("D_track", "track", 440.0, ["@trestle_track", (-12200.0, -24000.0), polar("D", 70.0, 2500.0), (-12150.0, -26250.0)]),
    ("Luchs", "foot", 260.0, ["@main_road", (22500.0, 28200.0), (18300.0, 28700.0)]),
    ("StuG", "foot", 240.0, ["@main_road", (14100.0, 3300.0), (15700.0, 4700.0)]),
    ("Wespe", "foot", 240.0, ["@main_road", (22700.0, -7300.0), (22300.0, -5900.0)]),
]



# Small groups of crushable Ore Mountains mineral trees (MineralFlora + the red Survivor spruce) on open ground, each on
# its own oxide patch: red = IronOxide, yellow = Ochre. Spots from a free-space scan (>= 13 m from tracks/paths,
# >= 22 m from the main road, off the sites, the gorge rim and the existing props). (id, x, y, colour, big tree?)
TREE_GROUPS = [
    ("T1", -9750.0, -5850.0, "red", True),
    ("T2", -28950.0, -250.0, "yellow", True),
    ("T3", 15250.0, 9850.0, "red", False),
    ("T4", 50.0, -20450.0, "yellow", False),
    ("T5", 11550.0, 29350.0, "red", True),
    ("T6", -27750.0, -21350.0, "yellow", False),
    ("T7", 19350.0, 24250.0, "yellow", True),
    ("T8", -9850.0, 26650.0, "red", False),
]
TREE_KITS = {
    # medium-crushable trees (MediumOrHeavyTank); the 15-16 m ones are heavy-tank only and block light/medium
    "red": {"small": ["MineralFlora/Trees/BP_OreFlora_RustSpruce_8m", "DeadForest/BP_OreDeadSpruce_Survivor_9m",
                      "MineralFlora/Trees/BP_OreFlora_RustSpruce_8m", "MineralFlora/Trees/BP_OreFlora_RustLog_7m"],
            "big": ["MineralFlora/Trees/BP_OreFlora_RedBroadleaf_15m", "MineralFlora/Trees/BP_OreFlora_RustSpruce_16m"]},
    "yellow": {"small": ["MineralFlora/Trees/BP_OreFlora_OchreLarch_7m", "MineralFlora/Trees/BP_OreFlora_OchreBirch_8m",
                         "MineralFlora/Trees/BP_OreFlora_OchreSnag_5m", "MineralFlora/Trees/BP_OreFlora_OchreBirch_8m"],
               "big": ["MineralFlora/Trees/BP_OreFlora_OchreLarch_15m"]},
}
TREE_PATCH_R = 1350.0

def nearest_on(pts, p):
    best, bd = None, 1e18
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy or 1.0
        t = max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L2))
        q = (ax + t * dx, ay + t * dy)
        d = (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2
        if d < bd:
            best, bd = q, d
    return best


def resolve_paths(lines):
    """lines: path id -> points of the layout's roads/tracks. Returns [(id, kind, width, [(x, y), ...])]."""
    out = []
    for pid, kind, width, pts in PATHS:
        res = []
        for k, p in enumerate(pts):
            if isinstance(p, str):
                p = nearest_on([tuple(q) for q in lines[p[1:]]], pts[k + 1])
            res.append((float(p[0]), float(p[1])))
        out.append((pid, kind, width, res))
    return out
