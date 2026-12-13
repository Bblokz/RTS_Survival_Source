"""Builds SM_RustedRefinery_WalkableWallHalf (590.58 cm) and SM_RustedRefinery_WalkableWallQuarter (295.29 cm): shorter
Soviet walkable wall straights for lattice spots where a full straight would clip a crater or radixite crystals.

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi.

Same frame as the straight (local +X out of the base, inner face at X = 0 running Y -L..0, pivot at the Y = 0 end).
Each piece is cut, not scaled: it keeps the straight's front end section (Y > cut) and its rear end section
(Y < cut - S, moved +S along Y, S = 1181.16 - L), so both end faces are the straight's own end faces.
- Shell (the solid wall body, one welded component): its outer face carries one recessed panel, flat for
  Y -1032.9..-152.6 with 102.1 cm ramps to the plain ends. The half cuts at -297.55 / -888.13, both on the flat panel.
  For the quarter (S = 885.87) no plane pair lands on the flat part twice, so it cuts on the two ramps where the panel
  is equally deep (front ramp at (a + d + S) / 2, rear ramp S further back; a, d = the ramps' outer Ys): mirrored
  ramps have one profile there, so the panel closes as a shallow V and no cap is needed.
- Dressing (walkway planks, frame, handrail, barbed-wire rails, coils, posts, brackets) is cut on its own plane pair
  where no plank, post, bracket or cross-bar crosses either plane: half -297.55 / -888.13, quarter -221.25 / -1107.12.
  Only continuous parts (walkway frame, handrail, wire rails) and wire coils are cut. The wire rails fall ~18 cm over
  the straight's length, so they step ~9 cm (half) / ~14 cm (quarter) in Z at the seam (cosmetic, under the wire).
- Collision: each of the straight's 4 hulls is cut at the shell plane pair and rebuilt as one convex hull of its front
  part and moved rear part, so end overhangs match the straight's.
- Seats (cargo_*) stay only on kept geometry at least 40 cm from both cut planes; rear seats move +S. The ground
  entrance socket (straight: Y -561, outside both short pieces) moves to Y = -L / 2.
Writes Saved/SkirmishAI/Walls/short_walls.json (mesh part) and FBX exports next to the other wall pieces.
Order: this, ue_build_short_walls_bp.py, ue_build_short_walls_pins.py, verify_short_walls.py, ue_check_short_walls_bp.py.
NOT safe to rerun on the existing assets as is: the sockets are moved in place (a rerun would treat the moved seats as
straight seats and drop cargo_8 from the half) and short_walls.json is rewritten from scratch (the Blueprint, pin and
verify parts are lost). Delete the two meshes first, or rerun the whole chain.
"""
import json
import os

import unreal

STRAIGHT_PATH = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWall"
NEW_FOLDER = "/Game/RTS_Survival/Meshes/RustedRefinery"
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT_JSON = os.path.join(SAVED, "SkirmishAI", "Walls", "short_walls.json")
FBX_DIR = os.path.join(SAVED, "SkirmishAI", "Walls", "fbx")

PITCH = 1181.16
HALF = {"name": "SM_RustedRefinery_WalkableWallHalf", "length": PITCH / 2.0, "shell_cut": -297.55, "dressing_cut": -297.55}
QUARTER = {"name": "SM_RustedRefinery_WalkableWallQuarter", "length": PITCH / 4.0, "shell_cut": None,
           "dressing_cut": -221.25}
SEAT_CUT_CLEARANCE = 40.0
EDGE_EPS = 2.0
WELD = 0.01

GS = unreal


def log(*args):
    unreal.log("RTS_SHORT_WALLS " + " ".join(str(a) for a in args))


def bounds(mesh):
    box = GS.GeometryScript_MeshQueries.get_mesh_bounding_box(mesh)
    return [[box.min.x, box.min.y, box.min.z], [box.max.x, box.max.y, box.max.z]]


def copy_straight(straight):
    mesh = unreal.new_object(unreal.DynamicMesh)
    mesh, outcome = GS.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(
        straight, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD(), True)
    if outcome != unreal.GeometryScriptOutcomePins.SUCCESS:
        raise RuntimeError("copy failed")
    return mesh


def positions_and_triangles(mesh):
    _, plist, gaps_v = GS.GeometryScript_MeshQueries.get_all_vertex_positions(mesh, False)
    _, tlist, gaps_t = GS.GeometryScript_MeshQueries.get_all_triangle_indices(mesh, False)
    if gaps_v or gaps_t:
        raise RuntimeError("fresh copy has ID gaps")
    points = [(p.x, p.y, p.z) for p in GS.GeometryScript_List.convert_vector_list_to_array(plist)]
    tris = [(t.x, t.y, t.z) for t in GS.GeometryScript_List.convert_triangle_list_to_array(tlist)]
    return points, tris


def split_shell(points, tris):
    """Triangle IDs of the shell (the position-welded component holding the recessed panel) and of the dressing."""
    parent = list(range(len(points)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra

    seen = {}
    for i, p in enumerate(points):
        key = (round(p[0] / WELD), round(p[1] / WELD), round(p[2] / WELD))
        if key in seen:
            union(seen[key], i)
        else:
            seen[key] = i
    for a, b, c in tris:
        union(a, b)
        union(a, c)
    panel = [i for i, p in enumerate(points) if abs(p[0] - 161.5) < 1.0 and abs(p[2] - 208.7) < 1.0]
    if not panel:
        raise RuntimeError("recessed panel vertex not found")
    shell_root = find(panel[0])
    shell = [t for t, tri in enumerate(tris) if find(tri[0]) == shell_root]
    dressing = [t for t, tri in enumerate(tris) if find(tri[0]) != shell_root]
    roots = {find(i) for i in range(len(points))}
    log("welded components", len(roots), "shell tris", len(shell), "dressing tris", len(dressing))
    shell_points = [points[i] for i in sorted({v for t in shell for v in tris[t]})]
    return shell, dressing, shell_points


def delete_triangles(mesh, triangle_ids):
    index_list = GS.GeometryScript_List.convert_array_to_index_list(triangle_ids, unreal.GeometryScriptIndexType.TRIANGLE)
    result = GS.GeometryScript_MeshEdits.delete_triangles_from_mesh(mesh, index_list)
    return mesh


def part_mesh(straight, delete_ids):
    mesh = copy_straight(straight)
    delete_triangles(mesh, delete_ids)
    return mesh


def plane_cut(make_mesh, y, keep_front, fill):
    """Cuts a fresh mesh from make_mesh() at the plane Y = y and keeps the +Y (front) or -Y (rear) side; tries both
    flip settings. Fresh copies keep the UV / material attribute layers that an append into an empty mesh would drop."""
    for flip in (False, True):
        piece = make_mesh()
        options = unreal.GeometryScriptMeshPlaneCutOptions()
        options.set_editor_property("fill_holes", fill)
        options.set_editor_property("fill_spans", False)
        options.set_editor_property("flip_cut_side", flip)
        rotation = unreal.MathLibrary.make_rot_from_z(unreal.Vector(0.0, 1.0, 0.0))
        frame = unreal.Transform(location=unreal.Vector(0.0, y, 0.0), rotation=rotation, scale=unreal.Vector(1, 1, 1))
        GS.GeometryScript_MeshBooleans.apply_mesh_plane_cut(piece, frame, options)
        box = bounds(piece)
        good = box[0][1] >= y - 0.05 if keep_front else box[1][1] <= y + 0.05
        if good and piece.get_triangle_count() > 0:
            return piece
    raise RuntimeError("no cut side kept the wanted part at y=%s" % y)


def shifted(mesh, shift):
    GS.GeometryScript_MeshTransforms.transform_mesh(
        mesh, unreal.Transform(location=unreal.Vector(0.0, shift, 0.0), rotation=unreal.Rotator(), scale=unreal.Vector(1, 1, 1)))
    return mesh


def panel_ramps(shell_points):
    """Ys of the recessed panel: a = front ramp start, b = front ramp end, c = rear ramp start, d = rear ramp end."""
    inner = [p[1] for p in shell_points if abs(p[0] - 161.5) < 1.0]
    outer = [p[1] for p in shell_points if abs(p[0] - 228.6) < 0.5 and abs(p[2] - 165.7) < 0.5 and -PITCH + 1.0 < p[1] < -1.0]
    ramps = {"a": max(outer), "b": max(inner), "c": min(inner), "d": min(outer)}
    log("panel ramps", ramps, "front ramp", ramps["a"] - ramps["b"], "rear ramp", ramps["c"] - ramps["d"])
    return ramps


def shell_cut_for(piece, ramps):
    shift = PITCH - piece["length"]
    if piece["shell_cut"] is not None:
        y = piece["shell_cut"]
        if not (y <= ramps["b"] and y - shift >= ramps["c"]):
            raise RuntimeError("half shell cut not on the flat panel")
        return y
    y = (ramps["a"] + ramps["d"] + shift) / 2.0
    if not (ramps["b"] <= y <= ramps["a"] and ramps["d"] <= y - shift <= ramps["c"]):
        raise RuntimeError("quarter shell cut not on both ramps")
    return y


def build_render_mesh(shell, dressing, piece, shell_cut):
    """shell / dressing: functions returning a fresh copy of that part of the straight."""
    shift = PITCH - piece["length"]
    dressing_cut = piece["dressing_cut"]
    out = plane_cut(shell, shell_cut, True, False)
    rear = shifted(plane_cut(shell, shell_cut - shift, False, False), shift)
    log(piece["name"], "shell front", bounds(out), "shell rear moved", bounds(rear))
    GS.GeometryScript_MeshEdits.append_mesh(out, rear, unreal.Transform())
    shell_box = bounds(out)
    front_d = plane_cut(dressing, dressing_cut, True, False)
    rear_d = shifted(plane_cut(dressing, dressing_cut - shift, False, False), shift)
    log(piece["name"], "dressing front", bounds(front_d), "dressing rear moved", bounds(rear_d))
    GS.GeometryScript_MeshEdits.append_mesh(out, front_d, unreal.Transform())
    GS.GeometryScript_MeshEdits.append_mesh(out, rear_d, unreal.Transform())
    return out, shell_box


def inner_face_extent(mesh):
    _, plist, _ = GS.GeometryScript_MeshQueries.get_all_vertex_positions(mesh, True)
    ys = [p.y for p in GS.GeometryScript_List.convert_vector_list_to_array(plist) if abs(p.x) < 0.5 and p.z < 600.0]
    return [min(ys), max(ys)]


def load_or_duplicate(name):
    path = NEW_FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    return unreal.EditorAssetLibrary.duplicate_asset(STRAIGHT_PATH, path)


def write_lods(asset):
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    count = sub.get_lod_count(asset)
    reductions = []
    for lod in range(1, count):
        settings = sub.get_lod_reduction_settings(asset, lod)
        reductions.append(settings.get_editor_property("percent_triangles"))
    # Generated LODs rebuild from the new LOD 0; imported ones would still show the straight, so they go.
    generated = all(r < 0.999 for r in reductions)
    if not generated and count > 1:
        sub.remove_lods(asset)
    count = sub.get_lod_count(asset)
    log("lods", count, "reductions", reductions, "kept" if generated else "removed")
    return count, reductions, generated


def straight_hulls(straight):
    component = unreal.new_object(unreal.StaticMeshComponent)
    component.set_static_mesh(straight)
    mesh = unreal.new_object(unreal.DynamicMesh)
    GS.GeometryScript_SceneUtils.copy_collision_meshes_from_object(component, mesh, False, False)
    pool = unreal.new_object(unreal.DynamicMeshPool)
    result = GS.GeometryScript_MeshDecomposition.split_mesh_by_components(mesh, pool)
    hulls = list(result[1] if isinstance(result, tuple) else result)
    return hulls, bounds(mesh)


def write_collision(asset, straight, piece, shell_cut):
    shift = PITCH - piece["length"]
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    hulls, straight_box = straight_hulls(straight)
    log("straight hulls", len(hulls), [bounds(h) for h in hulls])
    proxy = unreal.new_object(unreal.DynamicMesh)
    for index in range(len(hulls)):
        make_hull = lambda i=index: straight_hulls(straight)[0][i]
        both = plane_cut(make_hull, shell_cut, True, True)
        GS.GeometryScript_MeshEdits.append_mesh(both, shifted(plane_cut(make_hull, shell_cut - shift, False, True), shift),
                                                unreal.Transform())
        result = GS.GeometryScript_Containment.compute_mesh_convex_hull(
            both, unreal.new_object(unreal.DynamicMesh), unreal.GeometryScriptMeshSelection(),
            unreal.GeometryScriptConvexHullOptions())
        hull_mesh = result[-1] if isinstance(result, tuple) else result
        GS.GeometryScript_MeshEdits.append_mesh(proxy, hull_mesh, unreal.Transform())
    box = bounds(proxy)
    log(piece["name"], "collision proxy", box, "straight", straight_box)
    sub.remove_collisions(asset)
    options = unreal.GeometryScriptCollisionFromMeshOptions()
    options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.CONVEX_HULLS)
    options.set_editor_property("max_convex_hulls_per_mesh", 1)
    options.set_editor_property("simplify_hulls", False)
    options.set_editor_property("emit_transaction", False)
    GS.GeometryScript_Collision.set_static_mesh_collision_from_mesh(proxy, asset, options)
    hulls_now = sub.get_convex_collision_count(asset)
    log(piece["name"], "collision hulls", hulls_now)
    overhang = {"rear": round(box[0][1] + piece["length"], 3), "front": round(box[1][1], 3),
                "straight_rear": round(straight_box[0][1] + PITCH, 3), "straight_front": round(straight_box[1][1], 3)}
    return {"hulls": hulls_now, "bounds": box, "overhang": overhang}


def fix_sockets(asset, piece, shell_cut):
    shift = PITCH - piece["length"]
    dressing_cut = piece["dressing_cut"]
    front_limit = max(shell_cut, dressing_cut) + SEAT_CUT_CLEARANCE
    rear_limit = min(shell_cut, dressing_cut) - shift - SEAT_CUT_CLEARANCE
    kept, moved, dropped = [], [], []
    for socket in list(asset.get_sockets_by_tag("")):
        live = socket.relative_location
        loc = unreal.Vector(live.x, live.y, live.z)  # a copy: the property reads back live after the set below
        name = str(socket.socket_name)
        if name.startswith("entrance"):
            socket.set_editor_property("relative_location", unreal.Vector(loc.x, -piece["length"] / 2.0, loc.z))
            moved.append([name, round(loc.y, 2), round(-piece["length"] / 2.0, 2)])
        elif loc.y > front_limit:
            kept.append([name, round(loc.y, 2)])
        elif loc.y < rear_limit:
            socket.set_editor_property("relative_location", unreal.Vector(loc.x, loc.y + shift, loc.z))
            moved.append([name, round(loc.y, 2), round(loc.y + shift, 2)])
        else:
            asset.remove_socket(socket)
            dropped.append([name, round(loc.y, 2)])
    seats = [str(s.socket_name) for s in asset.get_sockets_by_tag("") if str(s.socket_name).startswith("cargo")]
    log(piece["name"], "sockets kept", kept, "moved", moved, "dropped", dropped)
    return {"kept": kept, "moved": moved, "dropped": dropped, "seat_count": len(seats), "seats": seats,
            "sockets": [[str(s.socket_name), round(s.relative_location.x, 2), round(s.relative_location.y, 2),
                         round(s.relative_location.z, 2)] for s in asset.get_sockets_by_tag("")]}


def export_fbx(asset, name):
    os.makedirs(FBX_DIR, exist_ok=True)
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = os.path.join(FBX_DIR, name + ".fbx")
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.StaticMeshExporterFBX()
    return unreal.Exporter.run_asset_export_task(task)


def build(straight, shell, dressing, ramps, piece):
    shift = PITCH - piece["length"]
    shell_cut = shell_cut_for(piece, ramps)
    mesh, shell_box = build_render_mesh(shell, dressing, piece, shell_cut)
    asset = load_or_duplicate(piece["name"])
    options = unreal.GeometryScriptCopyMeshToAssetOptions()
    options.set_editor_property("emit_transaction", False)
    _, outcome = GS.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, options, unreal.GeometryScriptMeshWriteLOD(), True)
    log(piece["name"], "written", outcome)
    lods = write_lods(asset)
    collision = write_collision(asset, straight, piece, shell_cut)
    sockets = fix_sockets(asset, piece, shell_cut)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    exported = export_fbx(asset, piece["name"])
    inner = inner_face_extent(mesh)
    info = {"asset": asset.get_path_name(), "length": piece["length"], "shift": shift,
            "cut_planes": {"shell": [shell_cut, shell_cut - shift], "dressing": [piece["dressing_cut"], piece["dressing_cut"] - shift],
                           "note": "front section keeps Y > first plane, rear section keeps Y < second plane and moves +shift"},
            "inner_face_y": inner, "inner_face_length": inner[1] - inner[0], "shell_bounds": shell_box,
            "bounds": bounds(mesh), "triangles": mesh.get_triangle_count(),
            "lods": {"count": lods[0], "reductions": lods[1], "generated": lods[2]}, "collision": collision,
            "sockets": sockets, "saved": saved, "fbx": exported}
    log(piece["name"], "done", json.dumps(info))
    return info


def main():
    straight = unreal.load_asset(STRAIGHT_PATH)
    whole = copy_straight(straight)
    points, tris = positions_and_triangles(whole)
    shell_ids, dressing_ids, shell_points = split_shell(points, tris)
    shell = lambda: part_mesh(straight, dressing_ids)
    dressing = lambda: part_mesh(straight, shell_ids)
    log("shell bounds", bounds(shell()), "dressing bounds", bounds(dressing()))
    ramps = panel_ramps(shell_points)
    report = {"straight": STRAIGHT_PATH, "pitch": PITCH, "panel_ramps": ramps, "pieces": {}}
    for piece in (HALF, QUARTER):
        report["pieces"][piece["name"]] = build(straight, shell, dressing, ramps, piece)
    with open(OUT_JSON, "w") as handle:
        json.dump(report, handle, indent=1)
    log("all done")


main()
