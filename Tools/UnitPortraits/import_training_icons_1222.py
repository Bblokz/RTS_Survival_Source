"""Import the five December 22 placards with the UE 5.5 PythonScript commandlet."""
import json
from pathlib import Path

import unreal


SAVED = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()))
ICON_DIR = SAVED / "UnitPortraits/gaps_1222_icons"
ICON_ROOT = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger"
REFERENCE = ICON_ROOT + "/LightTanks/T_Ger_LightTank_JagdPz"
TABLE = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions"
DT = unreal.DataTableFunctionLibrary
ASSETS = unreal.EditorAssetLibrary

# Folder, texture, title and description. Unit and weapon data come from CPPGameState.cpp.
ROWS = {
    "Train_Tank_Wespe": (
        "LightTanks", "T_Ger_LightTank_Wespe", "Wespe",
        "A self-propelled <Text_Armor>105mm howitzer</> on a Panzer II hull. "
        "Keep it behind the line. The open top leaves the <Text_Bad>crew exposed</>."),
    "Train_Tank_Sdkfz251_Transport": (
        "ArmoredCar", "T_Ger_ArmoredCar_Sdkfz251_Transport", "Sdkfz. 251 Transport",
        "An armored half-track that <Text_Armor>carries infantry</> into battle. "
        "It can back out at the same speed it drives forward."),
    "Train_Tank_Panzerwerfer": (
        "ArmoredCar", "T_Ger_ArmoredCar_Panzerwerfer", "Panzerwerfer",
        "A half-track that fires a salvo of <Text_Armor>ten 150mm rockets</>. "
        "Pull back while the crew reloads. It takes <Text_Bad>30 seconds</>."),
    "Train_Squad_Ger_LMGSquad": (
        "Squads", "T_Ger_Squad_LMGSquad", "LMG Squad",
        "Hardened infantry with <Text_Armor>light machine guns</>. "
        "Dig in and point the guns down the enemy's line of approach."),
    "Train_Squad_Ger_IronStorm": (
        "Squads", "T_Ger_Squad_IronStorm", "Iron Storm",
        "Elite infantry in <Text_Armor>heavy armor</>. They keep their nerve under fire "
        "and move as fast as regular infantry."),
}


def save(path):
    if not ASSETS.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("Could not save " + path)


def import_icon(folder, stem):
    destination = ICON_ROOT + "/" + folder
    path = destination + "/" + stem
    task = unreal.AssetImportTask()
    task.filename = str(ICON_DIR / (stem + ".png"))
    task.destination_path = destination
    task.destination_name = stem
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(path)
    if not texture or texture not in task.get_objects():
        raise RuntimeError("Failed to import " + stem)
    reference = unreal.load_asset(REFERENCE)
    for key in ("compression_settings", "lod_group", "mip_gen_settings", "srgb",
                "never_stream", "filter", "max_texture_size"):
        texture.set_editor_property(key, reference.get_editor_property(key))
    save(path)

    brush_path = path + "_Brush"
    if ASSETS.does_asset_exist(brush_path):
        asset = unreal.load_asset(brush_path)
    else:
        asset = ASSETS.duplicate_asset(REFERENCE + "_Brush", brush_path)
    if not asset or asset.get_path_name() != brush_path + "." + stem + "_Brush":
        raise RuntimeError("Unexpected brush asset for " + stem)
    # The property is a live view into its owner. Edit only the destination's struct.
    brush = asset.get_editor_property("brush")
    brush.set_editor_property("resource_object", texture)
    asset.set_editor_property("brush", brush)
    save(brush_path)
    return asset.get_path_name()


def make_row(name, title, description, brush):
    def localized(field, value):
        return 'NSLOCTEXT("TrainingOptions", "%s_%s", %s)' % (name, field, json.dumps(value))

    return {
        "Name": name,
        "ImageBrush": "/Script/Engine.SlateBrushAsset'%s'" % brush,
        "Description": localized("Description", description),
        "Tooltip": localized("Tooltip", title),
        "Title": localized("Title", "<Text_Title>%s</>" % title),
    }


def snapshot(table):
    rows = json.loads(DT.export_data_table_to_json_string(table))
    indexed = {row["Name"].casefold(): row for row in rows}
    if len(indexed) != len(rows) or len(rows) != len(DT.get_data_table_row_names(table)):
        raise RuntimeError("Incomplete or duplicate training rows")
    return indexed


def main():
    table = unreal.load_asset(TABLE)
    before = snapshot(table)
    pending = {name: data for name, data in ROWS.items() if name.casefold() not in before}
    if not pending:
        unreal.log("All five training rows already exist")
        return
    for folder, stem, _, _ in pending.values():
        if not (ICON_DIR / (stem + ".png")).is_file():
            raise FileNotFoundError(stem + ".png")
        for row in before.values():
            if ("/" + stem + "_Brush.").casefold() in str(row["ImageBrush"]).casefold():
                raise RuntimeError("Brush already used by " + row["Name"])

    additions = [make_row(name, title, description, import_icon(folder, stem))
                 for name, (folder, stem, title, description) in pending.items()]
    # UE 5.5's AddDataTableRow is a Blueprint custom thunk. Python fills the whole
    # table, so pass existing records through verbatim and verify before saving.
    if snapshot(table) != before:
        raise RuntimeError("Training rows changed during icon import")
    original = list(before.values())
    try:
        if not DT.fill_data_table_from_json_string(table, json.dumps(original + additions)):
            raise RuntimeError("Training table import failed")
        after = snapshot(table)
        changed = [row["Name"] for key, row in before.items() if after.get(key) != row]
        if changed or len(after) != len(before) + len(additions):
            raise RuntimeError("Unexpected row count or changed rows: %s" % changed)
        for row in additions:
            actual = after[row["Name"].casefold()]
            brush_path = row["ImageBrush"].split("'")[1]
            if brush_path not in str(actual["ImageBrush"]) or not all(
                    actual[field] for field in ("Title", "Tooltip", "Description")):
                raise RuntimeError("Invalid training row " + row["Name"])
    except Exception:
        if not DT.fill_data_table_from_json_string(table, json.dumps(original)) or snapshot(table) != before:
            raise RuntimeError("Could not restore training rows in memory. Close without saving.")
        raise
    save(TABLE)
    unreal.log("Preserved %d training rows and added %s" % (len(before), ", ".join(pending)))


main()
