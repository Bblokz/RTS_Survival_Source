"""Pictures of the light designs in one editor start on the private copy TMP_ParisLight (never saves anything).   run_light_shots.sh
For every design: sky light in the editor world BEFORE play (never during a match), then play, the rest is set once at the start, five views, end play.
LIGHT_DESIGNS=today,A  picks designs, LIGHT_VIEWS=1_street,4_nest picks views, LIGHT_OUT = folder."""
import importlib
import math
import os
import runpy
import sys
import traceback

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3"
sys.path.insert(0, HERE)
plan = importlib.import_module(os.environ.get("LIGHT_PLAN", "light_plan"))      # noqa: E402
COPY = "/Game/RTS_Survival/Maps/COOP/" + os.environ.get("LIGHT_COPY", "TMP_ParisLight")
F = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
OUT = os.environ.get("LIGHT_OUT", "D:/UE5Projects/RTS_Survival/Saved/Paris/light3/raw/")
LOG = "D:/UE5Projects/RTS_Survival/Saved/Paris/light3/logs/light_shots.log"
DESIGNS = os.environ.get("LIGHT_DESIGNS", "today,A,B,C").split(",")
ORDER = [v for v in plan.ORDER if v in os.environ.get("LIGHT_VIEWS", ",".join(plan.ORDER)).split(",")]
DRY = "LIGHT_DRY" in os.environ
S = {"step": "wait", "mark": 0.0, "t": 0.0, "plays": 0, "home": {}, "look": False}
os.makedirs(OUT, exist_ok=True)
GS, ML = unreal.GameplayStatics, unreal.MaterialLibrary


def say(*a):
    unreal.log_warning("PARATMO LIGHT " + " ".join(str(x) for x in a))


def game():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def go(step):
    S["step"], S["mark"] = step, S["t"]


def command(text):
    for part in text.split("|"):
        unreal.SystemLibrary.execute_console_command(game(), part)


def lines(word):
    return [q for q in open(LOG, errors="ignore") if word in q]


def seen(word):
    return sum("PD_SCRIPT" in q for q in lines(word)) >= S["plays"]


def silent():
    q = lines("Using Audio Hardware Device")
    return bool(q) and all("Non-realtime Renderer" in x for x in q)


def height(x, y):
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 3000), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else None


def free(x, y, base, wide):
    for r in range(0, 1200, 120):
        for k in range(1 if r == 0 else 12):
            px, py = x + r * math.cos(k * math.pi / 6), y + r * math.sin(k * math.pi / 6)
            z = [height(px + a * wide, py + b * wide) for a, b in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (.7, .7), (-.7, .7), (.7, -.7), (-.7, -.7))]
            if None not in z and max(z) - min(z) < 60 and abs(z[0] - base) < 260:
                return px, py, z[0]
    return None


def colour(c):
    return unreal.LinearColor(c[0], c[1], c[2], c[3] if len(c) > 3 else 1.0)


def editor_actors(cls):
    return [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if isinstance(a, cls)]


def before_play(d):
    """Only the sky light, in the editor world."""
    if d.get("as_saved"):
        return
    row = d.get("sky_light", {"intensity": 1.46, "color": (1.0, 0.84, 0.90)})
    for sky in editor_actors(unreal.SkyLight):
        sky.light_component.set_light_color(colour(row["color"]))
        sky.light_component.set_intensity(row["intensity"])


def mid(name, values):
    m = ML.create_dynamic_material_instance(game(), unreal.load_asset(F + "Light3/" + name))
    for key, value in values.items():
        m.set_vector_parameter_value(key, unreal.LinearColor(*value))
    return m


def sunshine(row):
    c = GS.get_all_actors_of_class(game(), unreal.DirectionalLight)[0].light_component
    c.set_intensity(row["intensity"])
    c.set_light_color(colour(row["color"]))


def look(trial):
    """pd-look's calmer growth: on, or the live files again. Only the running game changes."""
    old, sys.argv = sys.argv, ["trial_on.py"] + ([] if trial else ["live"])
    try:
        runpy.run_path("D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/trial_on.py", run_name="__main__")
    finally:
        sys.argv = old
    say("growth look", "trial" if trial else "live")


def jobs(view):
    """Pictures of one view: (name behind the view, sun or None, calmer growth, small).  A plan with SUNS shows more suns, one with TRIAL also the calmer growth."""
    suns = getattr(plan, "SUNS", {}).get(S["name"], {"": None})
    looks = (False, True) if view in getattr(plan, "TRIAL", ()) else (S["look"],)
    out = [(S["name"] + key + ("_calm" if calm else ""), sun, calm, False) for calm in looks for key, sun in suns.items() if calm or len(looks) == 1 or key in getattr(plan, "LIVE_SUNS", suns)]
    return out + ([(n, sun, calm, True) for n, sun, calm, _s in out if calm == looks[-1]] if view in plan.SMALL else [])


def at_start(d):
    w = game()
    for fow in [a for a in GS.get_all_actors_of_class(w, unreal.Actor) if "FogOfWar_Manager" in a.get_class().get_name()]:
        for pp in fow.get_components_by_class(unreal.PostProcessComponent):
            pp.set_editor_property("enabled", False)
            say("fog of war picture off", pp.get_editor_property("enabled"))
    if not d or d.get("as_saved"):
        return
    sun = GS.get_all_actors_of_class(w, unreal.DirectionalLight)[0]
    c, row = sun.light_component, d["sun"]
    sun.set_actor_rotation(unreal.Rotator(roll=0, pitch=row["pitch"], yaw=row["yaw"]), False)
    sunshine(row)
    c.set_light_source_angle(row["angle"])
    c.set_light_function_material(mid("TMP_M_ParisLight_Clouds", {"Pattern": d["clouds"]}))
    c.set_light_function_fade_distance(60000.0)
    p = d["pp"]
    volume = GS.get_all_actors_of_class(w, unreal.PostProcessVolume)[0]
    s = volume.get_editor_property("settings")
    sat, con = p["saturation"], p["contrast"]
    for key, value in (("color_saturation", unreal.Vector4(sat, sat, sat, 1)), ("color_contrast", unreal.Vector4(con, con, con, 1)), ("white_temp", p["white_temp"]), ("auto_exposure_min_brightness", p["exposure"][0]),
                       ("auto_exposure_max_brightness", p["exposure"][1]), ("vignette_intensity", p["vignette"])):
        s.set_editor_property("override_" + key, True)
        s.set_editor_property(key, value)
    volume.set_editor_property("settings", s)
    volume.add_or_update_blendable(mid("TMP_M_ParisLight_Haze", d["haze"]), 1.0)
    done = [False, 0, 0]
    sky = mid("TMP_M_ParisLight_Sky", d["sky"])
    for a in GS.get_all_actors_of_class(w, unreal.StaticMeshActor):
        m = a.static_mesh_component.get_material(0)
        if m and m.get_name() == "M_Paris_SkyDust":
            a.static_mesh_component.set_material(0, sky)
            done[0] = True
    mpc = unreal.load_asset(F + "MPC_ParisAtmosphere")
    ruin, fire, ground = d["mpc"]
    for names, k in ((("RuinSmokeColor",), ruin), (("FireSmokeColor",), fire), (("GroundFogColor", "GroundFogColorLow"), ground)):
        for name in names:
            v = next(q for q in mpc.get_editor_property("vector_parameters") if str(q.get_editor_property("parameter_name")) == name).get_editor_property("default_value")
            ML.set_vector_parameter_value(w, mpc, name, unreal.LinearColor(v.r * k * plan.VIOLET[0], v.g * k * plan.VIOLET[1], v.b * k * plan.VIOLET[2], v.a))
    for a in GS.get_all_actors_of_class(w, unreal.Actor):
        for light in a.get_components_by_class(unreal.PointLightComponent):
            fires = "PAR_ATMO" in a.get_class().get_name() or a.get_class().get_name() == "PointLight"
            light.set_intensity(light.get_editor_property("intensity") * d["fires" if fires else "lamps"])
            done[1 if fires else 2] += 1
    o = d.get("omen_lights")
    for x, y, z in plan.OMEN_PLACES if o else []:
        a = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.PointLight, unreal.Vector(x, y, z), unreal.Rotator())
        q = a.point_light_component
        q.set_mobility(unreal.ComponentMobility.MOVABLE)
        q.set_editor_property("use_inverse_squared_falloff", False)
        q.set_cast_shadows(False)
        q.set_attenuation_radius(o["radius"])
        q.set_light_color(colour(o["color"]))
        q.set_intensity(o["intensity"])
    say("design set: sky dome", done[0], "fire lights", done[1], "other lamps", done[2])


def park(away):
    """The tanks of the nest picture: away = behind the Arc, else back at their place."""
    for n, wait in zip(plan.NEST_TANKS, plan.WAIT_AT):
        for a in GS.get_all_actors_with_tag(game(), "LIGHT_%d" % n):
            if away:
                S["home"][n] = a.get_actor_location(), a.get_actor_rotation()
                to, turn = unreal.Vector(wait[0], wait[1], wait[2] + 60), a.get_actor_rotation()
            else:
                to, turn = S["home"][n][0] + unreal.Vector(0, 0, 15), S["home"][n][1]
            say("tank", n, "to", [round(q) for q in to.to_tuple()], a.set_actor_location_and_rotation(to, turn, False, True))


def men():
    squad = GS.get_all_actors_with_tag(game(), "LIGHT_%d" % plan.NEST_MEN)
    x, y = plan.UNITS[plan.NEST_MEN][1:3]
    near = [a for a in GS.get_all_actors_of_class(game(), unreal.SquadUnit) if abs(a.get_actor_location().x - x) < 3500 and abs(a.get_actor_location().y - y) < 3500]
    for a, (mx, my, mz) in zip(near, S["men"]):
        a.set_actor_location(unreal.Vector(mx, my, mz + 98), False, True)
    say("men beside the nest", len(near), "squads", len(squad))


def ray(a, b):
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(*a), unreal.Vector(*b), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    return hit is not None and hit.to_tuple()[0]


def sun_from(row):
    p, y = math.radians(row["pitch"]), math.radians(row["yaw"])
    return -math.cos(p) * math.cos(y), -math.cos(p) * math.sin(y), -math.sin(p)


def find_stage():
    """Open, flat spots in the sun and in the shade of B's sun that the camera sees. Before play: probes work only in the editor world."""
    S["stage"], b, t = {}, sun_from(plan.DESIGNS.get("B", {}).get("sun", {"pitch": -34.0, "yaw": -120.0})), sun_from({"pitch": -34.0, "yaw": -120.0})
    for view, (cx, cy, reach) in getattr(plan, "STAGE", {}).items():
        eye, got = plan.VIEWS[view][:3], {"sun": [], "shade": []}
        tanks = [u[1:3] for u in plan.UNITS]
        for k in range(1400):
            q, a = reach * math.sqrt((k + .5) / 1400), k * 2.399963
            x, y = cx + q * math.cos(a), cy + q * math.sin(a)
            z = [height(x + i, y + j) for i, j in ((0, 0), (90, 0), (-90, 0), (0, 90), (0, -90))]
            if None in z or max(z) - min(z) > 25 or z[0] > 640 or min(math.hypot(x - v, y - w) for v, w in tanks) < 500:
                continue
            man = (x, y, z[0] + 100)
            if ray(eye, man) or any(math.hypot(x - g[0], y - g[1]) < 330 for g in got["sun"] + got["shade"]):
                continue
            lit = [not ray(man, tuple(man[n] + d[n] * 30000 for n in range(3))) for d in (b, t)]
            kind = "sun" if lit[0] else "shade"
            if len(got[kind]) < 6:
                got[kind].append((x, y, z[0], lit[1]))
            if min(len(got["sun"]), len(got["shade"])) >= 6:
                break
        S["stage"][view] = got
        say("stage", view, {k: len(v) for k, v in got.items()})


def on_stage(view):
    """Riflemen to their spots; time stands still from here until the pictures of this view are taken."""
    all_men = GS.get_all_actors_of_class(game(), unreal.SquadUnit)
    russians = [a for a in all_men if "Rus" in a.get_class().get_name()]
    germans = [a for a in all_men if a not in russians]
    for kind, spots in S["stage"][view].items():
        for i, (x, y, z, today_lit) in enumerate(spots):
            side, men_left = ("German", germans) if i % 2 == 0 else ("Russian", russians)
            if not men_left:
                say("NO MAN LEFT", side, view)
                continue
            a = men_left.pop(0)
            a.set_actor_location(unreal.Vector(x, y, z + 92), False, True)
            if side == "Russian" and hasattr(plan, "ENEMY"):                                # the colour of the other side, from the moment time stands still
                owner = a.get_component_by_class(unreal.RTSComponent)
                owner.set_owning_player_runtime(plan.ENEMY)
                S.setdefault("enemies", []).append(owner)
                say("enemy", owner.get_owning_player())
            a.set_actor_hidden_in_game(False)
            say("man", S["name"], view, side, kind, "sun" if today_lit else "shade", [round(x), round(y), round(z)])
    GS.set_global_time_dilation(game(), 0.0001)


def places(view):
    """Where the units are, for the readability numbers."""
    for n in range(len(plan.UNITS)):
        for a in GS.get_all_actors_with_tag(game(), "LIGHT_%d" % n):
            say("where", S["name"], view, n, [round(q) for q in a.get_actor_location().to_tuple()], round(a.get_actor_rotation().yaw))
    say("where", S["name"], view, "men", [[round(q) for q in a.get_actor_location().to_tuple()] for a in GS.get_all_actors_of_class(game(), unreal.SquadUnit)])


def aim(view):
    x, y, z, pitch, yaw = plan.VIEWS[view]
    S["cam"].set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw), False, True)
    GS.get_player_controller(game(), 0).set_view_target_with_blend(S["cam"], 0.0)


def shoot(name, wide, high):
    if DRY:
        return
    unreal.AutomationLibrary.take_high_res_screenshot(wide, high, OUT + name + ".png", camera=S["cam"])


def tick(delta):
    if S.get("inside"):
        return
    S["inside"] = True
    try:
        advance(delta)
    except Exception:  # noqa: BLE001
        say("ERROR", traceback.format_exc())
        S["step"] = "done"
        unreal.SystemLibrary.quit_editor()
    finally:
        S["inside"] = False


def advance(delta):
    S["t"] += delta
    wait, step = S["t"] - S["mark"], S["step"]
    if step == "wait" and wait > 8:
        S["step"] = "busy"
        if not silent():
            raise RuntimeError("this run could be heard, or there is no sound device line: stopped before anything plays")
        unreal.EditorLoadingAndSavingUtils.load_map(COPY)
        sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        sub.destroy_actors([a for a in sub.get_all_level_actors() if "MissionManager" in a.get_class().get_name()])      # no film, no waves
        for path, x, y, base, yaw, wide in plan.UNITS:
            at = free(x, y, base, wide)
            if at is None:
                say("NO FREE PLACE for", path.rsplit("/", 1)[1], "near", x, y, "ground", height(x, y))
                continue
            what = unreal.EditorAssetLibrary.load_blueprint_class(path), unreal.Vector(at[0], at[1], at[2] + 90), unreal.Rotator(roll=0, pitch=0, yaw=yaw)
            if DRY:                                       # without a graphics card the editor's own spawn divides by the size of a viewport that is not there
                actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), *what)
            else:
                actor = sub.spawn_actor_from_class(*what)
            actor.set_editor_property("tags", [unreal.Name("LIGHT_%d" % plan.UNITS.index((path, x, y, base, yaw, wide)))])
            rts = actor.get_component_by_class(unreal.RTSComponent)
            if rts:
                rts.set_editor_property("owning_player", 1)
            say("unit", path.rsplit("/", 1)[1], "asked", x, y, "stands", [round(q) for q in at])
        S["men"] = [(x, y, height(x, y)) for x, y in plan.MEN_AT]
        find_stage()
        go("next")
    elif step == "next" and wait > 6:
        if not DESIGNS:
            say("PASS" if silent() else "FAIL a sound device was opened")
            S["step"] = "done"
            unreal.SystemLibrary.quit_editor()
            return
        S["name"] = DESIGNS.pop(0)
        S["design"] = plan.DESIGNS[S["name"]]
        before_play(S["design"])
        go("start")
    elif step == "start" and wait > 12:
        S["plays"] += 1
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go("begin")
    elif step == "begin" and wait > 5 and game() and seen("PARLIGHT_START"):
        w = game()
        GS.set_game_paused(w, False)
        command("scalability 3")
        unreal.WidgetLayoutLibrary.remove_all_widgets(w)
        at_start(S["design"])
        S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.CameraActor, unreal.Vector(0, 0, 9000), unreal.Rotator())
        S["cam"].camera_component.set_editor_property("constrain_aspect_ratio", False)
        S["cam"].camera_component.set_editor_property("field_of_view", 90.0)
        S["views"] = [v for v in ORDER if v in getattr(plan, "ONLY", {}).get(S["name"], ORDER)]
        S["all"] = len(S["views"])
        say("play", S["name"], "soldiers", len(GS.get_all_actors_of_class(w, unreal.SquadUnit)))
        S["back"] = False
        aim(S["views"][0])
        go("view")
    elif step == "view" and (wait > getattr(plan, "PATIENCE", {}).get(S["views"][0], 10) or S["views"][0] == "4_nest"):
        view = S["views"][0]
        if view == "4_nest" and not S["back"] and seen("PARLIGHT_SPINES"):
            S["back"] = True                                              # tanks, men and spines in place, then time stands still: nobody fires, and both nest pictures show the same moment
            park(False)
            on_stage(view) if view in S["stage"] else men()
            GS.set_global_time_dilation(game(), 0.0001)
            S["mark"] = S["t"]
            return
        if view == "4_nest" and (not S["back"] or wait < 2.5):
            if wait > 400:
                raise RuntimeError("the nest never opened")
            return
        if view in S["stage"] and view != "4_nest" and S.get("staged") != (S["name"], view):
            S["staged"] = S["name"], view
            on_stage(view)
            S["mark"] = S["t"] - 7.0                                      # three more seconds for the picture to settle
            return
        if view != "4_nest":
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            if seen("PARLIGHT_NEST") and not hasattr(plan, "SUNS"):
                say("TOO LATE: the nest is open already in", view)
        places(view)
        S["views"].pop(0)
        S["view"], S["jobs"], S["settle"] = view, jobs(view), 0.0
        go("job")
    elif step == "job" and wait >= S["settle"]:
        if S["jobs"]:
            name, sun, calm, small = S["jobs"][0]
            if calm != S["look"]:
                S["look"], S["settle"] = calm, 20.0                       # its shaders
                look(calm)
                go("job")
                return
            if S.get("sun") != (S["plays"], sun):
                S["sun"], S["settle"] = (S["plays"], sun), 2.0
                if sun:
                    sunshine(sun)
                go("job")
                return
            S["jobs"].pop(0)
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            shoot("%s%s_%s" % ("720_" if small else "", S["view"], name), *((1280, 720) if small else (1920, 1080)))
            say("picture", S["view"], name, "small" if small else "")
            S["settle"] = 2.5
            go("job")
        elif S["views"]:
            for owner in S.pop("enemies", []):                            # nobody fights while time runs
                owner.set_owning_player_runtime(1)
            GS.set_global_time_dilation(game(), getattr(plan, "HURRY", {}).get(S["views"][0], 1.0))
            if len(S["views"]) == S["all"] - 1:
                park(True)
            aim(S["views"][0])
            go("view")
        else:
            S["enemies"], S["look"] = [], False
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            go("next")


unreal.register_slate_post_tick_callback(tick)
