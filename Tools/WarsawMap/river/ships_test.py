"""Shell holes on the River ships, in play mode on RTS_ToCopySmall (never saved). Started by ships_test.sh.
1 a Panzer IV fires at the steamer for up to 60 s; 2 every ship gets test hits of 88 mm; 3 nav: nobody stands inside; 4 lethal damage: the ship stays as a
remnant and its nav blockers stay. With graphics first the river pictures on Ger_Warschau
(req/open_place.py, req/shots.py; map never saved), then this test with pictures after the hits and after the death.
Results: Saved/Warsaw/river/ships/result.json"""
import json
import math
import os

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/river/"
exec(open(TOOLS + "wr_assets.py").read())                                    # sets its own OUT
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/ships/"
SMALL = "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
PZ4 = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G"
AT = {"Steamer": (-6000, 0, 90), "Barge_Sand": (-2500, 0, 60), "Barge_Broken": (1000, 0, 100), "Tug": (4500, 0, 60), "Lighter": (7000, 0, 60), "RibWreck": (9500, 0, 60)}
FIRE = (-6000, 0 + 3000, -90)                                               # inside the gun range, so it need not drive first
VIEWS = {"steamer": (-6000, 0, 3600, 52, -180), "steamer_low": (-6000, 0, 2300, 50, -120), "barge": (-2500, 0, 2600, 52, -180), "broken": (1000, 0, 2600, 52, -180), "tug": (4500, 0, 2300, 52, -180), "ribs": (9500, 0, 2200, 52, -180), "lighter": (7000, 0, 2200, 52, -180)}
NO_PICS = "-nullrhi" in unreal.SystemLibrary.get_command_line().lower()
S = {"phase": "load", "t": 0.0, "mark": 0.0, "ns": {"unreal": unreal, "__name__": "river_shots"}, "log": [], "pics": [], "ships": {}, "busy": False, "bad": 0}
os.makedirs(OUT, exist_ok=True)
V = unreal.Vector


def log(m):
    S["log"].append("%.1f %s" % (S["t"], m))
    unreal.log_warning("RIVER " + m)


def go(phase):
    S["phase"], S["mark"] = phase, S["t"]


def finish():
    log("not as wanted: %d" % S["bad"])
    json.dump(S["log"], open(OUT + ("result_logic.json" if NO_PICS else "result.json"), "w"), indent=1)
    S["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


ues = lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
asub = lambda: unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def ground_z(world, x, y):
    h = unreal.SystemLibrary.line_trace_single(world, V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def place():
    w = ues().get_editor_world()
    for n, (x, y, yaw) in AT.items():
        a = asub().spawn_actor_from_object(unreal.load_asset(HOME + "/Blueprints/BP_WAR_" + n), V(x, y, ground_z(w, x, y)), unreal.Rotator(0, 0, yaw))
        a.set_actor_label("RIV_" + n)
    x, y, yaw = FIRE
    t = asub().spawn_actor_from_object(unreal.load_asset(PZ4), V(x, y, ground_z(w, x, y) + 60), unreal.Rotator(0, 0, yaw))
    t.get_component_by_class(unreal.RTSComponent).set_editor_property("owning_player", 1)
    if not NO_PICS:
        asub().spawn_actor_from_class(unreal.CameraActor, V(0, 6000, 3000), unreal.Rotator(0, 0, 0))


hole = lambda a: a.get_component_by_class(unreal.WallHoleDamageComponent)
mesh = lambda a: next(c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "StaticMesh")


def find(world):
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DestructableEnvActor):
        n = a.get_class().get_name()[7:-2]
        if n in AT and a.get_class().get_name().startswith("BP_WAR_"):
            S["ships"][n] = a
    tanks = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster)
    S["tank"] = min(tanks, key=lambda t: (t.get_actor_location() - V(FIRE[0], FIRE[1], 0)).length()) if tanks else None
    if S["tank"]:                                                             # the map's own units may not kill it
        S["tank"].set_editor_property("can_be_damaged", False)
    cams = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)
    S["cam"] = min(cams, key=lambda c: (c.get_actor_location() - V(0, 6000, 3000)).length()) if cams else None
    for k, a in S["ships"].items():
        log("%s health %.0f, nav boxes %d, ticks %s, slots %s" % (k, a.get_editor_property("Health"), len(a.get_components_by_class(unreal.BoxComponent)), a.is_actor_tick_enabled(), mesh(a).get_num_materials()))
    S["bad"] += len(S["ships"]) != len(AT)


def nav(world, when):
    data = {n: a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh) for n in ("Character", "LightTank", "MediumTank", "HeavyTank") if n in a.get_name()}
    for k, a in S["ships"].items():
        t, res = unreal.Transform(V(AT[k][0], AT[k][1], S["gz"][k]), unreal.Rotator(0, 0, AT[k][2])), {}
        for n, d in data.items():
            on = tot = 0
            for b in MESHES[SM + k]["boxes"]:
                for u in (.25, .5, .75):
                    for v in (.3, .7):
                        p = t.transform_location(V(b[0] + (b[3] - b[0]) * u, b[1] + (b[4] - b[1]) * v, 20))
                        q = unreal.NavigationSystemV1.project_point_to_navigation(world, p, d, None, V(15, 15, 90))
                        on += q is not None and abs(q.x - p.x) < 15 and abs(q.y - p.y) < 15 and (q.x, q.y) != (0, 0)
                        tot += 1
            res[n] = on
            S["bad"] += on > 0
        log("nav %s %s: points inside of %d on the mesh %s" % (when, k, tot, res))


def tank_state(world, when):
    """Where the tank is and what its line to each aim point meets first."""
    t, a = S["tank"], S["ships"]["Steamer"]
    if not t or not unreal.SystemLibrary.is_valid(t):
        return log("tank gone " + when)
    at = t.get_actor_location()
    out = []
    for p in a.get_editor_property("AimOffsetPoints"):
        q = a.get_actor_transform().transform_location(p)
        h = unreal.SystemLibrary.line_trace_single(world, at + V(0, 0, 150), q, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [t], unreal.DrawDebugTrace.NONE, True)
        k = h.to_tuple() if h else None
        out.append("%s first %s" % ((round(q.x), round(q.y), round(q.z)), k[9].get_name() if k and k[0] and k[9] else "nothing"))
    log("tank %s: %s at %s, %.0f from the ship, aims %s" % (when, t.get_name(), (round(at.x), round(at.y), round(at.z)), (at - a.get_actor_location()).length(), out))


def hits():
    for k, a in S["ships"].items():
        h, m = hole(a), mesh(a)
        o, _, _ = unreal.SystemLibrary.get_component_bounds(m)
        yaw, n, seen = math.radians(AT[k][2]), 0, []
        for along in (-900, -400, 100, 600) if k == "Steamer" else (-450, 100, 500):
            for z in (120, 200, 60, 280):
                d = V(math.sin(yaw), -math.cos(yaw), -.12)                    # broadside
                p = V(AT[k][0] + along * math.cos(yaw), AT[k][1] + along * math.sin(yaw), S["gz"][k] + z)
                hit = m.line_trace_component(p - d * 3000, p + d * 3000, False, False, False)
                res = h.debug_fire_test_hit(hit[0], d, 88.0) if hit else -9     # -9 = the trace met no hull
                seen.append((along, z, res))
                if res > 0:
                    n += 1
                    break
        mats = [m.get_material(i).get_name() for i in range(m.get_num_materials())]
        ok = n > 0 and any(x.endswith("_Holes") for x in mats)
        S["bad"] += not ok
        log("test hits %s: %d opened a hole, %d holes now, slots %s%s" % (k, n, h.get_hole_count(), mats, "" if ok else " WRONG %s" % seen))


def queue(prefix):
    if not NO_PICS:
        for n, (x, y, arm, pitch, yaw) in VIEWS.items():
            if prefix == "a_" or (prefix == "c_" and n not in ("steamer", "tug")):
                continue
            p, w = math.radians(pitch), math.radians(yaw)
            look = V(x, y, 120)
            S["pics"].append((prefix + n, look - V(math.cos(w) * math.cos(p), math.sin(w) * math.cos(p), -math.sin(p)) * arm, look))


def pictures(nxt):
    if S["t"] - S["mark"] < 2.0:
        return
    if S.get("pending"):
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + S.pop("pending") + ".png", camera=S["cam"])
        S["mark"] = S["t"]
        return
    if S["pics"]:
        name, eye, look = S["pics"].pop(0)
        c = S["cam"]
        c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_actor_location(eye, False, True)
        c.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
        unreal.GameplayStatics.get_player_controller(ues().get_game_world(), 0).set_view_target_with_blend(c, 0.0)
        S["pending"], S["mark"] = name, S["t"]
        return
    go(nxt)


def step():
    p, el, world = S["phase"], S["t"] - S["mark"], ues().get_game_world()
    if p == "load" and S["t"] > 15 and not NO_PICS and not S.get("shots"):
        S["shots"] = True
        try:
            for f in ("open_place.py", "shots.py"):
                exec(compile(open(TOOLS + "req/" + f).read(), f, "exec"), S["ns"])
            go("river")
        except Exception as error:  # noqa: BLE001
            log("ERROR river pictures %r" % error)
            S["bad"] += 1
            go("small")
    elif p == "river":
        try:
            done = S["ns"]["_defer"]()
        except Exception as error:  # noqa: BLE001
            log("ERROR river pictures %r" % error)
            S["bad"] += 1
            done = True
        if done or el > 1200:
            log("river pictures: %s, %.0f s" % (done, el))
            S["t"] = 16.0
            go("small")
    elif p == "small":
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SMALL)     # unsaved changes of the big map are dropped
        go("load")
    elif p == "load" and S["t"] > 15 and el > 3:
        place()
        unreal.SystemLibrary.execute_console_command(ues().get_editor_world(), "RebuildNavigation")
        go("editor_nav")
    elif p == "editor_nav" and el > 5 and (not unreal.NavigationSystemV1.is_navigation_being_built(ues().get_editor_world()) or el > 150):
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go("wait_pie")
    elif p == "wait_pie":
        if world is not None and el > 12:
            unreal.SystemLibrary.execute_console_command(world, "scalability 3")
            unreal.GameplayStatics.set_game_paused(world, False)
            S["gz"] = {k: ground_z(world, AT[k][0] + 2000 * (k == "RibWreck") , AT[k][1] + 3000) for k in AT}
            find(world)
            go("nav")
        elif el > 200:
            log("ERROR play mode never started")
            S["bad"] += 1
            finish()
    elif p == "nav" and el > 4:
        nav(world, "new")
        queue("a_")
        go("pics_new")
    elif p == "pics_new":
        pictures("fire")
    elif p == "fire":
        log("attack order: %s" % (S["tank"].attack_actor(S["ships"]["Steamer"], True) if S["tank"] else "no tank"))
        tank_state(world, "at the order")
        go("firing")
    elif p == "firing" and (el > 60 or el > 25 and hole(S["ships"]["Steamer"]).get_hole_count()):
        a = S["ships"]["Steamer"]
        tank_state(world, "after firing")
        n = hole(a).get_hole_count()
        S["bad"] += n == 0
        log("real fire at the steamer: health %.0f, holes %d" % (a.get_editor_property("Health"), n))
        S["tank"].stop_command() if S["tank"] and hasattr(S["tank"], "stop_command") else None
        hits()
        queue("b_")
        go("pics_hit")
    elif p == "pics_hit":
        pictures("kill")
    elif p == "kill":
        S["top"] = {k: unreal.SystemLibrary.get_component_bounds(mesh(a))[0].z for k, a in S["ships"].items()}
        for a in S["ships"].values():
            unreal.GameplayStatics.apply_damage(a, 1.0e6, None, None, unreal.DamageType)
        go("after")
    elif p == "after" and el > 9:
        for k, a in S["ships"].items():
            ok = unreal.SystemLibrary.is_valid(a) and mesh(a).is_visible()
            S["bad"] += not ok
            log("after deadly damage %s: stays %s, sank %.0f cm" % (k, ok, S["top"][k] - unreal.SystemLibrary.get_component_bounds(mesh(a))[0].z if ok else -1))
        nav(world, "dead")
        queue("c_")
        go("pics_dead")
    elif p == "pics_dead":
        pictures("end")
    elif p == "end":
        finish()
    if S["t"] > 900 and S["phase"] not in ("done", "river"):
        log("ERROR timeout in " + S["phase"])
        S["bad"] += 1
        finish()


def tick(delta):
    S["t"] += min(delta, 0.5)
    if S["busy"] or S["phase"] == "done":
        return
    S["busy"] = True
    try:
        step()
    except Exception as error:  # noqa: BLE001
        log("ERROR %s: %r" % (S["phase"], error))
        S["bad"] += 1
        finish()
    finally:
        S["busy"] = False


unreal.register_slate_post_tick_callback(tick)
log("test loaded")
