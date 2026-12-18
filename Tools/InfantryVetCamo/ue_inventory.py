"""Headless, read-only (infcamo step 1): for the squad unit Blueprints of one or more specs, lists each mesh component
(own and inherited, with Blueprint overrides), the material per slot with its parent chain, and finds the base colour
texture of every slot material (instance: the texture parameter that feeds Base Color; plain material: the texture
node reached from Base Color). Exports those textures as PNG and dumps each mesh's LOD0 as OBJ (positions in cm,
Unreal axes; UV0 per triangle corner, v down) plus a per-triangle material id file.

Args: --request=<json>  {"out": <dir>, "units": {<label>: <Blueprint path>}}
Writes <out>/inventory.json, <out>/textures/*.png, <out>/meshes/<mesh>.obj/.mat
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
report = {"units": {}, "materials": {}, "meshes": {}}
exported = set()


def log(text):
    unreal.log("INFCAMO " + text)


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


def walk(material, node, seen, found):
    """Texture nodes reached from node (graph inputs, depth first)."""
    if node is None or node.get_path_name() in seen:
        return
    seen.add(node.get_path_name())
    if isinstance(node, unreal.MaterialExpressionTextureBase):
        found.append(node)
    for child in mel.get_inputs_for_material_expression(material, node) or []:
        walk(material, child, seen, found)


def param_name(node):
    try:
        return str(node.get_editor_property("parameter_name"))
    except Exception:
        return None


def base_colour_nodes(material):
    found = []
    walk(material, mel.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR), set(),
         found)
    return found


def describe_material(material):
    path = material.get_path_name()
    if path in report["materials"]:
        return
    entry = {"class": material.get_class().get_name(), "parents": [], "textures": {}, "base_colour": None,
             "base_param": None}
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
            entry["textures"][str(name)] = texture.get_path_name() if texture else None
        # the parameter that feeds Base Color in the root material
        if isinstance(root, unreal.Material):
            for node in base_colour_nodes(root):
                name = param_name(node)
                if name and name in entry["textures"]:
                    entry["base_param"] = name
                    entry["base_colour"] = entry["textures"][name]
                    break
    else:
        nodes = base_colour_nodes(material)
        for node in nodes:
            texture = node.get_editor_property("texture")
            if texture:
                entry["base_colour"] = texture.get_path_name()
                entry["base_node"] = node.get_name()
                entry["base_param"] = param_name(node)
                break
    if entry["base_colour"]:
        texture = unreal.load_asset(entry["base_colour"].split(".")[0])
        export_texture(texture)
        entry["base_size"] = [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()]
        entry["base_png"] = texture.get_name() + ".png"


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
    info["material_ids"] = material_api is not None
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
        {"component": component.get_name(), "origin": origin, "mesh": mesh.get_path_name(), "slots": slots,
         "visible": bool(component.get_editor_property("visible"))})
    # weapons and props are listed, but only skeletal body meshes are dumped
    if isinstance(mesh, unreal.SkeletalMesh):
        dump_mesh(mesh)


def blueprint_users(paths):
    """Blueprints that reference any of these assets, directly or through other Blueprints (child classes)."""
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions()
    found, frontier = {}, list(paths)
    seen = set(frontier)
    while frontier:
        path = frontier.pop()
        for ref in registry.get_referencers(path, options) or []:
            ref = str(ref)
            if ref in seen:
                continue
            seen.add(ref)
            data = registry.get_assets_by_package_name(ref)
            if data and str(data[0].asset_class_path.asset_name) == "Blueprint":
                found[ref.rsplit("/", 1)[1]] = ref
                frontier.append(ref)
    return found


try:
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    if REQUEST.get("users_of"):
        users = blueprint_users(REQUEST["users_of"])
        report["users_of"] = {"assets": REQUEST["users_of"], "blueprints": users}
        for name, path in users.items():
            REQUEST["units"].setdefault(name, path)
    for unit, path in REQUEST["units"].items():
        blueprint = unreal.load_asset(path)
        report["units"][unit] = {"blueprint": path, "components": []}
        if blueprint is None:
            log(f"missing {path}")
            continue
        for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
            data = library.get_data(handle)
            # inherited components show the Blueprint's own override only through get_object_for_blueprint
            component = library.get_object_for_blueprint(data, blueprint)
            if isinstance(component, unreal.MeshComponent):
                describe_component(unit, component, "inherited" if library.is_inherited_component(data) else "own")
        log(f"{unit}: {len(report['units'][unit]['components'])} mesh components")
    with open(os.path.join(OUT, "inventory.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    log(f"done units={len(report['units'])} meshes={len(report['meshes'])} materials={len(report['materials'])}")
except Exception:
    unreal.log_error("INFCAMO failed " + traceback.format_exc())
    report["error"] = traceback.format_exc()
    with open(os.path.join(OUT, "inventory.json"), "w") as handle:
        json.dump(report, handle, indent=1)
finally:
    unreal.SystemLibrary.quit_editor()
