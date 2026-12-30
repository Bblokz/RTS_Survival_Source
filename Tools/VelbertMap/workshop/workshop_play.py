"""Fire and smoke of the mills in a running game: in the editor's own world an effect that starts for the first time never gets going, so its pictures say nothing about ruins.
    KIND=gpu sh ed.sh workshop_play.py play TAG=p1       -> V:/RR_Velbert/workshop/ue/<tag>_<name>.png       test map RTS_ToCopySmall with light rig 2, never saved
    REAL=1: on a private copy of Ger_Velbert (ed.sh deletes it), without the mission; the trial mills take the place of the installed ones
    LIVE=1: the installed files; with REAL=1 the actors that stand on the map
"""
import json
import math
import os
import shutil
import sys
import time
import traceback

import unreal

T = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/"
sys.path[:0] = [T + "terrain", T + "workshop"]
import vel_light  # noqa: E402
import vel_pics  # noqa: E402
import workshop_layout as L  # noqa: E402

OUT, TAG = "V:/RR_Velbert/workshop/ue/", os.environ.get("TAG", "p1")
ROWS = json.load(open("V:/RR_Velbert/workshop/placement.json"))["actors"]
REAL, LIVE = os.environ.get("REAL") == "1", os.environ.get("LIVE") == "1"
OFF = (0.0, 0.0) if REAL else L.YARD[:2]                                       # the test map has the yard at its middle
COPY = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/TMP_VelWorkshopPics"
GS, UES, SUB = unreal.GameplayStatics, unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem), unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
S = dict(t=0.0, phase="load", mark=0.0, i=0, busy=False, a={}, shot=None)
# (seconds after the step before, what: ("state", mill, state, at once) | ("look", x, y, z, arm, pitch) | ("shot", name))
STEPS = {"old": [
    (1, ("look", -4300, -35100, 1700, 1900, 45)), (10, ("shot", "stack")),
    (1, ("look", -4400, -34600, 400, 3000, 52)), (.5, ("state", 1, 2, False)), (1.2, ("shot", "fall")), (3, ("shot", "ruin1_3s")), (14, ("shot", "ruin1_17s")),
    (.5, ("look", -4400, -30000, 400, 3000, 52)), (.2, ("state", 2, 2, True)), (.3, ("shot", "ruin2_at_once")), (16, ("shot", "ruin2_16s")),
    (.5, ("look", -4400, -25500, 400, 3000, 52)), (.2, ("state", 3, 2, True)), (.3, ("shot", "ruin3_at_once")), (16, ("shot", "ruin3_16s")),
    (.5, ("look", -4400, -34600, 400, 3000, 52)), (50, ("shot", "ruin1_embers")), (.2, ("state", 1, 0, True)), (.4, ("shot", "raised_at_once")), (12, ("shot", "raised_12s")),
], "embers": [                                                                 # mills 1 and 2 fall together; what is left after the flames
    (1, ("look", -4400, -30000, 400, 3000, 52)), (.5, ("state", 1, 2, False)), (.1, ("state", 2, 2, False)), (1.2, ("shot", "fall2")), (3, ("shot", "ruin2_3s")), (14, ("shot", "ruin2_17s")),
    (76, ("shot", "ruin2_95s")), (.5, ("look", -4400, -34600, 400, 3000, 52)), (1, ("shot", "ruin1_97s")),
], "r6": [                                                                    # the installed state on the map of round 6: yard, dark mills from two sides, burning ruins
    (1, ("look", -6300, -32400, 200, 2600, 55)), (8, ("shot", "yard_stands")), (.3, ("look", -5000, -25500, 200, 3600, 57)), (1, ("shot", "mill3_lit")),
    (.2, ("state", "Evacuation", 1, True)), (.3, ("look", -7300, -31600, 200, 3400, 57)), (1, ("shot", "yard_column")), (.1, ("state", "Evacuation", 0, True)),
    (.1, ("state", 1, 1, True)), (.1, ("state", 2, 1, True)), (.1, ("state", 3, 1, True)),
    *[row for n, y in ((1, -34600), (2, -30000), (3, -25500)) for side, name in ((0, "south"), (180, "north")) for row in ((.3, ("look", -4400, y, 400, 2300, 40, side)), (1, ("shot", "dark%d_%s" % (n, name))))],
    (.5, ("look", -4400, -32000, 300, 4800, 52)), (.5, ("state", 1, 2, False)), (.05, ("state", 2, 2, False)), (.05, ("state", 3, 2, False)), (20, ("shot", "wide_20s")),
    (.3, ("look", -4400, -34600, 400, 3000, 52)), (1, ("shot", "ruin1_21s")), (.3, ("look", -4400, -30000, 400, 3000, 52)), (1, ("shot", "ruin2_23s")), (.3, ("look", -4400, -25500, 400, 3000, 52)), (1, ("shot", "ruin3_24s")),
], "wide": [                                                                  # the widest camera of the game over the burning mills, then the usual one
    (1, ("look", -4400, -32000, 300, 4800, 52)), (.5, ("state", 1, 2, False)), (.05, ("state", 2, 2, False)), (18, ("shot", "wide_18s")), (12, ("shot", "wide_30s")),
    (.3, ("look", -4400, -34600, 400, 3000, 52)), (1, ("shot", "m1_32s")), (.3, ("look", -4400, -30000, 400, 3000, 52)), (1, ("shot", "m2_33s")),
    (62, ("shot", "m2_95s")), (.3, ("look", -4400, -32000, 300, 4800, 52)), (1, ("shot", "wide_97s")),
], "fall7": [                                                                  # round 7: all three fall at once, the camera goes round them; then what stays, and two checkpoints
    (1, ("look", -6200, -30500, 200, 5200, 57)), (8, ("shot", "works_lit")), (.3, ("look", -6350, -32400, 100, 3000, 57)), (1.5, ("shot", "yard_1")), (.3, ("look", -7000, -27800, 100, 3000, 57)), (1.5, ("shot", "yard_2")), (.3, ("look", -9500, -29800, 100, 3000, 57)), (1.5, ("shot", "yard_3")), (.3, ("look", -6200, -30500, 200, 5200, 57)), (.2, ("state", 1, 1, True)), (.1, ("state", 2, 1, True)), (.1, ("state", 3, 1, True)), (1.5, ("shot", "works_dark")),
    (1, ("state", 1, 1, True)), (.1, ("state", 2, 1, True)), (.1, ("state", 3, 1, True)),
    *[row for n, y in ((1, -34600), (2, -30000), (3, -25500)) for side, name in ((0, "south"), (180, "north")) for row in ((.3, ("look", -4400, y, 400, 2300, 40, side)), (1, ("shot", "dark%d_%s" % (n, name))))],
    (1, ("look", -4400, -34600, 400, 3000, 52)), (.5, ("state", 1, 2, False)), (.05, ("state", 2, 2, False)), (.05, ("state", 3, 2, False)),
    (.35, ("shot", "m1_0s4")), (.35, ("shot", "m1_0s8")), (.8, ("shot", "m1_1s6")), (1.5, ("shot", "m1_3s")), (3, ("shot", "m1_6s")), (3.5, ("shot", "m1_10s")), (.3, ("look", -4400, -30000, 400, 3000, 52)), (1, ("shot", "m2_11s")), (.3, ("look", -4400, -25500, 400, 3000, 52)), (1, ("shot", "m3_13s")),
    (.3, ("look", -4400, -30000, 300, 4800, 52)), (8, ("shot", "all_22s")), (.3, ("look", -4400, -34600, 900, 2300, 40)), (8, ("shot", "m1_30s_near")),
    (.3, ("look", -4400, -34600, 400, 3000, 52)), (25, ("shot", "m1_56s")), (44, ("shot", "m1_100s")), (.3, ("look", -4400, -30000, 400, 3000, 52)), (1, ("shot", "m2_101s")), (.3, ("look", -4400, -25500, 400, 3000, 52)), (1, ("shot", "m3_103s")),
    (.2, ("state", 3, 0, True)), (1, ("state", 3, 2, True)), (.3, ("shot", "m3_checkpoint_at_once")), (4, ("shot", "m3_checkpoint_4s")),
    (.2, ("state", 3, 0, True)), (1, ("state", 3, 2, False)), (10, ("shot", "m3_again_10s")), (.2, ("state", 3, 0, True)), (.4, ("shot", "m3_raised_while_burning")),
], "fall8": [                                                                  # round 8: one mill after the other (three strengths of dust with WS_GAIN), then chimney and shed; the yard and the dark view again
    (1, ("look", -6200, -30500, 200, 5200, 57)), (8, ("shot", "works_lit")), (.3, ("look", -6350, -32400, 100, 3000, 57)), (1.5, ("shot", "yard_1")), (.3, ("look", -7000, -27800, 100, 3000, 57)), (1.5, ("shot", "yard_2")),
    (.3, ("look", -6200, -30500, 200, 5200, 57)), (.2, ("state", 1, 1, True)), (.1, ("state", 2, 1, True)), (.1, ("state", 3, 1, True)), (1.5, ("shot", "works_dark")),
    *[row for n, y in ((3, -25500), (2, -30000), (1, -34600)) for row in ((.5, ("look", -4900, y, 300, 3000, 52)), (1, ("state", n, 2, False)), (.4, ("shot", "m%d_0s4" % n)), (.4, ("shot", "m%d_0s8" % n)), (.8, ("shot", "m%d_1s6" % n)), (1.4, ("shot", "m%d_3s" % n)), (3, ("shot", "m%d_6s" % n)),
                                                                            (4, ("shot", "m%d_10s" % n)))],
    (.3, ("look", -4400, -30000, 300, 4800, 52)), (6, ("shot", "all_20s")), (.3, ("look", -4900, -34600, 300, 3000, 52)), (10, ("shot", "m1_30s")),
    (.3, ("look", -7600, -27700, 200, 3400, 55)), (.5, ("kill", "Chimney")), (.05, ("kill", "GoodsShed")), (.4, ("shot", "small_0s4")), (.6, ("shot", "small_1s")), (2, ("shot", "small_3s")), (5, ("shot", "small_8s")),
    (.3, ("look", -4400, -30000, 300, 4800, 52)), (70, ("shot", "all_late")),
]}[os.environ.get("FILM", "old")]
WATCH = [("TigerH1", 1650, -400, 90), ("PanzerIV", 1700, 1000, 80), ("PantherG", -1500, 300, 0)] if os.environ.get("FILM") in ("fall7", "fall8") else []       # tanks behind and before each mill: is any of them hidden?


def say(text):
    unreal.log("WSP " + str(text))


def real_map():
    """A private copy, so that terrain can go on saving; no mission in it."""
    real = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap"
    for _ in range(40):
        a = os.stat(real)
        if time.time() - a.st_mtime > 20:
            shutil.copyfile(real, "D:/UE5Projects/RTS_Survival/Content/" + COPY[6:] + ".umap")
            b = os.stat(real)
            if (a.st_size, a.st_mtime) == (b.st_size, b.st_mtime):
                break
        time.sleep(3)
    else:
        raise RuntimeError("no quiet moment to copy the map")
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(COPY)
    w = UES.get_editor_world()
    if not w.get_path_name().startswith(COPY):
        raise RuntimeError("wrong map")
    w.get_world_settings().set_editor_property("default_game_mode", unreal.GameModeBase)
    for a in SUB.get_all_level_actors():
        if a.get_actor_label().startswith(("VEL_WS_", "STAND_workshop")):
            if LIVE:
                a.set_editor_property("tags", list(a.get_editor_property("tags")) + ["WS_" + a.get_actor_label().split("_", 2)[2]])
                say("placed %s %s" % (a.get_actor_label(), a.get_actor_location()))
            else:
                SUB.destroy_actor(a)


def spawn():
    if REAL:
        real_map()
    w = UES.get_editor_world()
    vel_light.apply()
    say("light faults %s" % vel_light.faults())
    for row in ([] if REAL and LIVE else ROWS):
        path = row["class"].split(".")[0]
        trial = path.replace("/Workshop/", "/WorkshopTrial/")
        if not LIVE and unreal.EditorAssetLibrary.does_asset_exist(trial):
            path = trial
        say("%s from %s" % (row["label"], path.split("/")[-2]))
        cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
        x, y = row["at"][0] - OFF[0], row["at"][1] - OFF[1]
        h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        a = SUB.spawn_actor_from_class(cls, unreal.Vector(x, y, h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0), unreal.Rotator(0, 0, row["yaw"]))
        a.set_editor_property("tags", list(row["tags"]) + ["WS_" + row["label"]])
        trial = {} if LIVE else {m.get_name(): m for m in (unreal.load_asset(L.HOME + "Trial/Materials/MI_VEL_WS_" + n) for n in ("Slate", "Metal", "Atlas") if unreal.EditorAssetLibrary.does_asset_exist(L.HOME + "Trial/Materials/MI_VEL_WS_" + n)) if m}
        for c in a.get_components_by_class(unreal.StaticMeshComponent) if trial else []:
            for i in range(c.get_num_materials()):
                m = c.get_material(i)
                if m and m.get_name() in trial:
                    c.set_material(i, trial[m.get_name()])
    for n in (1, 2, 3):
        for mesh, dx, dy, yaw in WATCH:
            x, y = L.MILLS[n][0] + dx - OFF[0], L.MILLS[n][1] + dy - OFF[1]
            h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            t = SUB.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0), unreal.Rotator(0, 0, yaw))
            t.static_mesh_component.set_static_mesh(unreal.load_asset(L.HOME + "/Vehicles/SM_VEL_Still_" + mesh))
    cam = SUB.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000), unreal.Rotator(0, 0, 0))
    cam.set_editor_property("tags", ["WS_Cam"])
    cam.camera_component.set_editor_property("field_of_view", 90.0)
    cam.root_component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)


def effects(mill):
    out = []
    for c in S["a"]["Mill_%d" % mill].get_components_by_class(unreal.NiagaraComponent):
        out.append("%s seen %s active %s" % (c.get_name(), c.is_visible(), c.is_active()))
    return ", ".join(out)


def do(what):
    if what[0] == "state" and what[1] == "Evacuation":
        S["a"]["Evacuation"].call_method("SetVelbertState", args=(what[2], what[3]))
    elif what[0] == "state":
        S["a"]["Mill_%d" % what[1]].call_method("SetVelbertState", args=(what[2], what[3]))
        say("mill %d -> %d at once %s: %s" % (what[1], what[2], what[3], effects(what[1])))
    elif what[0] == "kill":
        GS.apply_damage(S["a"][what[1]], 50000, None, None, unreal.DamageType)
        say("killed %s, health %s" % (what[1], S["a"][what[1]].get_editor_property("Health")))
    elif what[0] == "look":
        x, y, z, arm, pitch, side = (*what[1:], 0)[:6]
        at, p, yaw = vel_pics.orbit(x - OFF[0], y - OFF[1], z, arm, pitch, side)
        S["a"]["Cam"].set_actor_location_and_rotation(unreal.Vector(*at), unreal.Rotator(roll=0, pitch=p, yaw=yaw), False, True)
        GS.get_player_controller(UES.get_game_world(), 0).set_view_target_with_blend(S["a"]["Cam"], 0.0)
    else:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + "%s_%s.png" % (TAG, what[1]), camera=S["a"]["Cam"])
        say("SHOT %s; %s" % (what[1], " | ".join("%d: %s" % (n, effects(n)) for n in (1, 2, 3))))


def step():
    since, w = S["t"] - S["mark"], UES.get_game_world()
    if S["phase"] == "load" and S["t"] > 12:                                    # the real map loads in here
        spawn()
        S.update(phase="warm", mark=S["t"])
    elif S["phase"] == "warm" and since > (60 if REAL else 20):
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S.update(phase="wait", mark=S["t"])
    elif S["phase"] == "wait" and w is not None:
        GS.set_game_paused(w, False)
        S.update(phase="begin", mark=S["t"])
    elif S["phase"] == "begin" and since > 14:
        for a in GS.get_all_actors_of_class(w, unreal.Actor):
            for t in a.get_editor_property("tags"):
                if str(t).startswith("WS_"):
                    S["a"][str(t)[3:]] = a
        say("%d actors in play" % len(S["a"]))
        for c in ("ShowFlag.PostProcessMaterial 0", "r.ScreenPercentage 100"):            # the fog of ground nobody has explored covers all but translucent things
            unreal.SystemLibrary.execute_console_command(w, c)
        S.update(phase="show", mark=S["t"], clock=GS.get_time_seconds(w))
    elif S["phase"] == "show":
        now = GS.get_time_seconds(w)
        if S["i"] >= len(STEPS):
            if now - S["clock"] > 4:
                S["phase"] = "done"
                say("RESULT play pictures done")
                unreal.SystemLibrary.quit_editor()
        elif now - S["clock"] >= STEPS[S["i"]][0]:                             # seconds of the game, not of the clock on the wall
            do(STEPS[S["i"]][1])
            S["i"], S["clock"] = S["i"] + 1, now


def tick(delta):
    S["t"] += delta
    if S["busy"] or S["phase"] == "done":
        return
    S["busy"] = True
    try:
        step()
        if S["t"] > 900:
            raise RuntimeError("timeout in %s %d" % (S["phase"], S["i"]))
    except Exception:  # noqa: BLE001
        S["phase"] = "done"
        say("RESULT FAIL " + traceback.format_exc()[-900:].replace("\n", " | "))
        unreal.SystemLibrary.quit_editor()
    finally:
        S["busy"] = False


unreal.register_slate_post_tick_callback(tick)
