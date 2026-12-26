# Corner points of the infantry and light tank path from base 2 to the Tower, per leg, to see where one takes a detour.
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
_c = paris_nav_check
for _k, _f in _c.AGENTS[:2]:
    _flt = unreal.EditorAssetLibrary.load_blueprint_class(_c.FILTERS + _f)
    for _a, _b in ((_c.H2, _c.WN), (_c.WN, _c.WS), (_c.WS, _c.TOWER), (_c.H1, _c.TOWER)):
        _r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _c._point(_a), _c._point(_b), _navs[_k], _flt)
        print(_k, _a, _b, "%.0f m, cost %.0f" % (_r.get_path_length() / 100, _r.get_path_cost() / 100), [(round(p.x), round(p.y)) for p in _r.path_points][:: max(1, len(_r.path_points) // 30)])
