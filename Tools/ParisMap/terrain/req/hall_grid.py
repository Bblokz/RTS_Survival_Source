# After load.py: the free floor of the Palais hall for the harvester's agent, 1 m grid, with the piles; nothing is saved
pc.rebuild_navigation()
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
for _k in ("MediumTank", "HeavyTank"):
    _flt = unreal.EditorAssetLibrary.load_blueprint_class(paris_nav_check.FILTERS + dict(paris_nav_check.AGENTS)[_k])
    print(_k, "rows x 7600..10200 (north up is last), columns y from 10700 by 100")
    for _x in range(10200, 7500, -100):
        _row = ""
        for _y in range(10700, 14600, 100):
            _p = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(_x, _y, 30.0), _navs[_k], _flt, unreal.Vector(40, 40, 150))
            _row += "#" if _p is not None and (_p.x or _p.y) and abs(_p.x - _x) < 55 and abs(_p.y - _y) < 55 else "."
        print(_x, _row)
for _a in pc.all_actors():
    if "metal_palais" in _a.get_actor_label(): _o, _e = _a.get_actor_bounds(True); print(_a.get_actor_label(), [round(v) for v in (_o.x, _o.y, _e.x, _e.y, _e.z)])
