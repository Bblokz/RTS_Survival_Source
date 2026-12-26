"""Imports the sheet of colours (textures.py) into a small project of its own, Saved/Warsaw/livingcity/stage, under the same /Game path and with the settings
of the old one. For the case that an editor holds the real file: `python stage_atlas.py` (outside Unreal) then waits for a free moment and moves it in."""
import os, sys, time
ROOT = "D:/UE5Projects/RTS_Survival/"; REL = "Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Materials/T_WAR_LCT_Atlas.uasset"; STAGE = ROOT + "Saved/Warsaw/livingcity/stage/"
try:
    import unreal
    P = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Materials"; task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name, task.automated, task.replace_existing, task.save = ROOT + "Saved/Warsaw/livingcity/textures/T_WAR_LCT_Atlas.png", P, "T_WAR_LCT_Atlas", True, True, False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task]); t = unreal.load_asset(P + "/T_WAR_LCT_Atlas"); t.set_editor_property("srgb", True); t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    unreal.log_warning("WARLCT staged %s %dx%d %s" % (unreal.EditorAssetLibrary.save_asset(P + "/T_WAR_LCT_Atlas", False), t.blueprint_get_size_x(), t.blueprint_get_size_y(), t.get_path_name()))
except ImportError:
    end = time.time() + 60 * float(sys.argv[1] if len(sys.argv) > 1 else 240)
    while time.time() < end:
        try: os.replace(STAGE + REL, ROOT + REL); print("moved in at", time.strftime("%H:%M:%S")); break
        except PermissionError: time.sleep(2)
    else: print("still held"); sys.exit(1)
