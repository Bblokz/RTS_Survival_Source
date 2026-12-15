"""Creates the four SK_Greenhouse layer infos (GHMoss, GHLeaf, GHGravel, GHPeat) for M_RTS_Landscape_Greenhouse.

LayerName is read-only to Python; the console SET trick fills it, but only in a headless run:

    UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>"
An editor that already holds an unsaved copy of these packages must reload them afterwards.
"""
import unreal

DATA_DIR = "/Game/RTS_Survival/Materials/ground/Landscape/Greenhouse/DATA"
LAYERS = {"GHMoss": (0.25, 0.45, 0.15), "GHLeaf": (0.60, 0.40, 0.15), "GHGravel": (0.60, 0.60, 0.55),
          "GHPeat": (0.15, 0.10, 0.08)}


def run():
    for name, color in LAYERS.items():
        path = "%s/%s_LayerInfo" % (DATA_DIR, name)
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            info = unreal.load_asset(path)
        else:
            unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                name + "_LayerInfo", DATA_DIR, unreal.LandscapeLayerInfoObject, None)
            info = unreal.load_asset(path)
        if str(info.get_editor_property("layer_name")) != name:
            unreal.SystemLibrary.execute_console_command(None, "set %s LayerName %s" % (info.get_path_name(), name))
        info.set_editor_property("no_weight_blend", False)
        info.set_editor_property("layer_usage_debug_color", unreal.LinearColor(color[0], color[1], color[2], 1.0))
        got = str(info.get_editor_property("layer_name"))
        if got != name:
            # Never leave a misnamed info on disk: importing a landscape with it crashes.
            unreal.log_error("[ls_greenhouse_layerinfo] %s has layer name %s, not saved" % (path, got))
            continue
        unreal.EditorAssetLibrary.save_loaded_asset(info, only_if_is_dirty=False)
        unreal.log_warning("[ls_greenhouse_layerinfo] saved %s with layer name %s" % (path, got))


run()
