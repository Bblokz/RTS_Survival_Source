"""Read only: how Ger_Berlin's mission manager starts ambience and battle music, and what is in the ruined city's ambience."""
import sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity")
from lct_common import *      # noqa: F401,F403
d = unreal.load_asset("/Game/RTS_Survival/Sounds/Ambience/DA_Ambience_RuinedCity"); log("AMBIENCE", d.export_text() if hasattr(d, "export_text") else "")
for p in ("bed_tracks", "one_shot_groups", "bed_volume"):
    try: v = d.get_editor_property(p); log("AMB", p, [x.export_text() for x in v] if hasattr(v, "__iter__") else v)
    except Exception as e: log("AMB", p, str(e)[:200])      # noqa: BLE001
world = unreal.load_asset("/Game/RTS_Survival/Maps/GermanCampaign/Ger_Berlin") if False else None
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets(unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Blueprint")], package_paths=["/Game/RTS_Survival"], recursive_paths=True)):
    n = str(a.asset_name)
    if "MissionManager" not in n: continue
    c = generated(str(a.package_name)); cdo = unreal.get_default_object(c) if c else None
    if cdo is None or not isinstance(cdo, unreal.MissionManager): continue
    row = {}
    for p in ("M_AmbienceType", "bUseDynamicBattleMusic", "DynamicMusicProfile"):
        try: v = cdo.get_editor_property(p); row[p] = v.export_text() if hasattr(v, "export_text") else str(v)
        except Exception as e: row[p] = str(e)[:120]      # noqa: BLE001
    log("MANAGER", a.package_name, row)
log("DONE")
