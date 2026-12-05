"""Read-only probe for the Radixite Repair Cell kit: candidate materials (parents, parameters, textures) and the vertices
of the hull meshes named in Saved/FieldKits/RepairCell/hull_meshes.json (static and skeletal). Writes
Saved/FieldKits/RepairCell/probe.json; nothing is saved. Throwaway headless DebugGame editor with -nullrhi."""
import json
import os
import traceback

import unreal

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell"
MATERIALS = [
    "/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Radixite/MI_PZIIF_RadixiteGlow",
    "/Game/RTS_Survival/Blueprints/Turrets/German/Medium/PanzerIIITurret/RadixiteCannon/MI_PZIIIJ_RadixGlow",
    "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixReactor/MI_SD_RadixiteGlow",
    "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Refinery/Kaskade/M_SD_RadixiteGlass",
    "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/LightTankRadixite/M_Radixite_Addon",
    "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma/RadixiteSniper/MI_Puma_RadixGlow_Yellow",
]
MESH_FOLDERS_FOR_MATERIALS = [
    "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/LightTankRadixite",
    "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixReactor",
    "/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Radixite",
]


def describe_material(path):
    material = unreal.load_asset(path)
    if material is None:
        return {"missing": True}
    info = {"class": material.get_class().get_name()}
    if isinstance(material, unreal.MaterialInstance):
        info["parent"] = material.get_editor_property("parent").get_path_name()
        info["scalars"] = {str(p.parameter_info.name): p.parameter_value
                           for p in material.get_editor_property("scalar_parameter_values")}
        info["vectors"] = {str(p.parameter_info.name): [p.parameter_value.r, p.parameter_value.g, p.parameter_value.b]
                           for p in material.get_editor_property("vector_parameter_values")}
        info["textures"] = {str(p.parameter_info.name): p.parameter_value.get_path_name() if p.parameter_value else None
                            for p in material.get_editor_property("texture_parameter_values")}
    else:
        info["blend_mode"] = str(material.get_editor_property("blend_mode"))
        info["shading_model"] = str(material.get_editor_property("shading_model"))
    return info


def materials_of_meshes(folder):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    result = {}
    for data in registry.get_assets_by_path(folder, recursive=True):
        if str(data.asset_class_path.asset_name) != "StaticMesh":
            continue
        mesh = unreal.load_asset(str(data.package_name))
        result[str(data.package_name)] = [
            (str(m.get_editor_property("material_slot_name")),
             m.get_editor_property("material_interface").get_path_name() if m.get_editor_property(
                 "material_interface") else None) for m in mesh.get_editor_property("static_materials")]
    return result


def pick(result, kind):
    """Python returns out-parameters as a tuple in no fixed order: take the first value of the wanted type."""
    values = result if isinstance(result, tuple) else (result,)
    for value in values:
        if isinstance(value, kind):
            return value
    raise TypeError("no %s in %r" % (kind, result))


def dynamic_mesh_of(mesh):
    dynamic_mesh = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    if isinstance(mesh, unreal.StaticMesh):
        options.apply_build_settings = True
        unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(
            mesh, dynamic_mesh, options, unreal.GeometryScriptMeshReadLOD(), False)
    else:
        unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
            mesh, dynamic_mesh, options, unreal.GeometryScriptMeshReadLOD())
    return dynamic_mesh


def mesh_geometry(mesh, with_triangles):
    """Vertex positions by id (gaps kept so triangle indices stay valid); triangles only for hull meshes."""
    queries = unreal.GeometryScript_MeshQueries
    dynamic_mesh = dynamic_mesh_of(mesh)
    positions = unreal.GeometryScript_List.convert_vector_list_to_array(
        pick(queries.get_all_vertex_positions(dynamic_mesh, False), unreal.GeometryScriptVectorList))
    result = {"vertices": [[round(v.x, 2), round(v.y, 2), round(v.z, 2)] for v in positions]}
    if not with_triangles:
        return result
    triangle_ids = unreal.GeometryScript_List.convert_index_list_to_array(
        pick(queries.get_all_triangle_i_ds(dynamic_mesh), unreal.GeometryScriptIndexList))
    triangles = []
    for triangle_id in triangle_ids:
        indices = pick(queries.get_triangle_indices(dynamic_mesh, triangle_id), unreal.IntVector)
        triangles.append([indices.x, indices.y, indices.z])
    result["triangles"] = triangles
    return result


def is_hull_mesh(mesh_path):
    name = mesh_path.split("/")[-1]
    return "Hull" in name and "HullMg" not in name


def hull_meshes():
    path = os.path.join(OUT_DIR, "hull_meshes.json")
    if not os.path.exists(path):
        return {}
    result = {}
    for mesh_path in json.load(open(path)):
        mesh = unreal.load_asset(mesh_path)
        if mesh is None:
            result[mesh_path] = {"missing": True}
            continue
        try:
            result[mesh_path] = dict(mesh_geometry(mesh, is_hull_mesh(mesh_path)), **{"class": mesh.get_class().get_name()})
        except Exception:  # noqa: BLE001 - keep the other meshes
            result[mesh_path] = {"error": traceback.format_exc()}
    return result


def main():
    result = {"materials": {path: describe_material(path) for path in MATERIALS},
              "mesh_materials": {folder: materials_of_meshes(folder) for folder in MESH_FOLDERS_FOR_MATERIALS},
              "hulls": hull_meshes()}
    with open(os.path.join(OUT_DIR, "probe.json"), "w") as handle:
        json.dump(result, handle, indent=1)
    unreal.log("REPAIR_CELL_PROBE done")


try:
    main()
except Exception:  # noqa: BLE001
    unreal.log_error("REPAIR_CELL_PROBE failed " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
