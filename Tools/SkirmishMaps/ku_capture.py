"""Screenshots of SK_Kursk (GPU editor only: ku_editor_gpu.sh, run inside ku_editor_server). The capture code is
spi_capture's, pointed at this map's folder and views (gh_capture.py, adapted 2026-12-12).

    import ku_capture as cap; _defer = cap.shots_hrs("r1")       # game camera at max zoom-out + far views (PNG)
    import ku_capture as cap; _defer = cap.preview("r1")         # straight-down lobby preview, 2048 x 2048

Never saves the map.
"""
import importlib
import json
import math
import os
import re

import unreal

import spi_capture as S

importlib.reload(S)

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/"
S.OUT_ROOT = ROOT + "shots/"
PREVIEW_HALF = 34200.0
# name -> (target x, y, z, yaw the camera looks along, pitch, distance cm, fov, size); x north, y east. Yaw 298 looks
# into the low sun.
H = 1712.0, 20330.0                     # the east hill; the west hill is its turned twin
S.VIEWS = {
    # whole-map looks
    "hero_from_south": (0, 0, 300, 0, -36, 64000, 60, (1920, 1080)),
    "hero_from_west": (0, -6000, 400, 90, -20, 42000, 60, (1920, 1080)),
    "hero_low_sun": (-2000, 2000, 300, 298, -13, 30000, 60, (1920, 1080)),
    "hero_west_hill": (-H[0], -H[1], 1200, 300, -17, 19000, 55, (1920, 1080)),
    "hero_dead_company": (-2500, -12800, 500, 250, -16, 8500, 55, (1920, 1080)),
    # game-like views
    "rts_hill_west": (-H[0], -H[1], 1500, 0, -54, 11000, 55, (1600, 900)),
    "rts_hill_east": (H[0], H[1], 1500, 0, -54, 11000, 55, (1600, 900)),
    "rts_kurgan": (0, 0, 500, 0, -54, 11000, 55, (1600, 900)),
    "rts_dead_company": (-1800, -12300, 700, 0, -54, 9000, 55, (1600, 900)),
    "rts_bridge": (-10486, -7704, 0, 0, -54, 8500, 55, (1600, 900)),
    "rts_ford": (-13268, -1926, 0, 0, -54, 8000, 55, (1600, 900)),
    "rts_kolkhoz": (11128, -31030, 0, 0, -54, 9000, 55, (1600, 900)),
    "rts_burnt_field": (-7400, 18600, 0, 0, -54, 9500, 55, (1600, 900)),
    "rts_base_1": (-24075, -14445, 0, 0, -56, 13000, 55, (1600, 900)),
    "rts_road_junction": (-6600, -6950, 0, 0, -54, 7500, 55, (1600, 900)),
    "rts_village": (3500, -4500, 300, 0, -46, 15000, 55, (1920, 1080)),
    "hero_village": (4500, -4500, 200, 50, -20, 11000, 55, (1920, 1080)),
    "rts_mine": (-26800, -6800, 0, 20, -44, 7500, 55, (1600, 900)),
    # close
    "close_trench": (-900, -16000, 1500, 140, -28, 2600, 55, (1600, 900)),
    "close_wreck": (860, -12600, 400, 230, -20, 2600, 55, (1600, 900)),
    "close_stream": (-14900, -20300, 0, 60, -22, 3400, 55, (1600, 900)),
    "close_road": (-2000, -7950, 0, 20, -24, 3200, 55, (1600, 900)),
    "close_belt": (-15000, 24800, 0, 60, -20, 4200, 55, (1600, 900)),
    "close_sunflowers": (-5225, 14546, 100, 40, -26, 2600, 55, (1600, 900)), "close_reeds": (-11400, -14400, 0, 70, -24, 3000, 55, (1600, 900)),
    "close_feather": (22537, -27356, 100, 30, -24, 2800, 55, (1600, 900)), "close_thorn": (-6617, 15608, 0, 60, -26, 2400, 55, (1600, 900)),
    "close_kolkhoz": (11128, -31030, 0, 45, -22, 4400, 55, (1600, 900)),
}
S.FAR_VIEWS = tuple(S.VIEWS)
S.TOP = ("top_down", 66000.0, (2000, 2000))


def _slug(text):
    return re.sub(r"[^A-Za-z0-9]+", "_", text).strip("_").lower()


S.GAME_VIEWS = {     # game camera (looks north, max zoom-out): name -> (target x, y, yaw)
    "hill_west": (-H[0], -H[1], 0), "hill_east": (H[0], H[1], 0), "kurgan": (0.0, 0.0, 0), "dead_company": (-1800.0, -12300.0, 0),
    "bridge": (-10486.0, -7704.0, 0), "ford_field": (-13268.0, -1926.0, 0), "ford_allies": (-21293.0, 428.0, 0),
    "kolkhoz": (11128.0, -31030.0, 0), "burnt_field": (-7400.0, 18600.0, 0), "base_1": (-24075.0, -14445.0, 0),
    "open_field": (-10500.0, 9000.0, 0), "tree_belt": (-13500.0, 25200.0, 0), "field_rdx": (1712.0, -9951.0, 0),
    "ramp_west": (-6700.0, -13900.0, 0), "trench_west": (-3100.0, -16100.0, 0), "ford_west": (-13696.0, -21935.0, 0),
    "hill_foot": (4500.0, -14500.0, 0), "bridge_north": (10486.0, 7704.0, 0),
    "slope_lee": (-1800.0, -15000.0, 0), "slope_wind": (-600.0, -21500.0, 0),
    "mine": (-26800.0, -6800.0, 0), "mine_north": (26800.0, 6800.0, 0), "rdx_home": (-26000.0, -22200.0, 0), "village_nw": (6200.0, -4400.0, 0), "village_se": (-6200.0, 4400.0, 0), "village_shed": (10400.0, -5600.0, 0), "old_crater": (7200.0, -12000.0, 0), "old_field": (13800.0, -3800.0, 0), "pit_ford": (-15900.0, -20400.0, 0), "pit_bridge": (-14500.0, -10600.0, 0), "pit_field": (-13800.0, 10800.0, 0), "pit_belt": (-15500.0, 21100.0, 0),
    # plants (2026-12-23)
    "veg_sunflowers": (1630.0, -32100.0, 0), "veg_reeds": (-10455.0, -30200.0, 0), "veg_feather": (-22100.0, -28900.0, 0), "veg_crater": (-6100.0, 15900.0, 0), "veg_verge": (3385.0, -6131.0, 0),
    "veg_bank": (1357.0, 30368.0, 0), "veg_open": (346.0, 14644.0, 0), "veg_drift": (-10500.0, -25500.0, 0), "veg_dense": (-13500.0, 28500.0, 0)}


def _ground(x, y):
    import ku_map_build as G
    return G.gz(x, y)


S._ground = _ground
shots = S.shots
shots_deferred = S.shots_deferred
shots_hrs = S.shots_hrs


def preview(tag, wait_ticks=240, bias=0.0, size=2048):
    """Top-down lobby picture: narrow perspective lens straight down, +X (north) up, covers +-PREVIEW_HALF."""
    folder = S.OUT_ROOT + tag + "/"
    os.makedirs(folder, exist_ok=True)
    fov = 45.0
    distance = PREVIEW_HALF / math.tan(math.radians(fov * 0.5))
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    sub.select_nothing()
    state = {"n": 0, "cam": None, "shot": 0}

    def tick():
        state["n"] += 1
        if state["cam"] is None:
            cam = sub.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, distance), unreal.Rotator(0.0, -90.0, 0.0))
            cc = cam.camera_component
            cc.set_editor_property("constrain_aspect_ratio", False)
            cc.set_field_of_view(fov)
            pp = cc.get_editor_property("post_process_settings")
            pp.set_editor_property("override_auto_exposure_bias", True)
            pp.set_editor_property("auto_exposure_bias", bias)
            cc.set_editor_property("post_process_settings", pp)
            state["cam"] = cam
            return False
        if state["n"] % wait_ticks:
            return False
        state["shot"] += 1
        if state["shot"] <= 2:            # the first pass is a warm-up: textures stream in for the new view
            name = "preview_warmup" if state["shot"] == 1 else "preview"
            unreal.AutomationLibrary.take_high_res_screenshot(size, size, folder + name + ".png", state["cam"])
            return False
        sub.destroy_actor(state["cam"])
        return True
    return tick
