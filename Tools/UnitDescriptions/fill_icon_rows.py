"""Fills the picture list of DA_TacticalIconCatalog from tactical_icon_catalog.json, without importing the badges again.
Use fill_tactical_icon_catalog.py instead when a plan brings a new badge.
Run: sh Source/Tools/UnitDescriptions/run_headless.sh fill_icon_rows.py"""
import json

import unreal

CATALOG_JSON = "D:/UE5Projects/RTS_Survival/Source/Tools/TacticalIconBackgrounds/tactical_icon_catalog.json"
CATALOG = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Placard/DA_TacticalIconCatalog"

with open(CATALOG_JSON, encoding="utf-8") as handle:
    wanted = json.load(handle)["portraits"]
catalog = unreal.load_asset(CATALOG)
known_icons = {str(key).lower() for key in catalog.get_editor_property("icons").keys()}
portraits = unreal.Map(unreal.Name, unreal.TacticalPortraitIcons)
for path, pair in wanted.items():
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.log_warning("UNITDESC no picture " + path)
        continue
    missing = [spec for spec in pair if spec and spec.lower() not in known_icons]
    if missing:
        unreal.log_warning("UNITDESC PROBLEM no icon %s for %s" % (missing, path))
        continue
    entry = unreal.TacticalPortraitIcons()
    entry.set_editor_property("left_icon", unreal.Name(pair[0] or "None"))
    entry.set_editor_property("right_icon", unreal.Name(pair[1] or "None"))
    portraits[unreal.Name(path)] = entry
before = len(catalog.get_editor_property("portraits"))
catalog.set_editor_property("portraits", portraits)
saved = unreal.EditorAssetLibrary.save_loaded_asset(catalog, False)
unreal.log_warning("UNITDESC icon rows before=%d now=%d saved=%s" % (before, len(portraits), saved))
