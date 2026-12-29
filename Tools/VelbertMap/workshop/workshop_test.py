"""Logic test of the workshop in a throwaway editor on RTS_ToCopySmall (never saved): states before and in play, damage to zero, holes, checkpoint, the drive of the evacuation, free lanes.
    bash ed.sh workshop_test.py test          result V:/RR_Velbert/workshop/test/result.json
The yard actor stands at (0, 0) of the test map, all others keep their distance to it.
"""
import json
import math
import os
import sys
import traceback

import unreal

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"]
import warsaw_common  # noqa: E402
import workshop_layout as L  # noqa: E402

warsaw_common.without_graphics()

OUT = "V:/RR_Velbert/workshop/test/"
os.makedirs(OUT, exist_ok=True)
ROWS = json.load(open("V:/RR_Velbert/workshop/placement.json"))["actors"]
S = dict(phase="load", t=0.0, mark=0.0, log=[], fails=[], busy=False, a={})
subs = unreal.get_editor_subsystem
LIT, DARK, RUIN = 0, 1, 2


def log(text):
    S["log"].append("%.1f %s" % (S["t"], text))
    unreal.log("WSP " + str(text))


def check(ok, text):
    log(("ok   " if ok else "FAIL ") + text)
    if not ok:
        S["fails"].append(text)


def finish():
    S["phase"] = "done"
    log("RESULT " + ("OK" if not S["fails"] else "FAIL %d: %s" % (len(S["fails"]), S["fails"])))
    json.dump(S["log"], open(OUT + "result.json", "w"), indent=1)
    unreal.SystemLibrary.quit_editor()


def ew():
    return subs(unreal.UnrealEditorSubsystem).get_editor_world()


def gw():
    return subs(unreal.UnrealEditorSubsystem).get_game_world()


def ground(w, x, y):
    h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def set_state(a, state, instant):
    a.call_method("SetVelbertState", args=(state, instant))


def get_state(a):
    return a.call_method("GetVelbertState")


def comp(a, name):
    return next((c for c in a.get_components_by_class(unreal.SceneComponent) if c.get_name() == name), None)


def look(a):
    """What a mill shows: (body, lit, dark, ruin, lamps on, lamps, parts of the ruin on)."""
    lamps, ruin = [], []
    for c in a.get_components_by_class(unreal.SceneComponent):
        tags = [str(t) for t in c.get_editor_property("component_tags")]
        if "Lit" in tags and isinstance(c, unreal.PointLightComponent):
            lamps.append(c.is_visible())
        if tags == ["Destroyed"] and isinstance(c, unreal.DecalComponent):
            ruin.append(c.is_visible())
    return tuple(comp(a, n).is_visible() for n in ("StaticMesh", "LitMesh", "DarkMesh", "RuinMesh")) + (sum(lamps), len(lamps), sum(ruin), len(ruin))


def burning_parts(a):
    """Which of the effects and lights of the big fires are seen."""
    return [c.is_visible() for c in a.get_components_by_class(unreal.SceneComponent) if "Burning" in [str(t) for t in c.get_editor_property("component_tags")]]


def looks_like(a, state):
    b, l, d, r, on, lamps, rubble, all_rubble = look(a)
    want = {LIT: (True, True, False, False), DARK: (True, False, True, False), RUIN: (False, False, False, True)}[state]
    return (b, l, d, r) == want and on == (lamps if state == LIT else 0) and rubble == (all_rubble if state == RUIN else 0) and get_state(a) == state


def trial(path):
    """WS_TRIAL=1: the Blueprint of the trial folder, if there is one."""
    other = path.replace("/Workshop/", "/WorkshopTrial/")
    return other if os.environ.get("WS_TRIAL") and unreal.EditorAssetLibrary.does_asset_exist(other) else path


def spawn(w):
    for row in ROWS:
        x, y = row["at"][0] - L.YARD[0], row["at"][1] - L.YARD[1]
        cls = unreal.EditorAssetLibrary.load_blueprint_class(trial(row["class"].split(".")[0]))
        a = subs(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, unreal.Vector(x, y, ground(w, x, y)), unreal.Rotator(0, 0, row["yaw"]))
        a.set_editor_property("tags", list(row["tags"]) + ["WS_" + row["label"]])
        S["a"][row["label"]] = a
    cam = subs(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000), unreal.Rotator(0, -57, 0))
    cam.root_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    cam.set_editor_property("tags", ["WS_TestCam"])


def camera(far):
    """The evacuation moves its vehicles only within 200 m of the camera."""
    cam = next(a for a in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.CameraActor) if "WS_TestCam" in [str(t) for t in a.tags])
    cam.set_actor_location(unreal.Vector(60000 if far else 0, 0, 4000), False, True)
    unreal.GameplayStatics.get_player_controller(gw(), 0).set_view_target_with_blend(cam)


def places():
    """Copies: get_editor_property gives a view into the component, which moves along with the vehicle."""
    return {n: c.get_editor_property("relative_location").copy() for n, c in vehicles().items()}


def camera_distance():
    eye = unreal.GameplayStatics.get_player_camera_manager(gw(), 0).get_camera_location()
    return min(dist_of(eye, c.get_world_location()) for c in vehicles().values())


def moved():
    """Vehicles that stand more than 50 cm from where they stood at S["from"]."""
    return sum(dist_of(p, S["from"][n]) > 50 for n, p in places().items())


def dist_of(p, q):
    return math.hypot(p.x - q.x, p.y - q.y)


def before_play():
    """Checkpoints call before BeginPlay."""
    m = S["a"]["Mill_1"]
    for state in (DARK, RUIN, LIT, RUIN, DARK, LIT):
        set_state(m, state, True)
        check(looks_like(m, state), "before play: mill 1 shows state %d, %s" % (state, look(m)))
    set_state(S["a"]["Mill_3"], DARK, True)


def collect():
    S["a"] = {}
    for a in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Actor):
        if isinstance(a, unreal.CameraActor):
            continue
        for t in a.get_editor_property("tags"):
            if str(t).startswith("WS_"):
                S["a"][str(t)[3:]] = a
    check(len(S["a"]) == len(ROWS), "%d of %d actors in play" % (len(S["a"]), len(ROWS)))
    for n in (1, 2, 3):
        found = unreal.GameplayStatics.get_all_actors_with_tag(gw(), "VEL_Mill_%d" % n)
        check(len(found) == 1, "one actor with the tag VEL_Mill_%d" % n)
        check(unreal.MathLibrary.class_is_child_of(found[0].get_class(), unreal.load_class(None, "/Script/RTS_Survival.VelbertMill")) and unreal.SystemLibrary.does_implement_interface(found[0], unreal.VelbertStateful.static_class()), "mill %d is stateful" % n)


def states():
    for n in (1, 2, 3):
        m = S["a"]["Mill_%d" % n]
        for state, instant in ((LIT, True), (DARK, False), (DARK, False), (LIT, False), (DARK, True), (LIT, True)):
            set_state(m, state, instant)
            check(looks_like(m, state), "mill %d state %d instant %s: %s" % (n, state, instant, look(m)))


def shoot_holes():
    for name in ("Mill_1", "Mill_2", "Mill_3", "Chimney", "GoodsShed"):
        a = S["a"][name]
        h, m, t = a.get_component_by_class(unreal.WallHoleDamageComponent), comp(a, "StaticMesh"), a.get_actor_transform()
        hit = 0
        for i, p in enumerate(list(a.get_editor_property("AimOffsetPoints"))[:4]):
            goal = t.transform_location(p)
            out = math.atan2(p.y, p.x) + (0, .4, -.3, .2)[i]
            start = goal + unreal.Vector(math.cos(out) * 2500, math.sin(out) * 2500, 200)
            d = (goal - start).normal()
            got = m.line_trace_component(start, start + d * 5000, False, False, False)
            if got:
                hit += 1
                h.debug_fire_test_hit(got[0], d, float((75, 88, 122, 75)[i]))
        mats = [m.get_material(i).get_name() for i in range(m.get_num_materials())]
        swapped = sum("WallHoles" in q for q in mats)
        check(h.get_hole_count() > 0 and swapped >= len(mats) - 1, "%s: %d hits, %d holes, %d of %d slots wear the hole material" % (name, hit, h.get_hole_count(), swapped, len(mats)))


def damage(a, amount):
    unreal.GameplayStatics.apply_damage(a, amount, None, None, unreal.DamageType)


def kill():
    m = S["a"]["Mill_2"]
    full = m.get_editor_property("Health")
    damage(m, 1020)
    left = m.get_editor_property("Health")
    check(abs(full - left - 1000) < 1, "mill 2: a hit of 1020 takes %.0f of %.0f" % (full - left, full))
    damage(m, 50000)
    check(get_state(m) == RUIN, "mill 2 is in state 2 at the moment of its death, health %.0f" % m.get_editor_property("Health"))
    set_state(S["a"]["Mill_3"], RUIN, False)
    check(get_state(S["a"]["Mill_3"]) == RUIN, "mill 3 destroyed by the mission")
    damage(S["a"]["Chimney"], 50000), damage(S["a"]["GoodsShed"], 50000)


def after_fall():
    a, b = S["a"]["Mill_2"], S["a"]["Mill_3"]
    if burning_parts(a):                                                       # the big fall: fires of the first minute
        check(a.get_is_burning() and all(burning_parts(a)) and b.get_is_burning() and all(burning_parts(b)), "mills 2 and 3 burn after the fall, parts seen %s %s" % (burning_parts(a), burning_parts(b)))
    check(looks_like(a, RUIN), "mill 2 lies in ruins (damage) %s" % (look(a),))
    check(looks_like(b, RUIN), "mill 3 lies in ruins (mission) %s" % (look(b),))
    for n in ("Chimney", "GoodsShed"):
        check(comp(S["a"][n], "RuinMesh").is_visible() and not comp(S["a"][n], "StaticMesh").is_visible(), n + " lies in ruins")
    set_state(a, LIT, False)
    check(get_state(a) == RUIN, "the blackout switch does not raise a ruin")
    set_state(a, LIT, True), set_state(b, DARK, True)
    check(looks_like(a, LIT) and looks_like(b, DARK), "a checkpoint raises both again")
    check(a.get_editor_property("Health") >= 8999, "with full health, %.0f" % a.get_editor_property("Health"))
    if burning_parts(a):
        check(not a.get_is_burning() and not any(burning_parts(a)) and not any(burning_parts(b)), "no fire on a raised mill")
        set_state(b, RUIN, True)
        check(looks_like(b, RUIN) and not b.get_is_burning() and not any(burning_parts(b)), "a checkpoint shows the ruin without the big fires")
        set_state(b, DARK, True)
    damage(a, 50000)
    check(get_state(a) == RUIN, "a raised mill can be shot down again")


def vehicles():
    e = S["a"]["Evacuation"]
    return {n: comp(e, "P_" + n) for n in L.VEHICLES}


def dist(c, p):
    q = c.get_editor_property("relative_location")
    return math.hypot(q.x - p[0], q.y - p[1])


def where(index):
    """Largest distance of a vehicle to its place: 0 stand, 1 column."""
    d = L.drives()
    return max((round(dist(c, L.local(L.YARD, *d[n]["to_column"][0 if index == 0 else -1]))), n) for n, c in vehicles().items())


def evacuation_instant():
    e = S["a"]["Evacuation"]
    check(get_state(e) == 0 and where(0)[0] < 5 and all(c.is_visible() for c in vehicles().values()), "evacuation starts under repair, worst %s" % (where(0),))
    for state in (1, 2, 0, 2, 1, 0):
        set_state(e, state, True)
        seen = sum(c.is_visible() for c in vehicles().values())
        good = seen == 0 if state == 2 else seen == len(L.VEHICLES) and where(state)[0] < 5
        check(good and not e.get_is_driving() and get_state(e) == state, "evacuation %d at once: %d vehicles seen" % (state, seen))
    points = {t: len(e.get_points(t)) for t in ("Column", "Truck", "Exit")}
    check(points == {"Column": 5, "Truck": 2, "Exit": 1}, "points %s" % points)
    camera(far=True)


def apart():
    """Closest pair of vehicles while they drive (centres, cm)."""
    seen = [(n, c.get_editor_property("relative_location")) for n, c in vehicles().items() if c.is_visible()]
    for i, (a, p) in enumerate(seen):
        for b, q in seen[i + 1:]:
            d = math.hypot(p.x - q.x, p.y - q.y)
            if d < S["bumps"].get((a, b), 1e9):
                S["bumps"][(a, b)] = d


def navs(agent):
    return next((n for n in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.RecastNavMesh) if agent in n.get_name()), None)


def on_nav(p, agent):
    r = unreal.NavigationSystemV1.project_point_to_navigation(gw(), p, navs(agent), None, unreal.Vector(25, 25, 150))
    return bool(r[0]) if isinstance(r, tuple) else r is not None and r is not False


def lanes():
    """The tank lane, both crossings and the ways through; and nobody may walk through a mill."""
    def share(points, agent):
        return sum(on_nav(unreal.Vector(x - L.YARD[0], y - L.YARD[1], S["z"] + 20), agent) for x, y in points) / len(points)
    lane = [(L.LANE, y) for y in range(-36800, -23600, 200)]
    check(share(lane, "HeavyTank") > .97, "heavy tanks: %.0f %% of the tank lane free" % (100 * share(lane, "HeavyTank")))
    for y in (-29630, -25400):
        line = [(x, y) for x in range(-10900, -7400, 150)]
        check(share(line, "HeavyTank") > .97, "heavy tanks: crossing at %d is %.0f %% free" % (y, 100 * share(line, "HeavyTank")))
    for name, (x, y) in (("chimney", L.CHIMNEY), ("goods shed", L.SHED)):
        check(not on_nav(unreal.Vector(x - L.YARD[0], y - L.YARD[1], S["z"] + 20), "Character"), name + " is closed to everybody")
    for n, (x, y, hx, hy) in L.MILLS.items():
        inside = [(x + hx * u, y + hy * v) for u in (-.3, 0, .3) for v in (-.4, -.2, 0, .2, .4)]
        check(share(inside, "HeavyTank") == 0 and share(inside, "Character") == 0, "mill %d is closed to everybody" % n)


def go(phase):
    S["phase"], S["mark"] = phase, S["t"]


def step():
    p, since = S["phase"], S["t"] - S["mark"]
    if p == "load" and S["t"] > 12:
        S["z"] = ground(ew(), 0, 0)
        spawn(ew())
        before_play()
        unreal.SystemLibrary.execute_console_command(ew(), "RebuildNavigation")
        go("nav")
    elif p == "nav" and since > 10:
        subs(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go("wait")
    elif p == "wait" and gw() is not None:
        unreal.GameplayStatics.set_game_paused(gw(), False)
        go("begin")
    elif p == "begin" and since > 14:
        collect(), check(looks_like(S["a"]["Mill_3"], LIT) or looks_like(S["a"]["Mill_3"], DARK), "mill 3 is whole at the start %s" % (look(S["a"]["Mill_3"]),))
        states(), shoot_holes(), lanes(), kill()
        go("fall")
    elif p == "fall" and since > 4:
        after_fall(), evacuation_instant()
        go("far")
    elif p == "far" and since > 2:                                               # the camera has moved by now
        S["from"] = places()
        check(camera_distance() > 20000, "the camera is %.0f m from the nearest vehicle" % (camera_distance() / 100))
        set_state(S["a"]["Evacuation"], 1, False)
        check(S["a"]["Evacuation"].get_is_driving(), "the drive to the column starts")
        go("far_drive")
    elif p == "far_drive" and since > 4.5:
        check(moved() == 0, "camera far: %d vehicles moved during the drive (0 wanted)" % moved())
        set_state(S["a"]["Evacuation"], 2, False)
        check(moved() >= 3, "new order during an unseen drive: %d vehicles stand where they had got to" % moved())
        set_state(S["a"]["Evacuation"], 0, True)
        check(where(0)[0] < 5, "back under repair, worst %s" % (where(0),))
        set_state(S["a"]["Evacuation"], 1, False)
        go("far_end")
    elif p == "far_end":
        if S["a"]["Evacuation"].get_is_driving() and since < 150:
            return
        check(where(1)[0] < 10, "camera far: all in the column after %.0f s, worst %s" % (since, where(1)))
        set_state(S["a"]["Evacuation"], 0, True), camera(far=False)
        go("near")
    elif p == "near" and since > 2:
        S["bumps"], S["from"], S["near_checked"] = {}, places(), False
        check(camera_distance() < 20000, "the camera is %.0f m from the nearest vehicle" % (camera_distance() / 100))
        set_state(S["a"]["Evacuation"], 1, False)
        go("column")
    elif p in ("column", "gone"):
        apart()
        e = S["a"]["Evacuation"]
        if p == "column" and not S["near_checked"] and since > 4.5:                # the control: the same drive as in `far_drive`, seen
            S["near_checked"] = True
            check(moved() >= 3, "camera near: %d vehicles moved after the same time" % moved())
        if e.get_is_driving() and since < 150:
            return
        near = sorted((round(d), a, b) for (a, b), d in S["bumps"].items())[:3]
        if p == "column":
            check(not e.get_is_driving() and where(1)[0] < 10, "all in the column after %.0f s, worst %s" % (since, where(1)))
            check(near[0][0] > 800, "closest pairs on the way %s" % near)
            S["bumps"] = {}
            set_state(e, 2, False)
            go("gone")
        else:
            check(not e.get_is_driving() and not any(c.is_visible() for c in vehicles().values()), "all gone after %.0f s" % since)
            check(near[0][0] > 800, "closest pairs on the way out %s" % near)
            finish()


def tick(delta):
    S["t"] += delta
    if S["busy"] or S["phase"] == "done":
        return
    S["busy"] = True
    try:
        step()
        if S["t"] > 700 and S["phase"] != "done":
            check(False, "timeout in " + S["phase"]), finish()
    except Exception:  # noqa: BLE001
        check(False, "ERROR " + traceback.format_exc()[-900:].replace("\n", " | ")), finish()
    finally:
        S["busy"] = False


unreal.register_slate_post_tick_callback(tick)
