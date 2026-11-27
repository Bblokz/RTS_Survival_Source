"""Polish rounds for Field_OreViadukt (owner 2026-11-27: 3 rounds of landscaping, layer blending, decals, POIs, each
followed by an adversarial review; MapDesigner/ConvoyMaps/POLISH_ROUNDS.md). Runs in the build editor:

    import ovk_polish as op; op.step_pois(); op.step_decals(); op.step_life()

Every actor has the label prefix OVK_P_ and sits under OreViadukt/Polish/, so each step clears and redoes its part.
All props are pushed clear of the main road (14 m + their own radius), the fuel branch, the tracks and the ramps; the
nav check after each round proves the convoy path, the branch and the ford still work.
"""
import math
import random

import unreal

import ovk_map_build as ob

P = "OVK_P_"
FOLDER = "Polish/"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DEST = ENV + "DestructableEnvActor/"
ORE = ENV + "OreMountains/"
FLORA = ORE + "MineralFlora/"
DECALS = {
    "scree_fan": ORE + "CliffKit/Decals/CliffStones/MI_CliffStoneDecal_ScreeFan",
    "rubble_strip": ORE + "CliffKit/Decals/CliffStones/MI_CliffStoneDecal_RubbleStrip",
    "fine_gravel": ORE + "CliffKit/Decals/CliffStones/MI_CliffStoneDecal_FineGravel",
    "chip_scatter": ORE + "CliffKit/Decals/CliffStones/MI_CliffStoneDecal_ChipScatter",
    "half_slab": ORE + "CliffKit/Decals/CliffStones/MI_CliffStoneDecal_HalfBuriedSlab",
    "dust_spill": ENV + "Splines/GroundPath/Decals/MI_PathDecal_DustSpill",
    "mud_churn": ENV + "Splines/GroundPath/Decals/MI_PathDecal_MudChurn",
    "rut_fade": ENV + "Splines/GroundPath/Decals/MI_PathDecal_RutFade",
    "gravel": "/Game/Megascans/Decals/Gravel_vcedbbxh/MI_Gravel_vcedbbxh_1K",
    "arid_debris": "/Game/Megascans/Decals/Arid_Debris_vbzebfrh/MI_Arid_Debris_vbzebfrh_2K",
    "damp_patch": ORE + "CliffKit/Decals/MI_OreCliffDecal_DampPatch",
    "lichen": ORE + "CliffKit/Decals/MI_OreCliffDecal_LichenCrust",
    "soot_fallout": ORE + "CliffKit/Decals/MI_OreCliffDecal_SootFallout",
    "rust_wash": ORE + "CliffKit/Decals/MI_OreCliffDecal_RustWash",
    "ore_fines": ORE + "CliffKit/Decals/MI_OreCliffDecal_OreFines",
    "flour_fan": ORE + "CliffKit/Decals/MI_OreCliffDecal_RockFlourFan",
}
DECAL_FADE_SCREEN_SIZE = 0.01
DECAL_SORT_ORDER = 2
REPORT = []


def log(text):
    REPORT.append(str(text))
    ob.log("polish " + str(text))


# ---- clearance -----------------------------------------------------------------------------------------------------
def _lines():
    main = ob.W.path("main_road")["points"]
    others = [ob.W.path(p)["points"] for p in ("branch_track", "ne_track", "sw_track", "trestle_track")]
    ramps = [f.get("centreline") or f["points"] for f in ob.L()["features"] if f["kind"] == "ramp"]
    return main, others, ramps


def clearance(x, y):
    """(main road, other tracks, ramps, gorge axis) distances in cm."""
    main, others, ramps = _lines()
    return (ob.W.dist_polyline(x, y, main), min(ob.W.dist_polyline(x, y, o) for o in others),
            min(ob.W.dist_polyline(x, y, r) for r in ramps if len(r) > 1), ob.gorge_dist(x, y))


def is_clear(x, y, radius, allow_gorge_floor=False):
    m, o, r, g = clearance(x, y)
    rim = ob.L()["gorge"]["rim_cm"]
    floor = ob.L()["gorge"]["floor_edge_cm"]
    if m < ob.MAIN_ROAD_CLEAR + radius or o < 600.0 + radius or r < 900.0 + radius:
        return False
    if allow_gorge_floor:
        return g < floor - 300.0 - radius and g > 900.0 + radius or g > rim + 400.0 + radius
    return g > rim + 400.0 + radius


def push_clear(x, y, radius, step=200.0, tries=40, allow_gorge_floor=False):
    """Move a point away from the main road until it is clear (or give up)."""
    main = ob.W.path("main_road")["points"]
    for _ in range(tries):
        if is_clear(x, y, radius, allow_gorge_floor):
            return x, y
        # direction away from the nearest road point
        best, q = 1e18, None
        for (ax, ay), (bx, by) in zip(main, main[1:]):
            dx, dy = bx - ax, by - ay
            t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-9)))
            px, py = ax + t * dx, ay + t * dy
            dd = math.hypot(x - px, y - py)
            if dd < best:
                best, q = dd, (px, py)
        vx, vy = x - q[0], y - q[1]
        n = math.hypot(vx, vy) or 1.0
        x, y = x + vx / n * step, y + vy / n * step
    return None


def _spawn(asset, label, x, y, yaw, folder, radius=300.0, owner=None, scale=None, dz=0.0, allow_gorge_floor=False):
    spot = push_clear(x, y, radius, allow_gorge_floor=allow_gorge_floor)
    if spot is None:
        log("SKIP %s at (%.0f, %.0f): no clear spot" % (label, x, y))
        return None
    x, y = spot
    actor = ob.spawn_bp(asset, P + label, x, y, yaw, FOLDER + folder, dz=dz, owner=owner, scale=scale)
    actor.set_actor_label(P + label)
    return actor


def _off(p, dx, dy):
    return p[0] + dx, p[1] + dy


# ---- POIs ----------------------------------------------------------------------------------------------------------
def step_pois():
    """Round 1 POIs from existing kits: the wreck of an earlier ambush at the NE abutment, a knocked-out Pz III by the
    rim woods, old roadblock remains at the SW viaduct head, sandbags at the depot, buried armour on the heap and in
    the bend, mineral flora along the rim and round the metal, dead-tree logs as cover."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "POI_")
    rng = random.Random(1946)
    placed = []

    def add(asset, name, x, y, yaw, folder, radius=300.0, **kw):
        a = _spawn(asset, "POI_" + name, x, y, yaw, folder, radius, **kw)
        if a is not None:
            placed.append(name)
        return a

    b1, b2, b3 = ob.xy("b1_abutment"), ob.xy("b2_rimwoods"), ob.xy("b3_heap")
    # 1. NE abutment: a T-34 from the first ambush on this bridge, logs beside it (cover over the deck end)
    add(DEST + "Military/DestTanks/BP_Env_DestroyedT34", "Abutment_T34", *_off(b1, -1200.0, 2200.0), 205.0,
        "AbutmentWreck", radius=500.0)
    for k, (dx, dy, yaw) in enumerate(((-300.0, 3300.0, 70.0), (-2200.0, 1500.0, 140.0), (-2600.0, 2900.0, 20.0))):
        add(DEST + "NaturalCover/Logs/BP_Cover_Log%d" % (k + 1), "Abutment_Log%d" % k, *_off(b1, dx, dy), yaw,
            "AbutmentWreck", radius=350.0)
    # 2. rim woods: a burnt Pz III that got this far, crew dugout of logs
    add(DEST + "Military/DestTanks/BP_Env_DestroyedPzIII", "RimWoods_PzIII", *_off(b2, 1500.0, 2600.0), 30.0,
        "RimWoodsWreck", radius=500.0)
    add(DEST + "NaturalCover/Logs/BP_Cover_Log2", "RimWoods_Log", *_off(b2, 2600.0, 3600.0), 115.0,
        "RimWoodsWreck", radius=350.0)
    # 3. SW viaduct head: the remains of an old roadblock pushed off the road (hedgehogs + wire on the verges)
    via_sw, _ = ob.crossing_ends("viaduct")
    for side in (-1, 1):
        a = math.radians(ob.CROSSINGS["viaduct"]["yaw_deg"])
        bx = via_sw[0] - math.cos(a) * 1800.0 - math.sin(a) * side * 1700.0
        by = via_sw[1] - math.sin(a) * 1800.0 + math.cos(a) * side * 1700.0
        for k in range(3):
            add(DEST + "Military/Barricades/BP_Military_Dest_Hedgehog", "Roadblock_%d_%d" % (side, k),
                bx + rng.uniform(-350, 350), by + rng.uniform(-350, 350), rng.uniform(0, 360), "OldRoadblock",
                radius=200.0)
        add(DEST + "Military/Barricades/BP_Military_Dest_BarbedWireLong", "Roadblock_Wire_%d" % side,
            bx - math.cos(a) * 700.0, by - math.sin(a) * 700.0, ob.CROSSINGS["viaduct"]["yaw_deg"] + 90.0,
            "OldRoadblock", radius=400.0)
    # 4. fuel depot: a sandbag post by the barrier (the guards' cover when the column stands)
    st = ob.xy("convoy_stop")
    add(DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_LongArc", "Depot_Sandbags", st[0] - 2300.0, st[1] + 900.0,
        0.0, "FuelDepot", radius=350.0)
    add(DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_Cornered", "Depot_Sandbags2", st[0] - 2400.0, st[1] - 1500.0,
        180.0, "FuelDepot", radius=300.0)
    # 5. buried 1945 armour: a StuG on the heap's flank (cover + scavenge), a Wespe inside the trestle bend
    add(ORE + "BuriedArmour/BP_BuriedArmour_StuGIII", "Buried_StuG", *_off(b3, -2300.0, 1500.0), 160.0, "BuriedArmour",
        radius=450.0, dz=-40.0)
    add(ORE + "BuriedArmour/BP_BuriedArmour_Wespe", "Buried_Wespe", 21800.0, -5200.0, 250.0, "BuriedArmour", radius=450.0,
        dz=-40.0)
    # 6. mineral flora: rust and ochre clumps along the rim, round the metal, a few red/ochre trees at the wood edges
    bushes = ("RustHeath", "RedDogwood", "RedBilberryMat", "RustRowan", "OchreBroom", "OchreBracken", "OchreTussock")
    spots = []
    for fid in ("metal_ne",):
        for p in ob.feat(fid)["points"]:
            for k in range(3):
                a = rng.uniform(0, 2 * math.pi)
                spots.append((p[0] + math.cos(a) * rng.uniform(500, 1100), p[1] + math.sin(a) * rng.uniform(500, 1100)))
    g = ob.L()["gorge"]
    axis = [tuple(p) for p in g["axis"]]
    total = ob.polyline_s(axis)[-1]
    s = 3000.0
    while s < total - 3000.0:
        p0, p1 = ob.point_at(axis, s), ob.point_at(axis, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        side = rng.choice((-1, 1))
        dd = g["rim_cm"] + rng.uniform(900.0, 2200.0)
        x, y = p0[0] + side * ty / n * dd, p0[1] - side * tx / n * dd
        b = ob.L()["bounds"]
        if b["xmin"] + 500 < x < b["xmax"] - 500 and b["ymin"] + 500 < y < b["ymax"] - 500:
            spots.append((x, y))
        s += rng.uniform(4500.0, 8000.0)
    # round 2: groups of 2-3 of one muted kind, slightly smaller, red ones rare (critique r1 #9)
    muted = ("OchreTussock",)                                   # final: only the muted tussock (critique r3 #9)
    for k, (x, y) in enumerate(spots):
        kind = rng.choice(muted)
        for m in range(2):
            add(FLORA + "Bushes/BP_OreFlora_" + kind, "Flora_Bush_%02d_%d" % (k, m), x + rng.uniform(-450, 450),
                y + rng.uniform(-450, 450), rng.uniform(0, 360), "MineralFlora", radius=300.0, scale=(0.85, 0.85, 0.85))
    trees = (("RustSpruce_8m", (16800.0, 6400.0)), ("OchreLarch_7m", (2200.0, 24800.0)), ("RustSpruce_8m", (-22500.0, -15500.0)), ("OchreLarch_7m", (9500.0, 9800.0)))
    for k, (kind, (x, y)) in enumerate(trees):
        add(FLORA + "Trees/BP_OreFlora_" + kind, "Flora_Tree_%02d" % k, x, y, rng.uniform(0, 360), "MineralFlora", radius=400.0)
    log("pois: removed %d, placed %d: %s" % (removed, len(placed), placed))
    return placed


# ---- decals --------------------------------------------------------------------------------------------------------
def _decal(mats, key, label, x, y, yaw, half_y, half_z, depth=150.0, folder="Decals"):
    mat = mats.get(key)
    if mat is None:
        return None
    z = ob.ground_or_deck(x, y)
    actor = ob.actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(x, y, z),
                                                   unreal.Rotator(roll=0.0, pitch=-90.0, yaw=yaw))
    comp = actor.get_editor_property("decal")
    comp.set_editor_property("decal_material", mat)
    comp.set_editor_property("decal_size", unreal.Vector(depth, half_y, half_z))
    comp.set_editor_property("fade_screen_size", DECAL_FADE_SCREEN_SIZE)
    comp.set_editor_property("sort_order", DECAL_SORT_ORDER)
    actor.set_actor_label(P + "Decal_" + label)
    actor.set_folder_path(ob.FOLDER + FOLDER + folder + "/" + key)
    return actor


def step_decals():
    """Fitted-depth ground decals (Ore life pass rules: projected straight down, depth fitted to the relief, small,
    default fade): scree fans and damp patches on the gorge floor, rubble strips and chips on the rim lip, dust spills
    and ruts at the road junctions and verges, oil/mud at the depot and shaft 7, gravel and debris round the start."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Decal_")
    mats = {k: unreal.load_asset(v) for k, v in DECALS.items()}
    missing = sorted(k for k, v in mats.items() if v is None)
    rng = random.Random(1947)
    g = ob.L()["gorge"]
    b = ob.L()["bounds"]
    axis = [tuple(p) for p in g["axis"]]
    total = ob.polyline_s(axis)[-1]
    count = 0

    def inside(x, y, m=300.0):
        return b["xmin"] + m < x < b["xmax"] - m and b["ymin"] + m < y < b["ymax"] - m

    s = 1500.0
    k = 0
    while s < total - 1500.0:
        p0, p1 = ob.point_at(axis, s), ob.point_at(axis, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        nx, ny = ty / n, -tx / n
        axis_yaw = math.degrees(math.atan2(ty, tx))
        for side in (-1, 1):
            # wall foot: scree fans pointing at the river (their Y half-size runs down the fan)
            dd = g["floor_edge_cm"] - rng.uniform(200.0, 500.0)
            x, y = p0[0] + side * nx * dd, p0[1] + side * ny * dd
            if inside(x, y) and not ob.on_crossing(x, y, "viaduct", 600.0) and not ob.on_crossing(x, y, "trestle", 400.0):
                key = rng.choice(("scree_fan", "scree_fan", "rubble_strip", "flour_fan"))
                if _decal(mats, key, "Foot_%d_%d" % (k, side), x, y, axis_yaw + rng.uniform(-15, 15),
                          rng.uniform(250, 420), rng.uniform(350, 600), depth=120.0):
                    count += 1
            # rim lip: rubble strips and chips along the edge on the upland
            dd = g["rim_cm"] + rng.uniform(150.0, 600.0)
            x, y = p0[0] + side * nx * dd, p0[1] + side * ny * dd
            if inside(x, y) and ob.W.dist_polyline(x, y, ob.W.path("main_road")["points"]) > 1300.0 \
                    and not ob.on_crossing(x, y, "viaduct", 900.0):
                key = rng.choice(("rubble_strip", "chip_scatter", "fine_gravel", "lichen"))
                if _decal(mats, key, "Rim_%d_%d" % (k, side), x, y, axis_yaw + rng.uniform(-10, 10),
                          rng.uniform(150, 260), rng.uniform(300, 520), depth=110.0):
                    count += 1
        # river banks: damp patches
        if rng.random() < 0.6:
            side = rng.choice((-1, 1))
            dd = g["river_half_cm"] + rng.uniform(250.0, 700.0)
            x, y = p0[0] + side * nx * dd, p0[1] + side * ny * dd
            if inside(x, y) and not ob.on_crossing(x, y, "viaduct", 400.0):
                if _decal(mats, "damp_patch", "Bank_%d" % k, x, y, rng.uniform(0, 360), rng.uniform(250, 400),
                          rng.uniform(300, 500), depth=110.0):
                    count += 1
        s += rng.uniform(1800.0, 2800.0)
        k += 1
    # road: dust spills where tracks meet the road, ruts on the verges in dashes
    main = [tuple(p) for p in ob.W.path("main_road")["points"]]
    for pid in ("branch_track", "ne_track", "trestle_track", "sw_track"):
        pts = ob.W.path(pid)["points"]
        for end in (pts[0], pts[-1]):
            if ob.W.dist_polyline(end[0], end[1], main) < 2500.0 and inside(*end):
                if _decal(mats, "dust_spill", "Junction_%s_%d" % (pid, int(end[0])), end[0], end[1], rng.uniform(0, 360),
                          500.0, 700.0, depth=100.0):
                    count += 1
    s_main = ob.polyline_s(main)[-1]
    s = 1500.0
    while s < s_main - 1500.0:
        p0, p1 = ob.point_at(main, s), ob.point_at(main, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        side = rng.choice((-1, 1))
        x, y = p0[0] + side * ty / n * 1050.0, p0[1] - side * tx / n * 1050.0
        if inside(x, y) and not ob.on_crossing(x, y, "viaduct", 300.0) and ob.gorge_dist(x, y) > g["rim_cm"] + 300.0:
            key = rng.choice(("rut_fade", "gravel", "dust_spill"))
            if _decal(mats, key, "Verge_%d" % int(s), x, y, math.degrees(math.atan2(ty, tx)) + 90.0 * (key != "rut_fade"),
                      rng.uniform(150, 250), rng.uniform(400, 700), depth=100.0):
                count += 1
        s += rng.uniform(3500.0, 6000.0)
    # depot + shaft 7: oil/mud and ore fines
    for fid, keys in (("convoy_stop", ("mud_churn", "soot_fallout", "gravel")),
                      ("branch_dest", ("ore_fines", "rust_wash", "mud_churn", "gravel"))):
        c = ob.xy(fid)
        for j in range(6):
            x, y = c[0] + rng.uniform(-2200, 1000), c[1] + rng.uniform(-1800, 1800)
            if ob.W.dist_polyline(x, y, main) < 700.0:
                continue
            if _decal(mats, rng.choice(keys), "%s_%d" % (fid, j), x, y, rng.uniform(0, 360), rng.uniform(150, 300),
                      rng.uniform(200, 380), depth=100.0):
                count += 1
    # player start: worn gravel and debris round the HQ
    h = ob.xy("hq")
    for j in range(10):
        a, r = rng.uniform(0, 2 * math.pi), rng.uniform(1200, 3800)
        x, y = h[0] + math.cos(a) * r, h[1] + math.sin(a) * r
        if _decal(mats, rng.choice(("gravel", "arid_debris", "fine_gravel")), "Start_%d" % j, x, y, rng.uniform(0, 360),
                  rng.uniform(200, 350), rng.uniform(250, 450), depth=100.0):
            count += 1
    log("decals: removed %d, placed %d, missing %s" % (removed, count, missing))
    return count


# ---- life ----------------------------------------------------------------------------------------------------------
ANIMALS = {
    "crow": ENV + "Animated/Birds/DesertFlocks/BP_BirdFlock_Crow",
    "raven": ENV + "Animated/Birds/DesertFlocks/BP_BirdFlock_InkRaven",
}


def step_life():
    """Crows over the gorge and the viaduct, ravens at shaft 7 (VAT flocks, as on Ger_2ndOreMountains)."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Life_")
    placed = []
    via = ob.CROSSINGS["viaduct"]["centre_cm"]
    for name, kind, (x, y) in (("Raven_Viaduct", "raven", (via[0] + 2500.0, via[1] - 2500.0)),
                               ("Raven_Gorge", "raven", (12000.0, -9000.0)),
                               ("Raven_Shaft7", "raven", tuple(ob.xy("branch_dest")))):
        cls = unreal.EditorAssetLibrary.load_blueprint_class(ANIMALS[kind])
        if cls is None:
            log("missing " + ANIMALS[kind])
            continue
        actor = ob.actors_sub().spawn_actor_from_class(cls, unreal.Vector(x, y, ob.gz(x, y)), unreal.Rotator(0, 0, 0))
        actor.set_actor_label(P + "Life_" + name)
        actor.set_folder_path(ob.FOLDER + FOLDER + "Life")
        placed.append(name)
    log("life: removed %d, placed %s" % (removed, placed))
    return placed


# =====================================================================================================================
# Round 2 (critique_r1.md): density, depot yard, gorge floor, heap/crag/trestle track, neutral decals, deck dirt
# =====================================================================================================================
STONES = ENV + "GroundStones/Meshes/SM_GS_"
TUFTS = ENV + "GroundFoliage/Meshes/SM_GF_"
ROCKS = ORE + "CrushableRocks/Blueprints/BP_OreRock_"
ROCK_M = ("M01_Block", "M02_Wedge", "M03_Slab", "M04_Split", "M05_Stack", "M06_Chunk", "M07_Tilted", "M08_Long")
ROCK_S = ("S01_Block", "S02_Wedge", "S03_Slab", "S04_Chunk", "S05_Split", "S06_Shard", "S07_Low", "S08_Pair")
# neutral decals only: the CliffStone / cliff-face decals read orange, bluish or square on the ground (story map life
# pass dropped them too; critique r1 #7, #9)
NEUTRAL = ("gravel", "arid_debris", "dust_spill", "rut_fade", "mud_churn", "damp_patch")
DECALS["bones"] = "/Game/Megascans/Decals/Scattered_Bones_uk1ceb1h/MI_Scattered_Bones_uk1ceb1h_4K"


def _field(seed, cell_cm):
    """Cheap value noise 0..1 at world (x, y) on a cell_cm lattice (bilinear), deterministic."""
    def h(i, j):
        v = math.sin(i * 127.1 + j * 311.7 + seed * 74.7) * 43758.5453
        return v - math.floor(v)

    def f(x, y):
        fx, fy = x / cell_cm, y / cell_cm
        i, j = math.floor(fx), math.floor(fy)
        tx, ty = fx - i, fy - j
        tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
        a, b, c, d = h(i, j), h(i + 1, j), h(i, j + 1), h(i + 1, j + 1)
        return a * (1 - tx) * (1 - ty) + b * tx * (1 - ty) + c * (1 - tx) * ty + d * tx * ty
    return f


def _zone_weight(x, y, g, main, hq, extra):
    """0..1 how much stone/tuft detail a spot wants (rim lip, wall foot, banks, heaps, crag, verges, start ring)."""
    d = ob.gorge_dist(x, y)
    rim, floor, river = g["rim_cm"], g["floor_edge_cm"], g["river_half_cm"]
    if floor <= d < rim:
        return 0.0                                              # the walls carry the cliff kit
    w = 0.12                                                    # open ground: sparse clumps
    if rim <= d < rim + 1100.0:
        w = 0.9
    elif floor - 1100.0 <= d < floor:
        w = 0.85
    elif river + 80.0 <= d < river + 600.0:
        w = 0.7
    elif d < floor - 1100.0:
        w = 0.35
    rd = ob.W.dist_polyline(x, y, main)
    if rd < 1250.0:
        return 0.0
    if rd < 2300.0:
        w = max(w, 0.35)
    for (cx, cy, r, ww) in extra:
        if math.hypot(x - cx, y - cy) < r:
            w = max(w, ww)
    dh = math.hypot(x - hq[0], y - hq[1])
    if dh < 4200.0:
        return 0.0                                              # the HQ build area stays clean
    if dh < 6800.0:
        w = max(w, 0.45)
    return w


def step_stones():
    """Instanced ground stones (SM_GS_*, no collision, no nav effect) in clumps of touching pieces, 70 % small, a few
    stragglers, sunk a third; dense on the rim lip, the wall foot, the banks, the heap, the crag and round the start,
    sparse clumps over the open upland (critique r1 #1, #4, #5). Dry tufts and litter in the same places."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Stones_") + ob.W.clear_prefix(P + "Tufts_")
    rng = random.Random(2026)
    g = ob.L()["gorge"]
    b = ob.L()["bounds"]
    main = ob.W.path("main_road")["points"]
    hq = ob.xy("hq")
    extra = [(ob.xy("b3_heap")[0], ob.xy("b3_heap")[1], 3200.0, 0.95),
             (ob.W.region("knoll_radio")["centre"][0], ob.W.region("knoll_radio")["centre"][1], 2600.0, 0.9),
             (ob.W.region("crag_exit")["centre"][0], ob.W.region("crag_exit")["centre"][1], 2600.0, 0.95),
             (ob.xy("branch_dest")[0] - 1700.0, ob.xy("branch_dest")[1] + 1400.0, 1500.0, 0.9)]
    clump = _field(11, 350.0)
    patch = _field(12, 1500.0)
    stone_kinds = {"Chunk_A": 0.2, "Chunk_B": 0.2, "Chunk_C": 0.16, "Chunk_D": 0.12, "Slab_A": 0.1, "Slab_B": 0.08,
                   "Long_A": 0.08, "Long_B": 0.06}
    for fid in ("b1_abutment",):
        extra.append((ob.xy(fid)[0] - 1500.0, ob.xy(fid)[1] + 2200.0, 2500.0, 0.85))
    for lab in ("OVK_P_POI_Buried_StuG", "OVK_P_POI_Buried_Wespe"):
        a = ob.W.by_label().get(lab)
        if a is not None:
            loc = a.get_actor_location()
            extra.append((loc.x, loc.y, 900.0, 0.95))
    for p in ob.feat("metal_gorge")["points"]:
        extra.append((p[0], p[1], 800.0, 0.95))
    kinds = list(stone_kinds)
    weights = [stone_kinds[k] for k in kinds]
    groups = {}
    tuft_groups = {}
    spacing = 260.0
    x = b["xmin"] + 200.0
    while x < b["xmax"] - 200.0:
        y = b["ymin"] + 200.0
        while y < b["ymax"] - 200.0:
            px, py = x + rng.uniform(0, spacing), y + rng.uniform(0, spacing)
            y += spacing
            if ob.on_crossing(px, py, "viaduct", 300.0) or ob.on_crossing(px, py, "trestle", 300.0):
                continue
            w = _zone_weight(px, py, g, main, hq, extra)
            if w <= 0.0:
                continue
            c = clump(px, py)
            if c < 1.0 - 0.55 * w and rng.random() > 0.04 * w:
                # tufts like the gaps between the stone clumps
                if rng.random() < 0.10 * w * patch(px, py):
                    kind = rng.choice(("DryTuft_A", "DryTuft_B", "DryTuft_B"))
                    tuft_groups.setdefault(kind, []).append((px, py, rng.uniform(0, 360), rng.uniform(0.8, 1.4)))
                continue
            n = 1 + int(3 * w * c)
            for _ in range(n):
                qx, qy = px + rng.uniform(-120, 120), py + rng.uniform(-120, 120)
                roll = rng.random()
                s = rng.uniform(0.5, 0.8) if roll < 0.7 else (rng.uniform(0.8, 1.25) if roll < 0.95 else rng.uniform(1.25, 1.9))
                groups.setdefault(rng.choices(kinds, weights)[0], []).append((qx, qy, rng.uniform(0, 360), s))
        x += spacing
    total = 0
    for kind, items in sorted(groups.items()):
        mesh = unreal.load_asset(STONES + kind)
        if mesh is None:
            log("missing stone " + kind)
            continue
        tf = [unreal.Transform(unreal.Vector(px, py, ob.ground_or_deck(px, py) - 12.0 * s), unreal.Rotator(0.0, 0.0, yaw),
                               unreal.Vector(s, s, s)) for px, py, yaw, s in items]
        ob._instance_actor(P + "Stones_" + kind, ob.FOLDER + FOLDER + "Stones", mesh, tf)
        total += len(items)
    tufts = 0
    for kind, items in sorted(tuft_groups.items()):
        mesh = unreal.load_asset(TUFTS + kind)
        if mesh is None:
            log("missing tuft " + kind)
            continue
        tf = [unreal.Transform(unreal.Vector(px, py, ob.ground_or_deck(px, py) - 3.0), unreal.Rotator(0.0, 0.0, yaw),
                               unreal.Vector(s, s, s)) for px, py, yaw, s in items]
        ob._instance_actor(P + "Tufts_" + kind, ob.FOLDER + FOLDER + "Tufts", mesh, tf)
        tufts += len(items)
    log("stones: removed %d, %d stones in %d kinds, %d tufts" % (removed, total, len(groups), tufts))
    return total, tufts


def step_dress_r2():
    """Rock clusters over the open upland, logs at wood edges and on the gorge floor, a ring of clusters and a log
    pile round the start, the depot yard built up, the exit crag as real rock, shaft 7 props, the trestle's NE foot
    track (critique r1 #1, #2, #4, #5, #7)."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "R2_")
    rng = random.Random(2027)
    placed = []

    def add(asset, name, x, y, yaw, folder, radius=300.0, **kw):
        a = _spawn(asset, "R2_" + name, x, y, yaw, folder, radius, **kw)
        if a is not None:
            placed.append(name)
        return a

    b = ob.L()["bounds"]
    hq = ob.xy("hq")
    # 1. crushable rock clusters, 3-6 pieces, every ~50 m over the open upland (not the HQ build area)
    k = 0
    for i in range(0, 13):
        for j in range(0, 13):
            x = b["xmin"] + (i + rng.uniform(0.2, 0.8)) * 4900.0
            y = b["ymin"] + (j + rng.uniform(0.2, 0.8)) * 4900.0
            if rng.random() < 0.45 or math.hypot(x - hq[0], y - hq[1]) < 5000.0:
                continue
            if not is_clear(x, y, 700.0):
                continue
            for n in range(rng.randint(3, 6)):
                kind = rng.choice(ROCK_M if n == 0 else ROCK_S)
                add(ROCKS + kind, "Rock_%03d_%d" % (k, n), x + rng.uniform(-450, 450), y + rng.uniform(-450, 450),
                    rng.uniform(0, 360), "RockClusters", radius=150.0)
            k += 1
    # 2. a ring round the start: 5 rock clusters + a log pile at 48-62 m (outside the HQ build radius)
    for n in range(5):
        a = math.radians(30.0 + n * 72.0 + rng.uniform(-12, 12))
        r = rng.uniform(4800.0, 6200.0)
        x, y = hq[0] + math.cos(a) * r, hq[1] + math.sin(a) * r
        for m in range(rng.randint(3, 5)):
            add(ROCKS + rng.choice(ROCK_S if m else ROCK_M), "StartRing_%d_%d" % (n, m), x + rng.uniform(-350, 350),
                y + rng.uniform(-350, 350), rng.uniform(0, 360), "StartRing", radius=150.0)
    for m, (dx, dy) in enumerate(((5600.0, 900.0), (5900.0, 1500.0), (5300.0, 1700.0))):
        add(DEST + "NaturalCover/Logs/BP_Cover_Log%d" % (m + 1), "StartLogs_%d" % m, hq[0] - dx, hq[1] + dy,
            rng.uniform(70, 110), "StartRing", radius=300.0)
    # 3. logs at the wood edges (fallen dead spruce) and on the gorge floor (carried down by floods)
    for rid in ("woods_rim", "woods_n", "woods_sw", "woods_nw", "woods_e"):
        r = ob.W.region(rid)
        cx, cy = r["centre"]
        for m in range(2):
            a = rng.uniform(0, 2 * math.pi)
            rr = rng.uniform(2500.0, 4200.0)
            add(DEST + "NaturalCover/Logs/BP_Cover_Log%d" % rng.randint(1, 3), "WoodLog_%s_%d" % (rid, m),
                cx + math.cos(a) * rr, cy + math.sin(a) * rr, rng.uniform(0, 360), "WoodLogs", radius=350.0)
    g = ob.L()["gorge"]
    axis = [tuple(p) for p in g["axis"]]
    total = ob.polyline_s(axis)[-1]
    for m in range(8):
        s = total * (0.18 + 0.08 * m) + rng.uniform(-800, 800)
        p0, p1 = ob.point_at(axis, s), ob.point_at(axis, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        side = rng.choice((-1, 1))
        dd = rng.uniform(900.0, 2600.0)
        x, y = p0[0] + side * ty / n * dd, p0[1] - side * tx / n * dd
        if b["xmin"] + 500 < x < b["xmax"] - 500 and b["ymin"] + 500 < y < b["ymax"] - 500 \
                and not ob.on_crossing(x, y, "viaduct", 800.0):
            add(DEST + "NaturalCover/Logs/BP_Cover_Log%d" % rng.randint(1, 3), "FloorLog_%d" % m, x, y,
                math.degrees(math.atan2(ty, tx)) + rng.uniform(-30, 30), "GorgeFloor", radius=300.0, allow_gorge_floor=True)
            add(ROCKS + rng.choice(ROCK_M), "FloorRock_%d" % m, x + rng.uniform(-600, 600), y + rng.uniform(-600, 600),
                rng.uniform(0, 360), "GorgeFloor", radius=200.0, allow_gorge_floor=True)
    # 4. the depot yard: drum and crate stacks, a shed, a camo net over the pumps, wire on the back edge
    d = ob.W.region("depot_yard")
    cx, cy, yaw = d["centre"][0], d["centre"][1], 10.0
    yard = [("Airport/BP_Airport_Dest_BarrelStack3", 200.0, -1500.0, 20.0), ("Airport/BP_Airport_Dest_CrateStack01", -300.0, 1700.0, 15.0),
            ("Airport/BP_Airport_Dest_CrateStack01", -1500.0, -1300.0, 60.0)]
    for m, (asset, lx, ly, ry) in enumerate(yard):
        x, y = ob.local(cx, cy, yaw, lx, ly)
        add(DEST + asset, "Depot_%d" % m, x, y, yaw + ry, "FuelDepot", radius=250.0)
    x, y = ob.local(cx, cy, yaw, -1700.0, 1500.0)
    add(ORE + "Sites/BaseA/BP_OreBaseA_NissenShed", "Depot_Shed", x, y, yaw + 90.0, "FuelDepot", radius=600.0)
    x, y = ob.local(cx, cy, yaw, -2300.0, -200.0)
    add(DEST + "Military/Barricades/BP_Military_Dest_BarbedWireLong", "Depot_Wire", x, y, yaw + 90.0, "FuelDepot", radius=300.0)
    # 5. shaft 7: drums and crates by the headframe, the tailings mound gets rocks
    sh = ob.xy("branch_dest")
    for m, (dx, dy, asset) in enumerate(((900.0, 1500.0, "Airport/BP_Airport_Dest_BarrelStack3"),
                                         (-500.0, 1900.0, "Airport/BP_Airport_Dest_CrateStack01"))):
        add(DEST + asset, "Shaft_%d" % m, sh[0] + dx, sh[1] + dy, rng.uniform(0, 360), "Shaft7", radius=250.0)
    for m in range(5):
        add(ROCKS + rng.choice(ROCK_S), "Tailings_%d" % m, sh[0] - 1700.0 + rng.uniform(-900, 900),
            sh[1] + 1400.0 + rng.uniform(-900, 900), rng.uniform(0, 360), "Shaft7", radius=150.0)
    log("dress r2: removed %d, placed %d" % (removed, len(placed)))
    return placed


CLIFF = ORE + "CliffKit/Meshes/SM_OreCliff_"


def step_crag():
    """The exit crag as real rock: cliff-kit outcrops (Crag9, Crag5, Chunk6) with blocking collision, set back from the
    road (critique r1 #5)."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Crag_")
    rng = random.Random(2028)
    c = ob.W.region("crag_exit")["centre"]
    placed = 0
    for m, (kind, dx, dy, s) in enumerate((("Crag9", 0.0, 0.0, 1.25), ("Crag9", -700.0, 900.0, 0.95),
                                           ("Crag5", 800.0, -500.0, 1.1), ("Crag5", -900.0, -700.0, 0.9),
                                           ("Chunk6", 500.0, 1100.0, 1.0), ("Chunk4", -1300.0, 200.0, 1.0))):
        spot = push_clear(c[0] + dx, c[1] + dy, 600.0 * s)
        if spot is None:
            continue
        x, y = spot
        ob.spawn_mesh(CLIFF + kind, "P_Crag_%d" % m, x, y, ob.gz(x, y) - 40.0, rng.uniform(0, 360), FOLDER + "Crag",
                      profile="BlockAll", scale=(s, s, s))
        placed += 1
    log("crag: removed %d, placed %d" % (removed, placed))
    return placed


def step_trestle_track():
    """Two-track from the trestle's NE end to the road (critique r1 #5; same points as ovk_terrain_gen.trestle_ne_track)."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Track_")
    c = ob.CROSSINGS["trestle"]
    a = math.radians(c["yaw_deg"])
    end = (c["centre_cm"][0] + math.cos(a) * (c["length_cm"] / 2.0 - 50.0),
           c["centre_cm"][1] + math.sin(a) * (c["length_cm"] / 2.0 - 50.0))
    road = ob.W.path("main_road")["points"]
    best = min(road, key=lambda q: math.hypot(q[0] - end[0], q[1] - end[1]))
    mid = (end[0] + (best[0] - end[0]) * 0.5 + 400.0, end[1] + (best[1] - end[1]) * 0.5)
    ob.W._path_actor(P + "Track_TrestleNE", "BP_GroundPathSpline_TwoTrack", ob.W._resample([end, mid, best], 1200.0), 460.0)
    log("trestle track: removed %d" % removed)


def step_decals_r2():
    """Neutral ground decals only (Megascans gravel/debris, path dust/ruts/mud, damp patches, a few bones), bigger and
    more of them on the verges, dirt carried onto both ends of the viaduct deck, oil/mud and turning ruts at the depot,
    no face decals on the ground (critique r1 #3, #7, #8, #9)."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Decal_")
    mats = {k: unreal.load_asset(v) for k, v in DECALS.items()}
    rng = random.Random(2029)
    g = ob.L()["gorge"]
    b = ob.L()["bounds"]
    main = [tuple(p) for p in ob.W.path("main_road")["points"]]
    axis = [tuple(p) for p in g["axis"]]
    count = 0

    def inside(x, y, m=300.0):
        return b["xmin"] + m < x < b["xmax"] - m and b["ymin"] + m < y < b["ymax"] - m

    def put(key, label, x, y, yaw, hy, hz, depth=110.0):
        nonlocal count
        if inside(x, y) and _decal(mats, key, label, x, y, yaw, hy, hz, depth=depth):
            count += 1

    total = ob.polyline_s(axis)[-1]
    s, k = 1500.0, 0
    while s < total - 1500.0:
        p0, p1 = ob.point_at(axis, s), ob.point_at(axis, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        nx, ny = ty / n, -tx / n
        ay = math.degrees(math.atan2(ty, tx))
        for side in (-1, 1):
            dd = g["floor_edge_cm"] - rng.uniform(250.0, 650.0)
            x, y = p0[0] + side * nx * dd, p0[1] + side * ny * dd
            if not ob.on_crossing(x, y, "viaduct", 600.0) and not ob.on_crossing(x, y, "trestle", 400.0):
                put(rng.choice(("gravel", "arid_debris")), "Foot_%d_%d" % (k, side), x, y, ay + rng.uniform(-30, 30),
                    rng.uniform(300, 520), rng.uniform(380, 650))
            dd = g["rim_cm"] + rng.uniform(200.0, 800.0)
            x, y = p0[0] + side * nx * dd, p0[1] + side * ny * dd
            if ob.W.dist_polyline(x, y, main) > 1300.0 and not ob.on_crossing(x, y, "viaduct", 900.0):
                put(rng.choice(("arid_debris", "gravel")), "Rim_%d_%d" % (k, side), x, y, ay + rng.uniform(-20, 20),
                    rng.uniform(220, 380), rng.uniform(380, 650))
        if rng.random() < 0.7:
            side = rng.choice((-1, 1))
            dd = g["river_half_cm"] + rng.uniform(250.0, 800.0)
            x, y = p0[0] + side * nx * dd, p0[1] + side * ny * dd
            if not ob.on_crossing(x, y, "viaduct", 400.0):
                put("damp_patch", "Bank_%d" % k, x, y, rng.uniform(0, 360), rng.uniform(250, 420), rng.uniform(300, 520))
        s += rng.uniform(1500.0, 2400.0)
        k += 1
    # verges: ruts and gravel every 20-35 m, alternating sides, along the road edge (dirt defines the edge, not glow)
    s_main = ob.polyline_s(main)[-1]
    s = 1200.0
    while s < s_main - 1200.0:
        p0, p1 = ob.point_at(main, s), ob.point_at(main, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        side = rng.choice((-1, 1))
        x, y = p0[0] + side * ty / n * 980.0, p0[1] - side * tx / n * 980.0
        if not ob.on_crossing(x, y, "viaduct", 300.0) and ob.gorge_dist(x, y) > g["rim_cm"] + 300.0:
            key = rng.choice(("rut_fade", "gravel", "gravel", "arid_debris"))
            put(key, "Verge_%d" % int(s), x, y, math.degrees(math.atan2(ty, tx)) + (0.0 if key == "rut_fade" else rng.uniform(0, 360)),
                rng.uniform(160, 260), rng.uniform(450, 800), depth=100.0)
        s += rng.uniform(2000.0, 3500.0)
    # junction dust
    for pid in ("branch_track", "ne_track", "trestle_track", "sw_track"):
        pts = ob.W.path(pid)["points"]
        for end, nxt in ((pts[0], pts[1]), (pts[-1], pts[-2])):
            if ob.W.dist_polyline(end[0], end[1], main) < 2500.0:
                vx, vy = nxt[0] - end[0], nxt[1] - end[1]
                n = math.hypot(vx, vy) or 1.0
                x, y = end[0] + vx / n * 1300.0, end[1] + vy / n * 1300.0
                if ob.W.dist_polyline(x, y, main) > 950.0:
                    put("dust_spill", "Junction_%s_%d" % (pid, int(end[0])), x, y, math.degrees(math.atan2(vy, vx)),
                        300.0, 600.0, 100.0)
    # viaduct deck: dirt carried onto the first 20 m of each end (the deck receives decals)
    c = ob.CROSSINGS["viaduct"]
    a = math.radians(c["yaw_deg"])
    for sign in (-1, 1):
        for m in range(4):
            along = sign * (c["length_cm"] / 2.0 - 400.0 - m * 450.0)
            across = rng.uniform(-500.0, 500.0)
            x = c["centre_cm"][0] + math.cos(a) * along - math.sin(a) * across
            y = c["centre_cm"][1] + math.sin(a) * along + math.cos(a) * across
            put("rut_fade", "Deck_%d_%d" % (sign, m), x, y, c["yaw_deg"] + rng.uniform(-8, 8), 200.0 - 25.0 * m, 450.0, depth=80.0)
    for lane in ():                                             # final: lane strips tried, they read as orange dashes
        for m, along in enumerate((-3400.0, 0.0, 3400.0)):
            along += rng.uniform(-200.0, 200.0)
            across = lane + rng.uniform(-60.0, 60.0)
            x = c["centre_cm"][0] + math.cos(a) * along - math.sin(a) * across
            y = c["centre_cm"][1] + math.sin(a) * along + math.cos(a) * across
            put("rut_fade", "DeckLane_%d_%d" % (int(lane), m), x, y, c["yaw_deg"] + rng.uniform(-1.5, 1.5), 190.0, 1800.0,
                depth=80.0)
    # depot: oil and mud on a dark pad, ruts turning in from the road
    dpt = ob.W.region("depot_yard")["centre"]
    for m in range(10):
        x, y = dpt[0] + rng.uniform(-1600, 1600), dpt[1] + rng.uniform(-1800, 1800)
        if ob.W.dist_polyline(x, y, main) > 1000.0:
            put(rng.choice(("damp_patch", "damp_patch", "gravel")), "Depot_%d" % m, x, y, rng.uniform(0, 360),
                rng.uniform(350, 600), rng.uniform(450, 750), 100.0)
    # shaft 7 and the start: mud, gravel, debris; two bone scatters somewhere quiet
    for fid, keys, n_d in (("branch_dest", ("damp_patch", "gravel", "arid_debris"), 7),
                           ("hq", ("gravel", "arid_debris", "dust_spill"), 12)):
        cpt = ob.xy(fid)
        for m in range(n_d):
            aa, rr = rng.uniform(0, 2 * math.pi), rng.uniform(900, 3600)
            x, y = cpt[0] + math.cos(aa) * rr, cpt[1] + math.sin(aa) * rr
            if ob.W.dist_polyline(x, y, main) > 900.0:
                put(rng.choice(keys), "%s_%d" % (fid, m), x, y, rng.uniform(0, 360), rng.uniform(250, 420), rng.uniform(300, 520), 100.0)
    fc, fd = g["ford_centre"], g["ford_dir"]
    fyaw = math.degrees(math.atan2(fd[1], fd[0]))
    for m, along in enumerate((-1150.0, -650.0, -150.0, 350.0, 850.0, 1250.0)):
        across = rng.uniform(-80.0, 80.0)
        x, y = fc[0] + fd[0] * along + fd[1] * across, fc[1] + fd[1] * along - fd[0] * across
        put("damp_patch", "FordWet_%d" % m, x, y, fyaw + rng.uniform(-10, 10), rng.uniform(420, 520), 420.0, 160.0)
        put("gravel", "FordGravel_%d" % m, x + rng.uniform(-150, 150), y + rng.uniform(-150, 150), rng.uniform(0, 360),
            rng.uniform(250, 350), rng.uniform(300, 420), 160.0)
    for m, (x, y) in enumerate(((ob.xy("b5_crag")[0] - 1500.0, ob.xy("b5_crag")[1] - 2500.0), (-26500.0, 12000.0))):
        put("bones", "Bones_%d" % m, x, y, rng.uniform(0, 360), 150.0, 200.0, 90.0)
    log("decals r2: removed %d, placed %d" % (removed, count))
    return count


# =====================================================================================================================
# Round 3 (critique_r2.md): map-local materials (cliff, water, deck), river boulders, abutment outcrops, depot cleanup,
# the start marker text
# =====================================================================================================================
MI_DIR = ob.DATA


def _make_mi(name, parent_path, scalars, vectors):
    path = MI_DIR + name
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = tools.create_asset(name, MI_DIR.rstrip("/"), unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", unreal.load_asset(parent_path))
    mel = unreal.MaterialEditingLibrary
    for k, v in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in vectors.items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    return mi


def step_materials():
    """Map-local MIs in the map's data folder (the shared masters and the kit MIs stay untouched):
    MI_OVK_Cliff (darker, warmer rock, more ground colour from the RVT at the foot: the kit read as pale cubes),
    MI_OVK_Water (thinner, more broken shore foam: the bank read as a sawtooth zipper),
    MI_OVK_DeckConcrete (more dust and grime, another wear seed: the deck slabs read as one repeated stamp)."""
    cliff = _make_mi("MI_OVK_Cliff", ORE + "CliffKit/Materials/MI_OreCliff",
                     {"DustAmount": 0.4, "MacroAmount": 0.32, "GroundFromRVT": 0.7, "CavityStrength": 1.0},
                     {"RockTint": (0.38, 0.32, 0.26, 1.0), "DustColor": (0.30, 0.25, 0.19, 1.0)})
    water = _make_mi("MI_OVK_Water", "/Game/RTS_Survival/Materials/water/JungleWater/MI_Water_Shore",
                     {"FoamIntensity": 0.9, "FoamOpacity": 0.3, "ShoreWidth": 200.0, "ContactStrength": 0.25,
                      "FoamBreakup": 0.75, "BandSharp": 2.5}, {})
    deck = _make_mi("MI_OVK_DeckConcrete", ORE + "A4Viaduct/MI_A4_Concrete",
                    {"BF_DustAmount": 1.0, "BF_GroundGrimeAmount": 0.35, "BF_WearSeed": 71.0, "BF_BatchVariation": 0.3,
                     "BF_StreakAmount": 0.8}, {"BG_StoneTint": (0.98, 0.94, 0.86, 1.0)})
    n_cliff = n_water = 0
    for actor in ob.W.all_actors():
        lab = actor.get_actor_label()
        if lab.startswith("OVK_Cliff_") or lab.startswith(P + "Crag_") or lab.startswith(P + "Boulder_") or lab.startswith(P + "AbutRock_") or lab.startswith(P + "F_AbutRock_"):
            for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
                for i in range(comp.get_num_materials()):
                    comp.set_material(i, cliff)
                n_cliff += 1
        elif lab.startswith("OVK_Water_"):
            actor.static_mesh_component.set_material(0, water)
            n_water += 1
        elif lab == "OVK_Cross_GorgeViaduct_Deck":
            comp = actor.static_mesh_component
            for i, slot in enumerate(comp.get_material_slot_names()):
                if "Concrete" in str(slot):
                    comp.set_material(i, deck)
    log("materials: cliff on %d components, water on %d planes, deck concrete" % (n_cliff, n_water))


def step_r3_scene():
    """Abutment outcrops (cover over the deck end), boulders in the river every 30-50 m and over both water ends at the
    ford, the depot's two wreck-like fuel piles removed, the start marker text hidden in game."""
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "Boulder_") + ob.W.clear_prefix(P + "AbutRock_")
    rng = random.Random(2030)
    b1 = ob.xy("b1_abutment")
    placed = 0
    for m, (kind, dx, dy, s_) in enumerate((("Crag5", -1600.0, 2600.0, 1.0), ("Chunk6", -2400.0, 3400.0, 1.1),
                                            ("Chunk4", -800.0, 3600.0, 1.0), ("Crag5", -3000.0, 2200.0, 0.85))):
        spot = push_clear(b1[0] + dx, b1[1] + dy, 500.0 * s_)
        if spot is None:
            continue
        ob.spawn_mesh(CLIFF + kind, "P_AbutRock_%d" % m, spot[0], spot[1], ob.gz(*spot) - 40.0, rng.uniform(0, 360),
                      FOLDER + "AbutmentWreck", profile="BlockAll", scale=(s_, s_, s_))
        placed += 1
    g = ob.L()["gorge"]
    axis = [tuple(p) for p in g["axis"]]
    total = ob.polyline_s(axis)[-1]
    b = ob.L()["bounds"]
    fc, fd = g["ford_centre"], g["ford_dir"]
    s = 1200.0
    k = 0
    while s < total - 1200.0:
        p0, p1 = ob.point_at(axis, s), ob.point_at(axis, s + 100.0)
        tx, ty = p1[0] - p0[0], p1[1] - p0[1]
        n = math.hypot(tx, ty) or 1.0
        across = rng.uniform(-250.0, 250.0)
        x, y = p0[0] + ty / n * across, p0[1] - tx / n * across
        along_f = (x - fc[0]) * fd[0] + (y - fc[1]) * fd[1]
        if (b["xmin"] + 300 < x < b["xmax"] - 300 and b["ymin"] + 300 < y < b["ymax"] - 300
                and abs(along_f) > g["ford_half_along_cm"] + 400.0 and not ob.on_crossing(x, y, "viaduct", 200.0)):
            kind = rng.choice(("Chunk3", "Chunk4"))
            sc = rng.uniform(0.8, 1.3)
            ob.spawn_mesh(CLIFF + kind, "P_Boulder_%03d" % k, x, y, g["water_z"] - 95.0 * sc, rng.uniform(0, 360),
                          FOLDER + "River", collision=False, scale=(sc, sc, sc))
            placed += 1
        s += rng.uniform(3000.0, 5000.0)
        k += 1
    for sign in (-1, 1):                                    # over both water ends at the ford
        for m, across in enumerate((-430.0, -220.0, -10.0, 200.0, 420.0)):
            across += rng.uniform(-60.0, 60.0)
            along = sign * (g["ford_half_along_cm"] + rng.uniform(-120.0, 320.0))
            x = fc[0] + fd[0] * along + fd[1] * across
            y = fc[1] + fd[1] * along - fd[0] * across
            sc = rng.uniform(0.9, 1.5)
            ob.spawn_mesh(CLIFF + rng.choice(("Chunk4", "Chunk3")), "P_Boulder_Ford_%d_%d" % (sign, m), x, y,
                          -1500.0 - rng.uniform(0.0, 40.0), rng.uniform(0, 360), FOLDER + "River", collision=False,
                          scale=(sc, sc, sc))
            placed += 1
    labels = ob.W.by_label()
    gone = 0
    for lab in ("OVK_Depot_Fuel1_A", "OVK_Depot_Fuel1_B"):
        if lab in labels:
            ob.actors_sub().destroy_actor(labels[lab])
            gone += 1
    hidden = 0
    for a in ob.W.all_actors():
        if a.get_class().get_name() == "RTS_PLayerStart_C":
            for c in a.get_components_by_class(unreal.TextRenderComponent):
                c.set_editor_property("hidden_in_game", True)
                hidden += 1
    log("r3 scene: removed %d, placed %d, depot piles removed %d, start texts hidden %d" % (removed, placed, gone, hidden))


# =====================================================================================================================
# Final fixes (critique_r3.md quick items): a two-track into the depot yard, a footpath from the start to the road,
# no trees through the wrecks, scree round the gorge metal, two more abutment rocks inside the ambush frame
# =====================================================================================================================
def _diag_markers():
    """Logs the primitive components of the player start and of actors near the abutment T-34 (the quads the critics
    saw in the editor captures)."""
    labels = ob.W.by_label()
    t34 = labels.get(P + "POI_Abutment_T34")
    for a in ob.W.all_actors():
        cls = a.get_class().get_name()
        near = t34 is not None and a != t34 and (a.get_actor_location() - t34.get_actor_location()).length() < 900.0
        if cls == "RTS_PLayerStart_C" or near or a == t34:
            for c in a.get_components_by_class(unreal.PrimitiveComponent):
                extra = ""
                if isinstance(c, unreal.StaticMeshComponent) and c.static_mesh:
                    extra = c.static_mesh.get_path_name()
                if isinstance(c, unreal.DecalComponent) and c.decal_material:
                    extra = c.decal_material.get_path_name()
                log("diag %s [%s] %s %s hidden_in_game=%s visible=%s %s" % (
                    a.get_actor_label(), cls, c.get_name(), c.get_class().get_name(),
                    c.get_editor_property("hidden_in_game") if c.get_class().get_name() != "DecalComponent" else "-",
                    c.get_editor_property("visible"), extra))


def step_final():
    ob.W.require_map()
    removed = ob.W.clear_prefix(P + "F_")
    rng = random.Random(2031)
    placed = []
    main = [tuple(p) for p in ob.W.path("main_road")["points"]]
    # 1. depot: a two-track from the road edge into the yard (the rut stamps sat on the asphalt)
    st, dpt = ob.xy("convoy_stop"), ob.W.region("depot_yard")["centre"]
    vx, vy = dpt[0] - st[0], dpt[1] - st[1]
    n = math.hypot(vx, vy) or 1.0
    start = (st[0] + vx / n * 1000.0, st[1] + vy / n * 1000.0)
    k = 0
    while ob.W.dist_polyline(start[0], start[1], main) < 1000.0 and k < 20:
        start = (start[0] + vx / n * 100.0, start[1] + vy / n * 100.0)
        k += 1
    mid = ((start[0] + dpt[0]) * 0.5 + 300.0, (start[1] + dpt[1]) * 0.5)
    ob.W._path_actor(P + "F_DepotTrack", "BP_GroundPathSpline_TwoTrack", ob.W._resample([start, mid, tuple(dpt)], 900.0), 480.0)
    placed.append("DepotTrack")
    # 2. the start: a footpath from outside the build area to the road edge
    hq = ob.xy("hq")
    near = min(main, key=lambda q: math.hypot(q[0] - hq[0], q[1] - hq[1]))
    vx, vy = near[0] - hq[0], near[1] - hq[1]
    n = math.hypot(vx, vy) or 1.0
    a0 = (hq[0] + vx / n * 2600.0, hq[1] + vy / n * 2600.0)
    a1 = (near[0] - vx / n * 1050.0, near[1] - vy / n * 1050.0)
    if math.hypot(a1[0] - a0[0], a1[1] - a0[1]) > 1500.0:
        m = ((a0[0] + a1[0]) * 0.5 - vy / n * 500.0, (a0[1] + a1[1]) * 0.5 + vx / n * 500.0)
        ob.W._path_actor(P + "F_StartPath", "BP_GroundPathSpline_Footpath", ob.W._resample([a0, m, a1], 900.0), 260.0)
        placed.append("StartPath")
    # 3. no tree trunks through the wrecks: clear dead spruce within 8 m of each wreck
    labels = ob.W.by_label()
    wrecks = [labels[l] for l in (P + "POI_Abutment_T34", P + "POI_RimWoods_PzIII") if l in labels]
    cut = 0
    for a in ob.W.all_actors():
        lab = a.get_actor_label()
        if not lab.startswith("OVK_Tree_"):
            continue
        loc = a.get_actor_location()
        if any(math.hypot(loc.x - w.get_actor_location().x, loc.y - w.get_actor_location().y) < 800.0 for w in wrecks):
            ob.actors_sub().destroy_actor(a)
            cut += 1
    # 4. scree round the gorge metal (the red node sat on bare floor)
    for lab, a in labels.items():
        if "Res_metal_gorge" not in lab:
            continue
        loc = a.get_actor_location()
        for m in range(6):
            ang, rr = rng.uniform(0, 2 * math.pi), rng.uniform(350.0, 700.0)
            sp = _spawn(ROCKS + rng.choice(ROCK_S), "F_Scree_%s_%d" % (lab[-12:], m), loc.x + math.cos(ang) * rr,
                        loc.y + math.sin(ang) * rr, rng.uniform(0, 360), "GorgeMetal", radius=120.0, allow_gorge_floor=True)
            if sp is not None:
                placed.append("Scree")
        _decal({"gravel": unreal.load_asset(DECALS["gravel"])}, "gravel", "F_Scree_%s" % lab[-12:], loc.x, loc.y,
               rng.uniform(0, 360), 600.0, 700.0, depth=160.0)
    # 5. two more outcrops between the T-34 and the hairpin (inside the abutment ambush frame)
    b1 = ob.xy("b1_abutment")
    for m, (kind, dx, dy, s_) in enumerate((("Chunk6", -300.0, 1300.0, 0.9), ("Chunk4", -2000.0, 900.0, 1.0))):
        spot = push_clear(b1[0] + dx, b1[1] + dy, 450.0 * s_)
        if spot is None:
            continue
        ob.spawn_mesh(CLIFF + kind, "P_F_AbutRock_%d" % m, spot[0], spot[1], ob.gz(*spot) - 40.0, rng.uniform(0, 360),
                      FOLDER + "AbutmentWreck", profile="BlockAll", scale=(s_, s_, s_))
        placed.append("AbutRock")
    _diag_markers()
    log("final: removed %d, placed %s, trees cut at wrecks %d" % (removed, placed, cut))
    return placed


def step_wreck_decals():
    """The wreck Blueprints' own crater/crack decals render as hard rectangles on this landscape (critique r2 #4, r3 #7):
    hide them on these two instances only (the Blueprints stay untouched) and lay neutral debris + a damp stain instead."""
    labels = ob.W.by_label()
    mats = {k: unreal.load_asset(DECALS[k]) for k in ("arid_debris", "damp_patch")}
    hidden = 0
    for lab in (P + "POI_Abutment_T34", P + "POI_RimWoods_PzIII"):
        a = labels.get(lab)
        if a is None:
            continue
        for c in a.get_components_by_class(unreal.DecalComponent):
            c.set_editor_property("visible", False)
            hidden += 1
        loc = a.get_actor_location()
        yaw = a.get_actor_rotation().yaw
        _decal(mats, "damp_patch", "F_Wreck_%s_damp" % lab[-5:], loc.x, loc.y, yaw + 20.0, 380.0, 520.0, depth=200.0)
        _decal(mats, "arid_debris", "F_Wreck_%s_debris" % lab[-5:], loc.x + 150.0, loc.y - 100.0, yaw + 70.0, 450.0, 600.0,
               depth=200.0)
    log("wreck decals: hidden %d" % hidden)
