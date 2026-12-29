"""Round 7 on a copy of the map (saves nothing there): puts in placement_r7.json of the heath (trial assets unless HEATH_LIVE=1), rebuilds navigation, terrain's route table -> V:/RR_Velbert/heath/r7_routes/, then how far the navmesh reaches past the new lips."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os, json, math
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/" + os.environ.get("HEATH_MAP", "Heath_Scratch")
pc.open_map()
_work = pc.WORK
pc.rebuild_navigation()
pc.WORK = "V:/RR_Velbert/heath/"
print("routes before:", str(vel_nav_check.run("r7_before"))[:300])
pc.WORK = _work
_json0 = imp._json
_d7 = json.load(open("V:/RR_Velbert/heath/placement_r7.json", encoding="utf-8"))
if not os.environ.get("HEATH_LIVE"):
    _x = [n.replace("SM_", "BP_", 1) + "." for n in json.load(open("V:/RR_Velbert/heath/extra7.json"))]
    for _a in _d7["actors"]:
        if "_n7." in _a["class"] or any(n in _a["class"] for n in _x):
            _a["class"] = _a["class"].replace("/Velbert/Heath/", "/Velbert/Heath/TrialR7/", 1)
imp._json = lambda package: _d7 if package == "heath" else _json0(package)
imp.run("heath")
imp._json = _json0
pc.rebuild_navigation()
print("heath actors now", sum(a.get_actor_label().startswith("VEL_HEATH_") for a in pc.all_actors()))
pc.WORK = "V:/RR_Velbert/heath/"
print("routes after:", str(vel_nav_check.run("r7_routes"))[:300])
pc.WORK = _work
_d = json.load(open("V:/RR_Velbert/heath/wall_places6.json"))
_navs, _f = vel_nav_check.navs_and_filters()
print("nav meshes", sorted(_navs))
_out = {}
for _k in ("Character", "HeavyTank"):
    _nav = _navs[_k]
    _reach, _bad, _none = [], [], []
    for w in [w for w in _d if w["play"]][::2]:
        yaw = math.radians(w["yaw"])
        fx, fy = math.cos(yaw), math.sin(yaw)
        mx, my = w["at"][0] + fx * 300, w["at"][1] + fy * 300
        best = None
        for s in range(-600, 420, 30):                                  # +Y of the piece = low side
            x, y = mx - fy * s, my + fx * s
            p = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, w["at"][2]), _nav, _f[_k], unreal.Vector(16, 16, 170))
            if p is not None and math.hypot(p.x - x, p.y - y) < 25 and abs(p.z - w["at"][2]) < 170:
                best = s
        _reach.append(best)
        if best is None:                                                 # why: is there ground for this agent anywhere within 12 m behind the lip?
            q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(mx + fy * 900, my - fx * 900, w["at"][2]), _nav, _f[_k], unreal.Vector(300, 300, 400))
            _none.append([w["run"], round(mx), round(my), None if q is None else [round(q.x), round(q.y), round(q.z)], round(pc.ground_z(mx + fy * 300, my - fx * 300) - w["at"][2])])
        if best is not None and best > 60:
            _bad.append([w["run"], w["mesh"], round(mx), round(my), best])
    got = sorted(q for q in _reach if q is not None)
    _out[_k] = dict(samples=len(_reach), none=_reach.count(None), median=got[len(got) // 2] if got else None, most=got[-1] if got else None, past_lip=_bad, no_mesh=_none)
    print(_k, "samples", len(_reach), "no mesh", _reach.count(None), "reach median", _out[_k]["median"], "max", _out[_k]["most"], "more than 60 cm past the lip:", len(_bad), _bad[:8])
json.dump(_out, open("V:/RR_Velbert/heath/edge_nav7.json", "w"), indent=1)
