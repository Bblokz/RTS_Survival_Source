"""The fixed picture set of Ger_Warschau. In a request:  _defer = warsaw_shots.start("r1")  -> Saved/Warsaw/terrain/<tag>/<name>.png"""
import math
import os

import unreal

import warsaw_common as pc

ARM = 5200.0
# Player views: arm 52 m, the most the game camera zooms out; name, target x, y, pitch down, yaw. -90 looks west like the opening camera.
VIEWS = [
    ("01_hq", 9500, 30500, 60, -90), ("02_praga_street", 1500, 21500, 58, -90), ("03_goods_yard", -20000, 30500, 58, -90),
    ("04_ford_beach", -3500, 13500, 55, -90), ("05_island", -2500, 8600, 55, -90), ("06_barge_bridge", 8500, 2200, 55, -90),
    ("07_quay_south", -16500, 5600, 55, -90), ("08_power", -10800, -1600, 58, -90), ("09_karowa", -5800, -7400, 55, -90),
    ("10_old_town", 7300, -11800, 58, -90), ("11_royal_route", -8500, -14500, 58, -90), ("12_main_gate", 25800, -18200, 52, -160),
    ("13_glacis_south", 13500, -10500, 55, 0), ("14_saxon_garden", -1600, -25000, 58, -90), ("15_brewery", -13500, -26700, 58, -90),
    ("16_marszalkowska", 3500, -30500, 58, -90), ("17_escarpment_north", 24000, -7600, 55, -90), ("18_theatre", 8300, -17900, 58, -90),
    # since round 3
    ("40_ksiazeca", -23500, -5200, 55, -90), ("41_weigh", -20800, -12600, 58, -90), ("42_dump", 27200, -31500, 55, -90), ("43_palmhouse", -22000, -35000, 55, -90),
    ("44_junction", -19000, 32800, 55, -90), ("45_vault", 17900, -17600, 55, -90), ("46_castle", -600, -9800, 55, -90),
]
# the same place at three zooms (the game allows arms of 1 to 52 m): close, usual, widest
ZOOMS = (("close", 1200.0), ("usual", 3000.0), ("wide", 5200.0))
ZOOM_VIEWS = [("30_riverbed", 27400, 800, 58, -90), ("31_sludge_shore", 3500, 2350, 58, -90), ("32_avenue", -3400, -19200, 58, -90), ("33_praga", -14000, 23200, 58, -90)]
SPECIAL = [   # name, camera x, y, z, pitch, yaw
    ("20_overview_top", 0, 0, 62000, -89.9, 0), ("21_overview_east", -9000, 62000, 26000, -27, -82),
    ("22_edge_north", 27500, 9000, 4300, -52, 0), ("23_edge_west", -6000, -33800, 5500, -52, -90),
]


CLOUD_TIME = 100           # seconds: the clouds stand still in every picture


def start(tag, only=None, warm=300):
    out = pc.WORK + tag + "/"
    os.makedirs(out, exist_ok=True)
    jobs = []
    zooms = [("%s_%s" % (n, z), x, y, p, w, arm) for n, x, y, p, w in ZOOM_VIEWS for z, arm in ZOOMS]
    for name, x, y, pitch, yaw, arm in [v + (ARM,) for v in VIEWS] + zooms:
        back, h = arm * math.cos(math.radians(pitch)), arm * math.sin(math.radians(pitch))
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        jobs.append((name, (x - back * c, y - back * s, pc.ground_z(x, y) + h), -pitch, yaw))
    jobs += [(n, (x, y, z), p, w) for n, x, y, z, p, w in SPECIAL]
    jobs = [j for j in jobs if not only or any(k in j[0] for k in only)]
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    state = {"i": 0, "n": -warm}
    pc.actors_sub().clear_actor_selection_set()
    for command in ("ShowFlag.Selection 0", "r.ScreenPercentage 100", "r.Test.OverrideTimeMaterialExpressions %d" % CLOUD_TIME):
        unreal.SystemLibrary.execute_console_command(pc.world(), command)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)

    def tick():
        if state["i"] >= len(jobs):
            print("pictures", len(jobs), out)
            return True
        name, at, pitch, yaw = jobs[state["i"]]
        n = state["n"]
        if n in (-warm, 0):
            ues.set_level_viewport_camera_info(unreal.Vector(*at), pc.rot(yaw, pitch))
        if n in (-10, 70):
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        if n in (40, 80):                                    # a shader needed for the first time here draws the engine's pale green default material until it is compiled
            unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
        if n == 100:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, out + name + ".png")
        state["n"] += 1
        if state["n"] > 125:
            state["n"], state["i"] = 0, state["i"] + 1
        return False
    return tick
