"""Read only: the paths the navmesh of the saved map really gives for every tested route and class, as points -> Saved/Warsaw/defences/real_ways.json"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
import json
nc = warsaw_nav_check; pc.rebuild_navigation(); _navs, _filters = nc.navs_and_filters(); _out = {}
for _name, _e in json.load(open(nc.WAYS))["routes"].items():
    for (_agent, _), _cls in zip(nc.AGENTS, nc.CLASSES):
        if _cls == "infantry" or not _e.get(_cls): continue
        _w, _at, _pts = _e[_cls]["way"], _e[_cls]["way"][0], []
        for _q in _w[1:]:
            _p = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), nc._point(_at), nc._point(_q), _navs[_agent], _filters[_agent])
            if _p and _p.is_valid() and not _p.is_partial():
                _pts += [[round(v.x), round(v.y)] for v in _p.path_points]; _at = _q
        _out["%s|%s" % (_name, _agent)] = _pts
json.dump(_out, open(pc.ROOT + "Saved/Warsaw/defences/real_ways.json", "w"))
print("ways", len(_out), "points", sum(map(len, _out.values())), "empty", [k for k, v in _out.items() if not v])
