"""Pictures from the editor viewport, one after another: _defer = vel_pics.start(jobs).  job = (file, (x, y, z), pitch, yaw[, call before it]).
Every picture waits for shaders and textures. Nothing is saved to the project."""
import math
import os

import unreal


def orbit(x, y, z, arm, pitch, yaw):
    """Camera as in the game: looks at (x, y, z) from arm cm away, pitch degrees down, heading yaw."""
    back, c, s = arm * math.cos(math.radians(pitch)), math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (x - back * c, y - back * s, z + arm * math.sin(math.radians(pitch))), -pitch, yaw


def start(jobs, warm=260, clock=100):
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    say = lambda text: unreal.SystemLibrary.execute_console_command(ues.get_editor_world(), text)
    unreal.get_editor_subsystem(unreal.EditorActorSubsystem).clear_actor_selection_set()
    for text in ("ShowFlag.Selection 0", "r.ScreenPercentage 100", "r.Test.OverrideTimeMaterialExpressions %d" % clock):
        say(text)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    state = {"i": 0, "n": -warm}

    def tick():
        if state["i"] >= len(jobs):
            print("pictures", len(jobs))
            return True
        name, at, pitch, yaw = jobs[state["i"]][:4]
        n = state["n"]
        if n in (-warm, 0):
            if n == 0 and len(jobs[state["i"]]) > 4 and jobs[state["i"]][4]:
                jobs[state["i"]][4]()
            ues.set_level_viewport_camera_info(unreal.Vector(*at), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
        if n in (-10, 70):
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        if n in (40, 80):                                    # a shader needed for the first time draws the engine's pale green default material until it is compiled
            say("Editor.AsyncAssetCompilationFinishAll")
        if n == 100:
            os.makedirs(os.path.dirname(name), exist_ok=True)
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, name)
        state["n"] += 1
        if state["n"] > 125:
            state["n"], state["i"] = 0, state["i"] + 1
        return False
    return tick
