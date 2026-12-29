"""Writes V:/RR_Velbert/death/placement_r6.json: the three stories, their wagon and trees, and the dead canister. Labels and tags of the sites are the old ones."""
import json
import sites_layout as SL
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death/"
kind = lambda name: ROOT + name + "." + name + "_C"
row = lambda label, cls, x, y, yaw=0, scale=1, tags=(), props=None: {"label": "VEL_DEATH_" + label, "class": kind(cls), "at": [x, y, 0], "yaw": yaw, "scale": scale, "ground": True, "tags": list(tags), "props": props or {}}
actors = [row("Demeter_%d" % n, "BP_VEL_DemeterSite_" + SL.NAMES[n], *SL.SPOTS[n], tags=["VEL_Demeter_%d" % n], props={"site_number": n}) for n in (1, 2, 3)]
actors += [row(name, "BP_VEL_DTH_" + mesh, SL.SPOTS[n][0] + north, SL.SPOTS[n][1] + east, yaw, scale) for n in (1, 2, 3) for name, mesh, north, east, yaw, scale in SL.ACTORS[n]]
actors.append(row("DeadCanister", "BP_VEL_DTH_DeadCanister_Bare", *SL.SPOTS[0]))
json.dump({"package": "death", "prefix": "VEL_DEATH_", "actors": actors}, open("V:/RR_Velbert/death/placement_r6.json", "w"), indent=1)
print(len(actors), "actors")
