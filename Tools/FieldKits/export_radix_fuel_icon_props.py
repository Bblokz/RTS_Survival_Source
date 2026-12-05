"""Exports the props of the Radix Fuel Injection tech icon (the FieldSupply fuel jerrycan and the engine-deck muffler)
as OBJ plus the textures their materials use (TGA), for the Blender PBR icon render. Read-only on the project.
Headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
  -script=D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/export_radix_fuel_icon_props.py -unattended -nullrhi
Writes Saved/FieldKits/RadixFuelIcons/props/<Mesh>.obj, <Texture>.tga and props.json (slots -> texture params).
"""
import json
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RadixFuelIcons/props/"
MESHES = [
    "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/FieldSupply/SM_BF_Jerrycan_Fuel",
    "/Game/RTS_Survival/SpecialEffects/AllExplosions/Mesh/EngineDeck/SM_EngineDeck_Muffler",
]


def export(asset, filename, options=None):
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = filename
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    if options is not None:
        task.options = options
    return unreal.Exporter.run_asset_export_task(task)


def material_textures(material):
    """Texture parameter name -> texture path, following material instances up to their parent."""
    result = {}
    current = material
    while current is not None:
        if isinstance(current, unreal.MaterialInstance):
            for value in current.get_editor_property("texture_parameter_values"):
                name = str(value.get_editor_property("parameter_info").get_editor_property("name"))
                texture = value.get_editor_property("parameter_value")
                if texture is not None and name not in result:
                    result[name] = texture.get_path_name()
            current = current.get_editor_property("parent")
            continue
        for texture in unreal.MaterialEditingLibrary.get_used_textures(current):
            result.setdefault(texture.get_name(), texture.get_path_name())
        current = None
    return result


def main():
    os.makedirs(OUT, exist_ok=True)
    report = {}
    for path in MESHES:
        mesh = unreal.load_asset(path)
        if mesh is None:
            unreal.log_error("RADIXFUEL_ICON_EXPORT missing " + path)
            continue
        # OBJ, not FBX: the FBX exporter is not trusted under -nullrhi.
        ok = export(mesh, OUT + mesh.get_name() + ".obj")
        slots = []
        for slot in mesh.get_editor_property("static_materials"):
            material = slot.get_editor_property("material_interface")
            textures = material_textures(material) if material else {}
            for texture_path in textures.values():
                texture = unreal.load_asset(texture_path.split(".")[0])
                if texture is not None:
                    export(texture, OUT + texture.get_name() + ".tga")
            slots.append({"slot": str(slot.get_editor_property("material_slot_name")),
                          "material": material.get_path_name() if material else None, "textures": textures})
        bounds = mesh.get_bounding_box()
        report[mesh.get_name()] = {"ue_path": path, "obj_ok": bool(ok), "slots": slots,
                                   "bounds_min": [bounds.min.x, bounds.min.y, bounds.min.z],
                                   "bounds_max": [bounds.max.x, bounds.max.y, bounds.max.z]}
        unreal.log("RADIXFUEL_ICON_EXPORT %s obj=%s slots=%d" % (mesh.get_name(), ok, len(slots)))
    with open(OUT + "props.json", "w") as handle:
        json.dump(report, handle, indent=1)
    unreal.log("RADIXFUEL_ICON_EXPORT RESULT done %d" % len(report))


main()
