"""Both breaches of the Citadel in the running game on Ger_Warschau: before, during, after, and a Tiger in the open gate. The map is never saved.

Started by gpu_pictures.sh. CIT_DRY=1: no graphics card, on RTS_ToCopySmall with the two openings alone; everything runs except the pictures.
The mission director is taken out of the loaded copy, so no film or wave disturbs the pictures. For a picture during the blast the game stands still.
Ends by itself after CIT_LIMIT seconds at the latest. Report: Saved/Warsaw/citadel/breach/report.txt (last line RESULT).
"""
import math
import os
import time

import unreal

DRY = os.environ.get("CIT_DRY") == "1"
LIMIT = float(os.environ.get("CIT_LIMIT", "420"))                        # from here; the editor itself needs about 30 s before
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/citadel/" + ("breach_dry/" if DRY else "breach/")
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau"
TIGER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerH1"
BPS = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Citadel/Blueprints/BP_WAR_CIT_"
FX = "/Game/RTS_Survival/ImpactSfxVfx/"
USUAL, WIDE = 3000.0, 5200.0                                             # arms of the game camera (it allows up to 52 m); field of view 90
# view: opening, target in its own space (x = outwards), yaw against its own, pitch, arm
VIEWS = {"gate_out_usual": ("MainGate", (350, 0, 150), 192, 55, USUAL), "gate_out_wide": ("MainGate", (350, 0, 150), 192, 55, WIDE),
         "gate_in_usual": ("MainGate", (-650, 0, 100), 8, 55, USUAL), "way_out_usual": ("SecondWay", (300, 0, 150), 180, 55, USUAL),
         "way_out_wide": ("SecondWay", (300, 0, 150), 180, 55, WIDE), "way_in_usual": ("SecondWay", (-500, 0, 100), 0, 55, USUAL),
         "battery": (None, (25207, -15146, 1200), 18, 55, USUAL), "bank": (None, (22439, -12955, 1600), 54, 52, USUAL)}
S = {"phase": "load", "start": time.time(), "mark": time.time(), "wait": 0.0, "log": [], "bad": [], "want": [], "busy": False}


def log(text):
    S["log"].append("%5.0f s  %s" % (time.time() - S["start"], text))
    unreal.log_warning("CITBREACH " + str(text))


def check(ok, text):
    log(("ok   " if ok else "BAD  ") + text)
    if not ok:
        S["bad"].append(text)


def finish(why):
    if S["phase"] == "done":
        return
    S["phase"] = "done"
    missing = [n for n in S["want"] if not DRY and (not os.path.exists(OUT + n + ".png") or os.path.getmtime(OUT + n + ".png") < S["start"])]
    log("%s; %d pictures asked, missing %s" % (why, len(S["want"]), missing))
    log("RESULT " + ("OK" if not S["bad"] and not missing and why == "all done" else "PROBLEMS %s" % S["bad"]))
    with open(OUT + "report.txt", "w", encoding="utf-8") as report:
        report.write("\n".join(S["log"]) + "\n")
    unreal.SystemLibrary.quit_editor()


def editor():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def spawn(world, asset, at, yaw, label):
    cls = asset if isinstance(asset, type) else unreal.EditorAssetLibrary.load_blueprint_class(asset)
    actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, at, unreal.Rotator(0, 0, yaw))
    actor.set_actor_label(label)
    actor.set_editor_property("tags", [label])
    return actor


def tagged(world, tag):
    return list(unreal.GameplayStatics.get_all_actors_with_tag(world, tag))


def prepare():
    """The loaded copy in memory: director out, test Tiger and camera in."""
    world = editor().get_editor_world()
    if DRY:
        for name, y, yaw in (("MainGate", -4000.0, -18.0), ("SecondWay", 4000.0, 126.0)):
            spawn(world, BPS + name, unreal.Vector(0, y, 0), yaw, "WAR_" + name)
    acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    out = [a for a in acts.get_all_level_actors() if a.get_actor_label().startswith("WAR_MISSION_")]
    log("map %s, taken out in memory: %s" % (world.get_name(), [a.get_actor_label() for a in out]))
    for actor in out:
        acts.destroy_actor(actor)
    gates = tagged(world, "WAR_MainGate")
    check(len(gates) == 1 and len(tagged(world, "WAR_SecondWay")) == 1, "one main gate and one second way in the map")
    frame = gates[0].get_actor_transform()
    at = frame.transform_location(unreal.Vector(2700, 0, 90))
    tiger = spawn(world, TIGER, at, gates[0].get_actor_rotation().yaw + 180.0, "CIT_TIGER")
    tiger.get_component_by_class(unreal.RTSComponent).set_editor_property("owning_player", 1)
    spawn(world, unreal.CameraActor, unreal.Vector(at.x, at.y, at.z + 3000), 0.0, "CIT_CAM")
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")


def begin(world):
    for name, tag in (("MainGate", "WAR_MainGate"), ("SecondWay", "WAR_SecondWay"), ("tiger", "CIT_TIGER"), ("cam", "CIT_CAM")):
        S[name] = next(iter(tagged(world, tag)), None)
    check(all(S[n] for n in ("MainGate", "SecondWay", "tiger", "cam")), "gate, way, Tiger and camera are in the running game")
    for command in ("ShowFlag.PostProcessMaterial 0", "ShowFlag.HUD 0", "scalability 3"):
        unreal.SystemLibrary.execute_console_command(world, command)
    unreal.GameplayStatics.set_game_paused(world, False)


def aim(view):
    """A target that is not an opening is a fixed place of the map."""
    opening, target, yaw, pitch, arm = VIEWS[view]
    at = unreal.Vector(*target)
    if opening:
        yaw += S[opening].get_actor_rotation().yaw
        at = S[opening].get_actor_transform().transform_location(at)
    a, p = math.radians(yaw), math.radians(pitch)
    forward = unreal.Vector(math.cos(p) * math.cos(a), math.cos(p) * math.sin(a), -math.sin(p))
    cam = S["cam"]
    cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
    cam.camera_component.set_field_of_view(90.0)
    cam.set_actor_location(at - forward * arm, False, True)
    cam.set_actor_rotation(unreal.Rotator(0, -pitch, yaw), True)
    unreal.GameplayStatics.get_player_controller(editor().get_game_world(), 0).set_view_target_with_blend(cam, 0.0)


def snap(name):
    S["want"].append(name)
    log("picture " + name)
    if DRY:
        return
    S["busy"] = True
    unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + ".png", camera=S["cam"])
    S["busy"] = False


def still(view, name, settle=2.5):
    aim(view)
    yield settle
    snap(name)
    yield 1.5


def shows(actor):
    parts = {c.get_name(): c.is_visible() for c in actor.get_components_by_class(unreal.SceneComponent) if c.get_name() in ("ClosedMesh", "LeafLeft", "OpenMesh", "BlastMark")}
    return "open" if parts["OpenMesh"] and parts["BlastMark"] else "shut" if parts["ClosedMesh"] else "between"


def breach(world, opening, view, prefix, moments):
    """The game runs at a quarter of its speed and stands still for each picture, so the moments are exact."""
    stats = unreal.GameplayStatics
    aim(view)
    yield 1.0
    stats.set_global_time_dilation(world, 0.25)
    zero = stats.get_time_seconds(world)
    S[opening].set_warsaw_state(1, False)
    for moment in moments:
        while stats.get_time_seconds(world) - zero < moment:
            yield 0.0
        stats.set_game_paused(world, True)
        now, look = stats.get_time_seconds(world) - zero, shows(S[opening])
        check(abs(now - moment) < 0.06 and look == ("shut" if now < 0.35 else "open"), "%s at %.2f s (asked %.2f) shows the %s look" % (opening, now, moment, look))
        yield 0.6
        snap("%s_%03dcs" % (prefix, round(moment * 100)))
        yield 1.3
        stats.set_game_paused(world, False)
    stats.set_global_time_dilation(world, 1.0)


def tiger_in_gate():
    gate, tiger = S["MainGate"], S["tiger"]
    goal = gate.get_actor_transform().transform_location(unreal.Vector(-100, 0, 20))
    log("order: %s" % tiger.move_to_location(goal, True, unreal.Rotator(0, 0, gate.get_actor_rotation().yaw + 180.0), False))
    begun, gap = time.time(), 1e9
    while time.time() - begun < 25.0 and gap > 250.0:
        at = tiger.get_actor_location()
        gap = math.hypot(at.x - goal.x, at.y - goal.y)
        yield 0.2
    if gap > 250.0:
        log("NOTE the Tiger stopped %.1f m short; it is set into the gate for the picture" % (gap / 100))
        tiger.set_actor_location(goal + unreal.Vector(0, 0, 60), False, True)
        yield 1.5
    else:
        log("the Tiger drove into the open gate by itself in %.0f s" % (time.time() - begun))


def script(world):
    begin(world)
    aim("gate_out_usual")
    if not DRY:                                                          # effects are compiled before they are needed, far from the first view
        far = S["SecondWay"].get_actor_transform().transform_location(unreal.Vector(6000, 0, 100))
        for path in ("4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge", "5Artillery/Stone/NS_Artillery_StoneImpact"):
            unreal.NiagaraFunctionLibrary.spawn_system_at_location(world, unreal.load_asset(FX + path), far)
    yield 2.0 if DRY else 12.0
    if not DRY:
        S["busy"] = True
        unreal.AutomationLibrary.finish_loading_before_screenshot()
        S["busy"] = False
    yield from still("gate_out_wide", "gate_1_whole_wide", 4.0)
    yield from still("gate_out_usual", "gate_1_whole_usual")
    yield from breach(world, "MainGate", "gate_out_usual", "gate_2", (0.30, 0.42, 0.90, 1.80, 3.50))
    yield from still("way_out_usual", "way_1_whole_usual")               # the dust over the gate gets time to go
    yield from breach(world, "SecondWay", "way_out_usual", "way_2", (0.30, 0.42, 1.00, 2.20))
    yield from still("gate_out_usual", "gate_3_broken_usual", 8.0)
    yield from still("gate_out_wide", "gate_3_broken_wide")
    yield from still("gate_in_usual", "gate_3_broken_inside")
    yield from tiger_in_gate()
    yield from still("gate_out_usual", "gate_4_tiger_usual", 1.5)
    yield from still("way_out_usual", "way_3_open_usual")
    yield from still("way_out_wide", "way_3_open_wide")
    yield from still("way_in_usual", "way_3_open_inside")
    if not DRY:
        yield from still("battery", "battery")
        yield from still("bank", "bank")


def advance():
    """One step of the job; a phase begins when the one before is through."""
    now, world = time.time(), editor().get_game_world()
    if S["phase"] == "load" and now - S["mark"] > 3.0:
        S["phase"] = "loading"
        if not DRY:
            unreal.EditorLoadingAndSavingUtils.load_map(MAP)
        check(DRY or editor().get_editor_world().get_path_name().startswith(MAP), "map open")
        prepare()
        S["phase"], S["mark"] = "nav", time.time()
    elif S["phase"] == "nav" and now - S["mark"] > (12.0 if DRY else 4.0) and not unreal.NavigationSystemV1.is_navigation_being_built(editor().get_editor_world()):
        # the project builds the navmesh again after every load; a game that starts before has units that do not move
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S["phase"], S["mark"] = "play", now
    elif S["phase"] == "play" and world is not None and unreal.GameplayStatics.get_real_time_seconds(world) > 8.0:
        S["phase"], S["job"], S["mark"] = "script", script(world), now
    elif S["phase"] == "script" and now - S["mark"] >= S["wait"]:
        try:
            S["wait"], S["mark"] = next(S["job"]), time.time()
        except StopIteration:
            finish("all done")


def tick(_delta):
    if S["busy"] or S["phase"] == "done":
        return
    try:
        if time.time() - S["start"] > LIMIT:
            finish("time is up in phase " + S["phase"])
            return
        advance()
    except Exception as error:  # noqa: BLE001 - the editor must end by itself
        import traceback
        S["busy"] = False
        for line in traceback.format_exc().splitlines()[-6:]:
            log(line)
        check(False, "script error: %r" % error)
        finish("stopped by an error")


os.makedirs(OUT, exist_ok=True)
unreal.register_slate_post_tick_callback(tick)
log("script loaded, dry run" if DRY else "script loaded")
