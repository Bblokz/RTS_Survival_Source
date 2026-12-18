"""Headless, read-only: for the German team weapon gun materials, lists every texture each samples (graph walk plus
named-reroute scan, as the vehicle camo kit does) with its texture properties, exports those textures as PNG, and lists
the parameters (with defaults) of the full-UV tank master the veterancy camo instances will use.
Writes Saved/TeamWeaponCamo/weapons/gun_materials.json and textures/*.png."""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons"
MATERIALS = [
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/37mmFlak/Skeleton/Materials/MI_Flak38",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/Materials/MI_SFH18_Gun",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/Materials/MI_SFH18_Trail",
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/Mesh/Mat/M_LeFH_18_Base",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Morser210MM/material/M_Morser",
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/pak38/Mesh/M_Pak38",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/M_Pak40",
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/WheeledMortar/Mesh/MI_gerMortar"
]
MASTER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Materials/" \
         "MM_Ger_PostApoTank_NoBlend_FullUV"
mel = unreal.MaterialEditingLibrary
report = {"materials": {}, "master": {}}
PROPERTIES = {n: getattr(unreal.MaterialProperty, n) for n in (
    "MP_BASE_COLOR", "MP_ROUGHNESS", "MP_METALLIC", "MP_SPECULAR", "MP_NORMAL", "MP_AMBIENT_OCCLUSION")
    if hasattr(unreal.MaterialProperty, n)}


def export_texture(texture):
    task = unreal.AssetExportTask()
    task.object = texture
    task.filename = os.path.join(OUT, "textures", texture.get_name() + ".png")
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    unreal.Exporter.run_asset_export_task(task)


def walk(material, node, seen, found, prop):
    if node is None or node.get_path_name() in seen:
        return
    seen.add(node.get_path_name())
    if isinstance(node, unreal.MaterialExpressionTextureBase):
        found.setdefault(node.get_path_name(), {"props": set(), "node": node})["props"].add(prop)
    for child in mel.get_inputs_for_material_expression(material, node) or []:
        walk(material, child, seen, found, prop)


def resolve(path):
    asset = unreal.load_asset(path)
    if asset is None:
        # The folder may differ: search by name.
        name = path.rsplit("/", 1)[1]
        hits = unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_package_name  # noqa: just a marker
        for data in unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons", True):
            if data.split(".")[0].endswith("/" + name):
                return unreal.load_asset(data.split(".")[0])
    return asset


try:
    for path in MATERIALS:
        material = resolve(path)
        if material is None:
            unreal.log_error("TWCAMO missing " + path)
            continue
        found = {}
        if isinstance(material, unreal.MaterialInstance):
            # Instances: their texture parameters, then the parent material's graph.
            for name in mel.get_texture_parameter_names(material):
                texture = mel.get_material_instance_texture_parameter_value(material, name)
                if texture:
                    export_texture(texture)
            parent = material
            while isinstance(parent, unreal.MaterialInstance):
                parent = parent.get_editor_property("parent")
            report["materials"][path.rsplit("/", 1)[1]] = {
                "path": material.get_path_name(), "parent_material": parent.get_path_name() if parent else None,
                "textures": {str(n): (mel.get_material_instance_texture_parameter_value(material, n).get_path_name()
                                      if mel.get_material_instance_texture_parameter_value(material, n) else None)
                             for n in mel.get_texture_parameter_names(material)}}
            continue
        for name, prop in PROPERTIES.items():
            walk(material, mel.get_material_property_input_node(material, prop), set(), found, name)
        base = material.get_path_name()
        for kind in ("TextureSample", "TextureSampleParameter2D", "TextureObject", "TextureObjectParameter"):
            for index in range(300):
                node = unreal.find_object(None, "%s:MaterialExpression%s_%d" % (base, kind, index))
                if node and node.get_path_name() not in found:
                    found[node.get_path_name()] = {"props": {"(reroute)"}, "node": node}
        entry = {"path": material.get_path_name(), "textures": [], "scalars": {}, "vectors": {},
                 "blend": str(material.get_editor_property("blend_mode")),
                 "two_sided": bool(material.get_editor_property("two_sided"))}
        for info in found.values():
            node = info["node"]
            texture = node.get_editor_property("texture")
            if texture is None:
                continue
            export_texture(texture)
            entry["textures"].append({
                "texture": texture.get_path_name(), "feeds": sorted(info["props"]),
                "sampler": str(node.get_editor_property("sampler_type")) if hasattr(node, "sampler_type") or True else "",
                "srgb": bool(texture.get_editor_property("srgb")),
                "size": [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()],
                "node": node.get_name()})
        for name in mel.get_scalar_parameter_names(material):
            entry["scalars"][str(name)] = mel.get_material_default_scalar_parameter_value(material, name)
        for name in mel.get_vector_parameter_names(material):
            value = mel.get_material_default_vector_parameter_value(material, name)
            entry["vectors"][str(name)] = [round(value.r, 4), round(value.g, 4), round(value.b, 4)]
        report["materials"][path.rsplit("/", 1)[1]] = entry
        unreal.log("TWCAMO %s textures=%d" % (material.get_name(), len(entry["textures"])))
    master = unreal.load_asset(MASTER)
    for name in mel.get_texture_parameter_names(master):
        value = mel.get_material_default_texture_parameter_value(master, name)
        report["master"].setdefault("textures", {})[str(name)] = value.get_path_name() if value else None
    for name in mel.get_scalar_parameter_names(master):
        report["master"].setdefault("scalars", {})[str(name)] = mel.get_material_default_scalar_parameter_value(
            master, name)
    for name in mel.get_vector_parameter_names(master):
        value = mel.get_material_default_vector_parameter_value(master, name)
        report["master"].setdefault("vectors", {})[str(name)] = [round(value.r, 4), round(value.g, 4),
                                                                round(value.b, 4)]
    # Instances already on the full-UV master show how vehicles fill it in.
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    users = registry.get_referencers(MASTER, unreal.AssetRegistryDependencyOptions()) or []
    report["master"]["users"] = [str(u) for u in users]
    for user in report["master"]["users"][:4]:
        instance = unreal.load_asset(user)
        if isinstance(instance, unreal.MaterialInstance):
            report["master"].setdefault("examples", {})[user] = {
                str(n): (mel.get_material_instance_texture_parameter_value(instance, n).get_path_name()
                         if mel.get_material_instance_texture_parameter_value(instance, n) else None)
                for n in mel.get_texture_parameter_names(instance)}
    with open(os.path.join(OUT, "gun_materials.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    unreal.log("TWCAMO done")
except Exception:
    unreal.log_error("TWCAMO failed " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
