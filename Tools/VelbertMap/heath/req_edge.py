"""In a throwaway editor with Ger_Velbert open (saves nothing): how far does the navmesh reach past the lip? Report: V:/RR_Velbert/heath/edge_nav.json"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/" + os.environ.get("HEATH_MAP", "Heath_Scratch")      # own copy, made and deleted by look.sh or nav.sh
import json, math, collections
pc.open_map()
_n = collections.Counter(a.get_actor_label().split("_")[2] for a in pc.all_actors() if a.get_actor_label().startswith("VEL_HEATH_"))
print("heath actors in the map", sum(_n.values()), dict(_n))
_d = json.load(open("V:/RR_Velbert/heath/wall_places.json"))
pc.rebuild_navigation()
_navs, _f = vel_nav_check.navs_and_filters()
print("nav meshes", sorted(_navs))
_out = {}
for _k in ("Character", "HeavyTank"):
    _nav = _navs[_k]
    _reach, _bad, _none = [], [], []
    for w in _d[::2]:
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
json.dump(_out, open("V:/RR_Velbert/heath/edge_nav.json", "w"), indent=1)
