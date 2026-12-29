"""What stands where in the workshop, in map space (cm, x north, y east, yaw 0 = north, -90 = west). Read by workshop_build.py (Unreal) and layout_look.py (plan picture); hand-placed.

The actors sit at plan.MILLS, plan.CHIMNEY, plan.SHED, plan.YARD; local() turns map space into the space of an actor.
"""
import math

from plan import CHIMNEY, MILLS, SHED, YARD, smooth_line  # noqa: F401

HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop"
B = "/Game/RTS_Survival/Blueprints/"
LIV = B + "Environment/Velbert/Living/Fx/NS_VEL_LIV_"                             # the burning wreck of the package `living`, coloured for this night
FX = HOME + "/Fx/NS_VEL_Works_"                                                   # own smoke, built by the step `smoke`: (tint linear, puffs a second, seconds, cm, cm/s, lean, opacity of one puff, growth, cm of the source)
PUFF, PAUSE = B + "Environment/Velbert/Living/Materials/M_VEL_LIV_Puff", B + "Environment/Berlin/Atmosphere/NET_BerlinAtmosphere"
SMOKE = {"Stack": dict(tint=(.125, .135, .155), rate=7.0, life=(4.5, 6.5), size=(50, 75), rise=(140, 200), lean=60, alpha=.30, grow=3.4, box=20),
         "Ruin": dict(tint=(.110, .104, .104), rate=7.0, life=(5.0, 7.5), size=(90, 140), rise=(130, 200), lean=60, alpha=.32, grow=3.2, box=110)}
RUBBLE = B + "Environment/Berlin/RubbleDecals/MI_BerlinRubbleDecal_"
BURST = "/Game/RTS_Survival/ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge"
DUST = "/Game/RTS_Survival/ImpactSfxVfx/5Artillery/Stone/NS_Artillery_StoneImpact"
FALL = "/Game/RTS_Survival/StarterContent/Audio/Collapse_Cue"
SHED_SIDE = B + "Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/FieldSupply/"
NET = B + "Buildings/BuildingExpansions/RusBuildings/CamoNets/SM_Rus_CamoNet"
DECAL_CELLS = {"Oil_A": 0, "Oil_B": 1, "Oil_C": 2, "Oil_D": 3, "Drips_A": 4, "Drips_B": 5, "Coal_A": 6, "Coal_B": 7, "Track_A": 8, "Track_B": 9, "Tyres": 10, "Turn": 11, "Ash": 12, "Swarf": 13, "RedLead": 14, "Mud": 15}
PRINT_CELLS = {n: i for i, n in enumerate(("Print_A", "Print_B", "Print_C", "Print_D", "Filled_A", "Filled_B", "Side_A", "Side_B", "Smear_A", "Smear_B", "Churn_A", "Churn_B", "Churn_C", "Tyre_A", "Tyre_B", "Clods"))}      # tex_prints.py


def local(origin, x, y, z=0.0):
    return x - origin[0], y - origin[1], z


# ------------------------------------------------------------------ mills: lights (x, y, z in metres of the mill, kind, share), smoke, blasts
# candela and reach are the first guess of the night rig; judged in the picture round.
AMBER, FURNACE = (255, 190, 118), (255, 150, 70)
MILL = {
    1: dict(health=9000, reduction=20, lamps=[(-9.8, -3.45, 3.6, AMBER, 60, 1000), (-9.8, 3.6, 3.8, AMBER, 60, 1000), (-5, 0, 3.2, AMBER, 90, 1100), (-6.6, 12.4, 3.4, AMBER, 60, 900)],
            smoke=[(1.1, -7.2, 15.2, FX + "Stack", 1.0)], blasts=[(-3, -9, 4, 0.0), (-2, 9, 4, .45), (3, 0, 7, .9)], net=[("Base", -7.0, -11.6, 0, 0)]),
    2: dict(health=9000, reduction=20, lamps=[(-9.8, -12.2, 3.8, AMBER, 60, 1000), (-9.8, 12.3, 3.8, AMBER, 60, 1000), (-9.8, 2, 3.8, AMBER, 60, 1000), (-6.5, -9.9, 3.0, AMBER, 90, 1100), (-6.5, 9.8, 3.0, AMBER, 90, 1100)],
            smoke=[], blasts=[(-4, -13, 4, 0.0), (-2, 0, 5, .4), (-4, 13, 4, .8), (4, 4, 8, 1.1)], net=[]),
    3: dict(health=9000, reduction=20, lamps=[(-9.8, -6.3, 3.0, AMBER, 60, 1000), (-9.8, 1.4, 3.0, AMBER, 60, 1000), (-6.2, -10.3, 2.8, AMBER, 80, 1000), (-6.2, -2.3, 2.8, AMBER, 80, 1000), (3.6, 12, 2.4, FURNACE, 110, 1200), (-4.4, 15.6, 4.0, AMBER, 60, 900)],
            smoke=[(5.05, -11.8, 16.0, FX + "Stack", 1.0)], blasts=[(-4, -10, 4, 0.0), (0, 4, 5, .5), (3, 12, 4, .85)], net=[]),
}
FIRE = {"Body": dict(wide=(150, 240), tall=(270, 460), box=170, rate=5.0, low=(3.0, 1.0, .22), high=(4.4, 1.7, .45), burns=(65, 85)), "Tongues": dict(wide=(90, 150), tall=(170, 300), box=190, rate=5.0, low=(4.0, 1.5, .35), high=(6.0, 2.6, .8), burns=(50, 70))}
FLAME = ""                                                                    # empty: the project's MI_RTS_BigFire2_DitherAA of the helper (lit: blue moonlight can turn it pink)
GLOW = {1: [(3, 9, 2.6, FURNACE, 45, 1100)], 2: [(-4.5, 5.5, 4.2, FURNACE, 45, 1100)], 3: [(2, 11, 2.6, FURNACE, 45, 1100)]}                    # the warm pool round the fire place, one light a ruin
BURNING = {                                                                    # places from fire_places.py: open to the camera, z on the rubble
           1: [(-2, -10, 1.2, FX + "Ruin", 1.0), (3, 9, 1.0, LIV + "WreckFire", 1.0), (3, 9, .6, FX + "Fire", 1.0)],
           2: [(-4.5, 5.5, 2.0, LIV + "WreckFire", 1.0), (-4.5, 5.5, 1.8, FX + "Fire", 1.0), (5.5, 12.5, 2.0, FX + "Ruin", 1.0)],
           3: [(0, -8, 1.0, FX + "Ruin", 1.0), (2, 11, 1.0, LIV + "WreckFire", 1.1), (2, 11, .6, FX + "Fire", 1.0)]}
RUIN_DECALS = {                                                                # beside the fallen parts, of different size: no row of stamps
    1: [("09_AshSoot", -11.6, 5.5, 20, 5.0), ("00_BrickSpillFan", -10.6, 9.5, 180, 3.4), ("08_CharredTimber", -12.6, 11.5, 235, 2.6), ("07_SlateShards", -10.8, -7.5, 70, 3.6), ("09_AshSoot", 11.0, 3, 140, 4.4)],
    2: [("00_BrickSpillFan", -11.0, 7.0, 180, 4.6), ("09_AshSoot", -12.4, 1.5, 75, 5.2), ("08_CharredTimber", -11.4, -12.5, 160, 2.8), ("07_SlateShards", -11.2, -5.5, 15, 3.0), ("09_AshSoot", 11.2, -6, 0, 4.0)],
    3: [("09_AshSoot", -12.0, -8.5, 45, 5.4), ("08_CharredTimber", -11.6, -3.5, 215, 3.4), ("07_SlateShards", -13.6, 4.5, 110, 2.8), ("00_BrickSpillFan", 10.6, 6, 0, 3.8)]}


# ------------------------------------------------------------------ evacuation
ROAD = [(-12080, -29400), (-12095, -30512), (-12198, -31905), (-12362, -33300), (-12556, -34633), (-12748, -35838), (-12907, -36848), (-13000, -37600), (-13040, -38400)]
LANE, CROSS = -7475, -29630


def eased(points, passes=20):
    """Corners a tank can take."""
    return smooth_line(points, 100.0, passes)


def way(stand, spot, side, yaw):
    """From the stand south into the lane, then along it. side: +1 looks east in the column, -1 looks west."""
    (x, y), (u, v) = stand, spot
    a = math.radians(yaw)
    return eased([(x, y), (x + 300 * math.cos(a), y + 300 * math.sin(a)), (u + 560, y + side * 40), (u + 160, y + side * 200), (u, v - side * 480)], 6) + [(u, v - side * 240), (u, v)]                     # the last 4.8 m straight: tanks stand in line


def way_out(spot, side):
    x, y = spot
    return eased([(x, y), (x, CROSS - side * 350), (x - 450, CROSS), (-11500, CROSS), (-12080, CROSS - 420)] + ROAD[1:])


# name: mesh, place under repair (x, y, yaw), raised cm, place in the column (x, y), looks (+1 east, -1 west), delay to the column, delay out
VEHICLES = {
    "Tiger_II": ("SM_VEL_Still_TigerII", (-6120, -31150, 176), 14, (LANE, -30300), 1, 0.0, 6.0),
    "Panzer_IV": ("SM_VEL_Still_PanzerIV", (-6050, -32120, 188), 14, (LANE, -31400), 1, 1.5, 9.5),
    "Tiger_I": ("SM_VEL_Still_TigerH1", (-6080, -33060, 180), 14, (LANE, -32450), 1, 3.0, 13.0),
    "Panther": ("SM_VEL_Still_PantherG", (-6120, -34750, 183), 14, (LANE, -33650), 1, 4.5, 16.5),
    "Jagdpanther": ("SM_VEL_Still_JagdPanther", (-6350, -26850, 180), 14, (LANE, -28250), -1, 2.0, 19.6),
    "Truck_A": ("SM_VEL_Still_OpelSupply", (-11000, -28150, -90), 0, (-11150, -28650), -1, 1.0, 0.0),
    "Truck_B": ("SM_VEL_Still_OpelSupply", (-10960, -27050, -84), 0, (-11150, -27750), -1, 2.0, 2.5),
}
STAYS = ("SM_Tiger1_H_Hull", B + "GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Meshes/H1/SM_Tiger1_H_Hull", (-6330, -24450, 86), 62)       # a hull nobody will finish


def drives():
    out = {}
    for name, (mesh, (x, y, yaw), up, spot, side, d0, d1) in VEHICLES.items():
        if name.startswith("Truck"):
            a = eased([(x, y), (x - 60, (y + spot[1]) / 2), spot])
            b = eased([spot, (spot[0] - 150, spot[1] - 500), (-12060, CROSS - 500)] + ROAD[1:])
        else:
            a, b = way((x, y), spot, side, yaw), way_out(spot, side)
        n = min(4, len(a) - 1)
        out[name] = dict(mesh=mesh, yaw=yaw, to_column=[(p[0], p[1], up * max(0, 1 - i / n)) for i, p in enumerate(a)], out=[(*p, 0.0) for p in b], delays=(d0, d1))
    return out


# ------------------------------------------------------------------ yard: (piece, x, y, yaw)
YARD_PROPS = [
    ("Engine", -6300, -35900, 80), ("Bench", -5650, -35850, 0), ("Wheels", -5760, -32700, 20), ("Scrap", -6350, -36950, 40), ("Barrels", -6250, -30150, 84),
    ("Tracks", -5900, -29250, 95), ("Coal", -5700, -26800, 180), ("Bench", -5620, -31650, 4), ("Wheels", -6560, -29300, 200), ("Engine", -5650, -28350, 176),
    ("Scrap", -6150, -23350, 130), ("Tracks", -8750, -23300, 88), ("Barrels", -10650, -31300, 4),
]
KIT_PROPS = [                                                                  # existing assets: barrels and cans in groups, never alone in a row
    (SHED_SIDE + "SM_BF_Barrel_3_Oil", -5560, -33280, 15), (SHED_SIDE + "SM_BF_Barrel_3_Oil", -5620, -33200, 80), (SHED_SIDE + "SM_BF_Barrel_3_Oil", -5545, -33120, 200),
    (SHED_SIDE + "SM_BF_Barrel_3_Oil", -9080, -28650, 40), (SHED_SIDE + "SM_BF_Barrel_3_Oil", -9090, -28560, 130), (SHED_SIDE + "SM_BF_Barrel_3_Oil", -5600, -30450, 60), (SHED_SIDE + "SM_BF_Barrel_3_Oil", -5540, -30380, 190),
]
PAVING = [                                                                     # setts before the doors, straight side at the wall; slabs under every stand
    ("Setts_A", -5580, -34430, 1), ("Setts_B", -5535, -33300, -2), ("Setts_A", -5580, -30960, -1), ("Setts_B", -5530, -29820, 1), ("Setts_A", -5585, -28720, 2), ("Setts_A", -5590, -26330, 0),
] + [("Slabs", x, y, yaw) for (x, y, yaw) in [v[1] for v in VEHICLES.values() if v[0] != "SM_VEL_Still_OpelSupply"] + [STAYS[2]]]


def along(points):
    """The way as a function: cm driven -> (x, y, heading in degrees, degrees turned within 3 m)."""
    far = [0.0]
    for a, b in zip(points, points[1:]):
        far.append(far[-1] + math.dist(a[:2], b[:2]))

    def at(s):
        s = max(0.0, min(far[-1], s))
        i = max(1, min(len(far) - 1, next((n for n, f in enumerate(far) if f >= s), len(far) - 1)))
        t = (s - far[i - 1]) / max(1e-6, far[i] - far[i - 1])
        return tuple(points[i - 1][q] + t * (points[i][q] - points[i - 1][q]) for q in (0, 1))

    def head(s):
        a, b = at(s - 60), at(s + 60)
        return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return far[-1], lambda s: (*at(s), head(s), (head(s + 150) - head(s - 150) + 180) % 360 - 180)


GATES = [(-5930, -31010), (-5920, -33190), (-5930, -34500), (-5960, -26380)]      # before the four doors: here all prints end in one churned place
CHURNED = [("Churn_%s" % "ABC"[i % 3], x, y, 90 + 7 * i, (520 + 25 * i, 640 - 20 * i)) for i, (x, y) in enumerate(GATES)] + [
    ("Churn_B", LANE + 60, -30900, 20, (560, 620)), ("Churn_C", LANE - 40, -33300, 130, (600, 540)), ("Churn_A", LANE + 40, -28500, 250, (540, 600)), ("Churn_A", -8300, CROSS, 70, (640, 560))]      # where the ways meet in the lane, and at the crossing


def yard_prints():
    """Remains of tracks, 1 to 3 m each, along the ways really driven. In the turns they are smeared, where two ways meet churned; no print is laid across another."""
    import random
    rng, d, out, laid = random.Random(7), drives(), [], []

    def lay(points, across, keep=.62, tyre=False, start=0.0):
        long, at = along(points)
        s = start + rng.uniform(60, 200)
        while s < long - 60:
            x, y, yaw, turned = at(s)
            half = rng.uniform(150, 215)
            s += half * rng.uniform(1.25, 2.1)
            if rng.random() > keep or any(math.hypot(x - c[1], y - c[2]) < .62 * min(c[4]) for c in CHURNED):
                continue
            near = [q for q in laid if math.hypot(x - q[0], y - q[1]) < 250]
            if any(abs(math.sin(math.radians(yaw - q[2]))) > .3 for q in near) or len(near) > 1:
                continue
            laid.append((x, y, yaw))
            if tyre:
                cell = rng.choice(("Tyre_A", "Tyre_B"))
            elif abs(turned) > 16:
                cell, half = rng.choice(("Smear_A", "Smear_B")), rng.uniform(210, 270)
            else:
                cell = rng.choice(("Print_A", "Print_B", "Print_C", "Print_D", "Filled_A", "Filled_B", "Side_A", "Side_B"))
            out.append((cell, x + rng.uniform(-22, 22), y + rng.uniform(-22, 22), yaw - 90 + rng.uniform(-5, 5) + 180 * (rng.random() < .5), (half, across * rng.uniform(.96, 1.04) * (1.25 if cell.startswith("Smear") else 1))))
    for n, across in (("Tiger_II", 215), ("Tiger_I", 210), ("Panther", 200), ("Jagdpanther", 200)):
        lay(d[n]["to_column"], across, .75, start=150)
    lay([(LANE + 45 * math.sin(y / 610.0) + 60 * math.sin(y / 1730.0), y) for y in range(-36700, -24000, 150)], 205, .60)
    lay([p for p in d["Tiger_I"]["out"] if p[1] > -30250 and p[0] > -8350], 210, .7)
    lay([p for p in d["Tiger_I"]["out"] if -11900 < p[0] < -9650], 210, .7)
    for n in ("Truck_A", "Truck_B"):
        lay(d[n]["to_column"], 260, .8, tyre=True)
    clods = [("Clods", x + rng.uniform(-330, 330), y + rng.uniform(-330, 330), rng.uniform(0, 360), rng.uniform(170, 280)) for x, y in GATES + [(LANE, -29700), (LANE, -32100), (LANE, -34300), (LANE, -27300)]]
    return CHURNED + out + clods


YARD_DECALS = [                                                                # cell, x, y, yaw, half size cm (or: along, across)
    ("Mud", LANE + 160, -29350, 0, (760, 520)), ("Mud", LANE - 90, -32050, 70, (560, 700)), ("Mud", LANE + 130, -34700, 200, (820, 560)), ("Mud", LANE - 60, -36500, 96, (480, 610)), ("Mud", LANE + 90, -27050, 148, (700, 500)), ("Mud", LANE - 20, -25100, 33, (520, 660)),
    ("Mud", -6560, -32650, 52, (360, 470)), ("Mud", -6700, -28150, 263, (520, 400)), ("Mud", -9900, -29600, 95, (600, 470)), ("Mud", -10800, -29750, 14, (430, 540)), ("Mud", -10350, -25450, 81, (380, 500)),
    ("Mud", -6350, -30000, 40, (420, 340)), ("Mud", -6500, -33900, 115, (380, 460)), ("Mud", -6450, -25600, 75, (400, 480)),      # trodden ground between the stands
] + yard_prints() + [
    ("Oil_A", -6150, -31150, 20, 260), ("Oil_B", -6050, -32120, 140, 230), ("Oil_C", -6100, -33060, 250, 260), ("Oil_D", -6150, -34750, 60, 270), ("Oil_A", -6380, -26850, 300, 230), ("Oil_C", -6330, -24450, 90, 250),
    ("Drips_A", -6500, -30450, 0, 260), ("Drips_B", -6550, -35300, 90, 240), ("Drips_A", -6300, -28700, 200, 220), ("Oil_D", -5620, -34300, 10, 150), ("Drips_B", -5700, -30900, 40, 200),
    ("Coal_A", -5850, -26700, 30, 260), ("Coal_B", -5700, -27250, 120, 220), ("Ash", -5930, -27420, 80, 130), ("Swarf", -5750, -35600, 0, 200), ("Swarf", -5750, -31500, 90, 200), ("RedLead", -6420, -30150, 10, 150),
]
LOADS = {"Truck_A": ("SM_VEL_Yard_Load_A", -140, 0, 108, 0), "Truck_B": ("SM_VEL_Yard_Load_B", -140, 0, 108, 0)}                       # on the bed of the truck (its own frame)
if __name__ == "__main__":
    for k, v in drives().items():
        print(k, len(v["to_column"]), len(v["out"]), [round(q) for q in v["out"][-1]], "faces %.0f" % math.degrees(math.atan2(v["to_column"][-1][1] - v["to_column"][-2][1], v["to_column"][-1][0] - v["to_column"][-2][0])), "%.0f m out" % (sum(math.dist(a, b) for a, b in zip(v["out"], v["out"][1:])) / 100))
