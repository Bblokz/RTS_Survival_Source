"""Runs ue_wall_bps.py headless on the DebugGame editor (the build that has bShowPlayerTeamColor)."""
import json, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "InfantryVetCamo"))
import infcamo
W = infcamo.PROJECT + "/Saved/WallTeamColor"
infcamo.wait_for_quiet_baseline()
cmd = [infcamo.ENGINE + "UnrealEditor-Win64-DebugGame-Cmd.exe", infcamo.UPROJECT, "-run=pythonscript",
       "-script=%s --report=%s" % (os.path.join(HERE, "ue_wall_bps.py").replace("\\", "/"), W + "/bps_report.json"),
       "-unattended", "-nullrhi", "-nosplash", "-nop4", "-DisablePlugins=Fab,BpGeneratorUltimate",
       "-abslog=" + W + "/bps.log"]
subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800)
r = json.load(open(W + "/bps_report.json"))
print("\n".join(r["log"]))
print("saved", r["saved"])
print("ERRORS", r["errors"])
