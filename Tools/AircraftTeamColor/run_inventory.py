import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "InfantryVetCamo"))
import infcamo
HERE = os.path.dirname(os.path.abspath(__file__))
WORK = infcamo.PROJECT + "/Saved/AircraftTeamColor"
os.makedirs(WORK, exist_ok=True)
req = {"out": WORK + "/inventory", "folders": ["/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft"]}
json.dump(req, open(WORK + "/inventory_request.json", "w"))
infcamo.HERE = HERE
infcamo.run_python("ue_air_inventory.py", ["--request=" + WORK + "/inventory_request.json"], WORK + "/inventory.log")
print(open(WORK + "/inventory.log", errors="replace").read().count("AIRTC"), "log lines")
