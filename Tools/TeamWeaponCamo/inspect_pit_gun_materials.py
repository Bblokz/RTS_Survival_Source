"""Headless, read-only: exports the source textures of the German pit guns that need their own veterancy camo
(Flak 88 pit gun, Puppchen / Panzerschreck pit guns on the German infantry weapon atlas), lists the expressions of
their materials (to see how M_GerSmallPit_Gun maps UVs into the atlas) and the slot names and materials of the Rail
Pak gun next to the Pak 40 team weapon. Writes Saved/TeamWeaponCamo/weapons/pit_gun_materials.json and textures/*.png.
Usage (via run_twcamo_editor.sh): inspect_pit_gun_materials.py
"""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons"
FLAK = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Flak88/"
TEXTURES = [FLAK + "Textures/Flak88_01_BC", FLAK + "Textures/Flak88_02_BC", FLAK + "Textures/Flak88_01_N",
            FLAK + "Textures/Flak88_02_N",
            "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MMaterial/T_Ger_InfWeapons_Base_atlas",
            "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MMaterial/T_Ger_InfWeapons_Normal_Atlas"]
MATERIALS = [FLAK + "Materials/M_Flak88_01", FLAK + "Materials/M_Flak88_02",
             "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/M_GerSmallPit_Gun"]
MESHES = ["/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/RailPakBunker/Mesh/SK_Pak40Rail",
          "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Mesh/Sk_FullAnimPak40TW",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/Flak88/SK_GerFlak88Pit_Gun"]
report = {"textures": {}, "materials": {}, "meshes": {}}


def log(text):
    unreal.log("TWCAMO " + text)


def export_texture(path):
    texture = unreal.load_asset(path)
    if texture is None:
        report["textures"][path] = "missing"
        return
    task = unreal.AssetExportTask()
    task.object = texture
    task.filename = os.path.join(OUT, "textures", texture.get_name() + ".png")
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    unreal.Exporter.run_asset_export_task(task)
    report["textures"][path] = {"size": [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()],
                                "srgb": bool(texture.get_editor_property("srgb"))}


def describe_expression(expression):
    entry = {"class": expression.get_class().get_name(), "name": expression.get_name()}
    for prop in ("texture", "coordinate_index", "u_tiling", "v_tiling", "parameter_name", "default_value", "r",
                 "material_function", "const_coordinate"):
        try:
            value = expression.get_editor_property(prop)
        except Exception:
            continue
        entry[prop] = value.get_path_name() if hasattr(value, "get_path_name") else str(value)
    return entry


def describe_material(path):
    material = unreal.load_asset(path)
    if material is None:
        report["materials"][path] = "missing"
        return
    entry = {"class": material.get_class().get_name(), "expressions": []}
    expressions = []
    try:
        expressions = list(material.get_editor_property("expressions"))
    except Exception:
        try:
            expressions = list(material.get_editor_property("editor_only_data").get_editor_property("expression_collection")
                               .get_editor_property("expressions"))
        except Exception:
            entry["error"] = traceback.format_exc().splitlines()[-1]
    for expression in expressions:
        entry["expressions"].append(describe_expression(expression))
    report["materials"][path] = entry


def describe_mesh(path):
    mesh = unreal.load_asset(path)
    slots = []
    for slot in mesh.get_editor_property("materials"):
        material = slot.get_editor_property("material_interface")
        slots.append({"slot_name": str(slot.get_editor_property("material_slot_name")),
                      "imported_name": str(slot.get_editor_property("imported_material_slot_name")),
                      "material": material.get_path_name() if material else None})
    report["meshes"][path] = slots


try:
    os.makedirs(os.path.join(OUT, "textures"), exist_ok=True)
    for path in TEXTURES:
        export_texture(path)
    for path in MATERIALS:
        describe_material(path)
    for path in MESHES:
        describe_mesh(path)
    with open(os.path.join(OUT, "pit_gun_materials.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    log("pit gun materials done " + json.dumps(report["meshes"])[:900])
except Exception:
    unreal.log_error("TWCAMO failed " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
