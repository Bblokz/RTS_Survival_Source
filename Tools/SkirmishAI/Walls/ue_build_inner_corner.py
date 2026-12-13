"""Builds SM_RustedRefinery_WalkableWallInnerCorner: the inward (concave) corner of the Soviet walkable wall.

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi.

The piece is two straights mitred at 45 degrees, in the frame of the first one (local +X out of the base, walk +Y):
- Straight A keeps its own place (inner face Y -1181.16..0) and is cut at the mitre through the inner corner point
  Q = (0, -159.04) and the outer corner (260, -419.04).
- Straight B runs on along +X (its outside is -Y) and ends 233.36 cm past Q: rotated -90 degrees and moved to
  (233.36, -159.04); it keeps the part on its side of the mitre.
Both halves share one profile, so their cut faces meet exactly on the mitre plane and no cap is needed.
Arms along the inner faces: 1022.12 cm in, 233.36 cm out. These are the convex corner's arms (947.8 in, 159.04 out)
taken from a straight's pitch in reverse order, so every stepped ring closes on whole straights
(SkirmishWallLayout.cpp).
Writes Saved/SkirmishAI/Walls/inner_corner.json and exports an FBX next to the other wall pieces.
"""
import json
import math
import os

import unreal

STRAIGHT_PATH = "/Game/RTS_Survival/Meshes/RustedRefinery/SM_RustedRefinery_WalkableWall"
NEW_FOLDER = "/Game/RTS_Survival/Meshes/RustedRefinery"
NEW_NAME = "SM_RustedRefinery_WalkableWallInnerCorner"
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT_JSON = os.path.join(SAVED, "SkirmishAI", "Walls", "inner_corner.json")
FBX_DIR = os.path.join(SAVED, "SkirmishAI", "Walls", "fbx")

PITCH = 1181.16
CONVEX_OUT_ARM = 1340.2 - PITCH          # stub to the first straight's body: 159.04
CONVEX_IN_ARM = 951.4 - 3.6              # last straight's end to the inner corner point: 947.8
IN_ARM = PITCH - CONVEX_OUT_ARM          # 1022.12
OUT_ARM = PITCH - CONVEX_IN_ARM          # 233.36
Q_Y = -PITCH + IN_ARM                    # -159.04
# Seats closer than this to the mitre (on the kept side) are dropped: a soldier there would stand in the joint.
SEAT_MITRE_CLEARANCE = 40.0
EDGE_EPS = 2.0

GS = unreal


def log(*args):
    unreal.log("RTS_INNER_CORNER " + " ".join(str(a) for a in args))


def new_mesh():
    return unreal.new_object(unreal.DynamicMesh)


def mitre_side(x, y):
    """Negative on straight A's side of the mitre, positive on B's."""
    return (x + y - Q_Y) / math.sqrt(2.0)


def bounds(mesh):
    box = GS.GeometryScript_MeshQueries.get_mesh_bounding_box(mesh)
    return [[box.min.x, box.min.y, box.min.z], [box.max.x, box.max.y, box.max.z]]


def copy_straight(straight):
    mesh = new_mesh()
    mesh, outcome = GS.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(
        straight, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD(), True)
    log("copied straight", outcome, "bounds", bounds(mesh))
    return mesh


def cut(mesh, flip):
    """Keeps the side the mitre test asks for; Flip picks the other half."""
    options = unreal.GeometryScriptMeshPlaneCutOptions()
    options.set_editor_property("fill_holes", False)
    options.set_editor_property("fill_spans", False)
    options.set_editor_property("flip_cut_side", flip)
    normal = unreal.Vector(1.0, 1.0, 0.0)
    rotation = unreal.MathLibrary.make_rot_from_z(normal)
    frame = unreal.Transform(location=unreal.Vector(0.0, Q_Y, 0.0), rotation=rotation, scale=unreal.Vector(1, 1, 1))
    GS.GeometryScript_MeshBooleans.apply_mesh_plane_cut(mesh, frame, options)
    return mesh


def cut_keeping(straight, transform, keep_a_side):
    """Cuts a transformed copy of the straight; tries both cut sides and keeps the one on the wanted side."""
    for flip in (False, True):
        mesh = copy_straight(straight)
        if transform is not None:
            GS.GeometryScript_MeshTransforms.transform_mesh(mesh, transform)
        cut(mesh, flip)
        box = bounds(mesh)
        # Straight A: nothing past the mitre at the inner face (x = 0, y <= Q_Y). B: nothing before x = 0.
        good = box[1][1] <= Q_Y + EDGE_EPS if keep_a_side else box[0][0] >= -EDGE_EPS
        log("cut keep_a=%s flip=%s bounds=%s good=%s" % (keep_a_side, flip, box, good))
        if good:
            return mesh, flip
    raise RuntimeError("no cut side kept the wanted half")


def load_or_duplicate(straight):
    path = NEW_FOLDER + "/" + NEW_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    return unreal.EditorAssetLibrary.duplicate_asset(STRAIGHT_PATH, path)


def keep_seats(asset):
    """Drops the copied straight's seats that ended up in the cut-away part or on the mitre."""
    kept, dropped = [], []
    for socket in list(asset.get_sockets_by_tag("")):
        loc = socket.relative_location
        name = str(socket.socket_name)
        on_a_side = mitre_side(loc.x, loc.y) < -SEAT_MITRE_CLEARANCE
        # The entrance stands on the ground inside the base, in front of straight A: it stays.
        if name.startswith("entrance") or on_a_side:
            kept.append(name)
            continue
        asset.remove_socket(socket)
        dropped.append(name)
    log("seats kept", kept, "dropped", dropped)
    return kept, dropped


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
    log("lods", count, "reductions", reductions, "kept" if generated else "removed")
    return count, reductions, generated


def copy_straight_collision(straight):
    """The straight's 4 simple hulls as closed meshes (one connected component per hull)."""
    component = unreal.new_object(unreal.StaticMeshComponent)
    component.set_static_mesh(straight)
    mesh = new_mesh()
    result = GS.GeometryScript_SceneUtils.copy_collision_meshes_from_object(component, mesh, False, False)
    log("straight collision as mesh", result if not isinstance(result, tuple) else result[1:], bounds(mesh))
    return mesh


def cut_collision(straight, transform, flip):
    mesh = copy_straight_collision(straight)
    if transform is not None:
        GS.GeometryScript_MeshTransforms.transform_mesh(mesh, transform)
    options = unreal.GeometryScriptMeshPlaneCutOptions()
    # Closed again after the cut, so each cut hull stays one convex part.
    options.set_editor_property("fill_holes", True)
    options.set_editor_property("flip_cut_side", flip)
    rotation = unreal.MathLibrary.make_rot_from_z(unreal.Vector(1.0, 1.0, 0.0))
    frame = unreal.Transform(location=unreal.Vector(0.0, Q_Y, 0.0), rotation=rotation, scale=unreal.Vector(1, 1, 1))
    GS.GeometryScript_MeshBooleans.apply_mesh_plane_cut(mesh, frame, options)
    return mesh


def write_collision(asset, straight, to_b, flip_a, flip_b):
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    sub.remove_collisions(asset)
    proxy = cut_collision(straight, None, flip_a)
    GS.GeometryScript_MeshEdits.append_mesh(proxy, cut_collision(straight, to_b, flip_b), unreal.Transform())
    log("collision proxy bounds", bounds(proxy))
    options = unreal.GeometryScriptCollisionFromMeshOptions()
    options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.CONVEX_HULLS)
    options.set_editor_property("max_convex_hulls_per_mesh", 1)
    options.set_editor_property("simplify_hulls", False)
    options.set_editor_property("emit_transaction", False)
    GS.GeometryScript_Collision.set_static_mesh_collision_from_mesh(proxy, asset, options)
    hulls = sub.get_convex_collision_count(asset)
    simple = sub.get_simple_collision_count(asset)
    log("collision hulls", hulls, "simple", simple)
    return hulls, simple


def export_fbx(asset):
    os.makedirs(FBX_DIR, exist_ok=True)
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = os.path.join(FBX_DIR, NEW_NAME + ".fbx")
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.StaticMeshExporterFBX()
    return unreal.Exporter.run_asset_export_task(task)


def main():
    straight = unreal.load_asset(STRAIGHT_PATH)
    half_a, flip_a = cut_keeping(straight, None, True)
    to_b = unreal.Transform(location=unreal.Vector(OUT_ARM, Q_Y, 0.0), rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0),
                            scale=unreal.Vector(1, 1, 1))
    half_b, flip_b = cut_keeping(straight, to_b, False)
    GS.GeometryScript_MeshEdits.append_mesh(half_a, half_b, unreal.Transform())
    asset = load_or_duplicate(straight)
    options = unreal.GeometryScriptCopyMeshToAssetOptions()
    options.set_editor_property("emit_transaction", False)
    _, outcome = GS.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(half_a, asset, options, unreal.GeometryScriptMeshWriteLOD(), True)
    log("written", outcome)
    lods = write_lods(asset)
    hulls = write_collision(asset, straight, to_b, flip_a, flip_b)
    seats = keep_seats(asset)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    exported = export_fbx(asset)
    info = {"asset": asset.get_path_name(), "bounds": bounds(half_a), "in_arm": IN_ARM, "out_arm": OUT_ARM, "q_y": Q_Y,
            "lods": lods, "collision": hulls, "seats": seats, "fbx": exported}
    with open(OUT_JSON, "w") as handle:
        json.dump(info, handle, indent=1)
    log("done", json.dumps(info))


main()
