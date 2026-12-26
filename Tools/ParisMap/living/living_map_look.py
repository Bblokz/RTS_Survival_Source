"""Pictures of the living objects in the light of the real map: runs living_place on a private copy of Coop_Paris and photographs it.
Never saves. Next to one fire barrel stands a fire with the light of the Berlin fires (atmosphere_place.FIRE_LIGHT) to compare with.
Started by living_gpu_batch.sh, which makes and deletes the copy. Pictures: Saved/Paris/living/map/."""
import math
import os
import sys
import traceback

import unreal

TOOL = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living"
if TOOL not in sys.path:
    sys.path.insert(0, TOOL)
import living_place as place      # noqa: E402

COPY = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/TMP_ParisCopy"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/map/"
place.OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/map_look.json"
ATM = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"
S = {"t": 0.0, "step": "wait", "mark": 0.0, "jobs": []}
os.makedirs(OUT, exist_ok=True)


def log(*a):
    unreal.log("PARLIV " + " ".join(str(x) for x in a))


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def berlin_fire(x, y, z):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    light = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z + 200.0), unreal.Rotator(0, 0, 0))
    comp = light.light_component
    comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    for k, v in (("intensity_units", unreal.LightUnits.UNITLESS), ("intensity", 36.0), ("attenuation_radius", 1150.0), ("use_inverse_squared_falloff", False),
                 ("light_falloff_exponent", 2.4), ("cast_shadows", False), ("indirect_lighting_intensity", 0.0), ("specular_scale", 0.3), ("source_radius", 45.0),
                 ("disabled_brightness", 0.5)):
        comp.set_editor_property(k, v)
    comp.set_light_color(unreal.LinearColor(1.0, 0.50, 0.17, 1.0))
    comp.set_light_function_material(unreal.load_asset(ATM + "MI_LF_BerlinAtmo_Flame_0"))


def jobs():
    done, plan = {}, {"FireBarrel": 3, "SludgeBubbles": 2, "LampCluster": 2, "StopBell": 2, "MetroSign": 1, "Carousel": 1, "TowerGirder": 1, "Awning": 1, "ShutterPair": 1,
                      "SedativePump": 1, "PigeonRow": 1, "TerraceCanopy": 1}
    for p in place.REPORT["placed"]:
        kind = p["label"][len(place.PREFIX):-3]
        if done.get(kind, 0) < plan.get(kind, 0):
            done[kind] = done.get(kind, 0) + 1
            far = 4200.0 if kind in ("SludgeBubbles", "FireBarrel") else 2400.0
            S["jobs"].append(("%s_%d" % (kind, done[kind]), p["at"], far))
            if kind == "SludgeBubbles" and done[kind] == 1:
                S["jobs"].append(("SludgeBubbles_close", p["at"], 900.0))
            if kind == "FireBarrel" and done[kind] == 1:
                S["jobs"].append(("FireBarrel_close", p["at"], 1500.0))
            if kind == "FireBarrel" and done[kind] == 3:
                berlin_fire(p["at"][0], p["at"][1] + 1500.0, p["at"][2])


def look(at, far):
    """The game camera: 55 degrees down, looking west."""
    a = math.radians(55.0)
    eye = unreal.Vector(at[0], at[1] + far * math.cos(a), at[2] + far * math.sin(a))
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, unreal.Rotator(roll=0.0, pitch=-55.0, yaw=-90.0))


def go(step):
    S["step"], S["mark"] = step, S["t"]


def tick(delta):
    S["t"] += delta
    wait, step = S["t"] - S["mark"], S["step"]
    if step in ("busy", "done"):
        return
    try:
        if step == "wait" and wait > 8.0:
            S["step"] = "busy"
            unreal.EditorLoadingAndSavingUtils.load_map(COPY)
            go("place")
        elif step == "place" and wait > 15.0:
            S["step"] = "busy"
            if not any("PAR_SEINEKIT_Sludge" in x.get_actor_label() for x in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()):
                try:                                     # the quay kit, when the map does not have it yet: the bubbles stand on its sludge sheets
                    import importlib.util
                    spec = importlib.util.spec_from_file_location("seine_place", "D:/UE5Projects/RTS_Survival/Saved/Paris/seine/place.py")
                    module = importlib.util.module_from_spec(spec)
                    spec.loader.exec_module(module)
                    log("seine kit on the copy:", module.run(world()))
                except Exception:  # noqa: BLE001
                    log("seine kit not placed:", traceback.format_exc()[-600:])
            log("COUNTS", place.run(world()), place.REPORT.get("sludge"))
            for p in place.REPORT["placed"]:
                if "Sludge" in p["label"] or "Metro" in p["label"]:
                    log("AT", p["label"], p["at"], p["nearest"])
            for command in ("ShowFlag.Selection 0", "r.ScreenPercentage 100"):
                unreal.SystemLibrary.execute_console_command(world(), command)
            unreal.get_editor_subsystem(unreal.EditorActorSubsystem).clear_actor_selection_set()
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
            jobs()
            look(S["jobs"][0][1], S["jobs"][0][2])
            go("warm")
        elif step == "warm" and wait > 25.0:
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            go("shoot")
        elif step == "shoot" and wait > 3.0:
            S["step"] = "busy"
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + S["jobs"][0][0] + ".png")
            go("next")
        elif step == "next" and wait > 2.0:
            S["jobs"].pop(0)
            if not S["jobs"]:
                log("pictures done")
                S["step"] = "done"
                unreal.SystemLibrary.quit_editor()
                return
            look(S["jobs"][0][1], S["jobs"][0][2])
            go("shoot")
    except Exception:  # noqa: BLE001
        log("ERROR", traceback.format_exc())
        S["step"] = "done"
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
