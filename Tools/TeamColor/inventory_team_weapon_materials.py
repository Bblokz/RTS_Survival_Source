"""Lists every team weapon Blueprint (ATeamWeapon children) with the materials its mesh components show.

Headless: UnrealEditor-Win64-DebugGame-Cmd <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
Writes Saved/TeamColorTest/team_weapon_materials.json: {bp: {component: [material paths]}} plus each material's root
material and whether that root already calls MF_TeamColor_CamoSwap.
"""
import json

import unreal

SAVED = unreal.Paths.project_saved_dir() + "TeamColorTest/"
FUNCTION_PATH = ("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor/"
                 "MF_TeamColor_CamoSwap")
TEAM_WEAPON_CLASS = unreal.load_class(None, "/Script/RTS_Survival.TeamWeapon")


def root_of(material):
    while isinstance(material, unreal.MaterialInstance):
        material = material.get_editor_property("parent")
    return material


def calls_team_color(material):
    for call in unreal.ObjectIterator(unreal.MaterialExpressionMaterialFunctionCall):
        if call.get_outer() != material:
            continue
        function = call.get_editor_property("material_function")
        if function is not None and function.get_path_name().split(".")[0] == FUNCTION_PATH:
            return True
    return False


def component_materials(template):
    if not isinstance(template, unreal.MeshComponent):
        return None
    mesh = None
    if isinstance(template, unreal.StaticMeshComponent):
        mesh = template.get_editor_property("static_mesh")
    elif isinstance(template, unreal.SkinnedMeshComponent):
        mesh = template.get_editor_property("skinned_asset") if hasattr(template, "skinned_asset") else None
        if mesh is None:
            try:
                mesh = template.get_editor_property("skeletal_mesh")
            except Exception:
                mesh = None
    overrides = list(template.get_editor_property("override_materials"))
    defaults = []
    if isinstance(mesh, unreal.StaticMesh):
        defaults = [slot.get_editor_property("material_interface") for slot in mesh.get_editor_property("static_materials")]
    elif mesh is not None:
        defaults = [slot.get_editor_property("material_interface") for slot in mesh.get_editor_property("materials")]
    result = []
    for index in range(max(len(overrides), len(defaults))):
        material = overrides[index] if index < len(overrides) and overrides[index] else (
            defaults[index] if index < len(defaults) else None)
        result.append(material)
    return {"mesh": mesh.get_path_name() if mesh else None, "materials": result}


def record_root(material, output):
    path = material.get_path_name().split(".")[0]
    root = root_of(material)
    root_path = root.get_path_name().split(".")[0]
    if root_path not in output["roots"]:
        output["roots"][root_path] = {"spliced": calls_team_color(root), "users": []}
    if path not in output["roots"][root_path]["users"]:
        output["roots"][root_path]["users"].append(path)
    return path


def add_dependency_materials(registry, package_name, entry, output):
    """Child Blueprints override the inherited mesh component in their InheritableComponentHandler, which the CDO does
    not show; the package's hard dependencies (meshes and override materials) do."""
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=False,
                                                    include_hard_package_references=True)
    dependencies = registry.get_dependencies(package_name, options) or []
    for dependency in dependencies:
        dependency = str(dependency)
        if not dependency.startswith("/Game/"):
            continue
        asset = unreal.load_asset(dependency)
        if isinstance(asset, unreal.MaterialInterface):
            entry.setdefault("dependency_materials", []).append(record_root(asset, output))
        elif isinstance(asset, unreal.StaticMesh):
            materials = [slot.get_editor_property("material_interface") for slot in asset.get_editor_property("static_materials")]
            entry.setdefault("dependency_meshes", {})[dependency] = [record_root(m, output) for m in materials if m]
        elif isinstance(asset, unreal.SkeletalMesh):
            materials = [slot.get_editor_property("material_interface") for slot in asset.get_editor_property("materials")]
            entry.setdefault("dependency_meshes", {})[dependency] = [record_root(m, output) for m in materials if m]


def main():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    filter_ = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Blueprint")],
                              package_paths=["/Game/RTS_Survival"], recursive_paths=True)
    output = {"blueprints": {}, "roots": {}}
    for data in registry.get_assets(filter_):
        parent = str(data.get_tag_value("ParentClass") or "")
        native = str(data.get_tag_value("NativeParentClass") or "")
        if "TeamWeapon" not in parent and "TeamWeapon" not in native:
            continue
        blueprint = unreal.load_asset(str(data.package_name))
        generated = blueprint.generated_class() if blueprint else None
        if generated is None or not unreal.MathLibrary.class_is_child_of(generated, TEAM_WEAPON_CLASS):
            continue
        entry = {}
        cdo = unreal.get_default_object(generated)
        templates = []
        for component in cdo.get_components_by_class(unreal.MeshComponent):
            templates.append(component)
        subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        handles = subsystem.k2_gather_subobject_data_for_blueprint(blueprint)
        for handle in handles:
            data_obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
            obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data_obj)
            if isinstance(obj, unreal.MeshComponent) and obj not in templates:
                templates.append(obj)
        for template in templates:
            info = component_materials(template)
            if info is None:
                continue
            paths = []
            for material in info["materials"]:
                if material is None:
                    paths.append(None)
                    continue
                path = material.get_path_name().split(".")[0]
                paths.append(path)
                root = root_of(material)
                root_path = root.get_path_name().split(".")[0]
                if root_path not in output["roots"]:
                    output["roots"][root_path] = {"spliced": calls_team_color(root), "users": []}
                output["roots"][root_path]["users"].append(path)
            entry[template.get_name()] = {"mesh": info["mesh"], "materials": paths}
        add_dependency_materials(registry, str(data.package_name), entry, output)
        output["blueprints"][str(data.package_name)] = entry
    with open(SAVED + "team_weapon_materials.json", "w", encoding="utf-8") as handle:
        json.dump(output, handle, indent=1)
    unreal.log(f"TeamWeaponInventory: {len(output['blueprints'])} blueprints, {len(output['roots'])} roots")


main()
