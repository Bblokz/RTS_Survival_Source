"""run_ue.py <script.py> <tag> [--key=value ...]: runs a script headless (-nullrhi) and prints its log, saves and errors.
Report and log go to Saved/SovietGunTeamColor/."""
import json, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "InfantryVetCamo"))
import infcamo
W = infcamo.PROJECT + "/Saved/SovietGunTeamColor"
os.makedirs(W, exist_ok=True)
script, tag, extra = sys.argv[1], sys.argv[2], sys.argv[3:]
rep = "%s/%s.json" % (W, tag)
if os.path.exists(rep):
    os.remove(rep)
infcamo.wait_for_quiet_baseline()
subprocess.run([infcamo.ENGINE + "UnrealEditor-Cmd.exe", infcamo.UPROJECT, "-run=pythonscript",
                "-script=%s --report=%s %s" % (os.path.join(HERE, script).replace("\\", "/"), rep, " ".join(extra)),
                "-unattended", "-nullrhi", "-nosplash", "-nop4", "-DisablePlugins=Fab,BpGeneratorUltimate",
                "-abslog=%s/%s.log" % (W, tag)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800)
r = json.load(open(rep))
print("\n".join(r.get("log", [])))
print("saved", json.dumps(r.get("saved", {}), indent=1))
print("ERRORS", r.get("errors"))
