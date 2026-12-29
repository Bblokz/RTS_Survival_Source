"""Writes the source pictures of ground textures that the project already has to V:/RR_Velbert/terrain/texref/ (reads only)."""
import os

import unreal

OUT = "V:/RR_Velbert/terrain/texref/"
os.makedirs(OUT, exist_ok=True)
G = "/Game/RTS_Survival/Materials/ground/Landscape/"
FOLDERS = ["/Game/Megascans/Surfaces/" + n for n in ("Arid_Soil_Ground_wihhfexbw", "Burnt_Forest_Floor_uhwpehcdy", "Burnt_Forest_Floor_uhxnacwn",
           "Desert_Western_Ground_Gravel_Slate_01_venoehv", "Dried_Grass_wjcpehl")]
FOLDERS += [G + n + "/Textures" for n in ("OreMountains", "UralShield", "Pripyat", "Greenhouse", "Kursk", "Berlin", "CastleGrassDesertDry")]
FOLDERS += ["/Game/DC3Wreckage/Ground/Texture", "/Game/LowPolyForest/Textures/Landscape", "/Game/Brushify/Materials/Landscape/Textures/Cliffs",
            "/Game/Brushify/Materials/Landscape/Textures/Forest", "/Game/Medieval_Environment/Real_Landscape/Core/Textures"]
n = 0
for folder in FOLDERS:
    for path in unreal.EditorAssetLibrary.list_assets(folder, True, False):
        tex = unreal.load_asset(path)
        if not isinstance(tex, unreal.Texture2D):
            continue
        name = tex.get_name()
        task = unreal.AssetExportTask()
        for key, value in dict(object=tex, filename=OUT + name + ".png", automated=True, prompt=False, replace_identical=True).items():
            task.set_editor_property(key, value)
        try:
            ok = unreal.Exporter.run_asset_export_task(task)
        except Exception:
            ok = False
        unreal.log_warning("VELBERT_ tex %s %s %dx%d %s" % (ok, path.split(".")[0], tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), tex.get_editor_property("compression_settings")))
        n += ok
unreal.log_warning("VELBERT_ exported %d" % n)
