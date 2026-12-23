"""Headless, read-only: the soldier materials, everything that uses them, and the geometry of every soldier mesh.
Writes Saved/InfantryTeamBands/inventory.json and meshes/<mesh>.json (reference pose, cm, Unreal axes)."""
import json
import traceback

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/InfantryTeamBands/"
SOLDIERS = "D:/UE5Projects/RTS_Survival/Saved/TeamColorDesigns/Infantry/export/soldiers.json"
VETERAN = ["SkeletonsRus/RusSoldier/VeterancyCamo/M_SovInfVet_RusSoldier_PepelZvezda",
           "SkeletonsRus/Hazmat/VeterancyCamo/MI_SovHzVet_Backroom_PepelZvezda",
           "Skeletons/RusLightGreenhzmt/VeterancyCamo/M_SovHzVet_LightGreen_PepelZvezda"]
UNITS = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/"
registry = unreal.AssetRegistryHelpers.get_asset_registry()
options = unreal.AssetRegistryDependencyOptions()
R = {"materials": {}, "meshes": {}, "errors": []}


def class_of(package):
    data = registry.get_assets_by_package_name(package)
    return str(data[0].asset_class_path.asset_name) if data else "?"


def referencers(package):
    return [str(r) for r in registry.get_referencers(package, options) or []]


def first(result, kind):
    return next(v for v in (result if isinstance(result, tuple) else (result,)) if isinstance(v, kind))


def dump(mesh):
    dynamic = unreal.DynamicMesh()
    dynamic, _ = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        mesh, dynamic, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    query, weights = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_BoneWeights
    out = {"v": [], "f": [], "mat": [], "w": []}
    for i in range(query.get_vertex_count(dynamic)):
        p = first(query.get_vertex_position(dynamic, i), unreal.Vector)
        out["v"].append([round(p.x, 3), round(p.y, 3), round(p.z, 3)])
        found = next(x for x in weights.get_vertex_bone_weights(dynamic, i, unreal.GeometryScriptBoneWeightProfile())
                     if isinstance(x, unreal.Array))
        out["w"].append([[b.bone_index, round(b.weight, 3)] for b in found])
    for t in range(dynamic.get_triangle_count()):
        tri = query.get_triangle_indices(dynamic, t)[0]
        out["f"].append([tri.x, tri.y, tri.z])
        out["mat"].append(first(unreal.GeometryScript_Materials.get_triangle_material_id(dynamic, t), int))
    bones = next(x for x in weights.get_all_bones_info(dynamic) if isinstance(x, unreal.Array))
    out["bones"] = [[str(b.name), b.index, b.parent_index, [b.world_transform.translation.x, b.world_transform.translation.y,
                     b.world_transform.translation.z]] for b in bones]
    return out


soldiers = json.load(open(SOLDIERS))
skip = ("WorldGrid", "UE4Man", "Elderberry", "MI_PZIII", "M_Equipment1", "CyborgEquipment", "Infantry_Weapons")
todo = set()
for path, info in soldiers["materials"].items():
    if not any(s in path for s in skip):
        todo.update(p.split(".")[0] for p in [path] + info["chain"])
todo.update(UNITS + v for v in VETERAN)
meshes = set(p.split(".")[0] for p, m in soldiers["meshes"].items() if m["class"] == "SkeletalMesh")
done = set()
while todo:
    package = todo.pop()
    if package in done or package.startswith("/Engine"):
        continue
    done.add(package)
    material = unreal.load_asset(package)
    entry = R["materials"][package] = {"class": material.get_class().get_name(), "users": {}}
    if isinstance(material, unreal.MaterialInstance):
        entry["parent"] = material.get_editor_property("parent").get_path_name().split(".")[0]
    for user in referencers(package):
        kind = class_of(user)
        entry["users"].setdefault(kind, []).append(user)
        if kind == "MaterialInstanceConstant":
            todo.add(user)
        if kind == "SkeletalMesh":
            meshes.add(user)
for path in sorted(meshes):
    try:
        mesh = unreal.load_asset(path)
        nanite = None
        try:
            nanite = bool(mesh.get_editor_property("nanite_settings").enabled)
        except Exception:
            pass
        R["meshes"][mesh.get_name()] = {
            "path": path, "nanite": nanite, "users": len(referencers(path)),
            "slots": [m.material_interface.get_path_name().split(".")[0] if m.material_interface else None
                      for m in mesh.materials]}
        json.dump(dump(mesh), open(ROOT + "meshes/%s.json" % mesh.get_name(), "w"))
    except Exception:
        R["errors"].append([path, traceback.format_exc()[-500:]])
json.dump(R, open(ROOT + "inventory.json", "w"), indent=1)
unreal.log("ITB done meshes=%d materials=%d errors=%d" % (len(R["meshes"]), len(R["materials"]), len(R["errors"])))
