"""Polish-round shot set for Field_OreViadukt (build editor), the same cameras every round.

    import ovk_shots as sh; sh.shots("r0")          -> Saved/FieldMaps/OreViadukt/polish/r0/*.exr
    python Source/Tools/FieldMaps/ovk_shots.py r0    -> tonemaps the EXRs to PNG + a contact sheet (system python)

Editor scene captures get no eye adaptation and come out near black (Desert session, memory desert-convoy-map-c), so
the shots are linear HDR (SCS_FINAL_COLOR_HDR, RGBA16F) and the exposure is applied afterwards like a game camera
(dfs_tonemap: geometric-mean auto exposure, ACES fit, sRGB). RTS views: the default game camera looks roughly NNW and
pitches ~55 deg down from about 90 m away.
"""
import math
import os
import sys

POLISH = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/OreViadukt/polish/"

# name, target (x, y) feature id or point, yaw (deg, 0 = looking north), distance cm, pitch deg
VIEWS = [
    ("viaduct", "viaduct_centre", -20.0, 9000.0, 55.0),
    ("depot_stop", "convoy_stop", -20.0, 8000.0, 55.0),
    ("rim_road", "az_rim", -20.0, 9000.0, 55.0),
    ("trestle_bend", "az_bend", -20.0, 9000.0, 55.0),
    ("shaft7_ford", "branch_dest", -20.0, 9500.0, 55.0),
    ("player_start", "hq", -20.0, 9000.0, 55.0),
    ("entry_west", "convoy_entry_in", -20.0, 9000.0, 55.0),
]

# from round 2: oblique views (35 deg) of the ambush landforms and POIs, so relief and props can be judged
OBLIQUE = [
    ("obl_abutment", "b1_abutment", -20.0, 7000.0, 35.0),
    ("obl_rimwoods", "b2_rimwoods", -20.0, 7000.0, 35.0),
    ("obl_heap", "b3_heap", -20.0, 7000.0, 35.0),
    ("obl_crag", "b5_crag", -20.0, 7000.0, 35.0),
    ("obl_ford", "ford_centre", -20.0, 8000.0, 35.0),
    ("obl_trestle", "trestle_centre", -20.0, 8000.0, 35.0),
    ("obl_depot", "depot_yard", -20.0, 6500.0, 35.0),
]

# round 4 (2026-12-08): the expansion sites (ovk_r4_data.SITES), an RTS view and an oblique each
R4_VIEWS = [("r4_%s%s" % (sid, sfx), "site_" + sid, -20.0, dist, pitch)
            for sid, d in (("A", 1.0), ("B", 1.0), ("C", 1.0), ("D", 1.0), ("E", 0.75))
            for sfx, dist, pitch in (("", 9000.0 * d, 55.0), ("_obl", 7500.0 * d, 32.0))]

# close looks at the round-4 POIs and the footpath ends (target given as a world xy)
R4_CLOSE = [("r4c_%s" % n, xy, -20.0, 3600.0, 40.0) for n, xy in (
    ("B_lookout", ("polar", "B", 112.0, 3800.0)), ("C_heap", ("polar", "C", 92.0, 3050.0)),
    ("D_shed", ("polar", "D", 5.0, 2350.0)), ("E_chute", ("polar", "E", 180.0, 700.0)),
    ("Luchs", (20000.0, 28500.0)), ("StuG", (14900.0, 4000.0)), ("Wespe", (22500.0, -6600.0)))]


def _target(ob, key):
    if isinstance(key, tuple):
        if key[0] == "polar":
            import ovk_r4_data as R
            return R.polar(*key[1:])
        return key
    if key.startswith("site_"):
        import ovk_r4_data as R
        return R.SITES[key[5:]]["c"]
    if key == "viaduct_centre":
        c = ob.CROSSINGS["viaduct"]["centre_cm"]
        return c[0], c[1]
    if key == "trestle_centre":
        c = ob.CROSSINGS["trestle"]["centre_cm"]
        return c[0], c[1]
    if key == "ford_centre":
        return tuple(ob.L()["gorge"]["ford_centre"])
    if key == "depot_yard":
        return tuple(ob.W.region("depot_yard")["centre"])
    if key == "convoy_entry_in":
        e = ob.xy("convoy_entry")
        return e[0] + 2500.0, e[1] + 6000.0
    return tuple(ob.xy(key))


def _capture_hdr(ob, out_dir, name, eye, rot, size, ortho_width=None, fov=50.0):
    import unreal
    world = ob.W.world()
    rt = unreal.RenderingLibrary.create_render_target2d(world, size[0], size[1], unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = ob.actors_sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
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
        unreal.RenderingLibrary.export_render_target(world, rt, out_dir, name + ".exr")
    finally:
        ob.actors_sub().destroy_actor(cap)
    return out_dir + name + ".exr"


def shots(tag, oblique=True, r4=False, only_r4=False):
    import unreal
    import ovk_map_build as ob
    out_dir = POLISH + tag + "/"
    os.makedirs(out_dir, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(ob.W.world(), "r.Streaming.FullyLoadUsedTextures")
    paths = [_capture_hdr(ob, out_dir, "top", (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (2048, 2048),
                          ortho_width=66000.0)]
    views = [] if only_r4 else VIEWS + (OBLIQUE if oblique else [])
    for name, key, yaw, dist, pitch in views + (R4_VIEWS + R4_CLOSE if r4 or only_r4 else []):
        tx, ty = _target(ob, key)
        tz = ob.ground_or_deck(tx, ty)
        ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
        ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
        ez = tz + math.sin(math.radians(pitch)) * dist
        paths.append(_capture_hdr(ob, out_dir, name, (ex, ey, ez), unreal.Rotator(0.0, -pitch, yaw), (1920, 1080)))
    ob.log("shots %s: %d" % (tag, len(paths)))
    return paths


def tonemap_tag(tag):
    """System python: EXR -> PNG with game-camera-like exposure, plus a contact sheet."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import dfs_tonemap
    from PIL import Image, ImageDraw
    d = POLISH + tag + "/"
    names = ["top"] + [v[0] for v in VIEWS] + [v[0] for v in OBLIQUE] + [v[0] for v in R4_VIEWS] + [v[0] for v in R4_CLOSE]
    pngs = []
    for n in names:
        if os.path.exists(d + n + ".exr"):
            pngs.append(dfs_tonemap.tonemap(d + n + ".exr")[0])
    tiles = []
    for p in pngs:
        im = Image.open(p).convert("RGB")
        im.thumbnail((960, 960))
        tiles.append((os.path.basename(p)[:-4], im))
    W_, H_ = 960, 560
    sheet = Image.new("RGB", (W_ * 4, H_ * 2 + 40), (20, 18, 16))
    dr = ImageDraw.Draw(sheet)
    dr.text((10, 10), "Field_OreViadukt polish %s" % tag, fill=(240, 230, 210))
    for i, (n, im) in enumerate(tiles[:8]):
        x, y = (i % 4) * W_, 40 + (i // 4) * H_
        sheet.paste(im, (x, y))
        dr.text((x + 6, y + 6), n, fill=(255, 220, 120))
    sheet.save(d + "sheet_%s.png" % tag)
    if len(tiles) > 8:
        sheet2 = Image.new("RGB", (W_ * 4, H_ * 2 + 40), (20, 18, 16))
        dr2 = ImageDraw.Draw(sheet2)
        dr2.text((10, 10), "Field_OreViadukt polish %s oblique" % tag, fill=(240, 230, 210))
        for i, (n, im) in enumerate(tiles[8:16]):
            x, y = (i % 4) * W_, 40 + (i // 4) * H_
            sheet2.paste(im, (x, y))
            dr2.text((x + 6, y + 6), n, fill=(255, 220, 120))
        sheet2.save(d + "sheet_%s_oblique.png" % tag)
    r4_tiles = [(n, im) for n, im in tiles if n.startswith("r4_")]
    if r4_tiles:
        sheet3 = Image.new("RGB", (W_ * 4, H_ * 3 + 40), (20, 18, 16))
        dr3 = ImageDraw.Draw(sheet3)
        dr3.text((10, 10), "Field_OreViadukt round 4 sites %s" % tag, fill=(240, 230, 210))
        for i, (n, im) in enumerate(r4_tiles[:12]):
            x, y = (i % 4) * W_, 40 + (i // 4) * H_
            sheet3.paste(im, (x, y))
            dr3.text((x + 6, y + 6), n, fill=(255, 220, 120))
        sheet3.save(d + "sheet_%s_sites.png" % tag)
    return pngs


if __name__ == "__main__":
    for t in sys.argv[1:]:
        print(tonemap_tag(t))
