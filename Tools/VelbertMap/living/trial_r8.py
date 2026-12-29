"""run_cmdlet.sh trial_r8.py trial_r8 render   Round 8 atlas (deeper timber) from living/r8/ into Velbert/Living_Work/Materials; the instances made by trial_r7.py show it. The things in use stay as they are."""
import os
import sys
import traceback

os.environ["VEL_ONLY"] = "textures"
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living")
import build as b       # noqa: E402

try:
    if b.owner_status() == "AWAY":
        b.DROP, b.HOME, b.MATERIALS = "V:/RR_Velbert/living/r8/", b.TRIAL, b.TRIAL + "/Materials"
        b.build_textures()
except Exception:  # noqa: BLE001
    b.error("trial", traceback.format_exc())
b.log("TRIAL R8 DONE errors:", len(b.REPORT["errors"]))
