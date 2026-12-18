"""Headless, read-only (copy of inventory_pit_guns.py for the four older German defense guns: old 37 mm Flak,
Flakvierling bunker, old Pak 38 and old static Flak 88). Writes inventory_legacy.json; also exports the
textures of plain (non-instance) materials. Original docstring: for every German team weapon, lists its mesh components (own and inherited), the material per
slot with parent chain and texture parameters, exports the camo textures as PNG, and dumps each mesh's LOD0 from
Unreal itself (Geometry Script): positions (cm, Unreal axes), UV0 per triangle corner (Unreal, v down), material id
per triangle and, when the API allows, the strongest bone per vertex.
Writes Saved/TeamWeaponCamo/weapons/inventory.json, textures/*.png and meshes/<mesh>.obj (+ .mat / .bone text files).
Usage (via run_twcamo_editor.sh): inventory_team_weapons.py
"""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons"
T = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets"
WEAPONS = {
    "Flak37Old": T + "/37mmFlak/RTS_BP_EmbTurret_37mmFlak",
    "Flakvierling": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/FlakvierlingBunker/"
                    "RTS_BP_EmbTurret_BF_Flakvierling",
    "Pak38Old": T + "/pak38/RTS_BP_EmbTurret_Pak38",
    "Flak88Old": T + "/Flak88/RTS_BP_EmbTurret_88mmFlak",
}
for folder in ("textures", "meshes"):
    os.makedirs(os.path.join(OUT, folder), exist_ok=True)
report = {"weapons": {}, "materials": {}, "meshes": {}}
exported = set()


def log(text):
    unreal.log("TWCAMO " + text)


def export_texture(texture):
    if texture.get_path_name() in exported:
        return
    exported.add(texture.get_path_name())
    task = unreal.AssetExportTask()
    task.object = texture
    task.filename = os.path.join(OUT, "textures", texture.get_name() + ".png")
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    unreal.Exporter.run_asset_export_task(task)


def describe_material(material):
    path = material.get_path_name()
    if path in report["materials"]:
        return
    entry = {"class": material.get_class().get_name(), "parents": [], "textures": {}, "vectors": {}, "scalars": {}}
    report["materials"][path] = entry
    current = material
    while isinstance(current, unreal.MaterialInstance):
        parent = current.get_editor_property("parent")
        if parent is None:
            break
        entry["parents"].append(parent.get_path_name())
        current = parent
    if not isinstance(material, unreal.MaterialInstance):
        for texture in unreal.MaterialEditingLibrary.get_used_textures(material):
            entry["textures"][texture.get_name()] = texture.get_path_name()
            export_texture(texture)
        return
    lib = unreal.MaterialEditingLibrary
    for name in lib.get_texture_parameter_names(material):
        texture = lib.get_material_instance_texture_parameter_value(material, name)
        entry["textures"][str(name)] = texture.get_path_name() if texture else None
        if texture:
            export_texture(texture)
    for name in lib.get_vector_parameter_names(material):
        value = lib.get_material_instance_vector_parameter_value(material, name)
        entry["vectors"][str(name)] = [round(value.r, 4), round(value.g, 4), round(value.b, 4), round(value.a, 4)]
    for name in lib.get_scalar_parameter_names(material):
        entry["scalars"][str(name)] = round(lib.get_material_instance_scalar_parameter_value(material, name), 4)


def first_of(result, kind):
    values = result if isinstance(result, tuple) else (result,)
    return next(value for value in values if isinstance(value, kind))


def dump_mesh(mesh):
    path = mesh.get_path_name()
    if path in report["meshes"]:
        return
    name = mesh.get_name()
    info = {"name": name, "class": mesh.get_class().get_name()}
    report["meshes"][path] = info
    dynamic = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    lod = unreal.GeometryScriptMeshReadLOD()
    utils = unreal.GeometryScript_AssetUtils
    if isinstance(mesh, unreal.SkeletalMesh):
        dynamic, outcome = utils.copy_mesh_from_skeletal_mesh(mesh, dynamic, options, lod)
        info["bones"] = [str(bone) for bone in _bone_names(mesh)]
    else:
        dynamic, outcome = utils.copy_mesh_from_static_mesh(mesh, dynamic, options, lod)
    queries = unreal.GeometryScript_MeshQueries
    vertex_count = dynamic.get_vertex_count() if hasattr(dynamic, "get_vertex_count") else \
        queries.get_vertex_count(dynamic)
    triangle_count = dynamic.get_triangle_count()
    info.update(outcome=str(outcome), vertices=vertex_count, triangles=triangle_count)
    lines, faces, materials = [], [], []
    for vertex in range(vertex_count):
        p = first_of(queries.get_vertex_position(dynamic, vertex), unreal.Vector)
        lines.append(f"v {p.x:.4f} {p.y:.4f} {p.z:.4f}")
    material_api = getattr(unreal, "GeometryScript_Materials", None)
    uv_index = 1
    for t in range(triangle_count):
        tri = queries.get_triangle_indices(dynamic, t)[0]
        for corner in ((1, 0, 0), (0, 1, 0), (0, 0, 1)):
            uv = first_of(queries.get_interpolated_triangle_uv(dynamic, 0, t, unreal.Vector(*corner)), unreal.Vector2D)
            lines.append(f"vt {uv.x:.6f} {uv.y:.6f}")
        faces.append(f"f {tri.x + 1}/{uv_index} {tri.y + 1}/{uv_index + 1} {tri.z + 1}/{uv_index + 2}")
        uv_index += 3
        material_id = -1
        if material_api is not None:
            try:
                material_id = first_of(material_api.get_triangle_material_id(dynamic, t), int)
            except Exception:
                material_api = None
        materials.append(str(material_id))
    base = os.path.join(OUT, "meshes", name)
    with open(base + ".obj", "w") as handle:
        handle.write("\n".join(lines + faces) + "\n")
    with open(base + ".mat", "w") as handle:
        handle.write("\n".join(materials) + "\n")
    info["material_ids"] = material_api is not None
    info["bone_weights"] = _dump_bones(dynamic, vertex_count, base) if isinstance(mesh, unreal.SkeletalMesh) else False
    log(f"mesh {name}: {vertex_count} vertices {triangle_count} triangles materials={info['material_ids']} "
        f"bones={info['bone_weights']}")


def _bone_names(mesh):
    try:
        skeleton = mesh.get_editor_property("skeleton")
        return [skeleton.get_bone_name(i) for i in range(skeleton.get_num_bones())] if hasattr(skeleton, "get_bone_name") \
            else []
    except Exception:
        return []


def _dump_bones(dynamic, vertex_count, base):
    """Strongest bone index per vertex, if this engine's Python exposes the bone weight functions."""
    api = getattr(unreal, "GeometryScript_BoneWeights", None)
    if api is None or not hasattr(api, "get_largest_vertex_bone_weight"):
        return False
    try:
        options = unreal.GeometryScriptBoneWeightProfile()
        bones = []
        for vertex in range(vertex_count):
            result = api.get_largest_vertex_bone_weight(dynamic, vertex, options)
            weight = first_of(result, unreal.GeometryScriptBoneWeight)
            bones.append(str(weight.get_editor_property("bone_index")))
        with open(base + ".bone", "w") as handle:
            handle.write("\n".join(bones) + "\n")
        return True
    except Exception:
        log("bone weights failed: " + traceback.format_exc().splitlines()[-1])
        return False


def describe_component(weapon, component, origin):
    mesh = None
    if isinstance(component, unreal.SkeletalMeshComponent):
        mesh = component.get_editor_property("skeletal_mesh_asset")
    elif isinstance(component, unreal.StaticMeshComponent):
        mesh = component.get_editor_property("static_mesh")
    if mesh is None or "/SquadUnits/" in mesh.get_path_name():
        # The crew soldiers wear no camo.
        return
    overrides = component.get_editor_property("override_materials")
    mesh_materials = mesh.get_editor_property("materials") if isinstance(mesh, unreal.SkeletalMesh) \
        else mesh.get_editor_property("static_materials")
    slots = []
    for index, slot in enumerate(mesh_materials):
        material = overrides[index] if index < len(overrides) and overrides[index] else \
            slot.get_editor_property("material_interface")
        slots.append(material.get_path_name() if material else None)
        if material:
            describe_material(material)
    report["weapons"][weapon]["components"].append(
        {"component": component.get_name(), "origin": origin, "mesh": mesh.get_path_name(), "slots": slots,
         "visible": bool(component.get_editor_property("visible")),
         "relative": str(component.get_editor_property("relative_location"))})
    dump_mesh(mesh)


try:
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for weapon, path in WEAPONS.items():
        blueprint = unreal.load_asset(path)
        report["weapons"][weapon] = {"blueprint": path, "components": []}
        if blueprint is None:
            log(f"missing {path}")
            continue
        generated = blueprint.generated_class()
        parent = unreal.SystemLibrary.get_super_class(generated) if hasattr(unreal.SystemLibrary, "get_super_class") \
            else None
        report["weapons"][weapon]["parent"] = parent.get_path_name() if parent else None
        for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
            data = library.get_data(handle)
            # Inherited components show their parent's template through get_object; the Blueprint's own override
            # (a different mesh on the same component) only through get_object_for_blueprint.
            component = library.get_object_for_blueprint(data, blueprint) if hasattr(
                library, "get_object_for_blueprint") else library.get_object(data)
            if isinstance(component, unreal.MeshComponent):
                describe_component(weapon, component, "inherited" if library.is_inherited_component(data) else "own")
        log(f"{weapon}: {len(report['weapons'][weapon]['components'])} mesh components")
    with open(os.path.join(OUT, "inventory_legacy.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    log(f"done weapons={len(report['weapons'])} meshes={len(report['meshes'])} materials={len(report['materials'])}")
except Exception:
    unreal.log_error("TWCAMO failed " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
