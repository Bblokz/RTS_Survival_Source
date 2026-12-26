"""Writes Saved/Paris/catacombs/placement.json from layout.json (cata_layout.py). Plain python."""
import json

SOURCE = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisCatacombs/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/catacombs/placement.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Catacombs/"
KIND = dict(sandbags="Sandbags", drums="Drums", pipe="Pipe", valve="PipeValve", dive="PipeDive", block="PipeBlock", marker="Marker")


def row(label, bp, at, yaw, ground=True):
    return {"label": "PAR_CATACOMBS_" + label, "class": f"{HOME}{bp}.{bp}_C", "at": [at[0], at[1], 0], "yaw": yaw, "scale": 1, "ground": ground, "props": {}}


layout = json.load(open(SOURCE + "layout.json"))
actors = [row("Station_" + n, "BP_ParisStation_" + n, s["at"], 0) for n, s in layout["stations"].items()]
# the entrances stand over pits: place.py lifts them to street level
actors += [row("Entrance_" + n, "BP_ParisCatacomb_" + e["mesh"], e["at"], e["yaw"], False) for n, e in layout["entrances"].items()]
actors += [row(p["label"], "BP_ParisCata_" + KIND[p["kind"]], (p["x"], p["y"]), p["yaw"]) for p in layout["crush"]]
json.dump({"package": "catacombs", "prefix": "PAR_CATACOMBS_", "actors": actors}, open(OUT, "w"), indent=1)
print(len(actors), "actors")
