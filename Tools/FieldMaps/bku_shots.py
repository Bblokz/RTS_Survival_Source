"""Look shots of Field_BerlinKanal for the polish rounds (run inside the bku_editor_server.py throwaway editor).

    import bku_shots as sh; sh.shots("r0")        # writes Saved/FieldMaps/BerlinKanal/polish/r0/*.exr
    python Source/Tools/FieldMaps/bku_tonemap.py r0   # (outside Unreal) exposes + tonemaps them into PNGs

Same camera set every round so rounds compare: a top-down overview plus six RTS-angle views of the key places.
Editor scene captures get no eye adaptation, so the capture is linear HDR (SCS_FINAL_COLOR_HDR) and the exposure is done
offline (the Desert session's method, dfs_shots / dfs_tonemap). Two capture passes per view, the first only warms the
texture streamer.
"""
import math
import os

import unreal

import bku_map_build as bb

POLISH = bb.SAVED + "polish/"


def _world():
    return bb.W.world()


def capture_hdr(folder, name, eye, rot, size, ortho_width=None, fov=50.0):
    rt = unreal.RenderingLibrary.create_render_target2d(_world(), size[0], size[1],
                                                       unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = bb.actors_sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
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
        unreal.RenderingLibrary.export_render_target(_world(), rt, folder, name + ".exr")
    finally:
        bb.actors_sub().destroy_actor(cap)
    return folder + name + ".exr"


def _rts(folder, name, target, yaw, dist, pitch=55.0, size=(1600, 900), fov=50.0):
    tx, ty = target
    tz = bb.gz(tx, ty)
    ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ez = tz + math.sin(math.radians(pitch)) * dist
    return capture_hdr(folder, name, (ex, ey, ez), unreal.Rotator(0.0, -pitch, yaw), size, fov=fov)


def views():
    """(name, kind, args): fixed for every round."""
    bridge = bb.L()["dams"]["road_bridge"]["centre"]
    return [
        ("top", "top", None),
        ("bridge", "rts", ((bridge[0] - 1500.0, bridge[1] + 500.0), 20.0, 8500.0)),
        ("quay_ambush", "rts", ((bb.xy("amb_quay")[0] + 2500.0, bb.xy("amb_quay")[1] + 500.0), 0.0, 8500.0)),
        ("entry_yard", "rts", ((bb.xy("director")[0] - 2000.0, bb.xy("director")[1] + 3000.0), 160.0, 9500.0)),
        ("flak_battery", "rts", ((bb.xy("battery_dest")[0] + 2000.0, bb.xy("battery_dest")[1] + 1500.0), 210.0, 9500.0)),
        ("warehouse_road", "rts", ((bb.xy("amb_warehouse")[0] - 1000.0, bb.xy("amb_warehouse")[1] + 2000.0), 120.0, 8500.0)),
        ("player_start", "rts", ((bb.xy("hq")[0] + 1500.0, bb.xy("hq")[1] + 1500.0), 30.0, 9000.0)),
    ]


def shots(tag, warm=True):
    folder = POLISH + tag + "/"
    os.makedirs(folder, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(_world(), "r.Streaming.PoolSize 1500")
    out = []
    for pass_no in ((0, 1) if warm else (1,)):
        for name, kind, args in views():
            if kind == "top":
                path = capture_hdr(folder, name, (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (2048, 2048),
                                   ortho_width=72000.0)
            else:
                path = _rts(folder, name, *args)
            if pass_no == 1:
                out.append(path)
    bb.log("shots %s" % out)
    return out


# ---- polish round 2+: the Ger_Berlin reference method (Saved/Berlin/cmd_shot.py) ----------------------------------------
# A CameraActor + AutomationLibrary.take_high_res_screenshot renders through the full viewport renderer: real shadows
# (virtual shadow maps), the sun light function, the real tonemapper and post process (critique_r1 #1). Deferred: the
# server calls the returned function every tick until it returns True.
EXTRA_VIEWS = ("exit_bend", "lock", "rail_bridge", "hill_crest", "quay_flak", "tram_depot")


def views_all():
    v = views()
    c = bb.L()["dams"]
    road = [tuple(p) for p in bb.W.path("main_road")["points"]]
    v += [
        ("exit_bend", "rts", ((road[-4][0] - 800.0, road[-4][1] + 2500.0), 140.0, 9500.0)),
        ("lock", "rts", ((c["weir"]["centre"][0] - 1500.0, c["weir"]["centre"][1]), 0.0, 8000.0)),
        ("rail_bridge", "rts", ((c["rail_bridge"]["centre"][0] - 1500.0, c["rail_bridge"]["centre"][1] + 1000.0), 10.0, 8500.0)),
        ("hill_crest", "rts", ((15500.0, 13000.0), 250.0, 10500.0)),
        ("quay_flak", "rts", ((bb.xy("amb_quay")[0] - 900.0, bb.xy("amb_quay")[1] - 1000.0), 15.0, 7000.0)),
        ("tram_depot", "rts", ((bb.L()["depot"]["centre"][0], bb.L()["depot"]["centre"][1]) if "depot" in bb.L()
                               else (bb.xy("hq")[0] - 3500.0, bb.xy("hq")[1] - 2500.0), 60.0, 11000.0)),
        ("yard_train", "rts", ((31000.0, -27600.0), 160.0, 9500.0)),
        ("bridgehead_n", "rts", ((c["road_bridge"]["centre"][0] + 3600.0, c["road_bridge"]["centre"][1] - 1500.0), 160.0, 9000.0)),
        ("bridgehead_s", "rts", ((c["road_bridge"]["centre"][0] - 3500.0, c["road_bridge"]["centre"][1] + 1500.0), 340.0, 9000.0)),
        ("hill_crown", "rts", (tuple(bb.xy("slot_2")), 230.0, 9000.0)),
        ("battery_pits", "rts", (tuple(bb.xy("battery_dest")), 200.0, 9000.0)),
        ("amb_bend", "rts", (tuple(bb.xy("amb_bend")), 120.0, 9000.0)),
        ("amb_bridgehead", "rts", (tuple(bb.xy("amb_bridgehead")), 20.0, 9000.0)),
        ("amb_weir", "rts", (tuple(bb.xy("amb_weir")), 0.0, 9000.0)),
    ]
    return v


GAME_ARM, GAME_PITCH, GAME_FOV = 5000.0, 65.0, 60.0    # the gameplay camera's max zoom is a 52 m arm (DefaultGame.ini)


def _pose(kind, args, game=False):
    if kind == "top":
        return (0.0, 0.0, 60000.0), (0.0, -90.0, 0.0)
    (tx, ty), yaw, dist = args
    pitch = 55.0
    if game:
        dist, pitch = GAME_ARM, GAME_PITCH
    tz = bb.gz(tx, ty)
    ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
    ez = tz + math.sin(math.radians(pitch)) * dist
    return (ex, ey, ez), (0.0, -pitch, yaw)


def shots_hrs(tag, wait_ticks=120, game=False):
    """far set (game=False): the round-0/1 camera poses (85-110 m out, more than the game shows); game set: the same
    targets from the gameplay camera's max zoom (50 m arm), where the sun's 70 m shadow range applies, saved as g_<name>."""
    folder = POLISH + tag + "/"
    os.makedirs(folder, exist_ok=True)
    plan = [v for v in views_all() if not (game and v[1] == "top")]
    state = {"i": 0, "wait": 0, "cam": None, "done": []}

    def tick():
        state["wait"] += 1
        if state["wait"] < wait_ticks:
            return False
        state["wait"] = 0
        if state["cam"] is not None:
            bb.actors_sub().destroy_actor(state["cam"])
            state["cam"] = None
        if state["i"] >= len(plan):
            bb.log("hrs shots %s" % state["done"])
            return True
        name, kind, args = plan[state["i"]]
        state["i"] += 1
        if kind == "top":
            # the ortho HighResShot came out oblique in round 2: the top is a scene capture (EXR), tonemapped offline
            capture_hdr(folder, "top", (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (2048, 2048),
                        ortho_width=72000.0)
            state["done"].append("top(exr)")
            return False
        loc, (roll, pitch, yaw) = _pose(kind, args, game)
        cam = bb.actors_sub().spawn_actor_from_class(unreal.CameraActor, unreal.Vector(*loc),
                                                     unreal.Rotator(roll, pitch, yaw))
        cc = cam.camera_component
        cc.set_editor_property("constrain_aspect_ratio", False)
        if kind == "top":
            cc.set_editor_property("projection_mode", unreal.CameraProjectionMode.ORTHOGRAPHIC)
            cc.set_editor_property("ortho_width", 72000.0)
            cc.set_editor_property("ortho_far_clip_plane", 200000.0)
            size = (2048, 2048)
        else:
            cc.set_field_of_view(GAME_FOV if game else 50.0)
            size = (1600, 900)
        state["cam"] = cam
        unreal.AutomationLibrary.take_high_res_screenshot(size[0], size[1], folder + ("g_" if game else "") + name + ".png",
                                                          cam)
        state["done"].append(name)
        return False

    return tick
