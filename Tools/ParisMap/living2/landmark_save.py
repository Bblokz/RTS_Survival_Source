"""Saves the eight landmark Blueprints with landmark_health.apply(). Asks the owner's status and the Shipping build again right before. Only with the orchestrator's word (run by landmark_save.sh)."""
import subprocess, sys
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2")
import landmark_health as LH      # noqa: E402
R = "D:/UE5Projects/RTS_Survival/"
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([LH.HOME[:-1]], True)
owner = subprocess.run(["powershell", "-ExecutionPolicy", "Bypass", "-File", R + "Source/Tools/AgentEditor/status.ps1"], capture_output=True, text=True).stdout.split("\n")[0].strip()
try: ship = "shield-rails-ship" in open(R + "Saved/Paris/locks/build.owner").read()
except OSError: ship = False
if owner != "AWAY" or ship: raise RuntimeError("STOP: owner %s, Shipping build %s: nothing saved" % (owner, ship))
held = []
for k in LH.TABLE:
    try: open(R + "Content/" + LH.path(k)[6:] + ".uasset", "r+b").close()
    except OSError: held.append(k[1])
if held: raise RuntimeError("STOP: held by another program: %s, nothing saved" % held)
say = lambda x: unreal.log("PARLIV2 " + str(x))      # noqa: E731
LH.apply(save=True, say=say); say("LANDMARKS SAVED")
