# after load.py: the real way of the heavy and the medium tank on a route, leg by leg, and what stands at the points where the heavy one turns away. Saves nothing.
import json, math
pc.rebuild_navigation()
_navs, _f = warsaw_nav_check.navs_and_filters()
_ways = json.load(open(pc.WORK + "gen/nav_ways.json"))["routes"]
_all = [(a.get_actor_label(), a.get_actor_location()) for a in pc.all_actors() if not a.get_actor_label().startswith(("WNAV_", "Bound", "Landscape"))]
for _r in ("hq to cr_n", "hq to rad_island", "hq to pocket_oldtown", "hq to rad_saxon"):
    _w = _ways[_r]["heavy"]["way"]
    for _a, _b in zip(_w[:-1], _w[1:]):
        _out = {}
        for _k in ("MediumTank", "HeavyTank"):
            _q = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), warsaw_nav_check._point(_a[:2]), warsaw_nav_check._point(_b[:2]), _navs[_k], _f[_k])
            _out[_k] = (_q.get_path_length() / 100.0, [(round(p.x), round(p.y)) for p in _q.path_points])
        _d = _out["HeavyTank"][0] - _out["MediumTank"][0]
        if _d > 8.0:
            print("%s  leg %s -> %s  medium %.0f heavy %.0f" % (_r, [round(v) for v in _a[:2]], [round(v) for v in _b[:2]], _out["MediumTank"][0], _out["HeavyTank"][0]))
            print("   medium", _out["MediumTank"][1]); print("   heavy ", _out["HeavyTank"][1])
            _m = _out["MediumTank"][1]
            for _p, _s in zip(_m[:-1], _m[1:]):
                for _t in (0.0, 0.5, 1.0):
                    _x, _y = _p[0] + (_s[0] - _p[0]) * _t, _p[1] + (_s[1] - _p[1]) * _t
                    _pt, _hit = unreal.Vector(_x, _y, pc.ground_z(_x, _y) + 40.0), unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(_x, _y, pc.ground_z(_x, _y) + 40.0), _navs["HeavyTank"], None, unreal.Vector(60, 60, 250))
                    if _hit is None or (_hit.x == 0 and _hit.y == 0):
                        print("   heavy cannot stand at", (round(_x), round(_y)), "near", sorted([(round(math.hypot(l.x - _x, l.y - _y) / 100.0, 1), n, round(l.x), round(l.y)) for n, l in _all if math.hypot(l.x - _x, l.y - _y) < 1200.0])[:5])
