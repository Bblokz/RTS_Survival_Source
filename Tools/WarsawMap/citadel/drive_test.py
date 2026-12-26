"""Drives through both openings of the Citadel on Ger_Warschau, without the graphics card. The map is never saved. Started by drive_test.sh.

0  navigation at the Tiger's start 4 s after loading (the moment at which breach_pictures.py had started its game), then a full rebuild
1  gate and second way broken in the running game: navigation of all four classes, and what stands within 5 m of the Tiger's start
2  one Tiger through the gate, place, speed and path every 2 s
3  Tiger and Panzer IV, three times in and out, through the gate and through the second way, then one squad in through each
Every line goes to Saved/Warsaw/citadel/drive/report.txt at once (last line RESULT). A file "stop" beside it ends the test early.
"""
import math
import os
import time

import unreal

LIMIT = float(os.environ.get("CIT_LIMIT", "1050"))
LEG = 90.0
SQUADS_ONLY = os.environ.get("CIT_SQUADS") == "1"                   # only the squads of part 3
AFTER = os.environ.get("CIT_AFTER", "D:/UE5Projects/RTS_Survival/Saved/Warsaw/citadel/logs/import9.log")
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/citadel/drive/"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
TANKS = {"Tiger": VEH + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1", "PanzerIV": VEH + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1"}
SQUAD = "/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser"
FILTERS = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = ("Character", "LightTank", "MediumTank", "HeavyTank")
# in the space of the opening, x = outwards: start of the Tiger, start of the Panzer IV, goal in the yard, start of the squad
PLACES = {"MainGate": ((2700, 0), (3600, 900), (-2000, 0), (4600, -500)), "SecondWay": ((2700, 0), (3600, 900), (-2500, 0), (4600, -500))}
NAV = unreal.NavigationSystemV1
S = {"phase": "load", "start": time.time(), "mark": time.time(), "bad": [], "beat": 0.0, "spots": {}}


def log(text):
    line = "%5.0f s  %s" % (time.time() - S["start"], text)
    unreal.log_warning("CITDRIVE " + line)
    with open(OUT + "report.txt", "a", encoding="utf-8") as report:
        report.write(line + "\n")


def check(ok, text):
    log(("ok   " if ok else "BAD  ") + text)
    if not ok:
        S["bad"].append(text)


def finish(why):
    S["phase"] = "done"
    log("RESULT " + ("OK" if not S["bad"] and why == "all done" else "PROBLEMS (%s) %s" % (why, S["bad"])))
    unreal.SystemLibrary.quit_editor()


def editor():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def tagged(world, tag):
    return next(iter(unreal.GameplayStatics.get_all_actors_with_tag(world, tag)), None)


def ground(world, x, y, z):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z + 900), unreal.Vector(x, y, z - 900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return unreal.Vector(x, y, hit.to_tuple()[4].z if hit else z)


def meshes(world):
    """Navmesh and filter of every class."""
    found = {}
    for nav in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh):
        for agent in AGENTS:
            if agent in nav.get_name() or agent in nav.get_actor_label():
                found[agent] = (nav, unreal.EditorAssetLibrary.load_blueprint_class(FILTERS + agent + "s"))
    return found


def on_mesh(world, point, nav, filt):
    q = NAV.project_point_to_navigation(world, point, nav, filt, unreal.Vector(60, 60, 200))
    return q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0)


def way(world, a, b, nav, filt):
    """(all the way?, text)"""
    path = NAV.find_path_to_location_synchronously(world, a, b, nav, filt)
    points = list(path.path_points) if path and path.is_valid() else []
    if len(points) < 2:
        return False, "no path"
    miss = math.hypot(points[-1].x - b.x, points[-1].y - b.y)
    return not path.is_partial() and miss < 200, "%.0f m%s, ends %.1f m off, points %s" % (
        path.get_path_length() / 100, " PARTIAL" if path.is_partial() else "", miss / 100, [(round(p.x), round(p.y)) for p in points][:9])


def spot(world, opening, local):
    at = tagged(world, "WAR_" + opening).get_actor_transform().transform_location(unreal.Vector(local[0], local[1], 0))
    return ground(world, at.x, at.y, at.z)


def prepare():
    world = editor().get_editor_world()
    acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    out = [a for a in acts.get_all_level_actors() if a.get_actor_label().startswith("WAR_MISSION_")]
    log("map %s, taken out in memory: %s" % (world.get_name(), [a.get_actor_label() for a in out]))
    for actor in out:
        acts.destroy_actor(actor)
    for opening, places in PLACES.items():
        S["spots"][opening] = [spot(world, opening, p) for p in places]
        yaw = tagged(world, "WAR_" + opening).get_actor_rotation().yaw + 180.0
        squad = S["spots"][opening][3]
        for kind, path, at in [(k, TANKS[k], p) for k, p in zip(TANKS, S["spots"][opening])] + [("Squad", SQUAD, squad)]:
            tank = unreal.MissionMapTestLibrary.map_test_spawn_actor(world, unreal.EditorAssetLibrary.load_blueprint_class(path), at + unreal.Vector(0, 0, 90), unreal.Rotator(0, 0, yaw))
            tank.set_editor_property("tags", ["CIT_%s_%s" % (kind, opening)])
            owner = tank.get_component_by_class(unreal.RTSComponent)
            if owner:
                owner.set_editor_property("owning_player", 1)


def import_done():
    """CIT_AFTER: log of an import that must have ended well before the map is opened."""
    try:
        with open(AFTER, encoding="utf-8", errors="ignore") as handle:
            text = handle.read()
    except OSError:
        return False
    return "CITADEL RESULT OK" in text and "Log file closed" in text


def early_look():
    """Was the navmesh there when the picture job began to play?"""
    world, start = editor().get_editor_world(), S["spots"]["MainGate"][0]
    away = spot(world, "MainGate", (5500, 0))
    log("0  4 s after loading: navigation still being built: %s" % NAV.is_navigation_being_built(world))
    for agent, (nav, filt) in sorted(meshes(world).items()):
        log("0  %-11s start on the mesh %s; 28 m along the glacis: %s" % (agent, on_mesh(world, start, nav, filt), way(world, start, away, nav, filt)[1][:90]))


def around(world):
    """What stands within 5 m of the Tiger's start."""
    at, own = S["spots"]["MainGate"][0], tagged(world, "CIT_Tiger_MainGate")
    kinds = [getattr(unreal.ObjectTypeQuery, "OBJECT_TYPE_QUERY%d" % k) for k in range(1, 25) if hasattr(unreal.ObjectTypeQuery, "OBJECT_TYPE_QUERY%d" % k)]
    parts = unreal.SystemLibrary.sphere_overlap_components(world, at + unreal.Vector(0, 0, 100), 500.0, kinds, None, [own]) or []
    log("1  start of the Tiger (%.0f, %.0f, %.0f); within 5 m: %s" % (at.x, at.y, at.z, sorted({"%s.%s" % (c.get_owner().get_actor_label(), c.get_name()) for c in parts})[:20]))


def navigation(world):
    for opening, (start, second, goal, _squad) in S["spots"].items():
        for agent, (nav, filt) in sorted(meshes(world).items()):
            ok, text = way(world, start, goal, nav, filt)
            check(ok, "1  %s %-11s start on the mesh %s, goal %s; into the yard: %s" % (opening, agent, on_mesh(world, start, nav, filt), on_mesh(world, goal, nav, filt), text))
            check(way(world, second, goal, nav, filt)[0], "1  %s %-11s from the second start" % (opening, agent))


def drive(tank, goal, name, limit, detail):
    """One order; a generator that ends when the tank is there, or after limit seconds. S["legs"] gets the result."""
    if not unreal.SystemLibrary.is_valid(tank):
        check(False, "%s: the tank is gone" % name)
        return
    answer = tank.move_to_location(goal + unreal.Vector(0, 0, 20), True, unreal.Rotator(0, 0, 0), False)
    begun, beat, driven, last = time.time(), -2.0, 0.0, tank.get_actor_location()
    while True:
        spent, at = time.time() - begun, tank.get_actor_location()
        driven, last = driven + math.hypot(at.x - last.x, at.y - last.y), at
        gap = math.hypot(at.x - goal.x, at.y - goal.y)
        if detail and spent - beat >= 2.0:
            beat, brain = spent, tank.get_controller()
            points = unreal.AIHelperLibrary.get_current_path_points(brain) or []
            log("2  %4.1f s at (%.0f, %.0f, %.0f) speed %.0f cm/s, %.1f m to go, path index %s of %s" % (
                spent, at.x, at.y, at.z, tank.get_velocity().length(), gap / 100, unreal.AIHelperLibrary.get_current_path_index(brain), [(round(p.x), round(p.y)) for p in points][:9]))
        if gap < 350.0 or spent > limit:
            break
        yield
    check(gap < 350.0, "%s: order %s, %.0f s, drove %.0f m, %.1f m short" % (name, str(answer).split(".")[-1].split(":")[0], spent, driven / 100, gap / 100))


def rounds(world, opening):
    """The Tiger three times in and out, then the Panzer IV; each has its own place outside."""
    for index, kind in enumerate(TANKS):
        tank, home, goal = tagged(world, "CIT_%s_%s" % (kind, opening)), S["spots"][opening][index], S["spots"][opening][2]
        for turn in (1, 2, 3):
            yield from drive(tank, goal, "3  %s %s in %d" % (opening, kind, turn), LEG, False)
            yield from drive(tank, home, "3  %s %s out %d" % (opening, kind, turn), LEG, False)
    yield from march(world, opening)


def find_men(world):
    """The soldiers stand round their squad only at the start; later they look for cover."""
    men = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SquadUnit)
    S["men"] = {o: [m for m in men if math.hypot(m.get_actor_location().x - p[3].x, m.get_actor_location().y - p[3].y) < 1500.0] for o, p in S["spots"].items()}


def march(world, opening):
    """One squad into the yard. Its actor does not walk: every soldier counts, and nobody may stay outside."""
    squad, goal, men = tagged(world, "CIT_Squad_" + opening), S["spots"][opening][2], S["men"][opening]
    log("3  %s squad before the order: %s" % (opening, [(round(m.get_actor_location().x), round(m.get_actor_location().y)) for m in men if unreal.SystemLibrary.is_valid(m)]))
    answer, begun, gaps = squad.move_to_location(goal + unreal.Vector(0, 0, 20), True, unreal.Rotator(0, 0, 0), False), time.time(), [1e9]
    while time.time() - begun < LEG and max(gaps) > 700.0:
        yield
        gaps = [math.hypot(m.get_actor_location().x - goal.x, m.get_actor_location().y - goal.y) for m in men if unreal.SystemLibrary.is_valid(m)] or [1e9]
    check(len(men) > 0 and len(gaps) == len(men) and max(gaps) <= 700.0, "3  %s squad in: order %s, %.0f s, %d of %d soldiers there, the last %.1f m from the goal" % (
        opening, str(answer).split(".")[-1].split(":")[0], time.time() - begun, sum(g <= 700.0 for g in gaps), len(men), max(gaps) / 100))


def pause(seconds):
    until = time.time() + seconds
    while time.time() < until:
        yield


def script(world):
    unreal.GameplayStatics.set_game_paused(world, False)
    find_men(world)
    for opening in PLACES:
        tagged(world, "WAR_" + opening).set_warsaw_state(1, False)
    yield from pause(6.0)
    if SQUADS_ONLY:
        jobs = [march(world, opening) for opening in PLACES]
        while jobs:
            jobs = [job for job in jobs if next(job, "ended") != "ended"]
            yield
        return
    around(world)
    navigation(world)
    tiger, (home, _second, goal, _squad) = tagged(world, "CIT_Tiger_MainGate"), S["spots"]["MainGate"]
    yield from drive(tiger, goal, "2  Tiger through the gate", 60.0, True)
    log("ANSWER 1 AND 2 READY")
    yield from drive(tiger, home, "2  Tiger back out", LEG, False)
    jobs = [rounds(world, opening) for opening in PLACES]
    while jobs:
        for job in list(jobs):
            try:
                next(job)
            except StopIteration:
                jobs.remove(job)
        yield


def advance():
    now, world = time.time(), editor().get_game_world()
    if S["phase"] == "load" and now - S["mark"] > 3.0:
        S["mark"] = now
        if not import_done():                                            # the empty start map holds none of my files
            return
        S["phase"] = "loading"
        unreal.EditorLoadingAndSavingUtils.load_map(MAP)
        check(editor().get_editor_world().get_path_name().startswith(MAP), "map open")
        prepare()
        S["phase"], S["mark"] = "early", time.time()
    elif S["phase"] == "early" and now - S["mark"] > 4.0:
        S["phase"] = "building"
        early_look()
        unreal.SystemLibrary.execute_console_command(editor().get_editor_world(), "RebuildNavigation")
        S["phase"], S["mark"] = "nav", time.time()
    elif S["phase"] == "nav" and now - S["mark"] > 3.0 and not NAV.is_navigation_being_built(editor().get_editor_world()):
        log("navigation complete, play begins")
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S["phase"] = "play"
    elif S["phase"] == "play" and world is not None and unreal.GameplayStatics.get_real_time_seconds(world) > 14.0:
        S["phase"], S["job"] = "script", script(world)
    elif S["phase"] == "script" and now - S["beat"] > 0.1:
        S["beat"] = now
        try:
            next(S["job"])
        except StopIteration:
            finish("all done")


def tick(_delta):
    if S["phase"] in ("done", "loading", "building"):
        return
    try:
        if os.path.exists(OUT + "stop"):                                 # somebody needs the map file: end in good order
            finish("stopped by the file drive/stop")
            return
        if time.time() - S["start"] > LIMIT:
            finish("time is up in phase " + S["phase"])
            return
        advance()
    except Exception as error:  # noqa: BLE001 - the editor must end by itself
        import traceback
        for line in traceback.format_exc().splitlines()[-6:]:
            log(line)
        check(False, "script error: %r" % error)
        finish("stopped by an error")


os.makedirs(OUT, exist_ok=True)
open(OUT + "report.txt", "w", encoding="utf-8").close()
if os.path.exists(OUT + "stop"):
    os.remove(OUT + "stop")
unreal.register_slate_post_tick_callback(tick)
log("script loaded")
