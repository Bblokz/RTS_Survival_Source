"""Raised Flak 37 pit: set Ger_BXP_GerPit_Flak37's lifted components to absolute heights (committed values + 100).
FR_BXP_FIX_CHECK=1 only reports. Headless -run=pythonscript -nullrhi."""
import os
import unreal
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Flak37"
TARGET_Z = {"Howitzer": 104.0, "ProgressBarWidget": 425.0, "bpSelectionArea": 165.0}
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
bp = unreal.load_asset(BXP)
check = os.environ.get("FR_BXP_FIX_CHECK") == "1"
for h in sds.k2_gather_subobject_data_for_blueprint(bp):
    o = lib.get_object(lib.get_data(h))
    name = o.get_name().replace("_GEN_VARIABLE", "") if o else ""
    if name in TARGET_Z:
        l = o.get_editor_property("relative_location")
        if not check:
            o.set_editor_property("relative_location", unreal.Vector(l.x, l.y, TARGET_Z[name]))
        unreal.log("FR_BXP_FIX %s (%.0f,%.0f,%.0f)%s" % (name, l.x, l.y, l.z, "" if check else " -> z %.0f" % TARGET_Z[name]))
if not check:
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.log("FR_BXP_FIX saved %s" % unreal.EditorAssetLibrary.save_asset(BXP, only_if_is_dirty=False))
