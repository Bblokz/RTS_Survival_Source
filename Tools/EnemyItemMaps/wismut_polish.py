"""Detail rounds for EnemyItem_WismutPlateau (owner 2026-12-07: a Soviet defended trench line below the hill base, a
more detailed landscape, 5 rounds with adversarial reviews). Runs in the editor that has the map open:

    import sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
    import importlib, wismut_polish as wp; importlib.reload(wp); wp.begin()
    wp.import_terrain(); wp.reseat(); wp.step_line(); wp.nav_report(); wp.save()

The terrain comes from wismut_terrain_gen.py (detail pass), the line from wismut_plan.py. Everything this file makes
has the label prefix WP_D_ (line: WP_D_Line_, dressing: WP_D_<step>_) under WismutPlateau/Detail/, so each step
clears and redoes its own part. Nothing here may touch another map: every entry point calls require_map().
"""
import importlib
import math
import random

import unreal

import wismut_map_build as wmb
import wismut_plan as plan

P = "WP_D_"
FOLDER = wmb.FOLDER + "Detail/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/EnemyItemMaps/WismutPlateau/polish/"
TRENCH_BP = "/Game/RTS_Survival/Blueprints/Environment/Trenches/SovFieldTrench/BP_SovFieldTrenchSpline"
REPORT = []


def log(text):
    REPORT.append(str(text))


def begin():
    importlib.reload(plan)
    importlib.reload(wmb)
    wmb.load_layout()
    wmb.require_map()
    del REPORT[:]
    return wmb.world().get_path_name()


def landscape():
    return [a for a in wmb.all_actors() if isinstance(a, unreal.Landscape)][0]


def trace_z(x, y, ignore=()):
    """Ground height by a visibility trace against the landscape only (None when nothing was hit)."""
    hits = unreal.SystemLibrary.line_trace_multi(
        wmb.world(), unreal.Vector(x, y, 20000.0), unreal.Vector(x, y, -5000.0),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, list(ignore), unreal.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        values = hit.to_tuple()
        actor = values[9] if len(values) > 9 else None
        if isinstance(actor, unreal.Landscape) or isinstance(actor, unreal.LandscapeProxy):
            return values[4].z
    return None


# ---- terrain ---------------------------------------------------------------------------------------------------------
def import_terrain():
    """Heights and all paint layers of the regenerated terrain into the existing landscape actor (no new actor)."""
    wmb.require_map()
    ls = landscape()
    info = unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(ls)
    min_x, min_y, max_x, max_y, _ = [int(v) for v in info.split()]
    files = wmb.LAYOUT["files"]
    names = list(wmb.LAYOUT["layers"])
    infos = [unreal.load_asset(wmb.LAYER_INFOS[n]) for n in names]
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(
        ls, min_x, min_y, max_x, max_y, files["height"], infos, [files["layers"][n] for n in names])
    wmb.HEIGHTS = None
    log("import_terrain grid %s ok=%s" % (info, ok))
    return ok


RESEAT = (("WP_Res_", 0.0), ("WP_Tree_", -8.0), ("WP_Base_", -5.0), ("WP_Site_", 50.0), ("WP_Slot_", 10.0),
          ("WP_Strength_", 10.0))


def reseat():
    """Puts every generated actor back on the (new) ground with the offset its build step used; the road splines
    are rebuilt because their tiles trace the ground."""
    wmb.require_map()
    moved, worst = 0, 0.0
    for actor in wmb.all_actors():
        label = actor.get_actor_label()
        for prefix, dz in RESEAT:
            if not label.startswith(prefix):
                continue
            loc = actor.get_actor_location()
            z = wmb.ground_z(loc.x, loc.y) + dz
            if abs(z - loc.z) > 0.5:
                worst = max(worst, abs(z - loc.z))
                actor.set_actor_location(unreal.Vector(loc.x, loc.y, z), False, False)
                moved += 1
    wmb.step_roads()
    log("reseat moved %d actors, largest step %.0f cm" % (moved, worst))
    return moved


# ---- the line --------------------------------------------------------------------------------------------------------
def _socket_world(actor, socket):
    for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
        if comp.does_socket_exist(socket):
            t = comp.get_socket_transform(socket)
            return t.translation, t.rotation.rotator().yaw
    return None, None


def _set_spline(trench, points):
    spline = trench.get_editor_property("TrenchPath")
    spline.clear_spline_points(False)
    for x, y in points:
        spline.add_spline_point(unreal.Vector(x, y, wmb.ground_z(x, y)), unreal.SplineCoordinateSpace.WORLD, False)
    for i in range(len(points)):
        spline.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)     # fire bays, not a hose
    spline.update_spline()
    trench.call_method("RebuildTrench")


def _pieces(trench):
    out = []
    for comp in trench.get_components_by_class(unreal.StaticMeshComponent):
        mesh = comp.get_editor_property("static_mesh")
        if comp.get_name() == "PieceCollisionTemplate" or mesh is None:
            continue
        out.append((mesh.get_name(), comp.get_world_transform().translation))
    return out


def _join_text(trench, name):
    join = trench.get_editor_property(name)
    target = join.get_editor_property("target")
    return "%s:%s" % (str(join.get_editor_property("kind")).split(".")[-1].split(":")[0],
                      target.get_actor_label() if target else "-")


def step_line():
    """The gun pits (owner 2), the two fire trenches between them, the mortar sap and the garrison strongpoint."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Line_")
    folder = FOLDER + "TrenchLine"
    pits = {}
    for pid, asset, x, y, yaw, socket in plan.PITS:
        cls = unreal.EditorAssetLibrary.load_blueprint_class(asset)
        if cls is None:
            raise RuntimeError("missing " + asset)
        actor = wmb._spawn_class(cls, P + "Line_Pit_" + pid, x, y, yaw, folder + "/Pits")
        wmb._set_owner(actor)
        port, port_yaw = _socket_world(actor, socket)
        pits[pid] = (actor, port, port_yaw)
        log("pit %s at (%.0f, %.0f) yaw %.0f, %s at %s yaw %s" % (
            pid, x, y, yaw, socket, None if port is None else (round(port.x), round(port.y)), port_yaw))
    cls = unreal.EditorAssetLibrary.load_blueprint_class(TRENCH_BP)
    trenches = {}

    def lay(tid, points):
        first = points[0]
        trench = wmb.actors_sub().spawn_actor_from_class(
            cls, unreal.Vector(first[0], first[1], wmb.ground_z(first[0], first[1])))
        trench.set_actor_label(P + "Line_Trench_" + tid)
        trench.set_folder_path(folder + "/Trenches")
        _set_spline(trench, points)
        trenches[tid] = trench
        return trench

    for tid, start, mid, end in plan.TRENCHES:
        pts = [(pits[start][1].x, pits[start][1].y)] + list(mid) + [(pits[end][1].x, pits[end][1].y)]
        lay(tid, pts)
    for tid, start, mid, end in plan.SAPS:
        # a sap ends on the centre line of the trench it meets (piece origins lie on it), so the side join takes
        near = min((t for tr in trenches.values() for _, t in _pieces(tr)),
                   key=lambda t: math.hypot(t.x - end[0], t.y - end[1]))
        lay(tid, [(pits[start][1].x, pits[start][1].y)] + list(mid) + [(near.x, near.y)])
    # joins settle once every trench exists: rebuild in plan order, saps last
    for trench in trenches.values():
        trench.call_method("RebuildTrench")
    for tid, trench in trenches.items():
        pieces = _pieces(trench)
        log("trench %s: %d pieces, length %.0f cm, steepest %.1f deg, start %s, end %s" % (
            tid, len(pieces), trench.get_editor_property("TrenchLength"),
            trench.get_editor_property("SteepestPieceSlope"), _join_text(trench, "StartJoin"),
            _join_text(trench, "EndJoin")))
    _strongpoint(folder)
    cleared = _clear_trees(900.0)
    log("line: removed %d old, cleared %d trees" % (removed, cleared))
    return trenches


def _enum_value(enum_type, wanted):
    key = wanted.replace("_", "").lower()
    for name in dir(enum_type):
        if name.replace("_", "").lower() == key:
            return getattr(enum_type, name)
    raise RuntimeError("no %s.%s" % (enum_type.__name__, wanted))


def _strongpoint(folder):
    sx, sy = plan.STRONGPOINT_AT
    sp = wmb._spawn_class(unreal.EnemyStrongpoint, P + "Line_Garrison", sx, sy, 0.0, folder, dz=20.0)
    sp.set_editor_property("StrongpointId", "WismutTrenchLine")
    posts = []
    base = sp.get_actor_location()
    for pid, x, y, yaw, units, difficulty in plan.POSTS:
        post = unreal.EnemyStrongpointPost()
        post.set_editor_property("post_id", pid)
        rel = unreal.Vector(x - base.x, y - base.y, wmb.ground_z(x, y) - base.z)
        post.set_editor_property("post", unreal.Transform(rel, unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(1, 1, 1)))
        options = []
        for unit in units:
            pu = unreal.EnemyPlacementUnit()
            pu.set_editor_property("kind", unreal.EnemyPlacementUnitKind.SQUAD)
            pu.set_editor_property("squad_subtype", _enum_value(unreal.SquadSubtype, unit))
            options.append(pu)
        post.set_editor_property("unit_options", options)
        try:
            post.set_editor_property("from_difficulty", _enum_value(unreal.RTSGameDifficulty, difficulty))
        except Exception as error:      # the enum is not exposed to Python by name: the post stays on every difficulty
            log("post %s keeps the default difficulty (%s)" % (pid, error))
        post.set_editor_property("dig_in", False)
        post.set_editor_property("take_nearby_cover", True)
        posts.append(post)
    sp.set_editor_property("Posts", posts)
    log("garrison: %d posts" % len(sp.get_editor_property("Posts")))
    return sp


def line_points():
    """Sampled points of the built trenches and the pit centres (for clearances)."""
    pts = []
    for actor in wmb.all_actors():
        label = actor.get_actor_label()
        if label.startswith(P + "Line_Trench_"):
            pts += [(t.x, t.y) for _, t in _pieces(actor)]
        elif label.startswith(P + "Line_Pit_"):
            loc = actor.get_actor_location()
            pts += [(loc.x + dx, loc.y + dy) for dx in (-400, 0, 400) for dy in (-400, 0, 400)]
    return pts


def _clear_trees(radius):
    pts = line_points()
    count = 0
    for actor in wmb.all_actors():
        if not actor.get_actor_label().startswith("WP_Tree_"):
            continue
        loc = actor.get_actor_location()
        if any(math.hypot(loc.x - x, loc.y - y) < radius for x, y in pts):
            wmb.actors_sub().destroy_actor(actor)
            count += 1
    return count


# ---- dressing --------------------------------------------------------------------------------------------------------
CLIFF_FILE = "D:/UE5Projects/RTS_Survival/Saved/EnemyItemMaps/WismutPlateau/terrain/WP_cliffs.json"


def _instance_actor(label, folder, mesh, transforms, collision=False):
    """One actor holding one hierarchical instanced mesh component (ore_map_build._instance_actor)."""
    actor = wmb.actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(
        parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
    comp = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
        unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    if not collision:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
    comp.add_instances(transforms, False, True)
    return actor


MAP_ASSETS = "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/EnemyItem_WismutPlateau"
CLIFF_PARENT = "/Game/RTS_Survival/Blueprints/Environment/OreMountains/CliffKit/Materials/MI_OreCliff"


def cliff_material():
    """Map-local child of MI_OreCliff (like MI_IntroCliff): darker, warmer slate so the crags stop reading as chalk
    (critique r1 #2, r2 #4). Created once, parameters refreshed every call."""
    path = MAP_ASSETS + "/MI_WismutCliff"
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mi = tools.create_asset("MI_WismutCliff", MAP_ASSETS, unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        unreal.MaterialEditingLibrary.set_material_instance_parent(mi, unreal.load_asset(CLIFF_PARENT))
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_vector_parameter_value(mi, "RockTint", unreal.LinearColor(0.43, 0.335, 0.25, 1.0))
    mel.set_material_instance_vector_parameter_value(mi, "DustColor", unreal.LinearColor(0.43, 0.36, 0.26, 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "DustAmount", 0.9)
    mel.set_material_instance_scalar_parameter_value(mi, "GroundFromRVT", 0.6)
    mel.set_material_instance_scalar_parameter_value(mi, "MacroAmount", 0.3)
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, True)
    return mi


def step_cliffs():
    """The Ore cliff kit over the plateau faces and pit walls from WP_cliffs.json (wismut_cliffs.py): instanced, no
    collision, no nav effect. Labels WP_D_Cliff_*."""
    import json
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Cliff_")
    with open(CLIFF_FILE, "r") as handle:
        data = json.load(handle)
    cliff_mat = cliff_material()
    groups = {}
    for item in data["instances"]:
        groups.setdefault((item["face"], item["piece"]), []).append(item)
    total, missing = 0, set()
    for (face, piece), items in sorted(groups.items()):
        mesh = unreal.load_asset(data["mesh_path"].replace("<piece>", piece))
        if mesh is None:
            missing.add(piece)
            continue
        transforms = [unreal.Transform(unreal.Vector(i["x"], i["y"], i["z"]),
                                       unreal.Rotator(i["roll"], i["pitch"], i["yaw"]),
                                       unreal.Vector(i["scale"], i["scale"], i["scale"])) for i in items]
        actor = _instance_actor("%sCliff_%s_%s" % (P, face, piece), FOLDER + "Cliffs/" + face, mesh, transforms)
        if cliff_mat is not None:
            for comp in actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
                comp.set_material(0, cliff_mat)
        total += len(items)
    log("cliffs: removed %d actors, placed %d instances in %d components, missing %s" % (
        removed, total, len(groups), sorted(missing)))
    return total


# ---- checks ----------------------------------------------------------------------------------------------------------
def nav_report():
    """Paths from the player start to the base (and through each ramp's top), the pit, every resource and the
    ground in front of each trench. Returns the lines; FAIL lines start with 'FAIL'."""
    w = wmb.world()
    hq = wmb.feature("hq")["points"][0]
    start = unreal.Vector(hq[0], hq[1], wmb.ground_z(*hq) + 50)
    targets = {"base_director": wmb.feature("enemy_base")["points"][0], "pit_centre": [-1000, -4000]}
    for fid in ("ramp_gate", "ramp_incline", "ramp_forest"):
        line = wmb.feature(fid).get("centreline") or wmb.feature(fid)["points"]
        targets[fid + "_top"] = line[0]
        targets[fid + "_foot"] = line[-1]
    for f in wmb.LAYOUT["features"]:
        if f["kind"] == "resource":
            for i, p in enumerate(f["points"]):
                targets["%s_%d" % (f["id"], i)] = p
    for pid, _, x, y, yaw, _ in plan.PITS:
        targets["front_of_" + pid] = [x + 1200.0 * math.cos(math.radians(yaw)), y + 1200.0 * math.sin(math.radians(yaw))]
    lines = []
    for label, p in targets.items():
        end = unreal.Vector(p[0], p[1], wmb.ground_z(p[0], p[1]) + 50)
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, start, end, None, None)
        pts = path.path_points if path else []
        ok = bool(pts) and (pts[-1] - end).length() < 900 and not path.is_partial()
        length = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) / 100.0 if pts else 0
        lines.append("%s %-22s len=%.0f m" % ("ok  " if ok else "FAIL", label, length))
    building = unreal.NavigationSystemV1.get_navigation_system(w).is_navigation_being_built(w)
    lines.append("nav building now: %s" % building)
    for text in lines:
        log(text)
    return lines


def write_report(name):
    with open(OUT + name, "w") as handle:
        handle.write("\n".join(REPORT))
    return OUT + name


def save():
    wmb.require_map()
    w = wmb.world()
    if unreal.NavigationSystemV1.get_navigation_system(w).is_navigation_being_built(w):
        log("save refused: navmesh still building")
        return False
    return wmb.save_level()


def dump_line(name="line_dump.json"):
    """Piece origins and yaws of every trench plus the pits, for an offline plot."""
    import json
    out = {"trenches": {}, "pits": {}}
    for actor in wmb.all_actors():
        label = actor.get_actor_label()
        if label.startswith(P + "Line_Trench_"):
            rows = []
            for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
                mesh = comp.get_editor_property("static_mesh")
                if comp.get_name() == "PieceCollisionTemplate" or mesh is None:
                    continue
                t = comp.get_world_transform()
                rows.append([mesh.get_name(), t.translation.x, t.translation.y, t.translation.z,
                             t.rotation.rotator().yaw, t.scale3d.x])
            out["trenches"][label] = rows
        elif label.startswith(P + "Line_Pit_"):
            loc = actor.get_actor_location()
            origin, extent = actor.get_actor_bounds(False)
            out["pits"][label] = [loc.x, loc.y, loc.z, actor.get_actor_rotation().yaw, extent.x, extent.y]
    with open(OUT + name, "w") as handle:
        json.dump(out, handle)
    return OUT + name


# ---- shots -----------------------------------------------------------------------------------------------------------
# name, target (x, y), yaw (0 = looking north), distance cm, pitch deg. The same set every round.
VIEWS = [
    ("rts_gate", (6500.0, 4500.0), -20.0, 9000.0, 55.0),
    ("rts_chute", (4800.0, 9500.0), -20.0, 9000.0, 55.0),
    ("rts_incline", (3800.0, 17800.0), -20.0, 9000.0, 55.0),
    ("rts_base", (13000.0, 12000.0), -20.0, 11000.0, 55.0),
    ("rts_pit", (-1000.0, -4000.0), -20.0, 11000.0, 55.0),
    ("rts_start", (-15000.0, -15000.0), -20.0, 9000.0, 55.0),
    ("rts_north", (15000.0, -8000.0), -20.0, 10000.0, 55.0),
    ("rts_gully", (-9000.0, 8000.0), -20.0, 10000.0, 55.0),
    ("obl_line_w", (5800.0, 7000.0), 10.0, 7000.0, 32.0),
    ("obl_line_e", (3800.0, 18000.0), -30.0, 6500.0, 32.0),
    ("obl_face", (6800.0, 11000.0), 0.0, 5000.0, 28.0),
    ("obl_pitwall", (3500.0, -1500.0), 60.0, 6000.0, 30.0),
    # added in round 2 (the fixed set above stays for comparison)
    ("rts_top", (12500.0, 13500.0), -20.0, 9000.0, 55.0),
    ("rts_trench", (5900.0, 7200.0), -20.0, 4500.0, 55.0),
    ("rts_field", (2800.0, 7000.0), -20.0, 6500.0, 55.0),
]


def _capture_hdr(out_dir, name, eye, rot, size, ortho_width=None, fov=50.0):
    world = wmb.world()
    rt = unreal.RenderingLibrary.create_render_target2d(world, size[0], size[1],
                                                        unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = wmb.actors_sub().spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*eye), rot)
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
        wmb.actors_sub().destroy_actor(cap)
    return out_dir + name + ".exr"


def shots(tag, names=None, size=(1280, 720)):
    """Linear HDR captures of the fixed camera set into polish/<tag>/ (tonemapped offline, see wismut_shots.py).
    The capture actors are destroyed again; the level is left dirty-free of them."""
    wmb.require_map()
    out_dir = OUT + tag + "/"
    done = []
    if names is None or "top" in names:
        done.append(_capture_hdr(out_dir, "top", (0.0, 0.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0), (1536, 1536),
                                 ortho_width=56000.0))
    if names is None or "top_line" in names:
        done.append(_capture_hdr(out_dir, "top_line", (6000.0, 11500.0, 40000.0), unreal.Rotator(0.0, -90.0, 0.0),
                                 (1536, 1536), ortho_width=21000.0))
    for name, (tx, ty), yaw, dist, pitch in VIEWS:
        if names is not None and name not in names:
            continue
        tz = wmb.ground_z(tx, ty)
        ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
        ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
        ez = tz + math.sin(math.radians(pitch)) * dist
        done.append(_capture_hdr(out_dir, name, (ex, ey, ez), unreal.Rotator(0.0, -pitch, yaw), size))
    return done


# ---- round 2+ dressing (clear-and-rebuild: rerun every step after a terrain import) ---------------------------------
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
BARR = ENV + "DestructableEnvActor/Military/Barricades/"
SAND = ENV + "DestructableEnvActor/NaturalCover/SandBagWalls/"
LOGS = ENV + "DestructableEnvActor/NaturalCover/Logs/"
AIRP = ENV + "DestructableEnvActor/Airport/"
ROCKS = ENV + "OreMountains/CrushableRocks/Blueprints/BP_OreRock_"
FLORA = ENV + "OreMountains/MineralFlora/Bushes/BP_OreFlora_"
STONES = ENV + "GroundStones/Meshes/SM_GS_"
TUFTS = ENV + "GroundFoliage/Meshes/SM_GF_"
SCORCH = "/Game/Crater_Decals/Decals/Scorched/MI_Decal_Crater_Scorched_Dirt_0"
DETAIL_FILE = "D:/UE5Projects/RTS_Survival/Saved/EnemyItemMaps/WismutPlateau/terrain/WP_detail.json"
PLATEAU_MID = (14500.0, 12500.0)
WAY_PATHS = (("haul_road", 800.0), ("east_track", 450.0), ("woods_track", 450.0), ("north_track", 450.0))


def _detail():
    import json
    with open(DETAIL_FILE, "r") as handle:
        return json.load(handle)


def _closed(points):
    return list(points) + [points[0]]


def built_road():
    """The haul road as wismut_map_build.step_roads lays it (down and up the ramp centre lines, through
    (7000, 600)), not the drawing's straight legs: hedgehogs stood on the carriageway in rounds 2-3 for that."""
    def line(fid):
        f = wmb.feature(fid)
        return list(f.get("centreline") or f["points"])
    return (wmb.path("haul_road")["points"][:2] + line("haul_sw") + line("haul_ne")[::-1] + [[7000.0, 600.0]] +
            line("ramp_gate")[::-1] + [[13000.0, 8000.0]])


class Zones:
    """Distances the dressing steps ask for again and again (built once per step)."""

    def __init__(self):
        lay = wmb.LAYOUT
        self.plateau = [tuple(p) for p in wmb.region("plateau")["points"]]
        self.pit = [tuple(p) for p in wmb.region("pit")["points"]]
        self.ways = [(built_road() if pid == "haul_road" else wmb.path(pid)["points"], clear)
                     for pid, clear in WAY_PATHS]
        self.ramps = [(f.get("centreline") or f["points"], (f.get("width") or 1000.0) / 2.0)
                      for f in lay["features"] if f["kind"] == "ramp"]
        self.resources = [tuple(p) for f in lay["features"] if f["kind"] == "resource" for p in f["points"]]
        self.keep = list(plan.KEEP_FLAT)
        self.hq = tuple(wmb.feature("hq")["points"][0])
        self.line = line_points()
        self.b = lay["bounds"]

    def d_plateau(self, x, y):
        """+ outside, - inside (cm)."""
        d = wmb.dist_polyline(x, y, _closed(self.plateau))
        return -d if wmb.point_in_poly(x, y, self.plateau) else d

    def d_pit(self, x, y):
        d = wmb.dist_polyline(x, y, _closed(self.pit))
        return -d if wmb.point_in_poly(x, y, self.pit) else d

    def d_way(self, x, y):
        """Clearance to the nearest road, track or ramp (<= 0: on it)."""
        best = 1e9
        for pts, clear in self.ways:
            best = min(best, wmb.dist_polyline(x, y, pts) - clear)
        for pts, half in self.ramps:
            if len(pts) > 1:
                best = min(best, wmb.dist_polyline(x, y, pts) - half - 250.0)
            else:
                best = min(best, math.hypot(x - pts[0][0], y - pts[0][1]) - half - 600.0)
        return best

    def d_res(self, x, y):
        return min(math.hypot(x - a, y - b) for a, b in self.resources)

    def d_keep(self, x, y):
        return min(math.hypot(x - a, y - b) - r for a, b, r in self.keep)

    def d_line(self, x, y):
        return min(math.hypot(x - a, y - b) for a, b in self.line) if self.line else 1e9

    def inside(self, x, y, margin=400.0):
        b = self.b
        return b["xmin"] + margin < x < b["xmax"] - margin and b["ymin"] + margin < y < b["ymax"] - margin

    def free(self, x, y, way=150.0, res=750.0, keep=150.0, line=0.0):
        return (self.inside(x, y) and self.d_way(x, y) > way and self.d_res(x, y) > res and
                self.d_keep(x, y) > keep and (line <= 0.0 or self.d_line(x, y) > line))


def _spawn_bp(asset, label, x, y, yaw, folder, dz=0.0, scale=None):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(asset)
    if cls is None:
        log("missing " + asset)
        return None
    actor = wmb.actors_sub().spawn_actor_from_class(cls, unreal.Vector(x, y, wmb.ground_z(x, y) + dz),
                                                    unreal.Rotator(0.0, 0.0, yaw))
    actor.set_actor_label(P + label)
    actor.set_folder_path(FOLDER + folder)
    if scale is not None:
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    return actor


def _trench_runs():
    """Per trench: ordered (x, y, front_x, front_y) along its pieces; front points away from the plateau."""
    runs = {}
    for actor in wmb.all_actors():
        label = actor.get_actor_label()
        if not label.startswith(P + "Line_Trench_"):
            continue
        pts = []
        seen = set()
        for _, t in _pieces(actor):
            key = (round(t.x / 50.0), round(t.y / 50.0))
            if key not in seen:
                seen.add(key)
                pts.append((t.x, t.y))
        run = []
        for k, (x, y) in enumerate(pts):
            a, b = pts[max(k - 1, 0)], pts[min(k + 1, len(pts) - 1)]
            tx, ty = b[0] - a[0], b[1] - a[1]
            n = math.hypot(tx, ty) or 1.0
            nx, ny = -ty / n, tx / n
            if (math.hypot(x + nx * 500 - PLATEAU_MID[0], y + ny * 500 - PLATEAU_MID[1]) <
                    math.hypot(x - nx * 500 - PLATEAU_MID[0], y - ny * 500 - PLATEAU_MID[1])):
                nx, ny = -nx, -ny
            run.append((x, y, nx, ny))
        runs[label[len(P + "Line_Trench_"):]] = run
    return runs


def _offset_line(run, offset, step, overshoot=0.0):
    """Points every `step` cm along the trench run pushed `offset` cm to the front (negative: behind)."""
    pts = [(x + nx * offset, y + ny * offset) for x, y, nx, ny in run]
    if overshoot > 0.0 and len(pts) > 1:
        for end, nxt in ((0, 1), (-1, -2)):
            dx, dy = pts[end][0] - pts[nxt][0], pts[end][1] - pts[nxt][1]
            n = math.hypot(dx, dy) or 1.0
            extra = (pts[end][0] + dx / n * overshoot, pts[end][1] + dy / n * overshoot)
            pts = [extra] + pts if end == 0 else pts + [extra]
    out, carry = [], 0.0
    for a, b in zip(pts, pts[1:]):
        seg = math.hypot(b[0] - a[0], b[1] - a[1])
        pos = carry
        while pos < seg:
            t = pos / seg
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t,
                        math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))))
            pos += step
        carry = pos - seg
    return out


def step_wire():
    """Two staggered wire belts in front of each fire trench (14 m and 21 m out) with lanes left open, hedgehogs on
    the shoulders of the haul road below ramp A. Wire and hedgehogs are the game's own destructible barricades."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Wire_") + wmb.clear_prefix(P + "Hedgehog_")
    zones = Zones()
    craters = _detail()["craters"]
    rng = random.Random(41)
    count = 0
    for tid, run in sorted(_trench_runs().items()):
        base = run[::8] + [run[-1]]                                  # the belts follow the line, not every bay
        for belt, offset in enumerate(plan.WIRE_BELTS_CM):
            pts = _offset_line(base, offset, 385.0, overshoot=1500.0)
            for k, (x, y, yaw) in enumerate(pts):
                if (k + belt * 5) % 11 in (9, 10):                  # an 8 m lane every ~42 m, staggered
                    continue
                zig = 24.0 if k % 2 else -24.0                      # zigzag apron: the pieces overlap at the ends
                x, y = x + rng.uniform(-25, 25), y + rng.uniform(-25, 25)
                if not zones.free(x, y, way=350.0, res=800.0, keep=250.0):
                    continue
                if zones.d_plateau(x, y) < 900.0 or zones.d_pit(x, y) < 500.0:
                    continue
                if any(math.hypot(x - p[2], y - p[3]) < 800.0 for p in plan.PITS):
                    continue
                if any(math.hypot(x - cx, y - cy) < r * 1.25 + 150.0 for cx, cy, r, _ in craters):
                    continue                                        # a shell hole cuts the belt (r3 #1)
                actor = _spawn_bp(BARR + "BP_Military_Dest_BarbedWire", "Wire_%s_%d_%02d" % (tid, belt, k), x, y,
                                  yaw + zig + rng.uniform(-5, 5), "TrenchLine/Wire")
                count += actor is not None
                # second row 1.6 m behind, half a piece along, leaning the other way: a belt, not a picket file
                rad = math.radians(yaw)
                x2 = x + 190.0 * math.cos(rad) + 160.0 * math.sin(rad)
                y2 = y + 190.0 * math.sin(rad) - 160.0 * math.cos(rad)
                if zones.free(x2, y2, way=350.0, res=800.0, keep=250.0):
                    actor = _spawn_bp(BARR + "BP_Military_Dest_BarbedWire", "Wire_%s_%d_%02db" % (tid, belt, k),
                                      x2, y2, yaw - zig + rng.uniform(-5, 5), "TrenchLine/Wire")
                    count += actor is not None
    # closures from the trench ends to the cliff toe (plan.WIRE_CLOSURES)
    closures = 0
    for c, (x0, y0, x1, y1) in enumerate(getattr(plan, "WIRE_CLOSURES", [])):
        length = math.hypot(x1 - x0, y1 - y0)
        yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
        for k in range(int(length // 420.0) + 1):
            t = min(1.0, (k * 420.0 + 210.0) / length)
            x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            if zones.d_way(x, y) < 200.0 or zones.d_plateau(x, y) < 250.0 or zones.d_res(x, y) < 700.0:
                continue
            actor = _spawn_bp(BARR + "BP_Military_Dest_BarbedWire", "Wire_Close%d_%02d" % (c, k), x, y,
                              yaw + rng.uniform(-6, 6), "TrenchLine/Wire")
            closures += actor is not None
    log("wire closures: %d pieces" % closures)
    # hedgehogs: a staggered double row on both shoulders of the haul road where it runs up to ramp A
    road = built_road()
    gate = wmb.feature("ramp_gate")
    foot = (gate.get("centreline") or gate["points"])[-1]              # [0] is the top
    hogs = 0
    a, b = [7000.0, 600.0], foot                                    # the leg that runs up to the ramp foot
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy) or 1.0
    dx, dy = dx / n, dy / n
    kinds = ("BP_Military_Dest_Hedgehog", "BP_Military_Dest_LargeHedgehog", "BP_Military_Dest_Hedgehog4")
    for back in ():     # no hedgehogs: every spot beside the ramp A foot is road, ramp or cliff (round 4)
        cx, cy = foot[0] - dx * back, foot[1] - dy * back
        for side in (-1.0, 1.0):
            for k in range(4):
                lat = side * (1250.0 + 380.0 * k + (190.0 if back > 2800.0 else 0.0))    # clear of the carriageway
                x, y = cx - dy * lat + rng.uniform(-40, 40), cy + dx * lat + rng.uniform(-40, 40)
                if not zones.free(x, y, way=150.0, res=700.0, keep=100.0, line=500.0):
                    log("hedgehog skipped at %d %d (way %.0f keep %.0f)" % (x, y, zones.d_way(x, y), zones.d_keep(x, y)))
                    continue
                if zones.d_plateau(x, y) < 300.0 or zones.d_pit(x, y) < 300.0:
                    continue
                actor = _spawn_bp(BARR + rng.choice(kinds), "Hedgehog_%d" % hogs, x, y, rng.uniform(0, 360),
                                  "TrenchLine/Hedgehogs")
                hogs += actor is not None
    log("wire: removed %d, %d wire pieces, %d hedgehogs" % (removed, count, hogs))
    return count, hogs


def step_dumps():
    """Was: supply dumps behind the trenches. The owner found them odd there (2026-12-07), so this step now only
    removes them; the strip between trench and cliff stays clear."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Dump_")
    log("dumps: removed %d, none placed (owner: nothing behind the trenches)" % removed)
    return 0
    zones = Zones()
    rng = random.Random(43)
    spots = []
    for tid, run in sorted(_trench_runs().items()):
        for share in ((0.22, 0.52, 0.8) if len(run) > 20 else (0.5,)):
            x, y, nx, ny = run[int(share * (len(run) - 1))]
            spots.append((tid, x, y, nx, ny))
    made = 0
    for k, (tid, x, y, nx, ny) in enumerate(spots):
        yaw = math.degrees(math.atan2(ny, nx))
        bx, by = x - nx * 1000.0, y - ny * 1000.0                       # behind the trench
        if zones.d_plateau(bx, by) < 500.0 or not zones.free(bx, by, way=300.0, res=700.0, keep=200.0):
            bx, by = x - nx * 650.0, y - ny * 650.0
            if zones.d_plateau(bx, by) < 200.0 or not zones.free(bx, by, way=300.0, res=700.0, keep=200.0):
                log("dump %s_%d skipped (no room)" % (tid, k))
                continue
        folder = "TrenchLine/Dumps"
        tx, ty = -ny, nx
        recipe = k % 4                                               # no two neighbours alike (critique r2 #5)
        bags = ("BP_Cover_RusSandbags_SingleStraight", "BP_Cover_RusSandbags_Cornered",
                "BP_Cover_RusSandbags_LongArc", None)[recipe]
        if bags:
            _spawn_bp(SAND + bags, "Dump_%d_Bags" % k, bx + nx * 300.0, by + ny * 300.0,
                      yaw + (90.0 if bags.endswith("LongArc") else 0.0), folder)
        crates = ("CrateStack02", "CrateStack01", "CrateStack02", "CrateStack03")[recipe]
        _spawn_bp(AIRP + "BP_Airport_Dest_" + crates, "Dump_%d_Crates" % k, bx + tx * 190.0, by + ty * 190.0,
                  yaw + rng.uniform(-25, 25), folder)
        if recipe in (1, 3):
            _spawn_bp(AIRP + "BP_Airport_Dest_CrateStack02", "Dump_%d_Crates2" % k, bx - tx * 260.0 - nx * 120.0,
                      by - ty * 260.0 - ny * 120.0, yaw + rng.uniform(40, 130), folder)
        if recipe in (0, 2):
            _spawn_bp(AIRP + "BP_Airport_Dest_BarrelStack", "Dump_%d_Barrels" % k, bx - tx * 230.0, by - ty * 230.0,
                      yaw + rng.uniform(0, 360), folder)
        for j in range(recipe % 3):
            _spawn_bp(LOGS + "BP_Cover_Log%d" % rng.randint(1, 3), "Dump_%d_Log%d" % (k, j),
                      bx - nx * (240.0 + 150.0 * j) + tx * 60.0, by - ny * (240.0 + 150.0 * j) + ty * 60.0,
                      yaw + 90.0 + rng.uniform(-25, 25), folder)
        made += 1
    log("dumps: removed %d, %d dumps" % (removed, made))
    return made


def _decal(mat, label, x, y, yaw, half, depth, folder):
    actor = wmb.actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(x, y, wmb.ground_z(x, y)),
                                                    unreal.Rotator(roll=0.0, pitch=-90.0, yaw=yaw))
    comp = actor.get_editor_property("decal")
    comp.set_editor_property("decal_material", mat)
    comp.set_editor_property("decal_size", unreal.Vector(depth, half, half))
    actor.set_actor_label(P + label)
    actor.set_folder_path(FOLDER + folder)
    return actor


def step_crater_decals():
    """A scorched-earth decal in every shell crater of the terrain pass (fitted depth, straight down)."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Decal_Crater_")
    rng = random.Random(45)
    mats = [m for m in (unreal.load_asset(SCORCH + str(i)) for i in range(1, 7)) if m is not None]
    if not mats:
        log("crater decals: no scorch materials found")
        return 0
    count = 0
    for k, (x, y, r, depth) in enumerate(_detail()["craters"]):
        # r2: a decal on every hole at 1.15 r read as tar pits. Fresh hits only (about half), inside the lip.
        # r3: still ink dots. Only the heavy hits keep a scorch mark, well inside the bowl; the rest is paint.
        # Round 4 tried scorch on the heaviest hits only: without the decals the holes vanish from the game camera.
        # Back to the round 3 state the owner saw in the editor: about half the holes, inside the lip.
        if rng.random() > 0.55:
            continue
        _decal(rng.choice(mats), "Decal_Crater_%02d" % k, x, y, rng.uniform(0, 360), r * rng.uniform(0.7, 0.9),
               depth + 60.0, "Decals/Craters")
        count += 1
    log("crater decals: removed %d, placed %d (%d materials)" % (removed, count, len(mats)))
    return count


def _noise_field(seed, cell_cm):
    def h(i, j):
        v = math.sin(i * 127.1 + j * 311.7 + seed * 74.7) * 43758.5453
        return v - math.floor(v)

    def f(x, y):
        fx, fy = x / cell_cm, y / cell_cm
        i, j = math.floor(fx), math.floor(fy)
        tx, ty = fx - i, fy - j
        tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
        return (h(i, j) * (1 - tx) * (1 - ty) + h(i + 1, j) * tx * (1 - ty) + h(i, j + 1) * (1 - tx) * ty +
                h(i + 1, j + 1) * tx * ty)
    return f


def _stone_weight(zones, detail, x, y):
    """0..1 how much loose stone a spot wants: cliff toes, plateau lip, pit walls, crater lips, spoil tips."""
    if zones.d_way(x, y) < 80.0 or zones.d_res(x, y) < 650.0 or zones.d_line(x, y) < 380.0:
        return 0.0
    if math.hypot(x - zones.hq[0], y - zones.hq[1]) < 3800.0:
        return 0.0
    dp, dq = zones.d_plateau(x, y), zones.d_pit(x, y)
    w = 0.04
    if 300.0 < dp < 1500.0:
        w = 0.95 - 0.5 * (dp - 300.0) / 1200.0
    elif -700.0 < dp <= -120.0:
        w = 0.55
    elif dp <= -700.0:
        w = 0.03                                                     # the base's working floor stays clean
    if -1300.0 < dq < -250.0:
        w = max(w, 0.9)
    elif 0.0 <= dq < 600.0:
        w = max(w, 0.5)
    elif dq <= -1300.0:
        w = max(w, 0.3)
    for cx, cy, r, _ in detail["craters"]:
        d = math.hypot(x - cx, y - cy)
        if d < r * 1.7:
            w = max(w, 0.55 if d > r * 0.75 else 0.3)
    for cx, cy, r, _ in detail["tips"]:
        if math.hypot(x - cx, y - cy) < r * 1.15:
            w = max(w, 0.5)
    return w


def step_stones():
    """Instanced ground stones and dry tufts (no collision, no nav): heaps of touching stones at the cliff toes,
    on the plateau lip, on crater lips and the spoil tips, sparse clumps over the open ground."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Stones_") + wmb.clear_prefix(P + "Tufts_")
    zones, detail = Zones(), _detail()
    rng = random.Random(2026)
    clump, patch = _noise_field(11, 520.0), _noise_field(12, 1500.0)
    kinds = {"Chunk_A": 0.18, "Chunk_B": 0.18, "Chunk_C": 0.14, "Chunk_D": 0.12, "Slab_A": 0.1, "Slab_B": 0.08,
             "Slab_C": 0.06, "Long_A": 0.07, "Long_B": 0.07}
    names, weights = list(kinds), list(kinds.values())
    stones, tufts = {}, {}
    b = zones.b
    spacing = 280.0
    x = b["xmin"] + 300.0
    while x < b["xmax"] - 300.0:
        y = b["ymin"] + 300.0
        while y < b["ymax"] - 300.0:
            px, py = x + rng.uniform(0, spacing), y + rng.uniform(0, spacing)
            y += spacing
            w = _stone_weight(zones, detail, px, py)
            if w <= 0.0:
                continue
            c = clump(px, py)
            if c < 1.0 - 0.5 * w * (0.4 + 0.9 * patch(px, py)) and rng.random() > 0.02 * w:
                if rng.random() < 0.16 * (0.3 + w) * patch(px, py):
                    kind = rng.choice(("DryTuft_A", "DryTuft_B", "DryTuft_B", "DryLitter"))
                    tufts.setdefault(kind, []).append((px, py, rng.uniform(0, 360), rng.uniform(0.8, 1.5)))
                continue
            for _ in range(1 + int(3 * w * c)):
                qx, qy = px + rng.uniform(-130, 130), py + rng.uniform(-130, 130)
                roll = rng.random()
                s = rng.uniform(0.5, 0.85) if roll < 0.68 else (rng.uniform(0.85, 1.3) if roll < 0.94 else rng.uniform(1.3, 2.1))
                stones.setdefault(rng.choices(names, weights)[0], []).append((qx, qy, rng.uniform(0, 360), s))
        x += spacing
    total = 0
    for kind, items in sorted(stones.items()):
        mesh = unreal.load_asset(STONES + kind)
        if mesh is None:
            log("missing stone " + kind)
            continue
        tf = [unreal.Transform(unreal.Vector(px, py, wmb.ground_z(px, py) - 12.0 * s), unreal.Rotator(0.0, 0.0, yaw),
                               unreal.Vector(s, s, s)) for px, py, yaw, s in items]
        _instance_actor(P + "Stones_" + kind, FOLDER + "Stones", mesh, tf)
        total += len(items)
    n_tufts = 0
    for kind, items in sorted(tufts.items()):
        mesh = unreal.load_asset(TUFTS + kind)
        if mesh is None:
            log("missing tuft " + kind)
            continue
        tf = [unreal.Transform(unreal.Vector(px, py, wmb.ground_z(px, py) - 3.0), unreal.Rotator(0.0, 0.0, yaw),
                               unreal.Vector(s, s, s)) for px, py, yaw, s in items]
        _instance_actor(P + "Tufts_" + kind, FOLDER + "Tufts", mesh, tf)
        n_tufts += len(items)
    log("stones: removed %d, %d stones in %d kinds, %d tufts" % (removed, total, len(stones), n_tufts))
    return total, n_tufts


ROCK_MESH = ENV + "OreMountains/CrushableRocks/Meshes/SM_OreRock_"
ROCK_M = ("M01_Block", "M02_Wedge", "M03_Slab", "M04_Split", "M05_Stack", "M06_Chunk", "M07_Tilted", "M08_Long")
ROCK_S = ("S01_Block", "S02_Wedge", "S03_Slab", "S04_Chunk", "S05_Split", "S06_Shard", "S07_Low", "S08_Pair")
BUSHES = ("OchreBroom", "RustHeath", "OchreTussock", "OchreBracken", "BrambleThicket_Rust", "RedBilberryMat",
          "OchreTussock", "RustHeath")


def step_clusters():
    """Prop clusters so no RTS frame is bare (critique r1 #7): fallen blocks with small stones round them at the
    cliff and pit-wall toes, and rock/bush groups every 50-60 m over the open ground, three round the start."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Rock_") + wmb.clear_prefix(P + "Bush_")
    zones, detail = Zones(), _detail()
    wrecks = [(w.get_actor_location().x, w.get_actor_location().y) for w in wmb.all_actors()
              if w.get_actor_label().startswith(P + "Wreck_")]
    rng = random.Random(47)
    spots = []

    def ok(x, y, way=350.0):
        if not zones.free(x, y, way=way, res=900.0, keep=250.0, line=1500.0):
            return False
        if any(math.hypot(x - cx, y - cy) < r * 1.35 for cx, cy, r, _ in detail["craters"]):
            return False
        if any(math.hypot(x - wx, y - wy) < 700.0 for wx, wy in wrecks):
            return False
        return math.hypot(x - zones.hq[0], y - zones.hq[1]) > 3600.0

    # 1. rockfall at the toes: walk the plateau and pit outlines
    for poly, off, step in ((zones.plateau, 900.0, 2100.0), (zones.pit, -950.0, 2400.0)):
        ring = _closed(poly)
        acc = rng.uniform(0, step)
        for a, b in zip(ring, ring[1:]):
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            while acc < seg:
                t = acc / seg
                x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                nx, ny = (b[1] - a[1]) / seg, -(b[0] - a[0]) / seg
                for sign in (1.0, -1.0):
                    qx, qy = x + nx * off * sign, y + ny * off * sign
                    inside = wmb.point_in_poly(qx, qy, poly)
                    if (off > 0.0 and not inside) or (off < 0.0 and inside):
                        if ok(qx, qy):
                            spots.append((qx, qy, "fall"))
                        break
                acc += step * rng.uniform(0.7, 1.4)
            acc -= seg
    # 2. open ground: a jittered grid, kept where the noise says so
    keepn = _noise_field(21, 5200.0)
    b = zones.b
    x = b["xmin"] + 1500.0
    while x < b["xmax"] - 1500.0:
        y = b["ymin"] + 1500.0
        while y < b["ymax"] - 1500.0:
            px, py = x + rng.uniform(-1500, 1500), y + rng.uniform(-1500, 1500)
            y += 5200.0
            if zones.d_plateau(px, py) < 1600.0 or abs(zones.d_pit(px, py)) < 900.0:
                continue
            if ok(px, py) and keepn(px, py) > 0.3:
                spots.append((px, py, "open"))
        x += 5200.0
    # 3. round the start, in view from the first frame
    for ang in (35.0, 150.0, 265.0):
        px = zones.hq[0] + 4300.0 * math.cos(math.radians(ang))
        py = zones.hq[1] + 4300.0 * math.sin(math.radians(ang))
        if ok(px, py):
            spots.append((px, py, "open"))
    # 4. on the spoil tips (r2 #7: nothing grows in a fresh shell hole or in the wire)
    for cx, cy, r, _ in detail["tips"]:
        a = rng.uniform(0, 6.283)
        px, py = cx + r * 0.8 * math.cos(a), cy + r * 0.8 * math.sin(a)
        if ok(px, py):
            spots.append((px, py, "open"))
    rocks = bushes = 0
    small = {}
    for k, (cx, cy, kind) in enumerate(spots):
        n_big = 0 if kind == "bush" else rng.choice((1, 1, 1, 2))
        n_small = 0 if kind == "bush" else rng.randint(2, 5)
        n_bush = rng.randint(1, 3) if kind != "fall" else rng.choice((0, 0, 1))
        if zones.d_line(cx, cy) < 4200.0 and zones.d_plateau(cx, cy) > 0.0:
            n_bush = 0                                               # a cleared field of fire
        species = rng.sample(BUSHES, 2)                              # one or two kinds per group, not the full mix
        for j in range(n_big):
            a, d = rng.uniform(0, 6.283), rng.uniform(0, 190.0) * (j > 0) + 120.0 * j
            x, y = cx + d * math.cos(a), cy + d * math.sin(a)
            if ok(x, y, 250.0):
                rocks += _spawn_bp(ROCKS + rng.choice(ROCK_M), "Rock_%03d_M%d" % (k, j), x, y, rng.uniform(0, 360),
                                   "Clusters/Rocks", dz=-14.0, scale=rng.uniform(0.85, 1.45)) is not None
        for j in range(n_small):
            a, d = rng.uniform(0, 6.283), rng.uniform(130.0, 420.0)
            x, y = cx + d * math.cos(a), cy + d * math.sin(a)
            if ok(x, y, 250.0):
                # small rocks are instanced meshes: the crushable blueprint carries a nav modifier box each, and
                # some 400 of them broke the navmesh up so far that the start -> base path search ran out of nodes
                small.setdefault(rng.choice(ROCK_S), []).append((x, y, rng.uniform(0, 360), rng.uniform(0.9, 1.7)))
        for j in range(n_bush):
            a, d = rng.uniform(0, 6.283), rng.uniform(150.0, 520.0)
            x, y = cx + d * math.cos(a), cy + d * math.sin(a)
            if ok(x, y, 250.0):
                bushes += _spawn_bp(FLORA + rng.choice(species), "Bush_%03d_%d" % (k, j), x, y, rng.uniform(0, 360),
                                    "Clusters/Bushes", dz=-4.0, scale=rng.uniform(0.55, 0.95)) is not None
    n_small = 0
    for kind, items in sorted(small.items()):
        mesh = unreal.load_asset(ROCK_MESH + kind)
        if mesh is None:
            log("missing rock mesh " + kind)
            continue
        tf = [unreal.Transform(unreal.Vector(px, py, wmb.ground_z(px, py) - 6.0), unreal.Rotator(0.0, 0.0, yaw),
                               unreal.Vector(sc, sc, sc)) for px, py, yaw, sc in items]
        _instance_actor(P + "Rock_Small_" + kind, FOLDER + "Clusters/SmallRocks", mesh, tf)
        n_small += len(items)
    log("clusters: removed %d, %d spots, %d crushable rocks, %d small rock instances, %d bushes" % (
        removed, len(spots), rocks, n_small, bushes))
    return len(spots), rocks, bushes


def _clear_of(points, x, y, radius):
    return all(math.hypot(x - a, y - b) > radius for a, b in points)


def step_plateau():
    """The plateau top is a working base, not a table (critique r1 #8, r2 #9): sandbag nests on both shoulders of
    each ramp head, stores stacked beside the slots and fixed buildings, logs by the lip. Nothing on a slot."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Top_")
    zones = Zones()
    rng = random.Random(53)
    taken = [tuple(f["points"][0]) for f in wmb.LAYOUT["features"]
             if f["id"].startswith(("slot_", "fix_", "enemy_base", "strip"))]
    taken += [(a.get_actor_location().x, a.get_actor_location().y) for a in wmb.all_actors()
              if a.get_actor_label().startswith(("WP_Base_", "WP_Site_", "WP_Slot_", "WP_Strength_", P + "Line_Pit_"))]
    made = 0
    for fid in ("ramp_gate", "ramp_incline", "ramp_forest"):
        f = wmb.feature(fid)
        line = f.get("centreline") or f["points"]
        top, nxt = line[0], line[1] if len(line) > 1 else line[0]
        dx, dy = top[0] - nxt[0], top[1] - nxt[1]
        n = math.hypot(dx, dy) or 1.0
        dx, dy = dx / n, dy / n
        half = (f.get("width") or 1000.0) / 2.0
        for side in (-1.0, 1.0):
            x = top[0] + dx * 350.0 - dy * side * (half + 520.0)
            y = top[1] + dy * 350.0 + dx * side * (half + 520.0)
            if zones.d_plateau(x, y) > -250.0 or not _clear_of(taken, x, y, 600.0):
                log("nest %s side %d skipped" % (fid, side))
                continue
            yaw = math.degrees(math.atan2(-dy, -dx))                    # the arc opens towards the base
            made += _spawn_bp(SAND + "BP_Cover_RusSandbags_LongArc", "Top_Nest_%s_%d" % (fid, side > 0), x, y,
                              yaw + 90.0, "Plateau/Nests") is not None
            taken.append((x, y))
    stores = 0
    # store yards (r3 #5: single crates read as litter): a sandbag corner with three or four stacks packed in it,
    # beside the fixed buildings only
    for k, f in enumerate([f for f in wmb.LAYOUT["features"] if f["id"].startswith("fix_")]):
        cx, cy = f["points"][0]
        for a in (rng.uniform(0, 6.283), rng.uniform(0, 6.283), rng.uniform(0, 6.283)):
            x, y = cx + 1700.0 * math.cos(a), cy + 1700.0 * math.sin(a)
            if zones.d_plateau(x, y) > -1500.0 or not _clear_of(taken, x, y, 1300.0) or zones.d_way(x, y) < 400.0:   # r5: a yard hung over the rim
                continue
            taken.append((x, y))
            yaw = rng.choice((0.0, 90.0, 180.0, 270.0)) + rng.uniform(-8, 8)
            c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

            def put(asset, name, ox, oy, dyaw=0.0):
                return _spawn_bp(asset, "Top_Yard_%d_%s" % (k, name), x + ox * c - oy * sn, y + ox * sn + oy * c,
                                 yaw + dyaw, "Plateau/Stores")
            recipe = stores % 3                                       # three yards, three layouts (critique r4 #4)
            if recipe == 0:        # crate yard closed on three sides
                put(SAND + "BP_Cover_RusSandbags_Cornered", "BagsA", -380.0, 0.0)
                put(SAND + "BP_Cover_RusSandbags_SingleStraight", "BagsB", 80.0, 470.0, 90.0)
                put(SAND + "BP_Cover_RusSandbags_SingleStraight", "BagsC", 80.0, -470.0, 90.0)
                put(AIRP + "BP_Airport_Dest_CrateStack01", "0", -40.0, -150.0)
                put(AIRP + "BP_Airport_Dest_CrateStack03", "1", 30.0, 200.0, 90.0)
                put(AIRP + "BP_Airport_Dest_CrateStack02", "2", 380.0, 0.0, 20.0)
            elif recipe == 1:      # fuel point: drums in an arc, a pipe stack beside it
                put(SAND + "BP_Cover_RusSandbags_LongArc", "BagsA", -300.0, 0.0, 90.0)
                put(AIRP + "BP_Airport_Dest_BarrelStack2", "0", 0.0, -160.0)
                put(AIRP + "BP_Airport_Dest_BarrelStack3", "1", 60.0, 170.0, 40.0)
                put(AIRP + "BP_Airport_Dest_BarrelStack", "2", 330.0, 20.0, 110.0)
                put(AIRP + "BP_Airport_Dest_DrainPipeStack", "3", 150.0, 620.0, 90.0)
            else:                  # timber and crates in a zigzag wall
                put(SAND + "BP_Cover_RusSandbags_ZigZag", "BagsA", -350.0, 0.0)
                put(LOGS + "BP_Cover_Log1", "0", 60.0, -220.0, 5.0)
                put(LOGS + "BP_Cover_Log2", "1", 90.0, -60.0, -4.0)
                put(LOGS + "BP_Cover_Log3", "2", 70.0, 110.0, 8.0)
                put(AIRP + "BP_Airport_Dest_CrateStack02", "3", 80.0, 420.0, 30.0)
            stores += 1
            break
    log("plateau: removed %d, %d nests, %d store groups" % (removed, made, stores))
    return made, stores


def step_start():
    """Three small story groups in view of the player's first frame (critique r1 #7, r2 #14): an abandoned
    survey camp, a log pile and a stores stack, 26-32 m from the HQ spot and off the build area."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Start_")
    zones = Zones()
    rng = random.Random(59)
    hx, hy = zones.hq
    made = 0
    for k, (ang, recipe) in enumerate(((20.0, "camp"), (120.0, "logs"), (215.0, "stores"), (300.0, "depot"))):
        for dist in (2900.0, 3300.0, 2500.0):
            x, y = hx + dist * math.cos(math.radians(ang)), hy + dist * math.sin(math.radians(ang))
            if zones.free(x, y, way=350.0, res=900.0, keep=250.0):
                break
        else:
            continue
        yaw = rng.uniform(0, 360)
        c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        if recipe == "camp":
            _spawn_bp(AIRP + "BP_Airport_Dest_CrateStack02", "Start_%d_Crates" % k, x, y, yaw, "Start")
            _spawn_bp(AIRP + "BP_Airport_Dest_BarrelStack", "Start_%d_Barrels" % k, x + 300 * c, y + 300 * s_, yaw + 40, "Start")
            _spawn_bp(LOGS + "BP_Cover_Log1", "Start_%d_Log" % k, x - 280 * s_, y + 280 * c, yaw + 15, "Start")
        elif recipe == "depot":                                         # the one group big enough to read
            _spawn_bp(SAND + "BP_Cover_RusSandbags_LongArc", "Start_%d_Bags" % k, x, y, yaw, "Start")
            for j, (ox, oy, kind) in enumerate(((330.0, -260.0, "CrateStack01"), (360.0, 240.0, "CrateStack03"),
                                                (720.0, 0.0, "BarrelStack2"), (120.0, 520.0, "CrateStack02"))):
                _spawn_bp(AIRP + "BP_Airport_Dest_" + kind, "Start_%d_%d" % (k, j), x + ox * c - oy * s_,
                          y + ox * s_ + oy * c, yaw + rng.uniform(-10, 10), "Start")
            _spawn_bp(LOGS + "BP_Cover_DeadTreeLog_03", "Start_%d_Log" % k, x - 420 * c, y - 420 * s_, yaw + 80, "Start")
        elif recipe == "logs":
            for j in range(3):
                _spawn_bp(LOGS + "BP_Cover_Log%d" % (1 + (j + k) % 3), "Start_%d_Log%d" % (k, j), x + 190 * j * s_,
                          y - 190 * j * c, yaw + rng.uniform(-12, 12), "Start")
        else:
            _spawn_bp(AIRP + "BP_Airport_Dest_CrateStack01", "Start_%d_Crates" % k, x, y, yaw, "Start")
            _spawn_bp(AIRP + "BP_Airport_Dest_CrateStack02", "Start_%d_Crates2" % k, x + 420 * c, y + 420 * s_, yaw + 80, "Start")
        made += 1
    log("start: removed %d, %d groups" % (removed, made))
    return made


DEST_TANKS = ENV + "DestructableEnvActor/Military/DestTanks/BP_Env_Destroyed"
# knocked-out German armour from the earlier attempts on the line (owner 2026-12-07: "add destroyed vehicles").
# kind, the crater zone it died in (centre x, y, search radius)
WRECKS = (("PzIII", 2300.0, 5200.0, 2000.0), ("PzII", 1200.0, 8200.0, 2000.0), ("Pz38T", 4200.0, 1200.0, 1800.0),
          ("PzIII", 300.0, 13300.0, 1900.0), ("PzII", 300.0, 17600.0, 2000.0), ("Pz38T", 5800.0, -4400.0, 1800.0),
          ("Pz38T", 1800.0, 3000.0, 2400.0), ("PzII", -300.0, 16200.0, 2800.0), ("Pz38T", 500.0, 10500.0, 2400.0))
WRECK_BAND_CM = (4000.0, 6800.0)        # 7-35 m in front of the outer wire belt, never on the wire (critique r4 #1)


def step_wrecks():
    """Destroyed German tanks in the shelled ground in front of the line: each beside a shell hole, nose roughly
    towards the trench it was attacking, on a scorch mark. Environment wrecks (cover, destructible), not
    scavenge objects, so the map's economy is unchanged."""
    wmb.require_map()
    removed = wmb.clear_prefix(P + "Wreck_")
    zones, detail = Zones(), _detail()
    rng = random.Random(61)
    mats = [m for m in (unreal.load_asset(SCORCH + str(i)) for i in range(1, 7)) if m is not None]
    placed = []
    for k, (kind, zx, zy, reach) in enumerate(WRECKS):
        best = None
        for _ in range(200):
            a, d = rng.uniform(0, 6.283), reach * math.sqrt(rng.random())
            x, y = zx + d * math.cos(a), zy + d * math.sin(a)
            dl = zones.d_line(x, y)
            if not WRECK_BAND_CM[0] < dl < WRECK_BAND_CM[1]:
                continue
            if not zones.free(x, y, way=450.0, res=950.0, keep=300.0):
                continue
            if zones.d_plateau(x, y) < 1200.0 or -1600.0 < zones.d_pit(x, y) < 600.0:     # r5: off the pit wall
                continue
            gap = min((math.hypot(x - c[0], y - c[1]) - c[2] for c in detail["craters"]), default=1e9)
            if gap < 260.0 or gap > 2600.0:                              # near a shell hole, not in it
                continue
            if any(math.hypot(x - px, y - py) < 1500.0 for px, py in placed):
                continue
            best = (x, y)
            break
        if best is None:
            log("wreck %d %s: no spot in its zone" % (k, kind))
            continue
        x, y = best
        tx, ty = min(zones.line, key=lambda q: math.hypot(q[0] - x, q[1] - y))
        yaw = math.degrees(math.atan2(ty - y, tx - x)) + rng.choice((-1.0, 1.0)) * rng.uniform(25.0, 75.0)
        actor = _spawn_bp(DEST_TANKS + kind, "Wreck_%d_%s" % (k, kind), x, y, yaw, "Wrecks")
        if actor is None:
            continue
        placed.append((x, y))
        # no scorch disc under the hull: it hid the tank's outline from the game camera (critique r4 #2)
    log("wrecks: removed %d, placed %d of %d" % (removed, len(placed), len(WRECKS)))
    return len(placed)


DRESS_STEPS = ("step_wire", "step_dumps", "step_crater_decals", "step_wrecks", "step_stones", "step_clusters",
               "step_plateau", "step_start")


def step_dress(names=DRESS_STEPS):
    """Every dressing step, in order. Each clears its own actors first, so this is safe after a terrain import."""
    for name in names:
        globals()[name]()


def rebuild(terrain=True, line=True, cliffs=True, dress=True):
    """One call after wismut_terrain_gen.py / wismut_cliffs.py were rerun."""
    if terrain:
        import_terrain()
        wmb.load_layout()
        reseat()
    if line:
        step_line()
    if cliffs:
        step_cliffs()
    if dress:
        step_dress()
