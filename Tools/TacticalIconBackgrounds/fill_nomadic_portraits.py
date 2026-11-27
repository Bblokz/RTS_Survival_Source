"""Nomadic vehicle portraits = the deployed building with its placard icons (owner 2026-11-27, plans/nomadic.txt).

In a running editor (no os/glob: the UECP bridge sandbox refuses them):
  exec(open(r"D:/UE5Projects/RTS_Survival/Source/Tools/TacticalIconBackgrounds/fill_nomadic_portraits.py").read())

1. Imports Placard/Ger/Ger_Buildings/Nomadic/T_Ger_Nomadic_<B>.png (placard_portraits.py plans/nomadic.txt output) to
   /Game/.../UnitIcons/Ger/Ger_Buildings/Nomadic with the texture settings of the old truck portrait.
2. Creates or updates SB_Ger_Nomadic_<B> (Slate brush asset) for each.
3. Points the Train_Nomadic_<Subtype> rows of DT_TrainingOptions at those brushes (training UI, action UI portrait,
   info takeover defaults) and adds the Armory and Experimental Units Factory rows, which did not exist.
The old truck / building textures and their brushes are left alone: the deploy info takeovers and the card menu show them.
Then run fill_tactical_icon_catalog.py so the unit description lists the icons. Logs NOMADIC_PORTRAITS lines.
"""
import json

import unreal

PNG_DIR = "D:/UE_Assets/Icons/TrainingUI/Placard/Ger/Ger_Buildings/Nomadic"
FOLDER = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/Ger_Buildings/Nomadic"
SETTINGS_FROM = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/Ger_Buildings/GerHQ/T_Ger_HQTruck"
TABLE = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions"
KEPT_SETTINGS = ("compression_settings", "lod_group", "mip_gen_settings", "srgb", "never_stream", "filter",
                 "max_texture_size", "compression_no_alpha")
BRUSH_TEMPLATE = "/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/TruckButtons/Brushes/Ger/Hq/SB_GerHqTruck"
LOCTEXT_NAMESPACE = "[E6F7362722B541D588886DE233734EE8]"

# Portrait name -> DT_TrainingOptions rows (Train_ + ENomadicSubtype name; the depot has a second, duplicate row).
ROWS = {
    "HQ": ["Train_Nomadic_GerHq"],
    "Refinery": ["Train_Nomadic_GerRefinery"],
    "MetalVault": ["Train_Nomadic_GerMetalVault"],
    "GammaFacility": ["Train_Nomadic_GerGammaFacility"],
    "LightSteelForge": ["Train_Nomadic_GerLightSteelForge"],
    "Barracks": ["Train_Nomadic_GerBarracks"],
    "MechanizedDepot": ["Train_Nomadic_GerMechanizedDepot", "Train_Nomadic_GerMechanizedDepot_0"],
    "Armory": ["Train_Nomadic_GerArmory"],
    "CommunicationCenter": ["Train_Nomadic_GerCommunicationCenter"],
    "MedTankFactory": ["Train_Nomadic_GerMedTankFactory"],
    "Airbase": ["Train_Nomadic_GerAirbase"],
    "ExperimentalUnitsFactory": ["Train_Nomadic_GerExperimentalUnitsFactory"],
}
# Rows that did not exist: (title, tooltip, description).
NEW_ROWS = {
    "Train_Nomadic_GerArmory": ("Armory Truck", "Armory Truck", "Converts into the <Text_Armor>Armory</>."),
    "Train_Nomadic_GerExperimentalUnitsFactory": (
        "Experimental Factory Truck", "Experimental Factory Truck",
        "Converts into the Experimental Units Factory which allows for construction of <Text_Armor>heavy tanks</>."),
}


def log(text):
    unreal.log_warning("NOMADIC_PORTRAITS " + text)


def import_portrait(name, settings):
    task = unreal.AssetImportTask()
    task.filename = PNG_DIR + "/" + name + ".png"
    task.destination_path = FOLDER
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(FOLDER + "/" + name)
    for setting, value in settings.items():
        texture.set_editor_property(setting, value)
    unreal.EditorAssetLibrary.save_loaded_asset(texture, False)
    return texture


def make_brush(name, texture):
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.load_asset(path)
    else:
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, unreal.SlateBrushAsset, unreal.SlateBrushAssetFactory())
    # Same brush settings (size, draw type) as the old truck brush; only the picture changes.
    brush = unreal.load_asset(BRUSH_TEMPLATE).get_editor_property("brush")
    brush.set_editor_property("resource_object", texture)
    asset.set_editor_property("brush", brush)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def loctext(text, key):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (LOCTEXT_NAMESPACE, key, text.replace('"', '\\"'))


def main():
    old = unreal.load_asset(SETTINGS_FROM)
    settings = {name: old.get_editor_property(name) for name in KEPT_SETTINGS}
    brush_paths = {}
    for portrait in ROWS:
        name = "T_Ger_Nomadic_" + portrait
        if not unreal.Paths.file_exists(PNG_DIR + "/" + name + ".png"):
            log("FAIL no png for " + portrait)
            continue
        texture = import_portrait(name, settings)
        brush = make_brush("SB_Ger_Nomadic_" + portrait, texture)
        brush_paths[portrait] = "/Script/Engine.SlateBrushAsset'%s.%s'" % (brush.get_path_name().split(".")[0],
                                                                            brush.get_name())
    table = unreal.load_asset(TABLE)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    by_name = {row["Name"]: row for row in rows}
    template = by_name["Train_Nomadic_GerMedTankFactory"]
    for row_name, (title, tooltip, description) in NEW_ROWS.items():
        if row_name in by_name:
            continue
        row = dict(template)
        row["Name"] = row_name
        row["Title"] = loctext("<Text_Title>%s</>" % title, row_name + "_Title")
        row["Tooltip"] = loctext(tooltip, row_name + "_Tooltip")
        row["Description"] = loctext(description, row_name + "_Description")
        rows.append(row)
        by_name[row_name] = row
        log("added row " + row_name)
    for portrait, row_names in ROWS.items():
        for row_name in row_names:
            if portrait in brush_paths and row_name in by_name:
                by_name[row_name]["ImageBrush"] = brush_paths[portrait]
                log("row %s -> SB_Ger_Nomadic_%s" % (row_name, portrait))
    untouched = {row["Name"]: json.dumps(row, sort_keys=True) for row in rows
                 if row["Name"] not in NEW_ROWS and not any(row["Name"] in names for names in ROWS.values())}
    unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows))
    after = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    changed = [row["Name"] for row in after
               if row["Name"] in untouched and json.dumps(row, sort_keys=True) != untouched[row["Name"]]]
    if len(after) != len(rows) or changed:
        # The JSON round trip altered rows it should not touch: throw the edit away instead of saving it.
        unreal.EditorLoadingAndSavingUtils.reload_packages([table.get_outermost()])
        log("FAIL table round trip changed %d rows (%s), count %d vs %d; table reloaded, not saved"
            % (len(changed), ", ".join(changed[:5]), len(after), len(rows)))
        return
    saved = unreal.EditorAssetLibrary.save_loaded_asset(table, False)
    log("done portraits=%d rows=%d table_saved=%s" % (len(brush_paths), len(rows), saved))


main()
