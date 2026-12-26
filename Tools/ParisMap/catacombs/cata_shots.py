"""Pictures of the package from the game camera (looks west). _defer = cata_shots.start("map_run", [views], burst, running)"""
import math
import os

import unreal

import paris_common as pc

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/catacombs/pictures/"
# name, x, y, height of the camera over the target, degrees down
VIEWS = [("station_tower", -5200, -5400, 4200, 55), ("station_arc", 14000, 3800, 4200, 55), ("station_invalides", -14100, 7400, 4200, 55),
         ("entrance_tower", -9000, -10300, 2300, 52), ("entrance_arc", 16200, -2700, 2300, 52), ("entrance_invalides", -16200, 1600, 2300, 52),
         ("run_arc", 15300, 800, 6000, 58), ("close_arc", 15500, 4500, 1700, 45), ("close_tower", -6100, -6400, 1700, 45), ("close_invalides", -15100, 5900, 1700, 45)]


def state(burst, running):
    for a in pc.all_actors():
        if a.get_actor_label().startswith("GREY_"):
            a.set_is_temporarily_hidden_in_editor(True)              # stand-ins of packages that are not there yet
        elif a.get_actor_label().startswith("PAR_CATACOMBS_Entrance_"):
            a.set_burst(burst)
        elif a.get_actor_label().startswith("PAR_CATACOMBS_Station_"):
            a.set_running(running)


def start(tag, names=None, burst=False, running=True, warm=240):
    os.makedirs(OUT, exist_ok=True)
    state(burst, running)
    jobs = []
    for name, x, y, up, pitch in VIEWS:
        if names and name not in names:
            continue
        back = up / math.tan(math.radians(pitch))
        jobs.append((name, unreal.Vector(x, y + back, pc.ground_z(x, y + 700) + up), pc.rot(-90, -pitch)))
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    pc.actors_sub().clear_actor_selection_set()
    for command in ("ShowFlag.Selection 0", "r.ScreenPercentage 100"):
        unreal.SystemLibrary.execute_console_command(pc.world(), command)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    s = {"i": 0, "n": -warm}

    def tick():
        if s["i"] >= len(jobs):
            print(len(jobs), "pictures", tag)
            return True
        name, at, rot = jobs[s["i"]]
        if s["n"] in (-warm, 0):
            ues.set_level_viewport_camera_info(at, rot)
        if s["n"] in (-10, 60):
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        if s["n"] == 90:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + tag + "_" + name + ".png")
        s["n"] += 1
        if s["n"] > 112:
            s["n"], s["i"] = 0, s["i"] + 1
        return False
    return tick
