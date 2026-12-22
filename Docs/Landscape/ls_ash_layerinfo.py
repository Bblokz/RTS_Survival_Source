"""Creates CinderAsh_LayerInfo and imports the ash textures for M_RTS_Landscape_DesertPaintable (see ls_ash_build.py).

LayerName is read-only to Python; the console SET trick fills it, but only in a headless run:
    UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>"
"""
import unreal

NAME = "CinderAsh"
DIR = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable"
TEX_DIR = DIR + "/CinderAsh"
SRC = "D:/UE5Projects/RTS_Survival/Saved/IntroPaint/ash/"


def textures():
    for name, normal in (("T_CinderAsh_D", False), ("T_CinderAsh_N", True)):
        task = unreal.AssetImportTask()
        for k, v in dict(filename=SRC + name + ".png", destination_path=TEX_DIR, destination_name=name, automated=True,
                         replace_existing=True, save=False).items():
            task.set_editor_property(k, v)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        t = unreal.load_asset(TEX_DIR + "/" + name)
        t.set_editor_property("srgb", not normal)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal
                              else unreal.TextureCompressionSettings.TC_DEFAULT)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal
                              else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        t.set_editor_property("flip_green_channel", False)
        print("ASH texture", name, unreal.EditorAssetLibrary.save_loaded_asset(t, False), t.blueprint_get_size_x())


def layer_info():
    path = "%s/%s_LayerInfo" % (DIR, NAME)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME + "_LayerInfo", DIR,
                                                                unreal.LandscapeLayerInfoObject, None)
    info = unreal.load_asset(path)
    if str(info.get_editor_property("layer_name")) != NAME:
        unreal.SystemLibrary.execute_console_command(None, "set %s LayerName %s" % (info.get_path_name(), NAME))
    info.set_editor_property("no_weight_blend", False)
    info.set_editor_property("layer_usage_debug_color", unreal.LinearColor(0.10, 0.06, 0.05, 1.0))
    # Never leave a misnamed info on disk: importing a landscape with it crashes.
    if str(info.get_editor_property("layer_name")) != NAME:
        unreal.log_error("ASH layer name is %s, not saved" % info.get_editor_property("layer_name"))
        return
    print("ASH layer info", unreal.EditorAssetLibrary.save_loaded_asset(info, False))


textures()
layer_info()
