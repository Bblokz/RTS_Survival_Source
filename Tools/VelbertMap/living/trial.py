"""run_cmdlet.sh trial.py trial   The paler steam and stump smoke in Velbert/Living_Work/Fx, for pictures only. The effects in use stay as they are.
Into the game (install window): VEL_PALER=1 VEL_ONLY=fx VEL_FX=Steam,EmberSmoke bash run_cmdlet.sh build.py build_paler"""
import os
import sys

os.environ.update(VEL_PALER="1", VEL_FX="Steam,EmberSmoke")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living")
import build as b       # noqa: E402

if b.owner_status() == "AWAY":
    b.FX = b.ab.FOLDER = b.TRIAL + "/Fx"
    b.ab.RECIPE_FILE = b.DROP + "recipe_trial.json"
    b.ASSETS.make_directory(b.FX)
    b.build_fx()
b.log("TRIAL DONE errors:", len(b.REPORT["errors"]))
