"""Places the Ore Mountains convoy content in the open map Ger_2ndOreMountains (editor Python, re-runnable).

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/OreMountainsMission")
    import place_convoy_content as pcc; importlib.reload(pcc); pcc.run()

It never saves: save the map yourself after reading the report it prints. Actors are found by label and updated in
place, so running it again keeps references other actors hold to them.

Places (folder OreMountains/Convoys):
- ORE_Convoy1..6: AEnemyConvoyRoute, RouteId ORE_Convoy1..6, Definition DA_Convoy_Ore_N, no start on BeginPlay,
  Repeat Once, FirstConvoyDelay 20 s. Since 2026-12-01 the routes alternate between two loops over the player's ridge
  that end on the Base B knoll (ROUTE_SHAPE, see "route shapes" below): A for convoys 1/3/5, B for 2/4/6. Points every
  ~25 m, snapped to the landscape. Route 2 (B) stops 60 s at the weighbridge; route 3 (A) branches its ammo trucks off
  at its turn-off to the battery; route 4 (B) drops hunters at the ambush corridor (attack target
  ORE_HQ_AttackMarker); routes 4-6 have two ambush zones each (AMBUSH_XY), with RadioPostActor = ORE_BaseB_RadioMast
  when that actor exists. run_routes_only() re-places just the routes.
- ORE_HQ_AttackMarker: TargetPoint at the player HQ area for the hunters.
- ORE_Battery: AEnemyArtilleryBattery (BatteryId ORE_Battery, pits auto-collected within 35 m).
- ORE_PressureDirector: AConvoyPressureDirector watching the six routes; tier responses left empty for the owner
  (wave spawners); the Concrete response gets the dormant defence slots.
- ORE_BaseB_DormantSlot_1..4: ADormantDefenceSlot on the Base B knoll top (Rus AT pits / bunkers).
Then it checks every route (and the ammo branch) with UConvoyRouteLibrary::BuildNavigableRoute and prints problems.
"""
import unreal

ORE = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Convoys/"
FIRST_CONVOY_DELAY = {1: 80.0, 3: 55.0}
DATA = "/Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains/"  # the map's data assets, next to the level
MAP_NAME = "Ger_2ndOreMountains"
TEST_MAP_FOLDER = "/Game/RTS_Survival/Maps/Tmp/"
FOLDER = "OreMountains/Convoys"

# Valley road spline points (world cm, from ORE_Road_Valley on 2026-11-23); used only if the spline actor is missing.
ROAD_FALLBACK = [(-4728, 36660), (-1905, 28475), (-1039, 25962), (-163, 23450), (366, 20938), (608, 18425),
                 (862, 15912), (758, 13400), (189, 10888), (62, 8375), (-27, 5862), (-484, 3350), (-302, 838),
                 (-298, -1675), (-493, -4188), (214, -6700), (708, -9212), (1329, -11725), (1842, -14238),
                 (2691, -16750), (2711, -19262), (3022, -21775), (3517, -24288), (4234, -28475), (5963, -38576)]
ROAD_LABEL = "ORE_Road_Valley"
START_XY = (-1750.0, 27650.0)        # east edge, where the road enters the play area (convoys come from the east)
EXIT_XY = (4096.0, -27671.0)         # "convoys out" at the west edge
ROUTE_SPACING = 2500.0               # cm between route points (nav queries stay short)
WEIGHBRIDGE_STOP_XY = (133.0, 7900.0)  # on the weighbridge deck, short of the gate barrier at y 7102
AMBUSH_CORRIDOR_XY = (-2814.0, 1842.0)
VIADUCT_GAP_XY = (-300.0, -4188.0)
# Ammo branch (route 3): the fork on the road east of the weighbridge, then across the valley floor to the battery.
FORK_XY = (862.0, 15912.0)
BRANCH_VIA = []
BRANCH_END_XY = (18443.0, 15732.0)   # head of the battery's truck lane at the ammo point (2026-11-27 redesign)
BATTERY_XY = (18760.0, 13400.0)
# Hunters (route 4): up the prow sally ramp onto the bench, then to the HQ.
HUNTER_WAYPOINTS_XY = [(-4400.0, -1950.0), (-9600.0, -2850.0), (-14500.0, 2500.0)]
HQ_MARKER_XYZ = (-21000.0, 8000.0, 1800.0)
DIRECTOR_XY = (13600.0, -6000.0)
KNOLL_TOP_Z = 1600.0
# (label suffix, defence Blueprint, x, y, yaw): the knoll top around (12700, -6000), facing the valley road (-X)
DORMANT_SLOTS = [
    ("1", "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Rus53KPit/Rus_BXP_53KPit", 11300.0, -7400.0, 180.0),
    ("2", "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bunker02_ZIS", 11200.0, -4600.0, 180.0),
    ("3", "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBS3Pit/Rus_BXP_BS3Pit", 12500.0, -8300.0, 200.0),
    ("4", "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_MGBunker", 12600.0, -3800.0, 160.0),
]
RADIO_MAST_LABEL = "ORE_BaseB_RadioMast"
REPORT = []

# ---- route shapes (owner 2026-12-01) ---------------------------------------------------------------------------------
# The valley road alone gave the player too little time to reach a convoy. Convoys now alternate between two loops over
# the player's ridge and both end on the Base B knoll (escaped cargo reinforces Base B):
#   A (convoys 1, 3, 5): south off the road at once, up the east ramp, the whole bench along the rim, down the west
#     ramp, then north past the broken viaduct's west side on the depot track and up the knoll's west ramp.
#   B (convoys 2, 4, 6): the valley road past the ammo fork, the weighbridge and the ambush corridor, up the prow sally
#     ramp, a short bench leg, down the west ramp, then the same depot track and knoll ramp.
# Every point is world cm (layout ore_01_impl.layout.json, the 570 m build). Bench points are pushed south until they
# stand RIM_MARGIN_CM inside the escarpment rim (bench_point), so the drive path never hugs the cliff edge.
# 2026-12-02 (owner): convoy 2 takes the old way again, "V": the valley road down the middle of the map, the
# weighbridge stop, the ambush corridor, through the broken viaduct gap, then the depot track and knoll ramp to Base B
# (the same points as the fallback). Its Checkpoint radio lines play at the weighbridge stop (Mission_Ore_Convoy2).
ROUTE_SHAPE = {1: "A", 2: "V", 3: "A", 4: "B", 5: "A", 6: "B"}
ROAD_TURN_XY = {"A": (-1039.0, 25962.0), "B": (-302.0, -1675.0)}   # last valley road point before the climb
EAST_RAMP_UP = [(-5074.58, 24656.0), (-6883.58, 24455.0), (-8692.58, 23316.0), (-10032.58, 20971.0),
                (-11573.58, 19564.0), (-12712.58, 17420.0)]
SALLY_RAMP_UP = [(-4589.5, -1876.0), (-5728.5, -1407.0), (-7135.5, -1407.0), (-8609.5, -2010.0), (-9413.5, -2680.0)]
WEST_RAMP_DOWN = [(-11735.05, -10050.0), (-10596.05, -12194.0), (-9055.05, -13601.0), (-7715.05, -15946.0),
                  (-5906.05, -17085.0), (-4097.05, -17286.0)]
# No A point within the HQ's 57 m build radius (owner 2026-12-01): the leg past the HQ (None) is one long leg that is not
# densified, so the drive path built at launch finds its own way round whatever the player built there (along the rim
# when open, down the main ramp and up the prow when a walled base reaches the rim). Both ends are ~70 m from the HQ.
HQ_XY = (-17085.0, 8040.0)
BENCH_A = [(-13300.0, 14000.0), None, (-13000.0, 2000.0), (-12600.0, -2500.0), (-12400.0, -6500.0)]
BENCH_B = [(-11000.0, -4000.0), (-12000.0, -7000.0)]
# West ramp foot -> across the valley road west of the viaduct -> depot track -> Base B west ramp (foot to top) -> yard.
TO_BASE_B = [(-1000.0, -16000.0), (1654.0, -14070.0), (5360.0, -12730.0), (10385.0, -10385.0),
             (14026.0, -13522.0), (14191.0, -11981.0), (14381.0, -10379.0), (14475.0, -8841.0), (14194.0, -7345.0),
             (13600.0, -7200.0)]   # end: on the knoll top inside the ramp head, 13 m clear of the store and hoist house
BENCH_MIN_Z = 1500.0                 # bench 18 m, valley 0 m: anything lower is off the rim
RIM_MARGIN_CM = 1200.0
# Route 3 on shape A leaves the road before the old fork: the ammo trucks fork at the turn-off and take the designed
# ammo road past Base A (layout path ammo_route) to the battery lane head.
BRANCH_VIA_A = [(2010.0, 24120.0), (5360.0, 23316.0), (8710.0, 22244.0)]
# Ambush zones per shape (routes 4-6): A = east ramp top + west ramp foot, B = ambush corridor + west ramp foot.
AMBUSH_XY = {"A": [(-12712.58, 17420.0), (-4097.05, -17286.0)], "B": [AMBUSH_CORRIDOR_XY, (-4097.05, -17286.0)],
             "V": [AMBUSH_CORRIDOR_XY, VIADUCT_GAP_XY]}
# Fallback (AEnemyConvoyRoute::FallbackRoutePoints, 2026-12-01): driven when the loop has no drivable path at launch,
# e.g. player walls sealing the bench. The old valley road through the viaduct gap to the depot-track turn-off, then
# the same depot track and knoll ramp to the same end. Same start, so stops, forks and the dismount point stay on it.
FALLBACK_ROAD_END_XY = (1842.0, -14238.0)
# Convoy 1 (shape A) ambush hint for the tutorial: A's first bench point east of the HQ (~70 m from it), ~210 m along
# the drive path (the old corridor hint was ~254 m along). The upper east ramp (141 m) came only ~10 s after the
# approach tour ends.
CONVOY1_AMBUSH_HINT_XY = (-13300.0, 14000.0)


def log(text):
    REPORT.append(str(text))
    unreal.log_warning("ORE_CONVOY_PLACE " + str(text))


# ---- world -------------------------------------------------------------------------------------------------------

def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def require_map():
    package = world().get_outermost().get_name()
    if package.split("/")[-1] == MAP_NAME or package.startswith(TEST_MAP_FOLDER):
        return
    raise RuntimeError("open level is %s, expected %s (or a test copy under %s)" % (package, MAP_NAME, TEST_MAP_FOLDER))


def find_by_label(label):
    for actor in actors_sub().get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor
    return None


def find_or_spawn(label, cls, location, yaw=0.0):
    actor = find_by_label(label)
    if actor is not None and not isinstance(actor, cls):
        log("WARNING: %s exists as %s, replaced by %s" % (label, actor.get_class().get_name(), cls.__name__))
        actor.destroy_actor()
        actor = None
    if actor is None:
        actor = actors_sub().spawn_actor_from_class(cls, location, unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        actor.set_actor_label(label)
        log("spawned %s" % label)
    else:
        actor.set_actor_location(location, False, True)
        actor.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), True)
        log("updated %s" % label)
    actor.set_folder_path(FOLDER)
    return actor


def is_landscape(actor):
    return isinstance(actor, unreal.LandscapeProxy)


def ground_z(x, y):
    """Landscape height under (x, y): traces down and steps through placeholders and props standing on it."""
    ignore = []
    for _ in range(8):
        hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 30000.0), unreal.Vector(x, y, -10000.0),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        fields = hit.to_tuple()
        if not fields[0]:
            break
        actor = fields[9]
        if actor is None or is_landscape(actor):
            return fields[4].z
        ignore.append(actor)
    log("WARNING: no landscape under (%.0f, %.0f); using 0" % (x, y))
    return 0.0


def ground(x, y, lift=50.0):
    return unreal.Vector(x, y, ground_z(x, y) + lift)


# ---- road ---------------------------------------------------------------------------------------------------------

def road_samples(step=200.0):
    road = find_by_label(ROAD_LABEL)
    spline = road.get_component_by_class(unreal.SplineComponent) if road is not None else None
    if spline is None:
        log("WARNING: %s not found; using the baked road points" % ROAD_LABEL)
        pts = []
        for (ax, ay), (bx, by) in zip(ROAD_FALLBACK[:-1], ROAD_FALLBACK[1:]):
            length = ((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5
            n = max(1, int(length / step))
            for k in range(n):
                t = float(k) / n
                pts.append((ax + (bx - ax) * t, ay + (by - ay) * t))
        pts.append(ROAD_FALLBACK[-1])
        return pts
    length = spline.get_spline_length()
    pts = []
    d = 0.0
    while d < length:
        v = spline.get_location_at_distance_along_spline(d, unreal.SplineCoordinateSpace.WORLD)
        pts.append((v.x, v.y))
        d += step
    v = spline.get_location_at_distance_along_spline(length, unreal.SplineCoordinateSpace.WORLD)
    pts.append((v.x, v.y))
    return pts


def nearest_index(samples, xy):
    best, best_d = 0, None
    for i, (x, y) in enumerate(samples):
        d = (x - xy[0]) ** 2 + (y - xy[1]) ** 2
        if best_d is None or d < best_d:
            best, best_d = i, d
    return best


def road_point(samples, xy):
    x, y = samples[nearest_index(samples, xy)]
    return ground(x, y)


def bench_point(x, y):
    """Push (x, y) south (-X) until it and the RIM_MARGIN_CM in front of it (north, towards the rim) are on the bench."""
    step = 200.0
    shift = 0.0
    while shift <= 6000.0:
        bx = x - shift
        probe = 0.0
        on_bench = True
        while probe <= RIM_MARGIN_CM:
            if ground_z(bx + probe, y) < BENCH_MIN_Z:
                on_bench = False
                break
            probe += step
        if on_bench:
            if shift > 0.0:
                log("bench point (%.0f, %.0f) moved %.0f m south, off the rim" % (x, y, shift / 100.0))
            return (bx, y)
        shift += step
    log("WARNING: no bench within 60 m south of (%.0f, %.0f); kept as is" % (x, y))
    return (x, y)


def densify(xys):
    """Keeps every control point and adds points on segments longer than ROUTE_SPACING (corners stay exact). A None
    between two points keeps that segment as one leg (no points added), so the drive path chooses its own way there."""
    pairs = []
    keep_whole = False
    points = []
    for xy in xys:
        if xy is None:
            keep_whole = True
            continue
        if points:
            pairs.append((points[-1], xy, keep_whole))
        points.append(xy)
        keep_whole = False
    out = [points[0]]
    for (ax, ay), (bx, by), whole in pairs:
        n = 1 if whole else max(1, int(((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5 / ROUTE_SPACING + 0.999))
        for k in range(1, n + 1):
            t = float(k) / n
            out.append((ax + (bx - ax) * t, ay + (by - ay) * t))
    return out


def shape_control_xy(shape):
    if shape == "A":
        return EAST_RAMP_UP + [None if p is None else bench_point(*p) for p in BENCH_A] + WEST_RAMP_DOWN + TO_BASE_B
    return SALLY_RAMP_UP + [bench_point(x, y) for x, y in BENCH_B] + WEST_RAMP_DOWN + TO_BASE_B


def shape_world_points(samples, shape):
    """Valley road from the east edge to the shape's turn-off (every ~25 m), then the shape's loop to Base B."""
    i0, i1 = nearest_index(samples, START_XY), nearest_index(samples, ROAD_TURN_XY[shape])
    step = max(1, int(ROUTE_SPACING / 200.0))
    indices = list(range(i0, i1, step if i1 > i0 else -step))
    if indices[-1] != i1:
        indices.append(i1)
    road = [samples[i] for i in indices]
    loop = densify([road[-1]] + shape_control_xy(shape))[1:]
    return [ground(x, y) for x, y in road + loop]


def fallback_world_points(samples):
    """Valley road from the east edge to the depot-track turn-off, then the depot track and knoll ramp to Base B."""
    i0, i1 = nearest_index(samples, START_XY), nearest_index(samples, FALLBACK_ROAD_END_XY)
    step = max(1, int(ROUTE_SPACING / 200.0))
    indices = list(range(i0, i1, step if i1 > i0 else -step))
    if indices[-1] != i1:
        indices.append(i1)
    road = [samples[i] for i in indices]
    loop = densify([road[-1]] + TO_BASE_B[2:])[1:]
    return [ground(x, y) for x, y in road + loop]


def nearest_point(points, xy):
    return min(points, key=lambda p: (p.x - xy[0]) ** 2 + (p.y - xy[1]) ** 2)


def relative(origin, points):
    return [unreal.Vector(p.x - origin.x, p.y - origin.y, p.z - origin.z) for p in points]


# ---- settings helpers ----------------------------------------------------------------------------------------------

def set_struct(actor, prop, **values):
    struct = actor.get_editor_property(prop)
    for key, value in values.items():
        struct.set_editor_property(key, value)
    actor.set_editor_property(prop, struct)
    return struct


def squad_unit(subtype):
    return unreal.EnemyPlacementUnit(kind=unreal.EnemyPlacementUnitKind.SQUAD, squad_subtype=subtype)


# ---- placement -----------------------------------------------------------------------------------------------------

def place_routes(samples, hq_marker, radio_mast):
    shape_points = {shape: shape_world_points(samples, shape) for shape in ("A", "B")}
    fallback = fallback_world_points(samples)
    shape_points["V"] = fallback
    routes = []
    stop_world = road_point(samples, WEIGHBRIDGE_STOP_XY)
    dismount_world = road_point(samples, AMBUSH_CORRIDOR_XY)
    for n in range(1, 7):
        label = "ORE_Convoy%d" % n
        shape = ROUTE_SHAPE[n]
        points = shape_points[shape]
        origin = points[0]
        ambush_world = [nearest_point(points, xy) for xy in AMBUSH_XY[shape]]
        route = find_or_spawn(label, unreal.EnemyConvoyRoute, origin)
        route.set_editor_property("route_id", label)
        route.set_editor_property("definition", unreal.load_asset(DATA + "DA_Convoy_Ore_%d" % n))
        route.set_editor_property("route_points", relative(origin, points))
        route.set_editor_property("fallback_route_points", relative(origin, fallback))
        route.set_editor_property("enemy_player", 2)
        # Route 1 waits longer (owner 2026-11-24): the player must reach the ambush spot before the tutorial convoy.
        # Route 3 too (same day, intro tours): its column sets off after the light counterattack's tour.
        set_struct(route, "timing", start_on_begin_play=False, first_convoy_delay=FIRST_CONVOY_DELAY.get(n, 20.0),
                   repeat=unreal.EnemyWaveSpawnerRepeat.ONCE)
        set_struct(route, "ownership", has_owning_building=False)   # Base A is loot only: never the owner
        stop = route.get_editor_property("stop")
        stop.set_editor_property("enabled", n == 2)
        if n == 2:
            stop.set_editor_property("stop_seconds", 60.0)
            route.set_editor_property("stop_point", relative(origin, [stop_world])[0])
        route.set_editor_property("stop", stop)
        branch = route.get_editor_property("branch")
        branch.set_editor_property("enabled", n == 3)
        if n == 3:
            branch.set_editor_property("cargo_type", unreal.ConvoyCargoType.AMMO)
            branch.set_editor_property("destination_actor", None)
            # 2026-11-27: trucks stop at the head of the battery's truck lane, by the dump (1500 = top of the ramp)
            branch.set_editor_property("arrival_radius", 500.0)
            route.set_editor_property("branch_points", relative(origin, branch_world_points(samples, points, shape)))
        route.set_editor_property("branch", branch)
        hunters = route.get_editor_property("hunters")
        hunters.set_editor_property("enabled", n == 4)
        if n == 4:
            hunters.set_editor_property("squads_per_truck", [squad_unit(unreal.SquadSubtype.SQUAD_RUS_MOSIN)])
            hunters.set_editor_property("per_truck_squads", [
                unreal.EnemyConvoyRouteHunterTruckLoad(squads=[squad_unit(unreal.SquadSubtype.SQUAD_RUS_MOSIN)]),
                unreal.EnemyConvoyRouteHunterTruckLoad(squads=[squad_unit(unreal.SquadSubtype.SQUAD_RUS_OKHOTNIK)])])
            hunters.set_editor_property("attack_target", hq_marker)
            route.set_editor_property("dismount_point", relative(origin, [dismount_world])[0])
            route.set_editor_property("hunter_waypoints", relative(origin, [ground(x, y) for x, y in HUNTER_WAYPOINTS_XY]))
        route.set_editor_property("hunters", hunters)
        ambush = route.get_editor_property("ambush")
        ambush.set_editor_property("radio_post_actor", radio_mast if n >= 4 else None)
        route.set_editor_property("ambush", ambush)
        route.set_editor_property("ambush_zone_points", relative(origin, ambush_world) if n >= 4 else [])
        routes.append(route)
    return routes


def branch_world_points(samples, points, shape):
    """Fork on the route itself (shape A leaves the road before the old fork, so it forks at its turn-off)."""
    if shape == "A":
        fork = nearest_point(points, ROAD_TURN_XY["A"])
        return [fork] + [ground(x, y) for x, y in BRANCH_VIA_A] + [ground(*BRANCH_END_XY)]
    return [road_point(samples, FORK_XY)] + [ground(x, y) for x, y in BRANCH_VIA] + [ground(*BRANCH_END_XY)]


def place_battery():
    battery = find_or_spawn("ORE_Battery", unreal.EnemyArtilleryBattery, ground(*BATTERY_XY, lift=0.0))
    battery.set_editor_property("battery_id", "ORE_Battery")
    battery.set_editor_property("enemy_player", 2)
    set_struct(battery, "pits", auto_collect_pits=True, auto_collect_radius_cm=3500.0, minimum_calibre_mm=20.0)
    return battery


def place_slots():
    slots = []
    for suffix, bp_path, x, y, yaw in DORMANT_SLOTS:
        location = ground(x, y, lift=0.0)
        if abs(location.z - KNOLL_TOP_Z) > 300.0:
            log("WARNING: dormant slot %s at (%.0f, %.0f) is at z %.0f, not on the knoll top (~%.0f)"
                % (suffix, x, y, location.z, KNOLL_TOP_Z))
        slot = find_or_spawn("ORE_BaseB_DormantSlot_" + suffix, unreal.DormantDefenceSlot, location, yaw)
        slot.set_editor_property("slot_id", "ORE_BaseB_Dormant_" + suffix)
        slot.set_editor_property("enemy_player", 2)
        cls = unreal.EditorAssetLibrary.load_blueprint_class(bp_path)
        if cls is None:
            log("WARNING: no defence Blueprint " + bp_path)
        slot.set_editor_property("defence_class", cls)
        slots.append(slot)
    return slots


def place_director(routes, slots):
    director = find_or_spawn("ORE_PressureDirector", unreal.ConvoyPressureDirector, ground(*DIRECTOR_XY, lift=0.0))
    director.set_editor_property("enemy_player", 2)
    director.set_editor_property("watched_routes", routes)
    # Owner: fill the tier responses with wave spawners (tier 1 patrols, tier 3 ridge raids) and the tier 2
    # targeted attack on the 2 spoil-heap stations; the names say so in the details panel.
    director.set_editor_property("tier_responses", [
        unreal.ConvoyPressureTierResponse(tier_name="Tier1_Patrols_TODO_AddWaveSpawners"),
        unreal.ConvoyPressureTierResponse(tier_name="Tier2_RetakeStations_TODO_TargetedAttack"),
        unreal.ConvoyPressureTierResponse(tier_name="Tier3_RidgeRaids_TODO_AddWaveSpawners")])
    # array elements come back as copies: rebuild the list with the edited Concrete entry
    responses = []
    has_concrete = False
    for response in director.get_editor_property("cargo_responses"):
        if response.get_editor_property("cargo_type") == unreal.ConvoyCargoType.CONCRETE:
            response.set_editor_property("dormant_defences", slots)
            if response.get_editor_property("dormant_defences_per_escaped_truck") < 1:
                response.set_editor_property("dormant_defences_per_escaped_truck", 1)
            has_concrete = True
        responses.append(response)
    if not has_concrete:
        responses.append(unreal.ConvoyPressureCargoResponse(cargo_type=unreal.ConvoyCargoType.CONCRETE,
                                                            dormant_defences=slots, dormant_defences_per_escaped_truck=1))
    director.set_editor_property("cargo_responses", responses)
    concrete = [r for r in director.get_editor_property("cargo_responses")
                if r.get_editor_property("cargo_type") == unreal.ConvoyCargoType.CONCRETE]
    log("director: %d watched routes, Concrete response holds %d dormant slots"
        % (len(director.get_editor_property("watched_routes")),
           len(concrete[0].get_editor_property("dormant_defences")) if concrete else 0))
    return director


# ---- checks --------------------------------------------------------------------------------------------------------

def nav_ready():
    nav = unreal.NavigationSystemV1.get_navigation_system(world())
    if nav is None:
        log("PROBLEM: no navigation system in this world; drive paths not checked")
        return False
    if nav.is_navigation_being_built(world()):
        log("navigation is being built: running the blocking RebuildNavigation first")
        unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")
    return True


DRIVE_PATHS = {}   # name -> [(x, y, z)] of the built drive path, for pictures (convoy_reroute_job writes them out)


def check_segments(context, points, name, problems):
    """Each leg between two route points on its own: a long detour hides inside a whole-route length check (a point
    projected below a cliff makes the path go down a ramp and back up)."""
    for index, (a, b) in enumerate(zip(points[:-1], points[1:])):
        leg, reached = unreal.ConvoyRouteLibrary.build_navigable_route(context, [a, b], 800.0, "%s_leg%d" % (name, index))
        count = len(leg.get_editor_property("points"))
        length = unreal.ConvoyRouteLibrary.get_route_length(leg) if count > 1 else 0.0
        straight = ((b.x - a.x) ** 2 + (b.y - a.y) ** 2) ** 0.5
        if not reached or count < 2:
            problems.append("%s leg %d (%.0f, %.0f) -> (%.0f, %.0f) not reached" % (name, index, a.x, a.y, b.x, b.y))
        elif length > straight * 2.0 + 3000.0:
            problems.append("%s leg %d (%.0f, %.0f) -> (%.0f, %.0f): %.0f m for %.0f m"
                            % (name, index, a.x, a.y, b.x, b.y, length / 100.0, straight / 100.0))


def check_path(context, points, name, problems):
    route, reached = unreal.ConvoyRouteLibrary.build_navigable_route(context, points, 800.0, name)
    DRIVE_PATHS[name] = [(p.x, p.y, p.z) for p in route.get_editor_property("points")]
    count = len(route.get_editor_property("points"))
    length = unreal.ConvoyRouteLibrary.get_route_length(route) if count > 1 else 0.0
    straight = 0.0
    for a, b in zip(points[:-1], points[1:]):
        straight += ((b.x - a.x) ** 2 + (b.y - a.y) ** 2) ** 0.5
    log("drive path %s: reached=%s points=%d length=%.0f m (control polyline %.0f m)"
        % (name, reached, count, length / 100.0, straight / 100.0))
    if not reached or count < 2:
        problems.append("%s: the drive path does not reach its end" % name)
    elif length > straight * 1.35 + 5000.0:
        problems.append("%s: the drive path is %.0f m for a %.0f m polyline (detour)" % (name, length / 100.0, straight / 100.0))


def check_routes(routes, samples):
    problems = []
    if not nav_ready():
        return ["navigation missing"]
    segments_checked = set()
    for n, route in enumerate(routes, start=1):
        origin = route.get_actor_location()
        points = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in route.get_editor_property("route_points")]
        check_path(route, points, route.get_actor_label(), problems)
        if ROUTE_SHAPE[n] not in segments_checked:
            segments_checked.add(ROUTE_SHAPE[n])
            check_segments(route, points, "shape " + ROUTE_SHAPE[n], problems)
        try:
            route.call_method("PreviewDrivePath")
        except Exception as error:
            log("PreviewDrivePath not called: %s" % error)
    first = routes[0]
    origin = first.get_actor_location()
    fallback = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z)
                for p in first.get_editor_property("fallback_route_points")]
    check_path(first, fallback, "fallback", problems)
    third = routes[2]
    origin = third.get_actor_location()
    branch = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in third.get_editor_property("branch_points")]
    check_path(third, branch, "ORE_Convoy3 ammo branch", problems)
    return problems


def run_routes_only():
    """Re-places only the six routes (shapes A/B) and checks them; leaves the battery, director and slots alone, so
    tier responses the owner filled in survive. Never saves."""
    del REPORT[:]
    DRIVE_PATHS.clear()
    require_map()
    samples = road_samples()
    hq_marker = find_by_label("ORE_HQ_AttackMarker")
    radio_mast = find_by_label(RADIO_MAST_LABEL)
    if hq_marker is None:
        hq_marker = find_or_spawn("ORE_HQ_AttackMarker", unreal.TargetPoint, ground(HQ_MARKER_XYZ[0], HQ_MARKER_XYZ[1]))
    routes = place_routes(samples, hq_marker, radio_mast)
    problems = check_routes(routes, samples)
    for problem in problems:
        log("PROBLEM: " + problem)
    log("routes only: %d routes, %d problems (not saved)" % (len(routes), len(problems)))
    return problems


def run():
    del REPORT[:]
    require_map()
    samples = road_samples()
    log("road: %d samples" % len(samples))
    hq_marker = find_or_spawn("ORE_HQ_AttackMarker", unreal.TargetPoint, ground(HQ_MARKER_XYZ[0], HQ_MARKER_XYZ[1]))
    radio_mast = find_by_label(RADIO_MAST_LABEL)
    if radio_mast is None:
        log("NOTE: %s not in the map yet; Ambush.RadioPostActor stays empty on routes 4-6 (run again once Base B "
            "is placed, or set it by hand)" % RADIO_MAST_LABEL)
    routes = place_routes(samples, hq_marker, radio_mast)
    battery = place_battery()
    slots = place_slots()
    director = place_director(routes, slots)
    problems = check_routes(routes, samples)
    for problem in problems:
        log("PROBLEM: " + problem)
    log("done: %d routes, battery %s, director %s, %d dormant slots, %d problems (not saved)"
        % (len(routes), battery.get_actor_label(), director.get_actor_label(), len(slots), len(problems)))
    return REPORT


def run_convoy2_valley():
    """2026-12-02: only route 2 onto shape V (its own fallback points become its main points; same start, so the
    weighbridge stop, dismount and timing stay). Checks the drive path and the stop projection. Never saves."""
    del REPORT[:]
    DRIVE_PATHS.clear()
    require_map()
    route = find_by_label("ORE_Convoy2")
    if route is None:
        log("PROBLEM: ORE_Convoy2 missing")
        return REPORT
    origin = route.get_actor_location()
    fallback_rel = route.get_editor_property("fallback_route_points")
    route.modify()
    route.set_editor_property("route_points", list(fallback_rel))
    points = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in fallback_rel]
    route.set_editor_property("ambush_zone_points",
                              relative(origin, [nearest_point(points, xy) for xy in AMBUSH_XY["V"]]))
    problems = []
    if nav_ready():
        check_path(route, points, "ORE_Convoy2 (V)", problems)
        check_segments(route, points, "shape V", problems)
    stop = route.get_editor_property("stop")
    stop_point = route.get_editor_property("stop_point")
    near = nearest_point(points, (origin.x + stop_point.x, origin.y + stop_point.y))
    log("stop enabled=%s seconds=%s point=(%.0f, %.0f), nearest route point %.0f m away"
        % (stop.get_editor_property("enabled"), stop.get_editor_property("stop_seconds"), origin.x + stop_point.x,
           origin.y + stop_point.y, ((near.x - origin.x - stop_point.x) ** 2 + (near.y - origin.y - stop_point.y) ** 2) ** 0.5 / 100.0))
    gap = nearest_point(points, VIADUCT_GAP_XY)
    log("nearest point to the viaduct gap: %.0f m" % (((gap.x - VIADUCT_GAP_XY[0]) ** 2 + (gap.y - VIADUCT_GAP_XY[1]) ** 2) ** 0.5 / 100.0))
    log("route 2: %d main points (was the B loop), problems: %s" % (len(points), problems or "none"))
    try:
        route.call_method("PreviewDrivePath")
    except Exception as error:
        log("PreviewDrivePath not called: %s" % error)
    return REPORT
