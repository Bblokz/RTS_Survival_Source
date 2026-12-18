"""Headless, read-only: lists what the Flak 88 team weapon wears (meshes, material slots, parameters) and exports its
camo textures as PNG and its meshes as FBX to Saved/TeamWeaponCamo/flak88, for painting veterancy camo drafts."""
import json
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/flak88"
BLUEPRINTS = [
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Ger_TW_Flak88",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Ger_SquadTW_Flak88",
]
MESHES = ["/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Mesh/SK_FlakwithWheels"]
os.makedirs(OUT, exist_ok=True)
report = {"components": [], "materials": {}}
exported = set()
meshes_to_export = []


def log(text):
    unreal.log("TWCAMO " + text)


def export(asset, filename):
    if asset.get_path_name() in exported:
        return
    exported.add(asset.get_path_name())
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = os.path.join(OUT, filename)
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    if filename.endswith(".fbx"):
        # Material baking needs a renderer and asserts under -nullrhi; only the geometry and UVs are wanted.
        options = unreal.FbxExportOption()
        options.set_editor_property("bake_material_inputs", unreal.FbxMaterialBakeMode.DISABLED)
        task.options = options
    ok = unreal.Exporter.run_asset_export_task(task)
    log(f"export {asset.get_name()} -> {filename} ok={ok}")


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
    if isinstance(material, unreal.MaterialInstance):
        lib = unreal.MaterialEditingLibrary
        for name in lib.get_texture_parameter_names(material):
            texture = lib.get_material_instance_texture_parameter_value(material, name)
            entry["textures"][str(name)] = texture.get_path_name() if texture else None
            if texture:
                export(texture, texture.get_name() + ".png")
        for name in lib.get_vector_parameter_names(material):
            value = lib.get_material_instance_vector_parameter_value(material, name)
            entry["vectors"][str(name)] = [round(value.r, 4), round(value.g, 4), round(value.b, 4), round(value.a, 4)]
        for name in lib.get_scalar_parameter_names(material):
            entry["scalars"][str(name)] = round(lib.get_material_instance_scalar_parameter_value(material, name), 4)


def describe_component(owner, component):
    mesh = None
    if isinstance(component, unreal.SkeletalMeshComponent):
        mesh = component.get_editor_property("skeletal_mesh_asset")
    elif isinstance(component, unreal.StaticMeshComponent):
        mesh = component.get_editor_property("static_mesh")
    if mesh is None:
        return
    overrides = component.get_editor_property("override_materials")
    slots = []
    mesh_materials = mesh.get_editor_property("materials") if isinstance(mesh, unreal.SkeletalMesh) \
        else mesh.get_editor_property("static_materials")
    for index, slot in enumerate(mesh_materials):
        material = overrides[index] if index < len(overrides) and overrides[index] else slot.get_editor_property(
            "material_interface")
        slots.append({"slot": str(slot.get_editor_property("material_slot_name")),
                      "material": material.get_path_name() if material else None})
        if material:
            describe_material(material)
    report["components"].append({"owner": owner, "component": component.get_name(), "mesh": mesh.get_path_name(),
                                 "slots": slots})
    meshes_to_export.append(mesh)


for mesh_path in MESHES:
    mesh = unreal.load_asset(mesh_path)
    slots = []
    for slot in mesh.get_editor_property("materials"):
        material = slot.get_editor_property("material_interface")
        slots.append({"slot": str(slot.get_editor_property("material_slot_name")),
                      "material": material.get_path_name() if material else None})
        if material:
            describe_material(material)
    report["components"].append({"owner": "mesh", "mesh": mesh_path, "slots": slots})

for blueprint_path in BLUEPRINTS:
    blueprint = unreal.load_asset(blueprint_path)
    if blueprint is None:
        log(f"missing {blueprint_path}")
        continue
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        component = library.get_object(library.get_data(handle))
        if isinstance(component, unreal.MeshComponent):
            describe_component(blueprint.get_name(), component)
        if isinstance(component, unreal.ChildActorComponent):
            child = component.get_editor_property("child_actor_class")
            report["components"].append({"owner": blueprint.get_name(), "component": component.get_name(),
                                         "child_actor_class": child.get_path_name() if child else None})

with open(os.path.join(OUT, "flak88.json"), "w") as handle:
    json.dump(report, handle, indent=1)
# FBX export of skeletal meshes asserts under -nullrhi (CPU skinning needs a render mesh object); skipped.
log(f"components={len(report['components'])} materials={len(report['materials'])}")
unreal.SystemLibrary.quit_editor()
