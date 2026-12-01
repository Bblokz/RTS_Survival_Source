"""Nomadic expand / pack-up buttons (DT_TruckButtons) show the placard portraits (owner 2026-12-01).

In a running editor (no os/glob: the UECP bridge sandbox refuses them):
  exec(open(r"D:/UE5Projects/RTS_Survival/Source/Tools/TacticalIconBackgrounds/fill_nomadic_truck_buttons.py").read())

1. Imports Placard/Ger/Ger_Buildings/Nomadic/T_Ger_NomadicTruck_<B>.png (placard_portraits.py plans/nomadic_trucks.txt
   output: clean truck render + the same icons as the building) with the texture settings of the old truck portrait,
   and makes SB_Ger_NomadicTruck_<B> next to it.
2. DT_TruckButtons row Nomadic_Ger<B>: BuildingBrush (expand button, shown on the truck) -> SB_Ger_Nomadic_<B> (deployed
   building + icons, made by fill_nomadic_portraits.py); TruckBrush (pack-up button, shown on the building) ->
   SB_Ger_NomadicTruck_<B>. Adds the Metal Vault row, which did not exist.
Tooltips and the Rus / None / Training Centre rows are left alone. Logs NOMADIC_TRUCK_BUTTONS lines.
"""
import json

import unreal

PNG_DIR = "D:/UE_Assets/Icons/TrainingUI/Placard/Ger/Ger_Buildings/Nomadic"
FOLDER = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/Ger_Buildings/Nomadic"
SETTINGS_FROM = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/Ger_Buildings/GerHQ/T_Ger_HQTruck"
TABLE = "/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/TruckButtons/DT_TruckButtons"
KEPT_SETTINGS = ("compression_settings", "lod_group", "mip_gen_settings", "srgb", "never_stream", "filter",
                 "max_texture_size", "compression_no_alpha")
BRUSH_TEMPLATE = "/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/TruckButtons/Brushes/Ger/Hq/SB_GerHqTruck"
LOCTEXT_NAMESPACE = "[EB13DFD0689072F2066C354AEF9FA736]"

# Portrait name -> DT_TruckButtons row (Nomadic_ + ENomadicSubtype name; the HQ row is spelled GerHQ).
ROWS = {
    "HQ": "Nomadic_GerHQ",
    "Refinery": "Nomadic_GerRefinery",
    "MetalVault": "Nomadic_GerMetalVault",
    "GammaFacility": "Nomadic_GerGammaFacility",
    "LightSteelForge": "Nomadic_GerLightSteelForge",
    "Barracks": "Nomadic_GerBarracks",
    "MechanizedDepot": "Nomadic_GerMechanizedDepot",
    "Armory": "Nomadic_GerArmory",
    "CommunicationCenter": "Nomadic_GerCommunicationCenter",
    "MedTankFactory": "Nomadic_GerMedTankFactory",
    "Airbase": "Nomadic_GerAirbase",
    "ExperimentalUnitsFactory": "Nomadic_GerExperimentalUnitsFactory",
}
# Rows that did not exist: (truck tooltip, building tooltip).
NEW_ROWS = {"Nomadic_GerMetalVault": ("Convert back into truck", "Convert into Metal Vault")}


def log(text):
    unreal.log_warning("NOMADIC_TRUCK_BUTTONS " + text)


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
    # Same brush settings (size, draw type) as the old truck button brush; only the picture changes.
    brush = unreal.load_asset(BRUSH_TEMPLATE).get_editor_property("brush")
    brush.set_editor_property("resource_object", texture)
    asset.set_editor_property("brush", brush)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def brush_ref(path):
    name = path.rsplit("/", 1)[-1]
    return "/Script/Engine.SlateBrushAsset'%s.%s'" % (path, name)


def loctext(text, key):
    return 'NSLOCTEXT("%s", "%s", "%s")' % (LOCTEXT_NAMESPACE, key, text.replace('"', '\\"'))


def main():
    old = unreal.load_asset(SETTINGS_FROM)
    settings = {name: old.get_editor_property(name) for name in KEPT_SETTINGS}
    truck_brushes, building_brushes = {}, {}
    for portrait in ROWS:
        building = FOLDER + "/SB_Ger_Nomadic_" + portrait
        if unreal.EditorAssetLibrary.does_asset_exist(building):
            building_brushes[portrait] = brush_ref(building)
        else:
            log("FAIL no building brush SB_Ger_Nomadic_" + portrait)
        name = "T_Ger_NomadicTruck_" + portrait
        if not unreal.Paths.file_exists(PNG_DIR + "/" + name + ".png"):
            log("FAIL no png for " + name)
            continue
        texture = import_portrait(name, settings)
        brush = make_brush("SB_Ger_NomadicTruck_" + portrait, texture)
        truck_brushes[portrait] = brush_ref(brush.get_path_name().split(".")[0])
    table = unreal.load_asset(TABLE)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    by_name = {row["Name"]: row for row in rows}
    for row_name, (truck_tip, building_tip) in NEW_ROWS.items():
        if row_name in by_name:
            continue
        row = dict(by_name["Nomadic_GerRefinery"])
        row["Name"] = row_name
        row["TruckTooltip"] = loctext(truck_tip, row_name + "_TruckTooltip")
        row["BuildingTooltip"] = loctext(building_tip, row_name + "_BuildingTooltip")
        rows.append(row)
        by_name[row_name] = row
        log("added row " + row_name)
    for portrait, row_name in ROWS.items():
        row = by_name.get(row_name)
        if row is None:
            log("FAIL no row " + row_name)
            continue
        if portrait in building_brushes:
            row["BuildingBrush"] = building_brushes[portrait]
        if portrait in truck_brushes:
            row["TruckBrush"] = truck_brushes[portrait]
        log("row %s building=%s truck=%s" % (row_name, portrait in building_brushes, portrait in truck_brushes))
    touched = set(ROWS.values())
    untouched = {row["Name"]: json.dumps(row, sort_keys=True) for row in rows if row["Name"] not in touched}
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
    log("done trucks=%d buildings=%d rows=%d table_saved=%s"
        % (len(truck_brushes), len(building_brushes), len(rows), saved))


main()
