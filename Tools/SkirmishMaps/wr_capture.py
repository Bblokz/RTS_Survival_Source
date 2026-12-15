"""Screenshots of SK_Wrack (GPU editor only: wr_editor_gpu.sh, run inside wr_editor_server). The capture code is
spi_capture's, pointed at this map's folder and views (gh_capture.py, adapted 2026-12-12).

    import wr_capture as cap; _defer = cap.shots_hrs("r1")       # game camera at max zoom-out + far views (PNG)
    import wr_capture as cap; _defer = cap.preview("r1")         # straight-down lobby preview, 2048 x 2048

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

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Wrack/"
S.OUT_ROOT = ROOT + "shots/"
PREVIEW_HALF = 31500.0
# name -> (target x, y, z, yaw the camera looks along, pitch, distance cm, fov, size); x north, y east. The ship runs
# west-east across the middle; HQ 1 south, HQ 2 north.
S.VIEWS = {
    "hero_from_south": (0, 0, 200, 0, -34, 62000, 60, (1920, 1080)),
    "hero_from_west": (0, -2000, 200, 90, -26, 52000, 60, (1920, 1080)),
    "hero_bow_tower": (0, -26000, 300, 75, -24, 18000, 55, (1920, 1080)),
    "rts_hangar": (0, 0, 100, 0, -52, 13000, 55, (1600, 900)),
    "rts_bow": (0, -21500, 200, 0, -52, 13000, 55, (1600, 900)),
    "rts_stern": (0, 21500, 100, 0, -52, 13000, 55, (1600, 900)),
    "rts_south_base": (-21500, 0, 0, 0, -56, 14000, 55, (1600, 900)),
    "rts_north_base": (21500, 0, 0, 180, -56, 14000, 55, (1600, 900)),
    "rts_tower": (0, -29600, 600, 0, -48, 7000, 55, (1600, 900)),
    "rts_stern_pool": (0, 29000, 0, 0, -50, 9000, 55, (1600, 900)),
    "close_tower_deck": (0, -29600, 850, 60, -22, 2600, 55, (1600, 900)),
    "close_hangar_plating": (-8000, 1000, 200, 20, -20, 3600, 55, (1600, 900)),
    "close_barbette": (-1500, -22200, 200, 30, -26, 3800, 55, (1600, 900)),
    "close_break": (-4000, -10500, 200, 70, -24, 4200, 55, (1600, 900)),
    "close_mast": (-1500, 29990, 0, 60, -20, 3200, 55, (1600, 900)),
    # outside the hull (2026-12-12 rounds): hills, POIs, paths, radixite craters
    "hero_sw_quarter": (-19000, -15000, 200, 25, -30, 26000, 55, (1920, 1080)),
    "hero_se_quarter": (-19000, 15000, 200, -25, -30, 26000, 55, (1920, 1080)),
    "rts_fischerdorf": (-23300, -23300, 0, 0, -52, 9500, 55, (1600, 900)),
    "rts_funkstation": (-26000, -14000, 500, 0, -50, 9000, 55, (1600, 900)),
    "rts_beobachtung": (-26000, 24500, 600, 0, -50, 9000, 55, (1600, 900)),
    "rts_panzerfriedhof": (-12000, -23500, 600, 0, -52, 10500, 55, (1600, 900)),
    "rts_bergungslager": (-12300, 5000, 0, 0, -52, 8000, 55, (1600, 900)),
    "rts_trichter": (-14600, 23600, 0, 0, -52, 7500, 55, (1600, 900)),
    "close_trichter": (-16200, 23000, 0, 20, -24, 3600, 55, (1600, 900)),
    "close_fischerdorf": (-21500, -22800, 0, 200, -20, 4200, 55, (1600, 900)),
    "close_track": (-17500, -6200, 0, 35, -26, 3200, 55, (1600, 900)),
    "close_funk_tower": (-26000, -14300, 800, 40, -28, 2600, 55, (1600, 900)),
    "close_walbuckel_rocks": (-27300, 25200, 700, 200, -22, 4200, 55, (1600, 900)),
    "rts_funkstation_n": (26000, -14000, 500, 180, -50, 9000, 55, (1600, 900)),
    "rts_fischerdorf_n": (23300, -23300, 0, 180, -52, 9500, 55, (1600, 900)),
    "rts_glutkrater": (-15600, -17200, 0, 0, -52, 7000, 55, (1600, 900)),
    "close_glutkrater": (-17600, -17800, 0, 20, -26, 3600, 55, (1600, 900)),
    "rts_field_crater": (-17600, -22100, 0, 0, -52, 7500, 55, (1600, 900)),
    "close_bergungslager": (-13200, 5200, 0, 60, -24, 3600, 55, (1600, 900)),
    "close_panzerfriedhof": (-13500, -23500, 400, 200, -24, 5200, 55, (1600, 900)),
    "close_lookout": (-27300, 25200, 700, 30, -24, 2400, 55, (1600, 900)),
    "rts_splitterkrater": (-16600, 14700, 0, 0, -52, 6500, 55, (1600, 900)),
    # (2026-12-12 b) tall walls and frames on the wreck, the bigger hills with level tops
    "hero_wreck_tall": (-1500, -4000, 600, 20, -20, 24000, 55, (1920, 1080)),
    "close_hangar_super": (-3000, -2500, 900, 255, -14, 5600, 55, (1600, 900)),
    "close_break_skyline": (-1500, -8500, 900, 255, -12, 7000, 55, (1600, 900)),
    "rts_hull_frames": (-8000, -17000, 300, 0, -52, 11000, 55, (1600, 900)),
    "close_hull_frames": (-11500, 18000, 500, 40, -18, 4800, 55, (1600, 900)),
    "rts_westduene": (-27400, -14600, 950, 0, -52, 12500, 55, (1600, 900)),
    "rts_walbuckel": (-27300, 25200, 1050, 0, -52, 12500, 55, (1600, 900)),
    "rts_kielbank": (-24500, 15000, 650, 0, -52, 10500, 55, (1600, 900)),
}
S.FAR_VIEWS = tuple(S.VIEWS)
S.TOP = ("top_down", 66000.0, (2000, 2000))


def _slug(text):
    return re.sub(r"[^A-Za-z0-9]+", "_", text).strip("_").lower()


GAME = ("supply_point", "obs_post", "gun_a", "gun_d", "salvage_tower", "room west break", "room east break",
        "room magazine crater", "room drowned hold", "room deck collapse", "room blast pit", "home_rdx_s", "village_rdx_s",
        "whale_rdx_s", "camp_metal_s", "break_metal_s")


def _game_views():
    """Game camera (looks north, max zoom-out) on the main places of the design."""
    layout = json.load(open(ROOT + "terrain/WR_layout.json"))
    return {_slug(p["name"]): (p["at"][0], p["at"][1], 0) for p in layout["probes"] if p["name"] in GAME}


S.GAME_VIEWS = _game_views()
# (2026-12-12 b) game camera on the tall walls, the hull frames and two plateaus
S.GAME_VIEWS.update({"tall_hangar": (-3500.0, -2500.0, 0), "tall_break_w": (-4500.0, -10500.0, 0),
                     "tall_stern": (-3000.0, 17000.0, 0), "hull_frames_s": (-9000.0, -19000.0, 0),
                     "plateau_westduene": (-27400.0, -14600.0, 0), "plateau_kielbank": (-24500.0, 15000.0, 0)})


def _ground(x, y):
    import wr_map_build as G
    return G.gz(x, y)


S._ground = _ground
shots = S.shots
shots_deferred = S.shots_deferred
shots_hrs = S.shots_hrs


def preview(tag, wait_ticks=240, bias=0.0, size=2048):
    """Top-down lobby picture: narrow perspective lens straight down, +X (north) up, covers +-PREVIEW_HALF."""
    folder = S.OUT_ROOT + tag + "/"
    os.makedirs(folder, exist_ok=True)
    fov = 20.0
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
