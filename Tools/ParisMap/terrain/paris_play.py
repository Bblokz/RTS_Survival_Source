"""Play tests of Coop_Paris in play mode; the map is never saved.   In a request:  _defer = paris_play.start("drive" | "look", tag)

drive  no graphics needed: harvesters from both bases to their two fields and back (seconds), a Tiger through the wreck, the Arc, the
       Orsay hall and round both Invalides wings, a squad along the river strip and up the stairs, squads to each crown.
look   pictures at 1280 x 720 with a Panther, a T-34 and a squad of each side (01, 03, 05, 09, 12) from the game camera.
The mission manager and the crowns are taken out first, so no wave or film disturbs the test.
"""
import json
import math
import os

import unreal

import paris_common as pc

VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
SQUADS = "/Game/RTS_Survival/Blueprints/Squads/"
BP = {"harvester": VEH + "Ger_Light/Panzer1/Ger_Harvester_Panzer1", "tiger": VEH + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1",
      "panther": VEH + "Ger_Heavy/PantherG/Ger_Vehicle_PantherG", "t34": VEH + "Rus_Medium/T34/Rus_Vehicle_T3485_Soviet",
      "squad": SQUADS + "Ger/Squad_Ger_Mauser", "squad_rus": SQUADS + "Rus/Rus_Squad_ArmoredMosin"}
H1, H2 = (-12500, 27400), (13000, 22600)
DRIVES = {
    "harvester 1": ("harvester", 1, H1, [("radixite", (-18700, 31500)), ("home", H1), ("metal", (-8000, 31900)), ("home", H1)]),
    "harvester 2": ("harvester", 1, H2, [("radixite", (17500, 29000)), ("home", H2), ("metal", (9700, 28700)), ("home", H2)]),
    "tiger wreck": ("tiger", 1, (-7200, -5000), [("over the wreck", (6000, -3700)), ("back", (-4300, -5000)), ("off the crown", (-7000, -9000))]),
    "tiger arc": ("tiger", 1, (14000, 800), [("main passage", (14000, 6800)), ("round", (17600, 2500)), ("side passage", (10600, 2500))]),
    "tiger orsay": ("tiger", 1, (-3700, 16500), [("into the hall", (-7300, 16500)), ("out again", (-3700, 16500))]),
    "tiger invalides": ("tiger", 1, (-9900, 7500), [("round the west wing", (-11457, 3700)), ("to the court", (-12500, 6200)), ("round the east wing", (-11160, 12300))]),
    "squad strip": ("squad", 1, (60, 21000), [("down the strip", (691, 14600)), ("under the wreck", (900, -3000)), ("up the stairs", (4700, 14600)), ("along the quay", (4600, 22500))]),
    "tiger stump": ("tiger", 1, (-3700, -5000), [("under the stump", (-12000, -5000)), ("back", (-3700, -5000)), ("off the crown", (-12000, -5000))]),
    "tiger palais": ("tiger", 1, (5700, 12500), [("into the hall", (8800, 12500)), ("out again", (5700, 12500))]),
    "squad tower": ("squad", 1, (-4200, -7300), [("onto the crown", (-4300, -4900))]),
    # round 6: a Tiger turns round on the spot at every place that is fought over; they start when the others are through
    "turn tower": ("tiger", 1, (-7600, -6300), [("to the crown", (-4300, -4900)), ("back", (-7600, -6300)), ("crown again", (-4300, -4900)), ("back again", (-7600, -6300))]),
    "turn arc": ("tiger", 1, (14000, 9000), [("to the crown", (14000, 4600)), ("back", (14000, 9000)), ("crown again", (14000, 4600)), ("back again", (14000, 9000))]),
    "turn invalides": ("tiger", 1, (-12500, 12500), [("to the crown", (-13500, 8000)), ("back", (-12500, 12500)), ("crown again", (-13500, 8000)), ("back again", (-12500, 12500))]),
    "turn wreck": ("tiger", 1, (6000, -3700), [("south end", (-4300, -5000)), ("north end", (6000, -3700)), ("south end again", (-4300, -5000)), ("north end again", (6000, -3700))]),
    "turn deck": ("tiger", 1, (-7500, -1000), [("middle of the wreck", (1000, -4350)), ("back", (-6900, -5000)), ("middle again", (1000, -4350)), ("back again", (-6900, -5000))]),
    "turn bir": ("tiger", 1, (2300, -19200), [("south end", (-9000, -20700)), ("north end", (2300, -19200)), ("south end again", (-9000, -20700)), ("north end again", (2300, -19200))]),
    "turn hq1": ("tiger", 1, (-12500, 24500), [("to the base", (-12500, 29200)), ("back", (-12500, 24500)), ("base again", (-12500, 29200))]),
    "turn hq2": ("tiger", 1, (13000, 20000), [("to the base", (13000, 24400)), ("back", (13000, 20000)), ("base again", (13000, 24400))]),
    "turn back wall": ("tiger", 1, (-10300, 1000), [("along the back wall", (-10100, 5200)), ("back", (-10300, 1000)), ("again", (-10100, 5200))]),
    "tiger wire": ("tiger", 1, (5800, -29800), [("out through the wire", (1200, -29800)), ("in again", (5800, -29800))]),
}


LIMIT = float(os.environ.get("PARIS_LEG", "170"))                       # seconds until a leg counts as failed
FIRST = 10.0                                                            # nobody gets an order in the first seconds of play: some tanks were still settling and stood
DELAY = {k: 135.0 for k in DRIVES if k.startswith("turn")}
DELAY.update({"tiger stump": 115.0, "turn tower": 215.0, "turn wreck": 280.0, "turn deck": 455.0})      # one after the other: these share a road, and two Tigers that meet push each other
#                                                              # seconds before a unit gets its first order


def _stair_tests():
    """One squad per river stair. It starts beside the foot, where a fallen soldier would land, climbs out, goes down and up again and
    then walks along the brink past the stair top in both directions."""
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine")
    import seine_line
    for k, (name, st) in enumerate(sorted(seine_line.stairs().items())):
        (tx, ty), (fx, fy) = st["top"], st["foot"]
        n = math.hypot(fx - tx, fy - ty)
        dx, dy, side = (fx - tx) / n, (fy - ty) / n, 1.0 if k % 2 else -1.0
        at = lambda out, along: (tx + dx * out - dy * along, ty + dy * out + dx * along)
        DRIVES["squad bed " + name] = ("squad", 1, at(520.0, side * 900.0), [("out of the bed", at(-700.0, 0.0)), ("down", tuple(st["link"][1])), ("up", at(-700.0, 0.0)),
                                       ("brink one way", at(-330.0, 1600.0)), ("brink other way", at(-330.0, -1600.0))])


def _hall_harvest():
    """A harvester per hall with a real harvest order for each metal pile inside; a leg is ok when the pile gives metal."""
    with open(pc.GEN + "Coop_Paris_dress.json") as handle:                          # where the build really puts them
        piles = [{"field": a["label"].rsplit("_", 1)[0], "class": a["bp"].rsplit("/", 1)[1] + "." + a["bp"].rsplit("/", 1)[1] + "_C", "at": (a["x"], a["y"])}
                 for a in json.load(handle)["actors"] if a["kind"] == "Resources" and "metal" in a["label"]]
    for hall, start, step in (("palais", (5700, 9000), 700.0), ("orsay", (-3700, 13200), 700.0)):
        for i, p in enumerate(q for q in piles if q["field"].endswith(hall)):       # one each: a full harvester takes no second pile without a base
            at = (start[0], start[1] + i * step)
            DRIVES["harvester %s %d" % (hall, i + 1)] = ("harvester", 1, at, [("harvest %s" % p["class"].rsplit("_", 2)[-2], tuple(p["at"])), ("out again", at)])
            DELAY["harvester %s %d" % (hall, i + 1)] = 30.0 * i


def _pile(world, at):
    """The metal actor of that spot and its resource component."""
    best = min((a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_class().get_name().startswith("Resource_Metal")),
               key=lambda a: math.hypot(a.get_actor_location().x - at[0], a.get_actor_location().y - at[1]))
    off = math.hypot(best.get_actor_location().x - at[0], best.get_actor_location().y - at[1])
    if off > 400.0:
        raise RuntimeError("no metal at %s, nearest is %.0f cm away" % (at, off))
    return best, best.get_component_by_class(unreal.ResourceComponent)


def _own_fields():
    """A harvester with a real order for every metal pile of the players' own fields, the barrels twice from two sides."""
    with open(pc.GEN + "Coop_Paris_dress.json") as handle:
        piles = [(a["label"], a["bp"].rsplit("_", 1)[1], (a["x"], a["y"])) for a in json.load(handle)["actors"] if a["kind"] == "Resources" and a["label"].startswith(("metal_1", "metal_2"))]
    for base, home, side in (("metal_1", H1, (-9800.0, 34200.0)), ("metal_2", H2, (6500.0, 26500.0))):
        mine = [p for p in piles if p[0].startswith(base)]
        for i, (label, kind, at) in enumerate(mine + [p for p in mine if p[1] == "Barrels"]):
            begin = side if i >= len(mine) else (home[0] + 700.0 * (i - 2), home[1])
            DRIVES["field %s %d %s" % (base[-1], i + 1, kind)] = ("harvester", 1, begin, [("harvest %s" % kind, at), ("out again", begin)])
            DELAY["field %s %d %s" % (base[-1], i + 1, kind)] = 10.0 + 28.0 * i


_stair_tests()
_hall_harvest()
if os.environ.get("PARIS_DRIVES", "").startswith("field"):
    _own_fields()
else:                                                                   # the full list has the piles that once failed, from the far side of the field
    for _name, _start, _pile_at in (("field 1 last pile", (-9800.0, 34200.0), (-6900.0, 33750.0)), ("field 2 last pile", (6500.0, 26500.0), (8660.0, 28940.0))):
        DRIVES[_name], DELAY[_name] = ("harvester", 1, _start, [("harvest last", _pile_at), ("out again", _start)]), 300.0
if os.environ.get("PARIS_PARK"):                                        # the two tanks stay on the crown, as in the run where a Tiger stuck at the south ramp
    DRIVES = {k: (*v[:3], [g for g in v[3] if g[0] != "off the crown"]) for k, v in DRIVES.items()}
if os.environ.get("PARIS_LOOPS"):                                       # the same turn many times, one tank alone: PARIS_DRIVES="turn wreck" PARIS_LOOPS=5
    DRIVES = {k: (v[0], v[1], v[2], v[3] * int(os.environ["PARIS_LOOPS"])) if k.startswith("turn") else v for k, v in DRIVES.items()}
    if os.environ.get("PARIS_DRIVES") == "turn wreck":
        DELAY["turn wreck"] = 15.0
ONLY = tuple(filter(None, os.environ.get("PARIS_DRIVES", "").split(",")))      # e.g. "squad,harvester palais": only these
if ONLY:
    DRIVES = {k: v for k, v in DRIVES.items() if k.startswith(ONLY)}
SCENES = {"01_hq1": (-12800, 27500, 4200, 58), "03_tower": (-7000, -4600, 6500, 50), "05_arc": (13800, 3200, 4600, 55), "09_street_south": (-13800, 19000, 4200, 58),
          "12_soviet": (8500, -28500, 4600, 55)}
S = {}


def _ed():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def _put(path, x, y, yaw, label, player):
    asset = unreal.EditorAssetLibrary.load_blueprint_class(path)
    if asset is None:
        raise RuntimeError("no class " + path)
    actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(pc.world(), asset, unreal.Vector(x, y, S["z"](x, y) + 70.0), pc.rot(yaw))
    actor.set_actor_label(label)
    comp = actor.get_component_by_class(unreal.RTSComponent)
    if comp:
        comp.set_editor_property("owning_player", player)
    S["made"][label] = (x, y)
    return actor


def log(text):
    print("%.0f s  %s" % (S["t"], text))


def _over(x, y):
    """Ground, or the deck above it."""
    hit = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 1500.0), unreal.Vector(x, y, -900.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return pc.ground_z(x, y) if hit is None else hit.to_tuple()[4].z


def start(mode, tag):
    S.clear()
    S.update(mode=mode, tag=tag, t=0.0, phase="place", mark=0.0, made={}, runs={}, z=_over,
             out=pc.WORK + tag + "/units/")
    os.makedirs(S["out"], exist_ok=True)
    pc.clear_prefix("PAR_MISSION_")
    if mode == "drive":
        for label, (kind, player, at, legs) in DRIVES.items():
            z = S["z"]
            if "strip" in label or "bed" in label:
                S["z"] = lambda x, y: pc.ground_z(x, y)
            first = legs[0][1]
            _put(BP[kind], at[0], at[1], math.degrees(math.atan2(first[1] - at[1], first[0] - at[0])), "TEST_" + label, player)
            S["z"] = z
    else:
        for name, (x, y, _, _) in SCENES.items():
            y += 1900.0 if name.startswith("05") else 0.0                                  # in front of the Arc, not under it
            _put(BP["panther"], x - 450, y - 500, 200, "TEST_panther " + name, 1)
            _put(BP["t34"], x + 500, y - 900, 100, "TEST_t34 " + name, 1)                # one owner, so nobody shoots
            _put(BP["squad"], x - 300, y + 600, -90, "TEST_squad " + name, 1)
            _put(BP["squad_rus"], x + 700, y + 300, -90, "TEST_squad_rus " + name, 1)
        S["scenes"] = dict(SCENES)
        S["scenes"]["30_tower_girder"] = (-6906, -6817, 2600, 50, 90.0, 2880.0)                 # seen from the west; last two: yaw, height of the target
        _put(BP["squad"], -8300, -9000, 90, "TEST_squad girder", 1)
        barrels = sorted((a for a in pc.all_actors() if "FireBarrel" in a.get_actor_label()), key=lambda a: a.get_actor_label())
        if barrels:
            at = barrels[0].get_actor_location()
            S["scenes"]["31_fire_barrel"] = (at.x, at.y, 1800, 55)
            _put(BP["squad"], at.x + 450, at.y + 450, 200, "TEST_squad barrel", 1)
        log("fire barrels: %s" % [(a.get_actor_label(), round(a.get_actor_location().x), round(a.get_actor_location().y)) for a in barrels])
        cam = unreal.MissionMapTestLibrary.map_test_spawn_actor(pc.world(), unreal.CameraActor, unreal.Vector(0, 0, 4000), pc.rot())
        cam.set_actor_label("TEST_camera")
    unreal.SystemLibrary.execute_console_command(pc.world(), "RebuildNavigation")
    S["phase"], S["wall"] = "nav", 0
    return _tick


def _go(phase):
    S["phase"], S["mark"] = phase, S["t"]


def _find(world):
    """The played copies, by their class and place."""
    found = {}
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        label = actor.get_actor_label()
        if label.startswith("TEST_"):
            found[label[5:]] = actor
    return found


def _where(actor):
    """A squad's controller does not walk itself: the mean of the soldiers that stood round it at the start."""
    men = [m for m in S["men"].get(actor.get_name(), []) if unreal.SystemLibrary.is_valid(m)]
    at = [m.get_actor_location() for m in men or [actor]]
    return sum(a.x for a in at) / len(at), sum(a.y for a in at) / len(at)


def _soldiers(world):
    S["men"] = {}
    men = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SquadUnit)
    for label, unit in S["units"].items():
        if label.startswith("squad"):
            at = S["made"]["TEST_" + label]
            S["men"][unit.get_name()] = [m for m in men if math.hypot(m.get_actor_location().x - at[0], m.get_actor_location().y - at[1]) < 900.0]
            log("%s: %d soldiers" % (label, len(S["men"][unit.get_name()])))


def _drive(now):
    busy = False
    for label, (kind, _, _, legs) in DRIVES.items():
        unit, run = S["units"].get(label), S["runs"].setdefault(label, {"i": -1, "t": 0.0, "at": None, "still": 0, "out": []})
        if unit is None or run["i"] >= len(legs):
            continue
        busy = True
        if run["i"] < 0 and now - S["mark"] < max(DELAY.get(label, 0.0), FIRST):
            continue
        if not unreal.SystemLibrary.is_valid(unit):
            run["out"].append("LOST")
            run["i"] = len(legs)
            continue
        x, y = _where(unit)
        moved = 1e9 if run["at"] is None else math.hypot(x - run["at"][0], y - run["at"][1])
        run["at"] = (x, y)
        run["still"] = run["still"] + 1 if moved < 4.0 else 0
        ref = run.setdefault("ref", [x, y, now, False])                      # nobody may stand longer than 10 s with an open order
        if run["i"] < 0 or math.hypot(x - ref[0], y - ref[1]) > 50.0 or legs[run["i"]][0].startswith("harvest"):
            run["ref"], run["yaw"] = [x, y, now, False], unit.get_actor_rotation().yaw
        elif now - ref[2] > 10.0 and not ref[3]:
            ref[3] = True
            S["stood"] = S.get("stood", 0) + 1
            near = unreal.SystemLibrary.sphere_overlap_components(S["world"], unit.get_actor_location(), 420.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, [unit]) or []
            log("STANDS 10 s: %s, order %s, at %.0f, %.0f near %s" % (label, legs[run["i"]][0], x, y, sorted({c.get_owner().get_actor_label() for c in near if "Landscape" not in c.get_owner().get_actor_label()})[:8]) + ", other units %s" % _others(label, x, y))
            log("   turned %.0f degrees on the spot since then, %.0f s after the order" % ((unit.get_actor_rotation().yaw - run.get("yaw", 0.0) + 180.0) % 360.0 - 180.0, now - run["t"]))
            _why(unit, x, y, legs[run["i"]][1], kind)
        if run["i"] >= 0 and legs[run["i"]][0].startswith("harvest"):
            name, goal = legs[run["i"]]
            left, spent = run["comp"].get_editor_property("total_amount") if unreal.SystemLibrary.is_valid(run["comp"]) else -1, now - run["t"]
            if left == run["amount"] and spent <= LIMIT:
                continue
            ok = left != run["amount"]
            run["out"].append("%s %s %.0f s (%s -> %s)" % (name, "ok" if ok else "FAILED at %.0f, %.0f" % (x, y), spent, run["amount"], left))
            log("%s: %s" % (label, run["out"][-1]))
        elif run["i"] >= 0:
            name, goal = legs[run["i"]]
            gap, spent = math.hypot(x - goal[0], y - goal[1]), now - run["t"]
            if not (gap < 350.0 or (gap < 900.0 and run["still"] >= 6) or spent > LIMIT or run["still"] > 60):
                continue
            men = [m for m in S["men"].get(unit.get_name(), []) if unreal.SystemLibrary.is_valid(m)]
            lost = [m for m in men if math.hypot(m.get_actor_location().x - goal[0], m.get_actor_location().y - goal[1]) > 1100.0]
            if lost and gap < 900.0 and spent <= LIMIT and run["still"] <= 60:
                continue                                          # every soldier counts, not the middle of the squad
            gap = max([gap] + [math.hypot(m.get_actor_location().x - goal[0], m.get_actor_location().y - goal[1]) for m in lost])
            run["out"].append("%s %s %.0f s%s" % (name, "ok" if gap < 900.0 else "FAILED", spent, "" if gap < 900.0 else " (%.0f m short at %.0f, %.0f)" % (gap / 100, x, y)))
            log("%s: %s" % (label, run["out"][-1]))
            if label.startswith("squad bed") and spent > 30.0:                    # the game frees a stuck soldier after 60 s and the leg still ends "ok"
                log("STANDS (slow leg, %.0f s): %s" % (spent, label))
                S["stood"] = S.get("stood", 0) + 1
            if gap >= 900.0:
                log("   other units within 9 m: %s" % _others(label, x, y))
                for m in S["men"].get(unit.get_name(), []):
                    if unreal.SystemLibrary.is_valid(m):
                        at = m.get_actor_location()
                        near = unreal.SystemLibrary.sphere_overlap_components(S["world"], at, 160.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, [m]) or []
                        log("   soldier at %.0f, %.0f, %.0f near %s" % (at.x, at.y, at.z, sorted({c.get_owner().get_actor_label() for c in near})[:6]))
        run["i"] += 1
        if run["i"] < len(legs):
            goal = legs[run["i"]][1]
            if legs[run["i"]][0].startswith("harvest"):
                pile, run["comp"] = _pile(S["world"], goal)
                run["amount"], run["t"], run["still"] = run["comp"].get_editor_property("total_amount"), now, 0
                log("%s: order %s: %s" % (label, legs[run["i"]][0], unit.harvest_resource(pile, True)))
                continue
            z = pc.ground_z(*goal) if kind == "squad" else _over(*goal)
            run["answer"] = unit.move_to_location(unreal.Vector(goal[0], goal[1], z + 20.0), True, pc.rot(), False)
            run["t"], run["still"], run["ref"] = now, 0, [x, y, now, False]
    return not busy


def _why(unit, x, y, goal, kind):
    """What a standing unit sees: its heading and height, the way that navigation gives it, and what it touches."""
    try:
        at, turn = unit.get_actor_location(), unit.get_actor_rotation()
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(S["world"], at, unreal.Vector(goal[0], goal[1], (pc.ground_z(*goal) if kind == "squad" else _over(*goal)) + 20.0), unit)
        points = [(round(q.x), round(q.y), round(q.z)) for q in path.path_points][:6] if path else None
        touch = unreal.SystemLibrary.box_overlap_components(S["world"], at + unreal.Vector(0, 0, 130), unreal.Vector(400, 400, 100), [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, [unit]) or []
        log("   z %.0f, heading %.0f, pitch %.0f, roll %.0f, way %s, partial %s" % (at.z, turn.yaw, turn.pitch, turn.roll, points, path.is_partial() if path else None))
        log("   within 4 m: %s" % sorted({c.get_owner().get_actor_label() + "." + c.get_name() + " " + str(c.get_collision_profile_name()) for c in touch if "Landscape" not in c.get_owner().get_actor_label()})[:14])
    except Exception as error:
        log("   no detail: %s" % error)


def _others(label, x, y):
    """The other units within 9 m, with their distance: is it the map that stops a tank, or a second tank?"""
    out = []
    for name, unit in S["units"].items():
        if name != label and unit and unreal.SystemLibrary.is_valid(unit):
            a, b = _where(unit)
            if math.hypot(a - x, b - y) < 900.0:
                out.append("%s %.1f m" % (name, math.hypot(a - x, b - y) / 100.0))
    return out


def _tick():
    try:
        world = _ed().get_game_world()
        S["wall"] += 1
        S["t"] = unreal.GameplayStatics.get_real_time_seconds(world) if world else S["wall"] / 30.0
        el, phase = S["t"] - S["mark"], S["phase"]
        if phase == "nav":
            if S["wall"] > 60 and not unreal.NavigationSystemV1.is_navigation_being_built(pc.world()):
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
                S["phase"], S["wall"] = "begin", 0
        elif phase == "begin":
            if world is not None and S["t"] > 14.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                S["world"], S["units"] = world, _find(world)
                _soldiers(world)
                log("playing, units %s" % sorted(S["units"]))
                S["jobs"], S["wait"] = list(S.get("scenes", SCENES).items())[:1] + list(S.get("scenes", SCENES).items()), 0       # the first view is taken twice: the play camera needs a moment
                _go("drive" if S["mode"] == "drive" else "look")
            elif S["wall"] > 20000:
                raise RuntimeError("play never started")
        elif phase == "drive":
            if int(S["t"] * 4) != S.get("beat"):
                S["beat"] = int(S["t"] * 4)
                if _drive(S["t"]) or el > float(os.environ.get("PARIS_TOTAL", "760")):
                    text = "\n".join("%-18s %s" % (k, "; ".join(r["out"]) or "NOTHING") for k, r in S["runs"].items())
                    with open(pc.WORK + S["tag"] + "/drives.txt", "w") as handle:
                        handle.write(text + "\n")
                    print(text)
                    return _end()
        elif phase == "look":
            return _look(world)
        elif phase == "ending":
            return world is None or S["wall"] > 600
    except Exception:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        raise
    return False


def _look(world):
    S["wait"] += 1
    if S["wait"] == 1:
        if not S["jobs"]:
            return _end()
        name, (x, y, h, pitch, *more) = S["jobs"][0]
        yaw, floor = more if more else (-90.0, pc.ground_z(x, y))
        back = h / math.tan(math.radians(pitch))
        cam = S["units"]["camera"]
        cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        cam.set_actor_location(unreal.Vector(x - back * math.cos(math.radians(yaw)), y - back * math.sin(math.radians(yaw)), floor + h), False, True)
        cam.set_actor_rotation(pc.rot(yaw, -pitch), True)
        unreal.GameplayStatics.get_player_controller(world, 0).set_view_target_with_blend(cam, 0.0)
    if S["wait"] == 90:
        unreal.AutomationLibrary.finish_loading_before_screenshot()
    if S["wait"] == 120:
        unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, S["out"] + S["jobs"][0][0] + ".png", camera=S["units"]["camera"])
    if S["wait"] > 160:
        log("picture " + S["jobs"].pop(0)[0])
        S["wait"] = 0
    return False


def _end():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    S["phase"], S["wall"] = "ending", 0
    return False
