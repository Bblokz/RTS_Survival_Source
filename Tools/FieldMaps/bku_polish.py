"""Apply a polish round to Field_BerlinKanal in the build editor (bku_editor_server.py).

    import bku_polish as bp; bp.step_post(); bp.apply(1)

step_post: Ger_Berlin's look (probe_ger_berlin.json): no sky atmosphere and no fog, histogram auto exposure clamped
0.7..1.0 with speed-up 3, vignette 0.5, bloom 1, AO 0.5, saturation 0.86, white 6900 K; the sun at 6500 K with the
Berlin smoke-pall light function.
apply(n): Saved/FieldMaps/BerlinKanal/polish/BKU_polish_r<n>.json (bku_polish_gen.py): decals, actors and the special
scenes, all labelled BKU_P<n>_ so a round clears and redoes only its own part.
"""
import json
import math

import unreal

import bku_map_build as bb

LF = "/Game/RTS_Survival/Materials/Sky/M_LF_BerlinSmokePall"
FLAK88 = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Ger_TW_Flak88.Ger_TW_Flak88_C"
FLAK88_CREW = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Ger_SquadTW_Flak88.Ger_SquadTW_Flak88_C"


def log(t):
    bb.log("polish " + str(t))


def step_post():
    bb.W.require_map()
    rep = []
    for a in bb.W.all_actors():
        n = a.get_class().get_name()
        if n in ("SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud"):
            bb.actors_sub().destroy_actor(a)
            rep.append(n + " removed")
        elif n == "DirectionalLight":
            c = a.light_component
            c.set_editor_property("use_temperature", True)
            c.set_editor_property("temperature", 6500.0)
            c.set_light_color(unreal.LinearColor(0.97, 0.976, 1.0, 1.0))
            mat = unreal.load_asset(LF)
            if mat is not None:
                c.set_light_function_material(mat)
                c.set_light_function_fade_distance(150000.0)
                c.set_editor_property("disabled_brightness", 1.0)
                rep.append("sun light function")
        elif n == "PostProcessVolume":
            s = a.settings
            vals = {"auto_exposure_min_brightness": 0.7, "auto_exposure_max_brightness": 1.0,
                    "auto_exposure_speed_up": 3.0, "vignette_intensity": 0.5, "bloom_intensity": 1.0,
                    "ambient_occlusion_intensity": 0.5, "white_temp": 6900.0}
            for k, v in vals.items():
                s.set_editor_property("override_" + k, True)
                s.set_editor_property(k, v)
            s.set_editor_property("override_color_saturation", True)
            s.set_editor_property("color_saturation", unreal.Vector4(0.86, 0.86, 0.86, 1.0))
            s.set_editor_property("override_scene_color_tint", True)
            s.set_editor_property("scene_color_tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
            a.set_editor_property("settings", s)
            a.set_editor_property("unbound", True)
            rep.append("post")
    log("post %s" % rep)


def _decal(e, prefix, i, mats):
    m = mats.get(e["mat"])
    if m is None:
        m = mats[e["mat"]] = unreal.load_asset(e["mat"])
    if m is None:
        return False
    a = bb.actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0),
                                               unreal.Rotator(0.0, -90.0, e["yaw"]))
    c = a.decal
    c.set_decal_material(m)
    c.set_editor_property("decal_size", unreal.Vector(e.get("depth", 160.0), e["half"], e["half"]))
    c.set_editor_property("sort_order", e.get("sort", 1))
    c.set_fade_screen_size(0.003)
    if "color" in e:
        r, g, b, al = e["color"]
        c.set_editor_property("decal_color", unreal.LinearColor(r, g, b, al))
    a.set_actor_label("%sDecal_%s_%04d" % (prefix, e["kind"], i))
    a.set_folder_path(bb.FOLDER + "Polish/Decals/" + e["kind"].split("_")[0])
    return True


def _actor(e, prefix, classes):
    if "bp" in e:
        bp = e["bp"]
        if bp not in classes:
            classes[bp] = unreal.EditorAssetLibrary.load_blueprint_class(bp) \
                if unreal.EditorAssetLibrary.does_asset_exist(bp) else None
        if classes[bp] is None:
            return False
        a = bb.actors_sub().spawn_actor_from_class(classes[bp], unreal.Vector(e["x"], e["y"], e["z"]),
                                                   unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"]))
    else:
        a = bb.spawn_mesh(e["mesh"], "tmp", e["x"], e["y"], e["z"], e["yaw"], "Polish", collision=e.get("collision", True))
    s = e.get("scale", 1.0)
    if s != 1.0:
        a.set_actor_scale3d(unreal.Vector(s, s, s))
    if e.get("clear_of"):
        _push_clear_of_actor(a, prefix + e["clear_of"])
    if e.get("clear_of_line"):
        _push_clear_of_line(a, next(p for p in bb.L()["paths"] if p["id"] == e["clear_of_line"])["points"], 650.0)
    a.set_actor_label(prefix + e["label"])
    a.set_folder_path(bb.FOLDER + "Polish/" + e["folder"])
    return True


def _box2d(actor, pad=0.0):
    o, ext = actor.get_actor_bounds(False)
    return (o.x - ext.x - pad, o.x + ext.x + pad, o.y - ext.y - pad, o.y + ext.y + pad), o


def _push_clear_of_actor(actor, other_label):
    """Move `actor` straight away from the other actor's centre until their 2D bounds no longer overlap (max 8 m)."""
    other = bb.W.by_label().get(other_label)
    if other is None:
        return
    (ax0, ax1, ay0, ay1), ao = _box2d(other, 40.0)
    for _ in range(40):
        (bx0, bx1, by0, by1), bo = _box2d(actor)
        if bx1 < ax0 or bx0 > ax1 or by1 < ay0 or by0 > ay1:
            return
        dx, dy = bo.x - ao.x, bo.y - ao.y
        n = math.hypot(dx, dy) or 1.0
        loc = actor.get_actor_location()
        actor.set_actor_location(unreal.Vector(loc.x + dx / n * 20.0, loc.y + dy / n * 20.0,
                                               bb.gz(loc.x + dx / n * 20.0, loc.y + dy / n * 20.0)), False, False)


def _push_clear_of_line(actor, line, clear):
    """Move `actor` away from a road centre line until every corner of its 2D bounds is `clear` cm off it."""
    for _ in range(40):
        (x0, x1, y0, y1), o = _box2d(actor)
        dmin = min(bb.W.dist_polyline(px, py, line) for px, py in ((x0, y0), (x0, y1), (x1, y0), (x1, y1), (o.x, o.y)))
        if dmin >= clear:
            return
        # step along the gradient of the distance at the centre
        d0 = bb.W.dist_polyline(o.x, o.y, line)
        gx = bb.W.dist_polyline(o.x + 50.0, o.y, line) - d0
        gy = bb.W.dist_polyline(o.x, o.y + 50.0, line) - d0
        n = math.hypot(gx, gy) or 1.0
        loc = actor.get_actor_location()
        actor.set_actor_location(unreal.Vector(loc.x + gx / n * 25.0, loc.y + gy / n * 25.0,
                                               bb.gz(loc.x + gx / n * 25.0, loc.y + gy / n * 25.0)), False, False)


def _line_point(line, x_target):
    """Point and unit direction on the rail line where it passes x = x_target."""
    for a, b in zip(line[:-1], line[1:]):
        if min(a[0], b[0]) <= x_target <= max(a[0], b[0]) and a[0] != b[0]:
            t = (x_target - a[0]) / (b[0] - a[0])
            p = (a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]))
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            return p, ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    raise RuntimeError("x %.0f not on the rail line" % x_target)


def _mesh_len(mesh):
    box = mesh.get_bounding_box()
    sx, sy = box.max.x - box.min.x, box.max.y - box.min.y
    return (sx, True) if sx >= sy else (sy, False), box


def _train(sp, prefix, wreck=False):
    line = sp["line"]
    placed = []
    if wreck:
        p, d = _line_point(line, sp["at_x"])
    else:
        p, d = _line_point(line, sp["start_x"])
    n = (-d[1], d[0])
    cursor = 0.0
    for k, car in enumerate(sp["cars"]):
        mesh = unreal.load_asset(sp["root"] + car)
        if mesh is None:
            continue
        (length, along_x), box = _mesh_len(mesh)
        cx_, cy_ = (box.max.x + box.min.x) / 2.0, (box.max.y + box.min.y) / 2.0
        mid = cursor + length / 2.0
        if wreck:
            side = sp["side_cm"] * (1 if k == 0 else -1.4)
            x = p[0] + d[0] * (mid - 1500.0) + n[0] * side
            y = p[1] + d[1] * (mid - 1500.0) + n[1] * side
            yaw = math.degrees(math.atan2(d[1], d[0])) + (0.0 if along_x else -90.0) + (18.0 if k == 0 else -24.0)
            roll = 0.0 if k == 0 else 78.0
            pitch = 4.0 if k == 0 else 0.0
        else:
            x = p[0] + d[0] * mid
            y = p[1] + d[1] * mid
            yaw = math.degrees(math.atan2(d[1], d[0])) + (0.0 if along_x else -90.0)
            roll, pitch = 0.0, 0.0
        rad = math.radians(yaw)
        ox = cx_ * math.cos(rad) - cy_ * math.sin(rad)
        oy = cx_ * math.sin(rad) + cy_ * math.cos(rad)
        z = bb.gz(x, y) - box.min.z + (20.0 if not wreck else (-40.0 if k == 0 else 120.0))
        a = bb.actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x - ox, y - oy, z),
                                                   unreal.Rotator(roll, pitch, yaw))
        a.static_mesh_component.set_static_mesh(mesh)
        a.static_mesh_component.set_mobility(unreal.ComponentMobility.STATIC)
        a.set_actor_label("%s%s_%d" % (prefix, sp["label"], k))
        a.set_folder_path(bb.FOLDER + "Polish/POI/" + sp["label"])
        placed.append("%s %.0f cm" % (car, length))
        cursor += length + (60.0 if not wreck else 900.0)
    return placed


def _rails(sp, prefix):
    """Short tram-rail stubs into the depot sheds: the freight line's track panels, no collision."""
    mesh = unreal.load_asset(bb.RAIL_MESH)
    box = mesh.get_bounding_box()
    size = (box.max.x - box.min.x, box.max.y - box.min.y)
    along_x = size[0] >= size[1]
    centre = ((box.max.x + box.min.x) / 2.0, (box.max.y + box.min.y) / 2.0)
    transforms = []
    for line in sp["lines"]:
        bb._rail_panels([tuple(p) for p in line], max(size), along_x, centre, 1e9, transforms)
    bb.instance_actor(prefix + sp["label"], bb.FOLDER + "Polish/POI/TramDepot", mesh, transforms)
    return len(transforms)


ATM = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"


def _fx(sp, prefix):
    """Ger_Berlin's atmosphere systems (atmosphere_place.py): smoulder wisps/shells/heroes on ruins, slow Mitte smoke
    palls as landmarks."""
    n = 0
    for k, e in enumerate(sp["smoulder"]):
        system = unreal.load_asset(ATM + "NS_BerlinAtmo_Smoulder_" + e["system"])
        if system is None:
            continue
        a = bb.actors_sub().spawn_actor_from_class(unreal.NiagaraActor, unreal.Vector(e["x"], e["y"], e["z"]))
        a.niagara_component.set_asset(system)
        a.set_actor_label("%sFX_Smoulder_%02d" % (prefix, k))
        a.set_folder_path(bb.FOLDER + "Polish/FX")
        n += 1
    pall = unreal.load_asset(ATM + "NS_BerlinAtmo_MitteSmoke")
    for k, (x, y) in enumerate(sp["palls"]):
        if pall is None:
            break
        a = bb.actors_sub().spawn_actor_from_class(unreal.NiagaraActor, unreal.Vector(x, y, bb.gz(x, y) + 200.0))
        a.niagara_component.set_asset(pall)
        a.set_actor_label("%sFX_Pall_%d" % (prefix, k))
        a.set_folder_path(bb.FOLDER + "Polish/FX")
        n += 1
    return n


def apply(rnd):
    bb.W.require_map()
    prefix = "BKU_P%d_" % rnd
    # a round's data set is complete (bku_polish_gen regenerates everything): earlier rounds' actors go first
    removed = sum(bb.W.clear_prefix("BKU_P%d_" % k) for k in range(1, rnd + 1))
    data = json.load(open(bb.SAVED + "polish/BKU_polish_r%d.json" % rnd))
    mats, classes = {}, {}
    # the abandoned gun first: nest pieces are pushed clear of its real bounds
    for sp in data["special"]:
        if sp["kind"] == "abandoned_gun":
            cls = unreal.load_class(None, FLAK88)
            gun = bb.actors_sub().spawn_actor_from_class(cls, unreal.Vector(sp["x"], sp["y"], bb.gz(sp["x"], sp["y"])),
                                                         unreal.Rotator(0.0, 0.0, sp["yaw"]))
            gun.set_editor_property("start_abandoned", True)
            gun.set_editor_property("start_abandoned_crew_class", unreal.load_class(None, FLAK88_CREW))
            gun.set_actor_label(prefix + sp["label"])
            gun.set_folder_path(bb.FOLDER + "Polish/" + sp["folder"])
    data["special"] = [sp for sp in data["special"] if sp["kind"] != "abandoned_gun"]
    nd = sum(1 for i, e in enumerate(data["decals"]) if _decal(e, prefix, i, mats))
    missing_mats = sorted(k for k, v in mats.items() if v is None)
    na = sum(1 for e in data["actors"] if _actor(e, prefix, classes))
    missing_bp = sorted(k for k, v in classes.items() if v is None)
    special = []
    for sp in data["special"]:
        try:
            if sp["kind"] == "train":
                special.append(("train", _train(sp, prefix)))
            elif sp["kind"] == "wreck_train":
                special.append(("wreck", _train(sp, prefix, wreck=True)))
            elif sp["kind"] == "fx":
                special.append((sp["label"], _fx(sp, prefix)))
            elif sp["kind"] == "rails":
                special.append((sp["label"], _rails(sp, prefix)))
            elif sp["kind"] == "bp_if_exists":
                ok = _actor({"bp": sp["bp"], "label": sp["label"], "folder": sp["folder"], "x": sp["x"], "y": sp["y"],
                             "z": bb.gz(sp["x"], sp["y"]), "yaw": sp["yaw"]}, prefix, classes)
                special.append((sp["label"], ok))
            elif sp["kind"] == "abandoned_gun":
                cls = unreal.load_class(None, FLAK88)
                gun = bb.actors_sub().spawn_actor_from_class(cls, unreal.Vector(sp["x"], sp["y"], bb.gz(sp["x"], sp["y"])),
                                                             unreal.Rotator(0.0, 0.0, sp["yaw"]))
                gun.set_editor_property("start_abandoned", True)
                gun.set_editor_property("start_abandoned_crew_class", unreal.load_class(None, FLAK88_CREW))
                gun.set_actor_label(prefix + sp["label"])
                gun.set_folder_path(bb.FOLDER + "Polish/" + sp["folder"])
                special.append((sp["label"], True))
        except Exception as error:
            special.append((sp.get("label"), "FAILED %s" % error))
    log("round %d: removed %d, decals %d (missing %s), actors %d (missing %s), special %s" % (
        rnd, removed, nd, missing_mats, na, missing_bp, special))
