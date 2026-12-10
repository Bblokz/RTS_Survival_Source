"""Top-down preview picture of a skirmish map for the skirmish lobby (real renderer, HighResShot).

Run in a throwaway GPU editor that opens the map (never saves it):
    UnrealEditor.exe RTS_Survival.uproject <map> -ExecCmds="py <this file>" -unattended -nosplash -NoSound -NoLiveCoding
with env SKIRMISH_PREVIEW_OUT=<folder>, SKIRMISH_PREVIEW_HALF=<half width of the shot in cm> (default 33000),
SKIRMISH_PREVIEW_HIDE=<comma separated actor label prefixes to hide> (default "DOM_Scare_,DOM_Fog_": mist sheets,
light shafts and room fog sheets read as white haze from straight above), SKIRMISH_PREVIEW_HIDE_CLASSES (default
"ExponentialHeightFog"), SKIRMISH_PREVIEW_BIASES (exposure biases, default "0,1.5").

The camera looks straight down from above (0, 0) with a narrow perspective lens (FOV 20) instead of orthographic,
so the night lighting renders as in the game. The shot covers +-HALF on X and Y: +X (north) up, +Y (east) right.
Writes preview_ev<bias>.png per exposure bias, then quits the editor.
"""
import math
import os
import time

import unreal

OUT = os.environ.get("SKIRMISH_PREVIEW_OUT", "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Preview/")
HALF = float(os.environ.get("SKIRMISH_PREVIEW_HALF", "33000"))
HIDE = [p for p in os.environ.get("SKIRMISH_PREVIEW_HIDE", "DOM_Scare_,DOM_Fog_").split(",") if p]
SIZE = int(os.environ.get("SKIRMISH_PREVIEW_SIZE", "2048"))
BIASES = [float(b) for b in os.environ.get("SKIRMISH_PREVIEW_BIASES", "0,1.5").split(",")]
FOV = 20.0
# Classes hidden for the shot: from 2 km up the height fog integrates over the whole line of sight and greys the map.
HIDE_CLASSES = [c for c in os.environ.get("SKIRMISH_PREVIEW_HIDE_CLASSES", "ExponentialHeightFog").split(",") if c]
SETTLE_SECONDS = 45.0
# Seconds between shots: textures stream in for the new view (a tick count ran in 2.5 s and shot blurry mips).
SHOT_WAIT_SECONDS = 12.0


def sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(msg):
    unreal.log_warning("SKIRMISH_PREVIEW " + msg)


def shaders_busy():
    lib = getattr(unreal, "ShaderCompilationScreenBPLibrary", None)
    return bool(lib and lib.are_shaders_compiling())


def hide_haze():
    hidden = 0
    for actor in sub().get_all_level_actors():
        if any(actor.get_actor_label().startswith(p) for p in HIDE) or actor.get_class().get_name() in HIDE_CLASSES:
            actor.set_is_temporarily_hidden_in_editor(True)
            hidden += 1
    return hidden


def make_camera(bias):
    distance = HALF / math.tan(math.radians(FOV * 0.5))
    cam = sub().spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, distance),
                                       unreal.Rotator(0.0, -90.0, 0.0))
    cc = cam.camera_component
    cc.set_editor_property("constrain_aspect_ratio", False)
    cc.set_field_of_view(FOV)
    pp = cc.get_editor_property("post_process_settings")
    pp.set_editor_property("override_auto_exposure_bias", True)
    pp.set_editor_property("auto_exposure_bias", bias)
    cc.set_editor_property("post_process_settings", pp)
    return cam


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLevelLibrary.editor_set_game_view(True)
    sub().select_nothing()
    # warm-up shot first: a fresh GPU editor draws decals black on its first shot pass
    plan = [("warmup", 0.0)] + [("preview_ev%.1f" % b, b) for b in BIASES]
    state = {"t0": time.time(), "idle": None, "hidden": None, "i": 0, "wait": 0, "cam": None, "handle": None}

    def tick(_dt):
        try:
            if state["hidden"] is None:
                busy = shaders_busy()
                now = time.time()
                if busy:
                    state["idle"] = None
                    return
                state["idle"] = state["idle"] or now
                if now - state["idle"] < SETTLE_SECONDS or now - state["t0"] < SETTLE_SECONDS:
                    return
                state["hidden"] = hide_haze()
                state["wait"] = time.time()
                log("hidden %d haze actors; shooting %s" % (state["hidden"], [p[0] for p in plan]))
                return
            if time.time() - state["wait"] < SHOT_WAIT_SECONDS:
                return
            state["wait"] = time.time()
            if state["cam"] is not None:
                sub().destroy_actor(state["cam"])
                state["cam"] = None
            if state["i"] >= len(plan):
                log("done -> " + OUT)
                unreal.unregister_slate_post_tick_callback(state["handle"])
                unreal.SystemLibrary.quit_editor()
                return
            name, bias = plan[state["i"]]
            state["i"] += 1
            state["cam"] = make_camera(bias)
            unreal.AutomationLibrary.take_high_res_screenshot(SIZE, SIZE, OUT + name + ".png", state["cam"])
            log("shot " + name)
        except Exception as error:  # never leave a throwaway editor running on an error
            log("FAILED %r" % error)
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()

    state["handle"] = unreal.register_slate_post_tick_callback(tick)
    log("waiting for shaders (out %s, half %.0f, hide %s)" % (OUT, HALF, HIDE))


main()
