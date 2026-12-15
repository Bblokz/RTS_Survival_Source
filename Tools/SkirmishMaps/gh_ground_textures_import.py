"""Import the four SK_Greenhouse ground textures (gh_ground_textures_gen.py) into Unreal (editor Python).

Source: Saved/SkirmishMaps/Greenhouse/ground_textures/T_GH_<Layer>_{D,N}.png
Destination: /Game/RTS_Survival/Materials/ground/Landscape/Greenhouse/Textures
Settings as berlin_textures_import.py: _D sRGB + default compression (roughness in alpha), _N TC_NORMALMAP.
"""
import os

import unreal

LAYERS = ["GHMoss", "GHLeaf", "GHGravel", "GHPeat"]
DEST = "/Game/RTS_Survival/Materials/ground/Landscape/Greenhouse/Textures"
SRC = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/ground_textures"


def _log(msg):
    unreal.log_warning("[GHGroundTextures] " + msg)


def run():
    tasks, kinds = [], []
    for layer in LAYERS:
        for suffix, is_normal in (("D", False), ("N", True)):
            name = "T_GH_%s_%s" % (layer, suffix)
            path = os.path.join(SRC, name + ".png")
            if not os.path.isfile(path):
                _log("missing source " + path)
                continue
            t = unreal.AssetImportTask()
            t.filename, t.destination_path, t.destination_name = path, DEST, name
            t.automated, t.replace_existing, t.save = True, True, True
            tasks.append(t)
            kinds.append((name, is_normal))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    done = 0
    for name, is_normal in kinds:
        tex = unreal.EditorAssetLibrary.load_asset(DEST + "/" + name)
        if tex is None:
            _log("FAILED to load " + name)
            continue
        if is_normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("flip_green_channel", False)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
        else:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
            tex.set_editor_property("srgb", True)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        if unreal.EditorAssetLibrary.save_asset(DEST + "/" + name, only_if_is_dirty=False):
            done += 1
    _log("%d / %d imported into %s" % (done, len(kinds), DEST))
    return done
