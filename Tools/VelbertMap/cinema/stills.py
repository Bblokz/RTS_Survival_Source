"""Runs inside a real editor with the graphics card: start, middle and end of every shot on the saved map. Saves nothing in the project.

    bash run_stills.sh [film ...]        # V:/RR_Velbert/cinema/stills/<film>_<shot>_<a|b|c>.png, then sheets.py makes the sheets
"""
import json
import os
import sys
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/cinema"
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import camera as cam  # noqa: E402

OUT = "V:/RR_Velbert/cinema/stills/"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert"
SAME = {"LieBreaksGuns", "LieBreaksSeen", "LieBreaksLight", "LieBreaksShot"}         # the camera of LieBreaksClue
SETTLE, FIRST, HOLD = 70, 600, 100              # ticks: before the picture, before the very first one, per picture
STATE = {"tick": 0, "index": -1, "jobs": [], "handle": None}


def jobs():
    with open(HERE + "/shots.json", encoding="utf-8") as file:
        films = json.load(file)["source"]
    only = os.environ.get("VELBERT_FILMS", "").split()
    out = []
    for name, film in films.items():
        if (only and name not in only) or (not only and name in SAME):
            continue
        for index, shot in enumerate(film["Shots"]):
            for part, second in (("a", shot["BlendInSeconds"] if index else 0.0), ("b", shot["Seconds"] / 2), ("c", shot["Seconds"])):
                out.append((f"{name}_{index + 1}_{part}", cam.pose(film["Shots"], index, second)))
    return out


def show(state):
    eye = cam.camera(state)
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
        unreal.Vector(*eye), unreal.Rotator(roll=0, pitch=cam.ARM_PITCH + state[2], yaw=state[1]))


def begin():
    os.makedirs(OUT, exist_ok=True)
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not level.load_level(MAP):
        raise RuntimeError("the map does not load")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for command in ("Editor.AsyncAssetCompilationFinishAll", "ShowFlag.Selection 0", "r.ScreenPercentage 100"):
        unreal.SystemLibrary.execute_console_command(world, command)
    unreal.get_editor_subsystem(unreal.EditorActorSubsystem).clear_actor_selection_set()
    level.editor_set_game_view(True)
    STATE["jobs"] = jobs()
    unreal.log_warning(f"[VelbertCinema] {len(STATE['jobs'])} pictures to take")


def step(_):
    try:
        STATE["tick"] += 1
        if STATE["index"] < 0:
            if STATE["tick"] == 60:
                begin()
                STATE["index"], STATE["tick"] = 0, SETTLE - FIRST
                show(STATE["jobs"][0][1])
            return
        name, state = STATE["jobs"][STATE["index"]]
        if STATE["tick"] in (1, SETTLE // 2):
            show(state)
        if STATE["tick"] == SETTLE - 5:
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        if STATE["tick"] == SETTLE:
            unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, OUT + name + ".png")
        if STATE["tick"] >= HOLD:
            STATE["index"], STATE["tick"] = STATE["index"] + 1, 0
            if STATE["index"] >= len(STATE["jobs"]):
                end("all pictures taken")
    except Exception:  # noqa: BLE001 - the editor must close whatever happens
        end(traceback.format_exc())


def end(text):
    unreal.unregister_slate_post_tick_callback(STATE["handle"])
    unreal.log_warning("[VelbertCinema] " + text)
    unreal.SystemLibrary.quit_editor()


STATE["handle"] = unreal.register_slate_post_tick_callback(step)
