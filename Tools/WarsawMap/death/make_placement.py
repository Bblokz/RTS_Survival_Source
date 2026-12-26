"""Writes Saved/Warsaw/death/placement.json from the layout positions in WarsawPurpleDeath.md."""
import json
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death/"
actors = []


def add(label, name, at, yaw=0, **props):
    actors.append({"label": "WAR_DEA_" + label, "class": "%s%s.%s_C" % (ROOT, name, name), "at": [at[0], at[1], at[2]], "yaw": yaw, "scale": 1,
                   "ground": True, "tags": [], "props": props})


add("FirstTruck", "BP_WAR_DEA_FirstTruck", (-4800, 23750, 0), 168)          # its open top and the grain face the road
add("BargeGrain", "BP_WAR_DEA_BargeGrain", (-23500, 10342, -300), 10)
for n, (x, y, sx, sy, yaw) in enumerate(((27977, -18777, 1250, 2000, 135), (24200, -11700, 2200, 1600, 150), (26600, -12600, 1800, 1400, 150),
                                         (13700, -10800, 2200, 1600, 0), (10100, -21600, 2200, 1600, 150), (19400, -23700, 1500, 1100, 0))):
    add("TrialWheat_%d" % (n + 1), "BP_WAR_DEA_TrialWheat", (x, y, 1200), yaw, rectangle_cm=[sx, sy])
# From the east, where one comes in: green, spotted, brown, black.
for n, blight in enumerate((0.0, .2, .4, .6, .8, 1.0)):
    add("TestBed_%d" % (n + 1), "BP_WAR_DEA_TestBed", (-23230 if n % 2 == 0 else -24170, -35100 - 700 * (n // 2), 1200), 90, blight_per_state=[blight])
out = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/placement.json"
json.dump({"package": "Death", "prefix": "WAR_DEA_", "actors": actors}, open(out, "w"), indent=1)
print(len(actors), "actors")
