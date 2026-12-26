"""ONE scripted picture job on the saved Ger_Warschau: river views from the game camera (arm at most 52 m) with a German tank for scale. Nothing is saved, no
server: the editor quits itself after the last picture and at the latest after LIMIT seconds. Started by pics_job.sh.
Views with sludge are taken twice, the second time without BP_WAR_Sludge: req/glare.py then knows which pixels are sludge.
-> Saved/Warsaw/river/final/<name>.png, <name>__nosludge.png, job.txt        RIVER_DRY=1: test map, no pictures (nullrhi), only the sequence"""
import math
import os
import sys
import time

import unreal

sys.dont_write_bytecode = True
for p in ("terrain", "river"):
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/" + p)
import warsaw_common as pc  # noqa: E402

LIMIT = 540.0
DRY = bool(os.environ.get("RIVER_DRY"))
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/" + ("final_dry/" if DRY else "final/")
os.makedirs(OUT, exist_ok=True)
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
PZ4, LIGHT = VEH + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G", VEH + "Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T"
# vehicle, x, y, yaw: on the five crossings, a slipway and beside three wrecks
TANKS = [(PZ4, -3500, 12635, -101), (LIGHT, -14000, 14300, -98), (PZ4, 8500, 2263, -107), (LIGHT, -5500, 4627, -101), (PZ4, -16500, 6966, -98), (PZ4, 7400, -100, -90),
         (PZ4, -8700, 11300, 170), (PZ4, 12600, 6000, 20), (PZ4, -23300, 12000, 190)]
VIEWS = [  # name, x, y, arm, pitch, yaw, sludge in view; most important first
    ("praga_ford", -3500, 12635, 4600, 55, -90, 1), ("barge_bridge", 8500, 1900, 4600, 54, -90, 1), ("raft_chain", -14000, 14300, 3200, 54, -90, 1), ("pontoon_wreck", -5500, 4400, 3400, 54, -90, 1),
    ("czerniakow_ford", -16500, 6800, 4400, 55, -90, 1), ("slipway_n", 7700, 200, 3400, 52, -90, 0), ("steamer", -9000, 9900, 5000, 52, -90, 0), ("tug", 12500, 5000, 3000, 52, -90, 0), ("broken_barge", -23500, 10900, 3200, 52, -90, 1),
    ("junction_north", 24000, -2700, 4600, 52, -90, 1), ("junction_south", -31500, 8000, 4600, 52, -90, 1), ("mud_plates", 16500, 4150, 3000, 55, -90, 0), ("cover_ford_e", -3900, 10200, 3600, 55, -90, 0), ("cover_ford_e2", -14000, 11900, 3600, 55, -90, 0),
    ("sludge_near", 4000, 2900, 1800, 52, -90, 1), ("barge_bridge_near", 8300, 2300, 2400, 52, -40, 0), ("riverbed_wide", 27400, 800, 5200, 58, -90, 0), ("against_sun", 4000, 2900, 4000, 45, 90, 1)]
JOBS = [(v[0] + s, v, bool(s)) for v in VIEWS for s in (("", "__nosludge") if v[6] else ("",))]
S = {"t0": time.time(), "phase": "load", "mark": time.time(), "i": 0, "log": [], "busy": False}


def log(m):
    S["log"].append("%.0f s  %s" % (time.time() - S["t0"], m))
    unreal.log_warning("RIVER " + m)
    with open(OUT + "job.txt", "w") as f:
        f.write("\n".join(S["log"]) + "\n")


def go(p):
    S["phase"], S["mark"] = p, time.time()


def surface(x, y):
    h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 900), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    k = h.to_tuple() if h else None
    return k[4].z if k and k[0] else pc.ground_z(x, y)


def prepare():
    unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" if DRY else pc.MAP_PATH)
    pc.load_layout()
    pc.without_graphics()                                                    # spawns without asking the viewport: the same way with and without graphics
    acts = pc.all_actors()
    S["sludge"] = [a for a in acts if a.get_class().get_name().startswith("BP_WAR_Sludge")]
    log("map %s, %d actors, river %d, sludge %d" % (pc.world().get_path_name().split(".")[-1], len(acts), sum(a.get_actor_label().startswith("WAR_RIV_") for a in acts), len(S["sludge"])))
    for n, (cls, x, y, yaw) in enumerate(TANKS):
        a = pc.actors_sub().spawn_actor_from_class(unreal.load_asset(cls).generated_class(), unreal.Vector(x, y, surface(x, y) + 5), unreal.Rotator(pitch=0, yaw=yaw, roll=0))
        a.set_actor_label("RIV_SCALE_%d" % n)
        o, e = a.get_actor_bounds(False)
        log("tank %d at (%d, %d, %d) bottom %.0f over the ground" % (n, x, y, a.get_actor_location().z, o.z - e.z - surface(x + 700, y)))
    pc.actors_sub().clear_actor_selection_set()
    for c in ("scalability 3", "ShowFlag.Selection 0", "ShowFlag.Navigation 0", "r.ScreenPercentage 100", "r.Test.OverrideTimeMaterialExpressions 100"):
        unreal.SystemLibrary.execute_console_command(pc.world(), c)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)


def aim():
    name, (_, x, y, arm, pitch, yaw, _), hide = JOBS[S["i"]]
    c, w = math.radians(pitch), math.radians(yaw)
    eye = unreal.Vector(x - arm * math.cos(c) * math.cos(w), y - arm * math.cos(c) * math.sin(w), pc.ground_z(x, y) + arm * math.sin(c))
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, unreal.Rotator(pitch=-pitch, yaw=yaw, roll=0))
    for a in S["sludge"]:
        a.set_is_temporarily_hidden_in_editor(hide)


def finish(why):
    log("%s: %d of %d pictures" % (why, S["i"], len(JOBS)))
    log("done")
    go("done")
    unreal.SystemLibrary.quit_editor()


def step():
    p, el = S["phase"], time.time() - S["mark"]
    if time.time() - S["t0"] > LIMIT:
        finish("TIME LIMIT")
    elif p == "load" and el > 10:
        prepare()
        aim()
        go("warm")
    elif p == "warm" and el > (1 if DRY else 25):
        go("settle")
    elif p == "settle" and el > (.1 if DRY else 1.5 if JOBS[S["i"]][2] else 4):
        if not DRY:
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        go("shoot")
    elif p == "shoot" and el > (.1 if DRY else 1.2):
        S["file"] = OUT + JOBS[S["i"]][0] + ".png"
        if os.path.exists(S["file"]):
            os.remove(S["file"])
        if not DRY:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, S["file"])
        go("wait_file")
    elif p == "wait_file" and (DRY or el > 20 or el > .7 and os.path.exists(S["file"])):
        if not DRY and not os.path.exists(S["file"]):
            log("NO PICTURE " + JOBS[S["i"]][0])
        S["i"] += 1
        if S["i"] == len(JOBS):
            return finish("all taken")
        aim()
        go("settle")


def tick(_delta):
    if S["busy"] or S["phase"] == "done":
        return
    S["busy"] = True
    try:
        step()
    except Exception as error:  # noqa: BLE001
        log("ERROR in %s: %r" % (S["phase"], error))
        finish("STOPPED")
    finally:
        S["busy"] = False


unreal.register_slate_post_tick_callback(tick)
log("job loaded")
