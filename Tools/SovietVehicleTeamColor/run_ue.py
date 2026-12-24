"""run_ue.py <script.py> <tag> [--key=value ...]: runs a script headless (-nullrhi, or --gpu to draw) and prints its log, saves and errors.
Report and log go to Saved/SovietVehicleTeamColor/."""
import json, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "InfantryVetCamo"))
import infcamo
W = infcamo.PROJECT + "/Saved/SovietVehicleTeamColor"
os.makedirs(W, exist_ok=True)
script, tag, extra = sys.argv[1], sys.argv[2], [a for a in sys.argv[3:] if a != "--gpu"]
# --gpu: draw for real, offscreen. Take the shared render lock first.
DRAW = ["-AllowCommandletRendering", "-RenderOffscreen"] if "--gpu" in sys.argv else ["-nullrhi"]
# UE_CMD picks another build, e.g. UnrealEditor-Win64-DebugGame-Cmd.exe
ENGINE = infcamo.ENGINE + os.environ.get("UE_CMD", "UnrealEditor-Cmd.exe")
rep = "%s/%s.json" % (W, tag)
if os.path.exists(rep):
    os.remove(rep)
infcamo.wait_for_quiet_baseline()
subprocess.run([ENGINE, infcamo.UPROJECT, "-run=pythonscript",
                "-script=%s --report=%s %s" % (os.path.join(HERE, script).replace("\\", "/"), rep, " ".join(extra)),
                "-unattended", *DRAW, "-nosplash", "-nop4", "-DisablePlugins=Fab,BpGeneratorUltimate",
                "-abslog=%s/%s.log" % (W, tag)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800)
r = json.load(open(rep))
print("\n".join(r.get("log", [])))
print("saved", json.dumps(r.get("saved", {}), indent=1))
print("ERRORS", r.get("errors"))
