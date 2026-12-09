"""Read-only look at the German team weapon paint materials before they get the team colour (headless, nullrhi).

For each standalone root: what feeds Base Color, its textures, custom primitive data in use (4-7 must be free) and who
references it (a vehicle on the same root would start taking the colour too). For the MM_RTS_Env instances: their
texture and parameter overrides. Exports each diffuse texture to Saved/TeamColorTest/team_weapons/<name>.png.
Writes Saved/TeamColorTest/team_weapon_targets_inspect.json.
UnrealEditor-Win64-DebugGame-Cmd RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
"""
import json
import os
import re

import unreal

SAVED = os.path.join(unreal.Paths.project_saved_dir(), "TeamColorTest")
PNG_FOLDER = os.path.join(SAVED, "team_weapons")
OUTPUT_FILE = os.path.join(SAVED, "team_weapon_targets_inspect.json")
MEL = unreal.MaterialEditingLibrary
NOT_DIFFUSE = re.compile(r"(normal|_n$|_nm|rough|metal|_orm|_arm|_ao|spec|mask|emiss|height|faction)", re.IGNORECASE)

TEAM_WEAPON_ROOTS = [
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/pak38/Mesh/M_Pak38",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/M_Pak40",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Morser210MM/material/M_Morser",
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/Mesh/Mat/M_LeFH_18_Base",
]
ENV_INSTANCES = [
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/Materials/MI_SFH18_Gun",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/Materials/MI_SFH18_Trail",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/WheeledMortar/Mesh/MI_gerMortar",
]
EXTRA_LOOKUPS = ["MI_Flak38", "MI_Brumbar_Hull_DesertAPO"]


def expressions_of(material, expression_class=unreal.MaterialExpression):
    return [e for e in unreal.ObjectIterator(expression_class) if e.get_outer() == material]


def upstream_textures(material, expression, seen):
    if expression is None or expression in seen:
        return []
    seen.add(expression)
    found = []
    if isinstance(expression, unreal.MaterialExpressionTextureBase):
        texture = expression.get_editor_property("texture")
        found.append(texture.get_path_name() if texture else "None")
    for upstream in MEL.get_inputs_for_material_expression(material, expression):
        found += upstream_textures(material, upstream, seen)
    return found


def primitive_data(material):
    found = []
    for e in expressions_of(material):
        if isinstance(e, (unreal.MaterialExpressionScalarParameter, unreal.MaterialExpressionVectorParameter)):
            if e.get_editor_property("use_custom_primitive_data"):
                found.append([str(e.get_editor_property("parameter_name")), e.get_editor_property("primitive_data_index")])
        elif "PrimitiveData" in e.get_class().get_name():
            found.append([e.get_class().get_name(), -1])
    return found


def referencers(package):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                    include_hard_package_references=True)
    return [str(r) for r in (registry.get_referencers(package, options) or [])]


def export_png(texture):
    name = texture.get_name()
    path = os.path.join(PNG_FOLDER, name + ".png")
    task = unreal.AssetExportTask()
    task.object = texture
    task.filename = path
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = unreal.TextureExporterPNG()
    return path if unreal.Exporter.run_asset_export_task(task) else ""


def main():
    os.makedirs(PNG_FOLDER, exist_ok=True)
    result = {"roots": {}, "instances": {}, "lookups": {}}
    for root_path in TEAM_WEAPON_ROOTS:
        material = unreal.load_asset(root_path)
        base = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
        textures = upstream_textures(material, base, set())
        pngs = {}
        for texture_path in textures:
            texture = unreal.load_asset(texture_path.split(".")[0]) if texture_path != "None" else None
            if isinstance(texture, unreal.Texture2D) and texture.get_editor_property("srgb") and not NOT_DIFFUSE.search(
                    texture.get_name()):
                pngs[texture_path] = export_png(texture)
        result["roots"][root_path] = {
            "base_color_node": f"{base.get_class().get_name()} {base.get_name()}" if base else "None",
            "base_color_output": MEL.get_material_property_input_node_output_name(
                material, unreal.MaterialProperty.MP_BASE_COLOR) if base else "",
            "use_material_attributes": material.get_editor_property("use_material_attributes"),
            "blend_mode": str(material.get_editor_property("blend_mode")),
            "textures": textures, "pngs": pngs, "primitive_data": primitive_data(material),
            "referencers": referencers(root_path),
            "ps": MEL.get_statistics(material).num_pixel_shader_instructions}
    for instance_path in ENV_INSTANCES:
        instance = unreal.load_asset(instance_path)
        textures = {}
        for parameter in MEL.get_texture_parameter_names(instance):
            value = MEL.get_material_instance_texture_parameter_value(instance, parameter)
            textures[str(parameter)] = value.get_path_name() if value else "None"
            if value is not None and value.get_editor_property("srgb") and not NOT_DIFFUSE.search(value.get_name()):
                textures[str(parameter)] += " -> " + export_png(value)
        scalars = {str(p): MEL.get_material_instance_scalar_parameter_value(instance, p)
                   for p in MEL.get_scalar_parameter_names(instance)}
        vectors = {str(p): str(MEL.get_material_instance_vector_parameter_value(instance, p))
                   for p in MEL.get_vector_parameter_names(instance)}
        switches = {str(p): MEL.get_material_instance_static_switch_parameter_value(instance, p)
                    for p in MEL.get_static_switch_parameter_names(instance)}
        result["instances"][instance_path] = {"parent": instance.get_editor_property("parent").get_path_name(),
                                              "textures": textures, "scalars": scalars, "vectors": vectors,
                                              "switches": switches, "referencers": referencers(instance_path)}
    env = unreal.load_asset("/Game/RTS_Survival/Materials/MasterMaterials/MM_RTS_Env")
    result["env_master"] = {"primitive_data": primitive_data(env),
                            "ps": MEL.get_statistics(env).num_pixel_shader_instructions,
                            "use_material_attributes": env.get_editor_property("use_material_attributes")}
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    for name in EXTRA_LOOKUPS:
        for data in registry.get_assets_by_package_name if False else []:
            pass
        found = unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival", recursive=True)
        matches = [p for p in found if p.split(".")[-1] == name]
        for match in matches:
            package = match.split(".")[0]
            asset = unreal.load_asset(package)
            entry = {"parent": asset.get_editor_property("parent").get_path_name(), "referencers": referencers(package),
                     "textures": {}}
            for parameter in MEL.get_texture_parameter_names(asset):
                value = MEL.get_material_instance_texture_parameter_value(asset, parameter)
                entry["textures"][str(parameter)] = value.get_path_name() if value else "None"
                if value is not None and value.get_editor_property("srgb") and not NOT_DIFFUSE.search(value.get_name()):
                    entry["textures"][str(parameter)] += " -> " + export_png(value)
            result["lookups"][package] = entry
    with open(OUTPUT_FILE, "w", encoding="utf-8") as handle:
        json.dump(result, handle, indent=1)
    unreal.log(f"TeamWeaponInspect done -> {OUTPUT_FILE}")


main()
