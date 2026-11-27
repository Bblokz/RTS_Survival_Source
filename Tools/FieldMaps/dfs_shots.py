"""Look shots of Field_DesertFelsentor from the throwaway build editor (dfs_editor_server.py).

    import dfs_shots as sh; sh.diagnose(); sh.sweep(); sh.shots(bias)

Why the first captures were near black: a one-shot SceneCapture2D gets no eye adaptation, so it renders at the
default exposure under the map's physical sun (Ger_FirstMission's 6 lux). Fix the capture, not the map: manual
exposure (no physical camera), a bias picked by a sweep that brings the top view's mean luminance to ~105, texture
streaming off during the capture (scene-capture-texture-streaming), shaders finished first.
"""
import json
import math

import unreal

import dfs_map_build as db

OUT = db.SAVED + "shots/"


def _world():
    return db.W.world()


def _cmd(c):
    unreal.SystemLibrary.execute_console_command(_world(), c)


def _capture(name, eye, rot, size, bias, ortho_width=None, fov=50.0):
    rt = unreal.RenderingLibrary.create_render_target2d(_world(), size[0], size[1],
                                                       unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cap = db.actors_sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
    comp = cap.capture_component2d
    if ortho_width:
        comp.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
        comp.set_editor_property("ortho_width", ortho_width)
    else:
        comp.set_editor_property("fov_angle", fov)
    comp.set_editor_property("texture_target", rt)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.set_editor_property("capture_every_frame", False)
    pp = comp.get_editor_property("post_process_settings")
    pp.set_editor_property("override_auto_exposure_method", True)
    pp.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    pp.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
    pp.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
    pp.set_editor_property("override_auto_exposure_bias", True)
    pp.set_editor_property("auto_exposure_bias", float(bias))
    comp.set_editor_property("post_process_settings", pp)
    comp.set_editor_property("post_process_blend_weight", 1.0)
    # texture streaming stays on (VRAM is shared with the owner's editor); a first pass of each view is taken in an
    # earlier request so the streamer has ticks to load the mips the second pass needs
    try:
        for _ in range(3):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(_world(), rt, OUT, name + ".png")
    finally:
        db.actors_sub().destroy_actor(cap)
    return OUT + name + ".png"


def capture_hdr(name, eye, rot, size, ortho_width=None, fov=50.0):
    """Linear scene colour (SCS_FINAL_COLOR_HDR, RGBA16F) exported as EXR; dfs_tonemap.py exposes + tonemaps it.
    Editor captures get no eye adaptation (Ger_FirstMission itself captures near black this way), so the exposure is
    done outside: geometric-mean auto exposure with FirstMission's -0.5 EV bias."""
    rt = unreal.RenderingLibrary.create_render_target2d(_world(), size[0], size[1],
                                                       unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = db.actors_sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
    comp = cap.capture_component2d
    if ortho_width:
        comp.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
        comp.set_editor_property("ortho_width", ortho_width)
    else:
        comp.set_editor_property("fov_angle", fov)
    comp.set_editor_property("texture_target", rt)
    comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_HDR)
    comp.set_editor_property("capture_every_frame", False)
    try:
        for _ in range(3):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(_world(), rt, OUT, name + ".exr")
    finally:
        db.actors_sub().destroy_actor(cap)
    return OUT + name + ".exr"


def top(name, bias, size=2048):
    return _capture(name, (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (size, size), bias, ortho_width=70000.0)


def top_hdr(name, size=2048):
    return capture_hdr(name, (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (size, size), ortho_width=70000.0)


def sweep(biases=(-2.0, 0.0, 2.0, 4.0, 6.0, 8.0, 10.0)):
    out = []
    for b in biases:
        out.append(top("sweep_%+.0f" % b, b, size=384))
    return out


def diagnose():
    """What lights the map: sun, sky, fog, post volumes, and whether the landscape material is valid."""
    rep = {}
    for a in db.W.all_actors():
        n = a.get_class().get_name()
        if n == "DirectionalLight":
            c = a.light_component
            rep["sun"] = [c.get_editor_property("intensity"), str(c.get_editor_property("light_color")),
                          str(a.get_actor_rotation()), c.get_editor_property("use_temperature"), c.get_editor_property("temperature")]
        elif n == "SkyLight":
            c = a.light_component
            cube = c.get_editor_property("cubemap")
            rep["sky"] = [c.get_editor_property("intensity"), cube.get_name() if cube else None,
                          str(c.get_editor_property("source_type"))]
        elif n == "PostProcessVolume":
            st = a.settings
            rep.setdefault("post", []).append([a.get_editor_property("unbound"),
                                               str(st.get_editor_property("auto_exposure_method")),
                                               st.get_editor_property("override_auto_exposure_method"),
                                               st.get_editor_property("auto_exposure_min_brightness"),
                                               st.get_editor_property("auto_exposure_max_brightness")])
        elif isinstance(a, unreal.Landscape):
            m = a.get_editor_property("landscape_material")
            rep["landscape"] = m.get_path_name() if m else None
    db.log("diagnose %s" % json.dumps(rep))
    return rep


# RTS-style views: camera high and behind, pitched down ~55 deg (the game camera arm sits near -70 at max zoom)
def _rts(name, target, yaw, dist, pitch, bias=None, size=(1920, 1080), fov=50.0):
    tx, ty = target
    tz = db.gz(tx, ty)
    ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ez = tz + math.sin(math.radians(pitch)) * dist
    if bias is None:
        return capture_hdr(name, (ex, ey, ez), unreal.Rotator(0.0, -pitch, yaw), size, fov=fov)
    return _capture(name, (ex, ey, ez), unreal.Rotator(0.0, -pitch, yaw), size, bias, fov=fov)


def shots(bias=None):
    paths = [top_hdr("final_top") if bias is None else top("final_top", bias)]
    c = db.xy("amb_zone_canyon")
    paths.append(_rts("final_canyon", (c[0] - 1500, c[1] - 300), 20.0, 9000.0, 55.0, bias))
    s = db.xy("stop")
    paths.append(_rts("final_checkpoint", s, 60.0, 7500.0, 55.0, bias))
    h = db.xy("hq")
    paths.append(_rts("final_player_start", (h[0] + 1500, h[1] - 2500), 0.0, 9000.0, 55.0, bias))
    e = db.xy("conv_entry")
    paths.append(_rts("final_road_entry", (e[0] - 4500, e[1] + 2500), 200.0, 9000.0, 55.0, bias))
    db.log("shots %s" % paths)
    return paths


def _cut(fid):
    f = next(x for x in db.spec()["features"] if x["id"] == fid)
    line = f.get("path") or f.get("ends")
    (ax, ay), (bx, by) = line[0], line[-1]
    return ((ax + bx) / 2.0, (ay + by) / 2.0), math.degrees(math.atan2(by - ay, bx - ax))


def extra_r3():
    """Shots the r2 review asked for (added from r3 on): road exit + horizon, lake bed, both side gaps, pipeline."""
    out = []
    road = next(p for p in db.spec()["paths"] if p["id"] == "main_road")["points"]
    (ax, ay), (bx, by) = road[-2], road[-1]
    yaw = math.degrees(math.atan2(by - ay, bx - ax))
    out.append(_rts("final_road_exit", (bx, by), yaw, 7000.0, 14.0))
    lr = next(r for r in db.spec()["regions"] if r["id"] == "dry_lake")["blob"]
    lake, rad = lr["at"], lr["r"]
    # final: rim, road and bed in one frame: aim at the east rim, looking west from beyond the road
    out.append(_rts("final_lake_bed", (lake[0], lake[1] + rad * 0.85), 270.0, 11000.0, 45.0))
    for fid in ("pass_east", "slot_goat"):
        c, yaw = _cut(fid)
        out.append(_rts("final_" + fid, c, yaw + 30.0, 7500.0, 50.0))
    out.append(_rts("final_pipeline", (10800.0, 7000.0), 150.0, 7500.0, 45.0))
    return out


def polish(tag):
    """The polish-round shot set (same cameras every round) into Saved/FieldMaps/DesertFelsentor/polish/<tag>/."""
    global OUT
    OUT = db.SAVED + "polish/" + tag + "/"
    try:
        paths = shots()
        lx, ly = db.xy("ambush_lake")
        paths.append(_rts("final_lake_shore", (lx, ly - 1500), 120.0, 9000.0, 55.0))
        # the map edge and horizon: from inside the NE corner looking out, low pitch
        paths.append(_rts("final_edge", (33000.0, 28000.0), 45.0, 9000.0, 12.0))
        paths += extra_r3()
        return paths
    finally:
        OUT = db.SAVED + "shots/"
