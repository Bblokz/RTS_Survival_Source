"""Writes Saved/Warsaw/pockets/placement.json from pockets_layout.py and the kit JSON.   python pockets_placement.py"""
import json

import pockets_layout as L

KIT = json.load(open("D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPockets/warsaw_pockets_kit.json"))["meshes"]
BARRICADE = L.ENV + "Paris/Streets/BP_Paris_PavingBarricade_Short"


def row(label, path, at, yaw=0, tags=()):
    return dict(label="WAR_POC_" + label, **{"class": "%s.%s_C" % (path, path.rsplit("/", 1)[1])}, at=[round(v, 1) for v in at], yaw=yaw, scale=1, ground=True, tags=list(tags), props={})


rows = []
for yard, c in L.YARDS.items():
    cx, cy, z = *c["centre"], c["ground"]
    rows.append(row("Yard_" + yard, L.HOME + "/" + c["bp"], (cx, cy, z), 0, [c["mission_tag"], c["tag"]]))
    for name, info in KIT.items():
        if name.startswith("SM_WAR_" + yard) and "at_cm" in info:
            x, y = info["at_cm"]
            rows.append(row(name[7:], L.HOME + "/" + name.replace("SM_", "BP_"), (cx + x, cy + y, z), 0, [c["tag"]]))
    for i, (x, y, yaw) in enumerate(c["barricades"]):
        rows.append(row("%s_Barricade_%d" % (yard, i), BARRICADE, (cx + x * 100, cy + y * 100, z), yaw))
json.dump(dict(package="Pockets", prefix="WAR_POC_", actors=rows), open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/pockets/placement.json", "w"), indent=1)
print(len(rows), "actors")
