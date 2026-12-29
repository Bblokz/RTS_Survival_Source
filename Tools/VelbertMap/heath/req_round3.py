"""Round 3 on a copy of the map (saves nothing there): puts in placement.json of the heath, rebuilds navigation, terrain's route table -> V:/RR_Velbert/heath/r3_routes/, then what stands at the ramps and rims."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os, json, math
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/" + os.environ.get("HEATH_MAP", "Heath_Scratch")
pc.open_map()
_work = pc.WORK
pc.rebuild_navigation()
pc.WORK = "V:/RR_Velbert/heath/"
print("routes before:", str(vel_nav_check.run("r3_before"))[:300])
pc.WORK = _work
imp.run("heath")
pc.rebuild_navigation()
print("heath actors now", sum(a.get_actor_label().startswith("VEL_HEATH_") for a in pc.all_actors()))
pc.WORK = "V:/RR_Velbert/heath/"
print("routes after:", str(vel_nav_check.run("r3_routes"))[:300])
pc.WORK = _work
# seats: does a new piece hang or sink? pivot against the ground, and against the lip for pieces on the rims
_bad = []
for e in json.load(open("V:/RR_Velbert/heath/placement_r3_new.json"))["actors"]:
    z = pc.ground_z(*e["at"][:2])
    if e.get("ground") and min(abs(z - k) for k in (0, 900, 1000, -800)) > 170:
        _bad.append((e["label"], round(z)))
print("odd seats", len(_bad), _bad[:10])
