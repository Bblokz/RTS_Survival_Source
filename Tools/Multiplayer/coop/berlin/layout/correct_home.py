"""Corrects layout.json with the real navigation mesh: the first Soviet home stood on the river bank and the second
crater under a merged ruin, neither of which the actor export shows. Safe to run again."""
import json
import os

PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "layout.json")
RADIXITE, METAL = (-5300, -73600), (-5200, -76400)


def main():
    data = json.load(open(PATH))
    home = data["soviet_home"]
    home.update(volume=[5000, -28200, 13900, -21350], HQ=dict(x=8500, y=-24200, yaw=90),
                Building=dict(x=6600, y=-23800, yaw=90), Metal=dict(x=6800, y=-27000, yaw=0),
                Radixite=dict(x=12000, y=-26300, yaw=0), TrainerExit=dict(x=10200, y=-22400, yaw=90),
                Defence=dict(x=12800, y=-22500, yaw=90), hq_footprint=[7500, -25200, 9500, -23200], remove=[],
                existing_buildings=[], note="West of the Reichstag, two ruins cleared. StartId 0.")
    sources = {a["name"]: a["loc"] for a in data["crater2"]["actors"]}
    shift = data["crater2"]["offset"]
    for field in home["fields"]:
        radixite = any("Radixite" in a["name"] for a in field["actors"])
        offset = RADIXITE if radixite else METAL
        base = {a["name"]: a["loc"] for a in data["crater2"]["metal"]["actors"]}
        metal_shift = data["crater2"]["metal"]["offset"]
        for actor in field["actors"]:
            at = sources[actor["name"]] if radixite else base[actor["name"]]
            back = shift if radixite else metal_shift
            actor["loc"] = [at[0] - back[0] + offset[0], at[1] - back[1] + offset[1]]
        field["offset"] = list(offset)
    data["clear"] = [
        dict(rect=[6000, -28200, 13900, -21350], why="Soviet home"),
        dict(circle=[-3300, 46200, 2450], why="second crater"),
        dict(rect=[1300, 41900, 3300, 43900], why="second HQ"),
        dict(rect=[3650, 38700, 9650, 44700], why="second building area"),
        dict(rect=[7500, -25200, 9500, -23200], why="Soviet HQ"),
        dict(rect=[850, 41500, 2850, 43500], why="second alternate HQ")]
    data["links"]["Coop.SovietHome"]["xy"] = [9450, -24775]
    json.dump(data, open(PATH, "w"), indent=1)
    print(home["fields"])


main()
