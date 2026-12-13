"""Crash collections (GC_AircraftCrash_SM_<frame>) for the Soviet airstrike aircraft, headless."""
import unreal

for name in ("Rus_Yak3", "Rus_MiG21", "Rus_Su2"):
    unreal.SystemLibrary.execute_console_command(None, "RTS.Aircraft.BuildCrashCollections %s Overwrite" % name)
found = unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/Aircraft/CrashCollections", recursive=False)
open("D:/UE5Projects/RTS_Survival/Saved/RusStrike/rs_crash_report.txt", "w").write(
    "\n".join(a for a in found if any(k in a for k in ("Yak3", "MiG21", "Su2"))))
