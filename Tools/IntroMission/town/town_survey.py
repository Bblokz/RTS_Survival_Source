"""Survey for the west-edge town (2026-11-27): exec'd in the throwaway editor through rear_cmd.py.

Lists every actor in the area along the south (-Y) map edge west of the base, the landscape grid, and samples the
ground every 5 m into Saved/IntroTown/survey.json (heights) for town_plan.py.
"""
import json
import os

exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/IntroMission/rear/rear_lib.py", encoding="utf-8").read())

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/IntroTown"
os.makedirs(OUT_DIR + "/terrain", exist_ok=True)
# Town files (and the untouched backup of the town rectangle) live apart from the rear-area work.
TERRAIN = OUT_DIR + "/terrain/"
TOWN_RECT = (186, 75, 556, 240)   # vertex rect: x -33000..4000, y -25200..-8700 (south edge strip west of the base)
if not os.path.exists(TERRAIN + "town_orig_height.r16"):
    export_region("town_orig", TOWN_RECT)
export_region("town_cur", TOWN_RECT)
load_heights("town_cur", TOWN_RECT)
AREA = (-33000.0, 4000.0, -24400.0, -9000.0)   # x min, x max, y min, y max
survey = {"actors": [], "grid": None, "heights": None}

for actor in all_actors():
    loc = actor.get_actor_location()
    if not (AREA[0] <= loc.x <= AREA[1] and AREA[2] - 1000 <= loc.y <= AREA[3]):
        continue
    cls = actor.get_class().get_name()
    if cls in ("Landscape", "LandscapeStreamingProxy", "WorldSettings", "Brush"):
        continue
    origin, extent = actor.get_actor_bounds(False)
    survey["actors"].append({"label": actor.get_actor_label(), "class": cls,
                             "loc": [round(loc.x), round(loc.y), round(loc.z)],
                             "yaw": round(actor.get_actor_rotation().yaw),
                             "bounds_o": [round(origin.x), round(origin.y)],
                             "bounds_e": [round(extent.x), round(extent.y), round(extent.z)],
                             "folder": str(actor.get_folder_path())})

info = grid_info()
survey["grid"] = str(info)
step = 500.0
rows = []
y = AREA[2]
while y <= AREA[3]:
    row = []
    x = AREA[0]
    while x <= AREA[1]:
        row.append(round(ground_z(x, y), 1))
        x += step
    rows.append(row)
    y += step
survey["heights"] = {"x0": AREA[0], "y0": AREA[2], "step": step, "rows": rows}
with open(OUT_DIR + "/survey.json", "w", encoding="utf-8") as handle:
    json.dump(survey, handle, indent=0)
print("actors", len(survey["actors"]), "grid", survey["grid"])
