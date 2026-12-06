"""M_UI_MiniMap's Opacity pin had UseConstant on, so the engine compiled the constant 1.0 and ignored the wired
round mask: the map always drew opaque and showed outside the circle. UseConstant is protected from Python, so
this calls UMiniMapAssetTools::ClearOpacityConstant (C++, editor only) and saves the material.

Headless (DebugGame editor target built):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -unattended
"""
import traceback

import unreal

PATH = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMap"
OUT = r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/clear_minimap_opacity_constant_out.txt"
out = []
try:
    material = unreal.load_asset(PATH)
    cleared = unreal.MiniMapAssetTools.clear_opacity_constant(material)
    out.append("cleared %s" % cleared)
    if cleared:
        out.append("saved %s" % unreal.EditorAssetLibrary.save_asset(PATH, only_if_is_dirty=False))
except Exception:
    out.append(traceback.format_exc())
with open(OUT, "w") as handle:
    handle.write("\n".join(out))
