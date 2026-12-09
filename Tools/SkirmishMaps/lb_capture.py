"""Scene captures of SK_Leitungsbruch for the critique rounds (GPU editor only, run inside lb_editor_server).

    import lb_capture as cap; _defer = cap.shots_deferred("r1")

Writes HDR EXRs to Saved/SkirmishMaps/Leitungsbruch/shots/<tag>/; tonemap them with one shared exposure:
    python lb_tonemap.py <that folder> --ev 1.0
Never saves the map.
"""
import math
import time

import unreal

OUT_ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Leitungsbruch/shots/"

# name -> (target x, y, z, yaw the camera looks along, pitch, distance cm, fov, size)
# x north, y east; yaw 0 = looking north (the south player's view), 180 = the north player's view
VIEWS = {                                             # rev2 (round 1 rebuild) positions
    "rts_south_base": (-26000, 0, 300, 0, -58, 10500, 55, (1600, 900)),   # r7: wide enough to show the fields
    "rts_road_gap_s": (-18300, -4400, 300, 0, -58, 6500, 55, (1600, 900)),
    "rts_flank_gap_s": (-18300, 12500, 300, 0, -58, 6500, 55, (1600, 900)),
    "rts_westwerk_s": (-16000, -18500, 300, 0, -55, 7000, 55, (1600, 900)),
    "rts_westwerk_a_s": (-21000, -16900, 300, 0, -55, 7500, 55, (1600, 900)),   # owner 2026-12-07: Raffinerie
    "rts_westwerk_wide_s": (-18300, -17500, 300, 20, -50, 13000, 55, (1600, 900)),   # both compounds + tracks
    "rts_westwerk_a_n": (21000, -16900, 300, 180, -55, 7500, 55, (1600, 900)),   # north Raffinerie (mirror check)
    "rts_ostwerk_s": (-15500, 18500, 300, 0, -55, 7000, 55, (1600, 900)),
    "rts_kran_s": (-31600, -19000, 1000, 0, -55, 7500, 55, (1600, 900)),
    "rts_base_pipe_s": (-27500, -9300, 300, 0, -58, 6000, 55, (1600, 900)),
    "rts_tanklager_s": (-29500, 15000, 300, 0, -55, 8000, 55, (1600, 900)),
    # owner 2026-12-07: the Ostwerk compounds and the Tanklager depot, both halves
    "rts_ostwerk_a_s": (-21250, 16800, 300, 0, -55, 7500, 55, (1600, 900)),     # Destillation
    "rts_ostwerk_wide_s": (-18500, 17400, 300, 20, -50, 12000, 55, (1600, 900)),   # both compounds + spurs
    "rts_ostwerk_b_n": (15750, 17800, 300, 180, -55, 7500, 55, (1600, 900)),     # north Pumpstation (mirror check)
    "rts_tanklager_c_s": (-30350, 13550, 300, 0, -55, 6500, 55, (1600, 900)),   # depot
    "rts_tanklager_c_n": (30350, 13550, 300, 180, -55, 6500, 55, (1600, 900)),  # north depot
    "rts_rich_s": (-21000, 7500, 300, 0, -58, 6500, 55, (1600, 900)),
    "rts_feeder_mid_s": (-11000, 7500, 300, 0, -58, 7000, 55, (1600, 900)),
    "rts_hufeisen": (0, -10500, 300, 0, -55, 9500, 55, (1600, 900)),
    "rts_funk_hill": (0, 2000, 900, 0, -55, 7000, 55, (1600, 900)),
    "rts_pumpwerk": (0, 15500, 300, 0, -55, 9000, 55, (1600, 900)),
    "rts_junk_s": (-21000, -12500, 300, 0, -58, 5500, 55, (1600, 900)),
    "rts_north_base": (26000, -500, 300, 180, -58, 10500, 55, (1600, 900)),
    # round 3: the new Westwerk gap, the Kran gate and the 37 mm bunker had no gameplay-camera view
    "rts_west_gap_s": (-18300, -21500, 300, 0, -58, 6500, 55, (1600, 900)),
    "rts_kran_gate_s": (-30600, -9300, 300, 0, -58, 6000, 55, (1600, 900)),
    "rts_bunker_s": (-21000, -20000, 300, 0, -58, 6000, 55, (1600, 900)),
    "hero_from_south": (-4000, 0, 300, 0, -32, 62000, 60, (1920, 1080)),
    "hero_from_east": (0, 4000, 300, -90, -38, 52000, 60, (1920, 1080)),
}
TOP = ("top_down", 52000.0, (1600, 2400))   # ortho width (E-W cm), size (north up)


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
    unreal.log("LB_CAPTURE wrote %d files to %s" % (len(files), folder))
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
