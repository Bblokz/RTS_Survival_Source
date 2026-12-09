"""Scene captures of SK_Spreeinsel for the critique rounds (GPU editor only, run inside spi_editor_server).

    import spi_capture as cap; _defer = cap.shots_deferred("r1")

Writes HDR EXRs to Saved/SkirmishMaps/Spreeinsel/shots/<tag>/; tonemap them with one shared exposure:
    python spi_tonemap.py <that folder> --ev 1.0
Never saves the map.
"""
import math
import time

import unreal

OUT_ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/shots/"

# name -> (target x, y, z, yaw the camera looks along, pitch, distance cm, fov, size)
# x north, y east; yaw 0 = looking north (the south player's view), 180 = the north player's view
VIEWS = {
    "rts_south_base": (-21000, -8000, 200, 0, -58, 10500, 55, (1600, 900)),
    "rts_road_bridge_s": (-5600, -3600, 100, 0, -58, 6500, 55, (1600, 900)),
    "rts_foot_bridge_s": (-5600, 3600, 100, 0, -58, 6000, 55, (1600, 900)),
    "rts_island": (0, 0, 100, 0, -55, 9500, 55, (1600, 900)),
    "rts_church_s": (-12000, -14800, 300, 0, -55, 7000, 55, (1600, 900)),
    "rts_mine_s": (-20000, 20000, 0, 0, -58, 7000, 55, (1600, 900)),
    "rts_crater_s": (-17000, 13000, 100, 0, -58, 7000, 55, (1600, 900)),
    "rts_quay_s": (-6800, 20500, 100, 0, -58, 7500, 55, (1600, 900)),
    "rts_rail_bunker_s": (-4500, -22500, 100, 0, -55, 9000, 55, (1600, 900)),
    "rts_tram_depot_s": (-15500, -23000, 100, 0, -58, 7000, 55, (1600, 900)),
    "rts_north_base": (21000, 8000, 200, 180, -58, 10500, 55, (1600, 900)),
    "rts_church_n": (12000, 14800, 300, 180, -55, 7000, 55, (1600, 900)),
    "rts_mine_n": (20000, -20000, 0, 180, -58, 7000, 55, (1600, 900)),
    "hero_from_south": (-3000, 0, 200, 0, -32, 56000, 60, (1920, 1080)),
    "hero_from_east": (0, 3000, 200, -90, -38, 50000, 60, (1920, 1080)),
    "rts_brewery_s": (-10000, 13300, 100, 0, -55, 6500, 55, (1600, 900)),
}
TOP = ("top_down", 66000.0, (2000, 2000))   # ortho width (E-W cm), size (north up)


def _sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def _capture(folder, name, eye, rot, size, ortho_width=None, fov=55.0):
    rt = unreal.RenderingLibrary.create_render_target2d(_world(), size[0], size[1],
                                                        unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = _sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
    comp = cap.capture_component2d
    if ortho_width:
        comp.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
        comp.set_editor_property("ortho_width", ortho_width)
    else:
        comp.set_editor_property("fov_angle", fov)
    comp.set_editor_property("texture_target", rt)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_HDR)
    comp.set_editor_property("capture_every_frame", False)
    comp.set_editor_property("max_view_distance_override", 400000.0)
    pp = comp.get_editor_property("post_process_settings")
    pp.set_editor_property("override_auto_exposure_method", True)
    pp.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    pp.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
    pp.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
    pp.set_editor_property("override_auto_exposure_bias", True)
    pp.set_editor_property("auto_exposure_bias", 0.0)
    comp.set_editor_property("post_process_settings", pp)
    comp.set_editor_property("post_process_blend_weight", 1.0)
    try:
        for _ in range(4):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(_world(), rt, folder, name + ".exr")
    finally:
        _sub().destroy_actor(cap)
    return folder + name + ".exr"


def shots(tag, only=None):
    folder = OUT_ROOT + tag + "/"
    files = []
    if only is None or TOP[0] in only:
        files.append(_capture(folder, TOP[0], (0.0, 0.0, 60000.0), unreal.Rotator(0.0, -90.0, 0.0), TOP[2],
                              ortho_width=TOP[1]))
    for name, (tx, ty, tz, yaw, pitch, dist, fov, size) in VIEWS.items():
        if only is not None and name not in only:
            continue
        horiz = dist * math.cos(math.radians(-pitch))
        eye = (tx - horiz * math.cos(math.radians(yaw)), ty - horiz * math.sin(math.radians(yaw)),
               tz + dist * math.sin(math.radians(-pitch)))
        files.append(_capture(folder, name, eye, unreal.Rotator(0.0, pitch, yaw), size, fov=fov))
    unreal.log("SPI_CAPTURE wrote %d files to %s" % (len(files), folder))
    return files


def shots_deferred(tag, settle_seconds=40.0, only=None):
    """_defer callable: waits for shader/texture compiling to settle, captures once, returns True when done."""
    state = {"t0": time.time(), "idle": None, "done": False}

    def tick():
        if state["done"]:
            return True
        busy = unreal.ShaderCompilationScreenBPLibrary.are_shaders_compiling() if hasattr(
            unreal, "ShaderCompilationScreenBPLibrary") else False
        now = time.time()
        if busy:
            state["idle"] = None
            return False
        if state["idle"] is None:
            state["idle"] = now
        if now - state["idle"] < settle_seconds or now - state["t0"] < settle_seconds:
            return False
        shots(tag, only)
        state["done"] = True
        return True
    return tick


# ---- real-renderer shots (bku_shots.shots_hrs): CameraActor + HighResShot, real shadows, light function, tonemapper --
GAME_ARM, GAME_PITCH, GAME_FOV = 5000.0, 65.0, 60.0      # gameplay camera at max zoom-out (52 m arm)
GAME_VIEWS = {     # name -> (target x, y, yaw)
    "base_s": (-21000, -8500, 0), "base_n": (21000, 8500, 180),
    "road_bridge_s": (-5200, -3500, 0), "foot_bridge_s": (-5400, 3600, 0), "rail_bridge_s": (1500, -24100, 0),
    "dom": (0, -400, 0), "glasherz_s": (0, -2800, 0), "museum_s": (350, -9600, 0),
    "church_s": (-11500, -15000, 0), "graves_s": (-12800, -14800, 0), "church_n": (11500, 15000, 180),
    "mine_s": (-20000, 20500, 0), "mine_n": (20000, -20500, 180), "crater_s": (-17000, 13000, 0),
    "quay_s": (-6800, 20500, 0), "bunker_s": (-3400, -21000, 0), "tram_depot_s": (-16000, -25800, 0),
    "home_rdx_s": (-24000, -4500, 0), "street_s": (-13000, -2500, 0), "town_s": (-14000, 4500, 0),
    # r5: the brewery and the junctions (HQ fork, main x canal road, track mouths, east road at the canal road)
    "brewery_s": (-10200, 12600, 0), "brewery_n": (10200, -12600, 180), "j_main_ufer_s": (-8950, -4300, 0),
    "j_cross_east_s": (-15000, 3300, 0), "j_east_ufer_s": (-5600, 24000, 0), "j_tram_s": (-17700, -16600, 0),
    "ruins_s": (-9500, 6500, 0), "spill_a_s": (-8624, 20083, 0), "brewery_w_s": (-9600, 9400, 0),
    # r6: walled gardens (row yards with cross walls, single yards)
    "garden_row0_s": (-11100, 6200, 0), "garden_row1_s": (-13200, -1450, 0), "garden_row2_s": (-7860, -15170, 0),
    "garden_01_s": (-19860, 6030, 0), "garden_07_s": (-13580, 17340, 0), "garden_row0_n": (11100, -6200, 180),
}
FAR_VIEWS = ("hero_from_south", "hero_from_east", "rts_island", "rts_south_base", "rts_mine_s", "rts_church_s",
             "rts_brewery_s")


def _ground(x, y):
    import spi_map_build as S
    return S.gz(x, y)


def shots_hrs(tag, wait_ticks=90, only=None, far=True):
    folder = OUT_ROOT + tag + "/"
    import os
    os.makedirs(folder, exist_ok=True)
    plan = [("top", None)]
    for name, (tx, ty, yaw) in GAME_VIEWS.items():
        if only is None or name in only:
            plan.append(("g_" + name, (tx, ty, _ground(tx, ty), yaw, -GAME_PITCH, GAME_ARM, GAME_FOV)))
    if far:
        for name in FAR_VIEWS:
            tx, ty, tz, yaw, pitch, dist, fov, _size = VIEWS[name]
            if only is None or name in only:
                plan.append((name, (tx, ty, tz, yaw, pitch, dist, fov)))
    state = {"i": 0, "wait": 0, "cam": None, "done": []}
    _sub().select_nothing()                 # r5: a selected lane drew its spline points into the game shots

    def tick():
        state["wait"] += 1
        if state["wait"] < wait_ticks:
            return False
        state["wait"] = 0
        if state["cam"] is not None:
            _sub().destroy_actor(state["cam"])
            state["cam"] = None
        if state["i"] >= len(plan):
            unreal.log("SPI_CAPTURE hrs %s" % state["done"])
            return True
        name, pose = plan[state["i"]]
        state["i"] += 1
        if pose is None:
            _capture(folder, "top", (0.0, 0.0, 60000.0), unreal.Rotator(0.0, -90.0, 0.0), TOP[2], ortho_width=TOP[1])
            state["done"].append("top(exr)")
            return False
        tx, ty, tz, yaw, pitch, dist, fov = pose
        horiz = dist * math.cos(math.radians(-pitch))
        eye = unreal.Vector(tx - horiz * math.cos(math.radians(yaw)), ty - horiz * math.sin(math.radians(yaw)),
                            tz + dist * math.sin(math.radians(-pitch)))
        cam = _sub().spawn_actor_from_class(unreal.CameraActor, eye, unreal.Rotator(0.0, pitch, yaw))
        cc = cam.camera_component
        cc.set_editor_property("constrain_aspect_ratio", False)
        cc.set_field_of_view(fov)
        state["cam"] = cam
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, folder + name + ".png", cam)
        state["done"].append(name)
        return False
    return tick
