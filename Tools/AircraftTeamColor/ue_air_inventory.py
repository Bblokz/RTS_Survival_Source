"""Headless, read-only: every Blueprint under the given folders (Soviet aircraft), its mesh components (own and
inherited, with overrides) and per slot material: parent chain, texture parameters, and for the root material the
texture nodes that feed Base Color, Normal, Metallic, Roughness, Specular, AO and Emissive (with the node output pin
when the engine reports it). Exports every texture as PNG and dumps every mesh's LOD0 as OBJ (cm, Unreal axes, UV0 per
corner, v down) plus a per-triangle material id file.

Args: --request=<json> {"out": <dir>, "folders": [<content path>...]}
"""
import json
import os
import sys
import traceback

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
REQUEST = json.load(open(ARGS["request"]))
OUT = REQUEST["out"]
for folder in ("textures", "meshes"):
    os.makedirs(os.path.join(OUT, folder), exist_ok=True)
mel = unreal.MaterialEditingLibrary
report = {"units": {}, "materials": {}, "meshes": {}, "textures": {}}
PROPS = {"base_colour": "MP_BASE_COLOR", "normal": "MP_NORMAL", "metallic": "MP_METALLIC",
         "roughness": "MP_ROUGHNESS", "specular": "MP_SPECULAR", "ao": "MP_AMBIENT_OCCLUSION",
         "emissive": "MP_EMISSIVE_COLOR"}


def log(text):
    unreal.log("AIRTC " + text)


def export_texture(texture):
    path = texture.get_path_name()
    if path in report["textures"]:
        return
    png = texture.get_name() + ".png"
    report["textures"][path] = {"png": png, "size": [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()],
                                "srgb": bool(texture.get_editor_property("srgb")),
                                "compression": str(texture.get_editor_property("compression_settings"))}
    task = unreal.AssetExportTask()
    task.object = texture
    task.filename = os.path.join(OUT, "textures", png)
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    unreal.Exporter.run_asset_export_task(task)


def walk(material, node, seen, found, depth=0):
    if node is None or node.get_path_name() in seen:
        return
    seen.add(node.get_path_name())
    if isinstance(node, unreal.MaterialExpressionTextureBase):
        found.append((node, depth))
    for child in mel.get_inputs_for_material_expression(material, node) or []:
        walk(material, child, seen, found, depth + 1)


def param_name(node):
    try:
        return str(node.get_editor_property("parameter_name"))
    except Exception:
        return None


def describe_material(material):
    path = material.get_path_name()
    if path in report["materials"]:
        return
    entry = {"class": material.get_class().get_name(), "parents": [], "texture_params": {}, "props": {},
             "scalars": {}, "vectors": {}}
    report["materials"][path] = entry
    root = material
    while isinstance(root, unreal.MaterialInstance):
        parent = root.get_editor_property("parent")
        if parent is None:
            break
        entry["parents"].append(parent.get_path_name())
        root = parent
    if isinstance(material, unreal.MaterialInstance):
        for name in mel.get_texture_parameter_names(material):
            texture = mel.get_material_instance_texture_parameter_value(material, name)
            entry["texture_params"][str(name)] = texture.get_path_name() if texture else None
            if texture:
                export_texture(texture)
        for name in mel.get_scalar_parameter_names(material):
            entry["scalars"][str(name)] = mel.get_material_instance_scalar_parameter_value(material, name)
        for name in mel.get_vector_parameter_names(material):
            v = mel.get_material_instance_vector_parameter_value(material, name)
            entry["vectors"][str(name)] = [v.r, v.g, v.b, v.a]
    if isinstance(root, unreal.Material):
        entry["root"] = root.get_path_name()
        for key, prop in PROPS.items():
            prop_enum = getattr(unreal.MaterialProperty, prop)
            node = mel.get_material_property_input_node(root, prop_enum)
            if node is None:
                continue
            info = {"node": node.get_class().get_name()}
            try:
                info["pin"] = str(mel.get_material_property_input_node_output_name(root, prop_enum))
            except Exception as error:
                info["pin_error"] = str(error)[:80]
            found = []
            walk(root, node, set(), found)
            info["textures"] = []
            for tex_node, depth in found:
                texture = tex_node.get_editor_property("texture")
                if texture:
                    export_texture(texture)
                info["textures"].append({"param": param_name(tex_node), "depth": depth,
                                         "default": texture.get_path_name() if texture else None})
            entry["props"][key] = info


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
        slots = mesh.get_editor_property("materials")
    else:
        dynamic, outcome = utils.copy_mesh_from_static_mesh(mesh, dynamic, options, lod)
        slots = mesh.get_editor_property("static_materials")
    info["slots"] = [(s.get_editor_property("material_interface").get_path_name()
                      if s.get_editor_property("material_interface") else None) for s in slots]
    queries = unreal.GeometryScript_MeshQueries
    vertex_count = queries.get_vertex_count(dynamic)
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
    log(f"mesh {name}: {vertex_count} vertices {triangle_count} triangles")


def describe_component(unit, component, origin):
    mesh = None
    if isinstance(component, unreal.SkeletalMeshComponent):
        mesh = component.get_editor_property("skeletal_mesh_asset")
    elif isinstance(component, unreal.StaticMeshComponent):
        mesh = component.get_editor_property("static_mesh")
    if mesh is None:
        return
    overrides = component.get_editor_property("override_materials")
    mesh_slots = mesh.get_editor_property("materials") if isinstance(mesh, unreal.SkeletalMesh) \
        else mesh.get_editor_property("static_materials")
    slots = []
    for index, slot in enumerate(mesh_slots):
        material = overrides[index] if index < len(overrides) and overrides[index] else \
            slot.get_editor_property("material_interface")
        slots.append(material.get_path_name() if material else None)
        if material:
            describe_material(material)
    report["units"][unit]["components"].append(
        {"component": component.get_name(), "class": component.get_class().get_name(), "origin": origin,
         "mesh": mesh.get_path_name(), "slots": slots, "visible": bool(component.get_editor_property("visible")),
         "relative": [component.get_editor_property("relative_location").x,
                      component.get_editor_property("relative_location").y,
                      component.get_editor_property("relative_location").z]})
    dump_mesh(mesh)


try:
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for folder in REQUEST["folders"]:
        for data in registry.get_assets_by_path(folder, recursive=True):
            if str(data.asset_class_path.asset_name) != "Blueprint":
                continue
            path = str(data.package_name)
            blueprint = unreal.load_asset(path)
            unit = path.rsplit("/", 1)[1]
            report["units"][unit] = {"blueprint": path, "components": [],
                                     "parent": str(data.get_tag_value("ParentClass"))}
            for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
                sub = library.get_data(handle)
                component = library.get_object_for_blueprint(sub, blueprint)
                if isinstance(component, unreal.MeshComponent):
                    describe_component(unit, component, "inherited" if library.is_inherited_component(sub) else "own")
            log(f"{unit}: {len(report['units'][unit]['components'])} mesh components")
    with open(os.path.join(OUT, "inventory.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    log(f"done units={len(report['units'])} meshes={len(report['meshes'])} materials={len(report['materials'])}")
except Exception:
    unreal.log_error("AIRTC failed " + traceback.format_exc())
    report["error"] = traceback.format_exc()
    with open(os.path.join(OUT, "inventory.json"), "w") as handle:
        json.dump(report, handle, indent=1)
finally:
    unreal.SystemLibrary.quit_editor()
