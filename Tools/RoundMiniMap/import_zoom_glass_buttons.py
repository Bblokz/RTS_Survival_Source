"""Imports the round minimap's zoom glass buttons (T_GlassButton_ZoomIn/ZoomOut_<n|h|p>, drawn by
UISkins/_generator/glass_buttons.py: green plus like the idle-truck button, red minus like the idle-harvester button)
next to the other glass buttons, with the idle-harvester button's texture settings. Headless, -nullrhi is fine."""
import os

import unreal

SOURCE = "D:/UE5Projects/RTS_Survival/UISkins/13_Frontstahl_Gunmetal/GlassButtons"
DESTINATION = "/Game/RTS_Survival/Textures/GameUI/Skins/_Shared/GlassButtons"
REFERENCE = DESTINATION + "/T_GlassButton_Harvester_n"
SETTINGS = ["compression_settings", "lod_group", "mip_gen_settings", "srgb", "never_stream", "filter"]
OUT_FILE = "D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/import_zoom_glass_buttons_out.txt"

out = []
reference = unreal.load_asset(REFERENCE)
tasks = []
for name in ("ZoomIn", "ZoomOut"):
    for state in ("n", "h", "p"):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(SOURCE, "T_GlassButton_%s_%s.png" % (name, state)))
        task.set_editor_property("destination_path", DESTINATION)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", False)
        tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for task in tasks:
    for path in task.get_editor_property("imported_object_paths"):
        texture = unreal.load_asset(path)
        for setting in SETTINGS:
            try:
                texture.set_editor_property(setting, reference.get_editor_property(setting))
            except Exception as error:
                out.append("skip %s on %s: %s" % (setting, path, error))
        package_path = path.split(".")[0]
        out.append("%s saved %s" % (package_path, unreal.EditorAssetLibrary.save_asset(package_path, False)))
open(OUT_FILE, "w").write("\n".join(out))
