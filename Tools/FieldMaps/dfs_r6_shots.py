"""Round shots (run rs.shots("_warm") first as its own request, then rs.shots(tag)) for Field_DesertFelsentor rounds 6+ (villages, scorched city, hills, POIs, cacti) from a GPU throwaway
editor (dfs_editor_nullrhi.sh gpu). HDR scene captures (no eye adaptation in editor captures) -> EXR ->
dfs_tonemap.tonemap -> PNG, under r6/shots/<tag>/. Two distances per site: an overview (o_) and the game camera
(g_: spring arm 70 deg down, FOV 90, 50 m arm). Check VRAM before launching that editor.

    import dfs_r6_shots as rs; rs.shots("r1")
"""
import json
import math
import os

import unreal

import dfs_map_build as db

R6 = db.SAVED + "r6/"


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def gz(x, y):
    return db.gz(x, y)


def capture_hdr(out_dir, name, eye, rot, size, fov=50.0, ortho_width=None):
    rt = unreal.RenderingLibrary.create_render_target2d(world(), size[0], size[1],
                                                       unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), unreal.SceneCapture2D, unreal.Vector(*eye), rot)
    cap.set_actor_location_and_rotation(unreal.Vector(*eye), rot, False, True)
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
        for _ in range(4):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world(), rt, out_dir, name + ".exr")
    finally:
        unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(cap)
    return out_dir + name + ".exr"


def view(out_dir, name, target, yaw, dist, pitch, size=(1600, 900), fov=50.0):
    tx, ty = target
    tz = gz(tx, ty)
    ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ez = tz + math.sin(math.radians(pitch)) * dist
    return capture_hdr(out_dir, name, (ex, ey, ez), unreal.Rotator(0.0, -pitch, yaw), size, fov=fov)


def views():
    data = json.load(open(R6 + "DFS_r6.json"))
    z = data["zones"]
    p = lambda k: (z[k]["x"], z[k]["y"])
    out = [
        # (name, target, yaw, dist, pitch, fov)
        ("o_city", p("Brandstadt"), 150.0, 16000.0, 42.0, 50.0),
        ("o_city_street", (z["Brandstadt"]["x"] - 4000.0, z["Brandstadt"]["y"] - 600.0), 6.0, 6500.0, 22.0, 60.0),
        ("g_city_n", (z["Brandstadt"]["x"] + 3500.0, z["Brandstadt"]["y"]), 0.0, 5000.0, 70.0, 90.0),
        ("g_city_s", (z["Brandstadt"]["x"] - 5500.0, z["Brandstadt"]["y"] - 1500.0), 0.0, 5000.0, 70.0, 90.0),
        ("o_duenendorf", p("Duenendorf"), 230.0, 8000.0, 40.0, 50.0),
        ("g_duenendorf", p("Duenendorf"), 0.0, 5000.0, 70.0, 90.0),
        ("o_oasenweiler", p("Oasenweiler"), 120.0, 8000.0, 40.0, 50.0),
        ("g_oasenweiler", p("Oasenweiler"), 0.0, 5000.0, 70.0, 90.0),
        ("o_westweiler", p("Westweiler"), 30.0, 8000.0, 40.0, 50.0),
        ("g_westweiler", p("Westweiler"), 0.0, 5000.0, 70.0, 90.0),
        ("o_sandhof", p("Sandhof"), 200.0, 6000.0, 40.0, 50.0),
        ("o_hill_ostkuppe", p("Ostkuppe"), 90.0, 14000.0, 25.0, 50.0),
        ("o_hill_schleife", p("Schleifenhuegel"), 45.0, 13000.0, 25.0, 50.0),
        ("o_hill_tor", p("Torhuegel"), 0.0, 12000.0, 25.0, 50.0),
        ("g_post", p("Beobachtungsposten"), 0.0, 5000.0, 70.0, 90.0),
        ("o_feldlager", p("Feldlager"), 240.0, 5000.0, 40.0, 50.0),
        ("o_panzerfriedhof", p("Panzerfriedhof"), 45.0, 6000.0, 40.0, 50.0),
        ("o_friedhof", p("Friedhof"), 300.0, 4000.0, 40.0, 50.0),
        ("o_wrackkolonne", p("Wrackkolonne"), 150.0, 6000.0, 40.0, 50.0),
    ]
    if "Ziegelei" in z:
        out += [("o_ziegelei", p("Ziegelei"), 200.0, 7000.0, 38.0, 50.0), ("g_ziegelei", p("Ziegelei"), 0.0, 5000.0, 70.0, 90.0)]
    if "Suedkamm" in z:
        out += [("o_hill_suedkamm", p("Suedkamm"), 0.0, 12000.0, 25.0, 50.0),
                ("o_hill_oasenkamm", p("Oasenkamm"), 315.0, 11000.0, 25.0, 50.0),
                ("g_funkstation", p("Funkstation"), 0.0, 5000.0, 70.0, 90.0)]
    import dfs_r6_zones as Z
    out += [("g_city_end_s", Z.city_to_world(-8900.0, Z.AVENUE_V), 0.0, 4500.0, 60.0, 70.0),
            ("g_city_end_n", Z.city_to_world(9000.0, Z.AVENUE_V), 180.0, 4500.0, 60.0, 70.0),
            # pass 8 footprint decals: RTS-camera views of single ruins and their plots
            ("c_city_a", Z.city_to_world(-2700.0, -2950.0), Z.CITY["yaw"] + 90.0, 6500.0, 58.0, 45.0),
            ("c_city_b", Z.city_to_world(6200.0, 1100.0), Z.CITY["yaw"] + 200.0, 6500.0, 58.0, 45.0),
            ("c_city_c", Z.city_to_world(-7100.0, 3900.0), Z.CITY["yaw"] + 320.0, 6500.0, 58.0, 45.0)]
    if "Tankstelle" in z:
        out += [("o_tankstelle", p("Tankstelle"), 120.0, 5000.0, 38.0, 50.0)]
    if data.get("groves"):
        gx, gy = data["groves"][0]
        out.append(("o_grove0", (gx, gy), 45.0, 5000.0, 35.0, 50.0))
    return out


def shots(tag, only=None, top=True):
    out_dir = R6 + "shots/%s/" % tag
    os.makedirs(out_dir, exist_ok=True)
    # A fresh GPU editor draws decals as black squares (and smeared shadows) in the captures of its first shot run:
    # throwaway captures inside the same request did NOT help (2026-12-09). Run shots("_warm") as its own request
    # first, let the editor tick, then the real run in a second request.
    unreal.SystemLibrary.execute_console_command(None, "FinishAllShaderCompilation")
    paths = []
    if top and (only is None or "top" in only):
        paths.append(capture_hdr(out_dir, "top", (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (2048, 2048),
                                 ortho_width=70000.0))
    if only and "top_city" in only:
        import dfs_r6_zones as Z
        cx, cy = Z.city_to_world(-700.0, 0.0)
        # image right = city +u, image up = city -v
        paths.append(capture_hdr(out_dir, "top_city", (cx, cy, 30000.0), unreal.Rotator(0.0, -90.0, Z.CITY["yaw"] - 90.0),
                                 (2048, 1152), ortho_width=21500.0))
    for name, t, yaw, dist, pitch, fov in views():
        if only and name not in only:
            continue
        paths.append(view(out_dir, name, t, yaw, dist, pitch, fov=fov))
    print("shots", len(paths))
    return paths
