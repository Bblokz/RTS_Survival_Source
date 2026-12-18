"""Headless, read-only inventory of the Soviet wall building expansions (reuses AircraftTeamColor/ue_air_inventory.py):
meshes as OBJ, textures as PNG, materials -> Saved/WallTeamColor/inventory."""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "InfantryVetCamo"))
import infcamo
WORK = infcamo.PROJECT + "/Saved/WallTeamColor"
os.makedirs(WORK, exist_ok=True)
req = {"out": WORK + "/inventory",
       "folders": ["/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall"]}
json.dump(req, open(WORK + "/inventory_request.json", "w"))
infcamo.HERE = os.path.join(HERE, "..", "AircraftTeamColor")
infcamo.run_python("ue_air_inventory.py", ["--request=" + WORK + "/inventory_request.json"], WORK + "/inventory.log")
print(open(WORK + "/inventory.log", errors="replace").read().count("AIRTC"), "log lines")
