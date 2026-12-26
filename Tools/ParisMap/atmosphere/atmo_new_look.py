"""Play test with pictures on the private copy TMP_ParisAtmoOpen (never saves): the open fog and the torn smoke at normal and at the lowest settings, with own units in a court, in the
river bed and in the thickest smoke; the drift (same view, 5 s apart); terrain's view of the river bed with and without everything see-through.
Started by run_new_look.sh; result: PARATMO LOOK lines, pictures Saved/Paris/atmo/new2/."""
import json
import math
import os
import traceback

import unreal

COPY = "/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmoOpen"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/new2/"
LOG = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/logs/new_look.log"
MAUSER, MOSIN = "/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser", "/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin"
PANTHER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherG/Ger_Vehicle_PantherG"
UNITS = [(MAUSER, 12947, -9189, -90), (MOSIN, 14383, -8645, 90), (PANTHER, 12544, -8246, 200),            # the court of Kleber: under the thick haze, in the dark yard, in the light
         (MAUSER, 1020, 7900, -90), (MOSIN, 1980, 7200, 90), (PANTHER, 80, 7400, 200),                    # the river bed
         (MAUSER, -16800, -17750, -90), (MOSIN, -16400, -17300, 90)]                                      # in the smoke of Heavy_00
VIEW = {"court": (11000, -7876, 4189, -58, -90), "court_close": (13400, -7300, 2500, -58, -90), "bed": (1080, 10550, 3760, -58, -90), "Heavy_00": (-17382, -15491, 4533, -58, -90),
        "Shell_07": (-21371, -18140, 4383, -58, -90), "Wisp_31": (-17629, -18054, 4358, -58, -90), "river_east": (-700, 31399, 4098, -52, 90)}
SIZE = {"normal": 3, "low": 0}
# picture name, view, settings, seconds to wait before it, see-through things on
SHOTS = [("court_t0", "court", "normal", 12, 1), ("court_t5", "court", "normal", 5, 1), ("court_t10", "court", "normal", 5, 1), ("bed_t0", "bed", "normal", 10, 1), ("bed_t5", "bed", "normal", 5, 1),
         ("bed_t10", "bed", "normal", 5, 1), ("court_close", "court_close", "normal", 8, 1), ("Heavy_00", "Heavy_00", "normal", 9, 1), ("Shell_07", "Shell_07", "normal", 9, 1),
         ("Wisp_31", "Wisp_31", "normal", 9, 1), ("river_east", "river_east", "normal", 9, 1), ("river_east_nothing_seethrough", "river_east", "normal", 4, 0),
         ("court_low", "court", "low", 12, 1), ("court_close_low", "court_close", "low", 8, 1), ("bed_low", "bed", "low", 8, 1), ("Heavy_00_low", "Heavy_00", "low", 9, 1),
         ("Shell_07_low", "Shell_07", "low", 9, 1), ("Wisp_31_low", "Wisp_31", "low", 9, 1)]
PLAN = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/look_plan.json"                      # another turn: folder, units (exact places when "exact"), views, pictures
EXACT = False
if os.path.exists(PLAN):
    plan = json.load(open(PLAN))
    OUT, UNITS, VIEW, SHOTS, EXACT = plan["out"], [({"mauser": MAUSER, "mosin": MOSIN, "panther": PANTHER}[u[0]], *u[1:]) for u in plan["units"]], plan["view"], plan["shots"], True
S = {"step": "wait", "mark": 0.0, "t": 0.0, "now": None}
os.makedirs(OUT, exist_ok=True)


def say(*a):
    unreal.log_warning("PARATMO LOOK " + " ".join(str(x) for x in a))


def game():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def go(step):
    S["step"], S["mark"] = step, S["t"]


def command(text):
    for part in text.split("|"):
        unreal.SystemLibrary.execute_console_command(game(), part)


def height(x, y):
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 3000), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else None


def free(x, y, wide):
    """The nearest flat place to stand: nothing over it and no wall or heap within wide cm."""
    base = -480.0 if abs(x - 1000) < 1500 else 0.0
    for r in range(0, 1500, 150):
        for k in range(1 if r == 0 else 12):
            px, py = x + r * math.cos(k * math.pi / 6), y + r * math.sin(k * math.pi / 6)
            z = [height(px + a * wide, py + b * wide) for a, b in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (.7, .7), (-.7, .7), (.7, -.7), (-.7, -.7))]
            if None not in z and max(z) - min(z) < 70 and abs(z[0] - base) < 330:
                return px, py, z[0]
    return None


def silent():
    lines = [q for q in open(LOG, errors="ignore") if "Using Audio Hardware Device" in q]
    return bool(lines) and all("Non-realtime Renderer" in q for q in lines)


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


def aim(row):
    _name, view, size, _wait, clear = row
    if view != S.get("view"):
        x, y, z, pitch, yaw = VIEW[view]
        S["cam"].set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw), False, True)
        unreal.GameplayStatics.get_player_controller(game(), 0).set_view_target_with_blend(S["cam"], 0.0)
        S["view"] = view
    if size != S.get("size"):
        command("|".join("sg.%sQuality %d" % (q, SIZE[size]) for q in ("Effects", "Shadow", "PostProcess", "Texture")))
        S["size"] = size
    command("ShowFlag.Translucency %d" % clear)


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
        for sky in [a for a in sub.get_all_level_actors() if isinstance(a, unreal.SkyLight)] if EXACT else []:       # the light of round 8 (paris_map_build.py SKY_LIGHT), only in this run
            sky.light_component.set_light_color(unreal.LinearColor(1.0, 0.84, 0.90, 1.0))
            sky.light_component.set_intensity(1.46)
            say("sky light of round 8 on", sky.get_actor_label(), sky.light_component.get_editor_property("intensity"), sky.light_component.get_editor_property("light_color"))
        for path, x, y, yaw in UNITS:
            at = (x, y, height(x, y)) if EXACT else free(x, y, 330 if path == PANTHER else 230)
            if at is None:
                say("NO FREE PLACE for", path.rsplit("/", 1)[1], "near", x, y)
                continue
            actor = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(path), unreal.Vector(at[0], at[1], at[2] + 90), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
            rts = actor.get_component_by_class(unreal.RTSComponent)
            if rts:
                rts.set_editor_property("owning_player", 1)
            say("unit", path.rsplit("/", 1)[1], "asked", x, y, "stands", [round(q) for q in at])
        go("start")
    elif step == "start" and wait > 20:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go("begin")
    elif step == "begin" and wait > 25 and game():
        w = game()
        unreal.GameplayStatics.set_game_paused(w, False)
        command("scalability 3|ShowFlag.PostProcessMaterial 0")
        unreal.WidgetLayoutLibrary.remove_all_widgets(w)
        S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.CameraActor, unreal.Vector(0, 0, 9000), unreal.Rotator())
        S["cam"].camera_component.set_editor_property("constrain_aspect_ratio", False)
        S["cam"].camera_component.set_editor_property("field_of_view", 90.0)
        say("soldiers in the game", len(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.SquadUnit)))
        S["shots"] = list(SHOTS)
        aim(S["shots"][0])
        go("view")
    elif step == "view" and wait > S["shots"][0][3]:
        row = S["shots"].pop(0)
        if row[3] > 5:                                      # not inside a row of drift pictures: it would shift the 5 seconds
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        t = unreal.GameplayStatics.get_time_seconds(game())
        if EXACT and row[1] != S.get("told"):                # where the soldiers really are, on the ground and in the picture
            S["told"] = row[1]
            cx, cy, cz, pitch, _yaw = VIEW[row[1]]
            c, n, spots = math.cos(math.radians(-pitch)), math.sin(math.radians(-pitch)), []
            for soldier in unreal.GameplayStatics.get_all_actors_of_class(game(), unreal.SquadUnit):
                q = soldier.get_actor_location()
                f, u = -(q.y - cy) * c - (q.z - cz) * n, -(q.y - cy) * n + (q.z - cz) * c
                px, py = 960 + 960 * (q.x - cx) / f, 540 - 960 * u / f
                if 0 < px < 1920 and 0 < py < 1080:
                    spots.append((round(q.x), round(q.y), round(q.z), round(px), round(py)))
            say("soldiers in", row[1], spots)
        unreal.AutomationLibrary.take_high_res_screenshot(1920, 1080, OUT + row[0] + ".png", camera=S["cam"])
        say("picture %s at game time %.1f s" % (row[0], t))
        S["same"] = bool(S["shots"]) and S["shots"][0][1] == row[1] and S["shots"][0][2] == row[2] and S["shots"][0][4] == row[4]
        go("view" if S["same"] else "shot")
    elif step == "shot" and wait > 2.5:
        if S["shots"]:
            aim(S["shots"][0])
            go("view")
            return
        say("PASS" if silent() else "FAIL a sound device was opened")
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        go("quit")
    elif step == "quit" and wait > 6:
        S["step"] = "done"
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
