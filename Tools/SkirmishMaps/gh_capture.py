"""Screenshots of SK_Greenhouse (GPU editor only: gh_editor_gpu.sh, run inside gh_editor_server). The capture code is
spi_capture's, pointed at this map's folder and views.

    import gh_capture as cap; _defer = cap.shots_hrs("r1")       # game camera at max zoom-out + far views (PNG)
    import gh_capture as cap; _defer = cap.preview("r1")         # straight-down lobby preview, 2048 x 2048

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

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
S.OUT_ROOT = ROOT + "shots/"
PREVIEW_HALF = 31500.0
# name -> (target x, y, z, yaw the camera looks along, pitch, distance cm, fov, size); x north, y east
S.VIEWS = {
    "hero_from_south": (0, 0, 200, 0, -34, 60000, 60, (1920, 1080)),
    "hero_from_west": (0, 0, 200, 90, -30, 58000, 60, (1920, 1080)),
    "hero_dome": (0, 0, 300, 0, -40, 30000, 55, (1920, 1080)),
    "rts_specimen": (-1500, 0, 300, 0, -50, 11000, 55, (1600, 900)),
    "rts_potting_base": (0, -21000, 100, 0, -56, 13000, 55, (1600, 900)),
    "rts_shipping_base": (0, 21000, 100, 0, -56, 13000, 55, (1600, 900)),
    "rts_orchid_court": (-22500, -17000, -300, 0, -52, 12000, 55, (1600, 900)),
    "rts_boiler_floor": (-22000, 18000, 400, 0, -52, 12000, 55, (1600, 900)),
    "rts_nursery": (16500, -13500, 500, 0, -52, 12000, 55, (1600, 900)),
    "rts_ravine_lab": (17500, 9000, 0, 0, -52, 11000, 55, (1600, 900)),
    "rts_pool": (-10500, 3000, -200, 0, -52, 9000, 55, (1600, 900)),
    "close_dome_wall": (-900, -15000, 300, 60, -24, 5200, 55, (1600, 900)),
    "close_roots": (1200, -5800, 200, 30, -26, 4200, 55, (1600, 900)),
    "close_orchid_rim": (-18500, -21300, -100, 200, -28, 5200, 55, (1600, 900)),
    "close_campus_wall": (10600, -28800, 200, 110, -22, 5200, 55, (1600, 900)),
    "close_plants": (-6000, -3500, 100, 25, -30, 2600, 55, (1600, 900)),
}
S.FAR_VIEWS = tuple(S.VIEWS)
S.TOP = ("top_down", 66000.0, (2000, 2000))


def _slug(text):
    return re.sub(r"[^A-Za-z0-9]+", "_", text).strip("_").lower()


def _game_views():
    """Game camera (looks north, max zoom-out) on every design probe and on every ramp's two landings."""
    layout = json.load(open(ROOT + "terrain/GH_layout.json"))
    views = {}
    for label, (x, y), _veh in layout["probes"]:
        views[_slug(label)] = (x, y, 0)
    for f in layout["features"]:
        if f["kind"] == "ramp":
            a, b = f["points"][0], f["points"][-1]
            views["ramp_" + f["id"]] = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0, 0)
    views["specimen"] = (-3000, 0, 0)
    return views


S.GAME_VIEWS = _game_views()


def _ground(x, y):
    import gh_map_build as G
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
