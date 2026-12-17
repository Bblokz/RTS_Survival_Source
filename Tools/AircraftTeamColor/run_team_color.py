import os, sys, json
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "InfantryVetCamo"))
import infcamo
HERE = os.path.dirname(os.path.abspath(__file__))
WORK = infcamo.PROJECT + "/Saved/AircraftTeamColor"
infcamo.HERE = HERE
report = WORK + "/team_color_report.json"
infcamo.run_python("ue_air_team_color.py", ["--masks=" + WORK + "/masks", "--report=" + report], WORK + "/team_color.log")
r = json.load(open(report))
print("\n".join(r["log"]))
print("ERRORS:", r["errors"])
