"""Lists the rows of the training and expansion tables whose picture has no entry in the tactical icon catalog.
Reads only. Run: sh Source/Tools/UnitDescriptions/run_headless.sh list_pictures_without_icons.py"""
import json
import re

import unreal

TABLES = ["/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionItems/DT_Items"]


def picture_of(row):
    for value in row.values():
        text = json.dumps(value)
        found = re.search(r"/Game/[^'\"\\]+", text)
        if found and ("Texture2D" in text or "SlateBrushAsset" in text):
            asset = unreal.load_asset(found.group(0))
            if isinstance(asset, unreal.SlateBrushAsset):
                asset = asset.get_editor_property("brush").get_editor_property("resource_object")
            if asset:
                return asset.get_path_name().split(".")[0]
    return ""


TABLES.append("/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions")
catalog = unreal.load_asset("/Game/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Placard/DA_TacticalIconCatalog")
known = {str(key).lower() for key in catalog.get_editor_property("portraits").keys()}
for path in TABLES:
    table = unreal.load_asset(path)
    for row in json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table)):
        picture = picture_of(row)
        if picture.lower() not in known:
            unreal.log_warning("UNITDESC NOICON %s %s" % (row["Name"], picture))
