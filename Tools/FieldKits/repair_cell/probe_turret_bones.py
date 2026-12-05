"""Read-only probe of the turret skeletal meshes for the Radixite Repair Cell placement: reference-pose bones (name,
parent, component-space location and rotation) and every vertex's dominant bone, so the placement solver pitches only
the gun / rack vertices about their real trunnion. Writes Saved/FieldKits/RepairCell/turret_bones.json; nothing is
saved. Throwaway headless DebugGame editor with -nullrhi (-ExecutePythonScript).
"""
import json
import os
import traceback

import unreal

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell"
SKIP = ("Tracks", "Wheels", "PostApoSoldier")


def pick(result, kind):
    """Python returns out-parameters as a tuple in no fixed order: take the first value of the wanted type."""
    values = result if isinstance(result, tuple) else (result,)
    for value in values:
        if isinstance(value, kind):
            return value
    raise TypeError("no %s in %r" % (kind, result))


def probe_mesh(skeletal_mesh):
    dynamic_mesh = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        skeletal_mesh, dynamic_mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(),
        unreal.GeometryScriptMeshReadLOD())
    weights_library = unreal.GeometryScript_BoneWeights
    bones = []
    for position, info in enumerate(pick(weights_library.get_all_bones_info(dynamic_mesh), (list, unreal.Array))):
        transform = info.get_editor_property("world_transform")
        location = transform.translation
        rotation = transform.rotation.rotator()
        bones.append({"index": info.get_editor_property("index"), "name": str(info.get_editor_property("name")),
                      "parent": info.get_editor_property("parent_index"),
                      "loc": [round(location.x, 2), round(location.y, 2), round(location.z, 2)],
                      "rot_pyr": [round(rotation.pitch, 2), round(rotation.yaw, 2), round(rotation.roll, 2)]})
    profile = unreal.GeometryScriptBoneWeightProfile()
    dominant = []
    for vertex_id in range(dynamic_mesh.get_vertex_count()):
        result = weights_library.get_vertex_bone_weights(dynamic_mesh, vertex_id, profile)
        weights = pick(result, (list, unreal.Array))
        best = max(weights, key=lambda weight: weight.weight, default=None)
        dominant.append(best.bone_index if best is not None else -1)
    return {"bones": bones, "vertex_bone": dominant}


def main():
    result = {}
    for mesh_path in json.load(open(os.path.join(OUT_DIR, "hull_meshes.json"))):
        if any(token in mesh_path for token in SKIP):
            continue
        mesh = unreal.load_asset(mesh_path)
        if not isinstance(mesh, unreal.SkeletalMesh):
            continue
        try:
            result[mesh_path] = probe_mesh(mesh)
        except Exception:  # noqa: BLE001 - keep the other meshes
            result[mesh_path] = {"error": traceback.format_exc()}
    with open(os.path.join(OUT_DIR, "turret_bones.json"), "w") as handle:
        json.dump(result, handle, indent=1)
    unreal.log("REPAIR_CELL_BONES done %d meshes" % len(result))


try:
    main()
except Exception:  # noqa: BLE001
    unreal.log_error("REPAIR_CELL_BONES failed " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
