"""Writes V:/RR_Velbert/death/placement.json. Positions: Docs/Environment/VelbertPurpleDeath.md. The canister lies east-west, its lettering faces south (camera)."""
import json
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death/"
SITES = ((22400, -12400), (22400, 8200), (24600, 30800))          # beside attack lanes w1, w2, w3 of the layout
actors = [{"label": "VEL_DEATH_Demeter_%d" % n, "class": ROOT + "BP_VEL_DemeterSite.BP_VEL_DemeterSite_C", "at": [x, y, 0], "yaw": 0, "scale": 1, "ground": True,
           "tags": ["VEL_Demeter_%d" % n], "props": {"site_number": n}} for n, (x, y) in enumerate(SITES, 1)]
actors.append({"label": "VEL_DEATH_DeadCanister", "class": ROOT + "BP_VEL_DTH_DeadCanister.BP_VEL_DTH_DeadCanister_C", "at": [-24300, 35200, 0], "yaw": 0,
               "scale": 1, "ground": True, "tags": [], "props": {}})
json.dump({"package": "death", "prefix": "VEL_DEATH_", "actors": actors}, open("V:/RR_Velbert/death/placement.json", "w"), indent=1)
print(len(actors), "actors")
