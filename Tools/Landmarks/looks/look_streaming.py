"""Writes the texture density data that the material editor normally stores, for the landmark instances. Saves only those.

Instances made by script have none. The game then assumes texture channel 0 (which tiles a lot) and loads a 4096 set at 64 px.
Needs a commandlet with -AllowCommandletRendering. Run again after every look_install.py.
ONLY=MI_LL_Reichstag,... limits the saving. A save is tried for 4 minutes, because a running game or editor can hold the file.
"""
import os
import time
import unreal as X
HOME = "/Game/RTS_Survival/Blueprints/Environment/Landmarks/Looks"
log = lambda s: X.log_warning("PBR " + str(s))
found = X.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(HOME, True)
keep = [a.get_asset() for a in found if str(a.asset_class_path.asset_name) == "MaterialInstanceConstant"]
assert len(keep) == 11, len(keep)
X.SystemLibrary.execute_console_command(None, "BuildMaterialTextureStreamingData")
only = [n for n in os.environ.get("ONLY", "").split(",") if n]
for m in [m for m in keep if not only or m.get_name() in only]:
    m.modify(True)
    end = time.time() + 240
    while not (ok := X.EditorAssetLibrary.save_loaded_asset(m, False)) and time.time() < end:
        time.sleep(3)
    log(f"DENSITY {m.get_name()} saved {ok}")
log("DENSITY DONE")
