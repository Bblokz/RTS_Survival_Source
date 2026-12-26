# After load.py, settle.py: the way under the Tower stump to several end points south of it, for all classes
pc.rebuild_navigation()
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
for _k, _f in paris_nav_check.AGENTS:
    _flt, _out = unreal.EditorAssetLibrary.load_blueprint_class(paris_nav_check.FILTERS + _f), []
    for _x, _y in ((-13000, -5000), (-12700, -5000), (-12400, -5000), (-12000, -5000), (-13000, -4400), (-11000, -5000)):
        _a, _b = (unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(px, py, 20.0), _navs[_k], _flt, unreal.Vector(60, 60, 200)) for px, py in ((-3700, -5000), (_x, _y)))
        _ok = _b is not None and (_b.x or _b.y)
        _r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _a, _b, _navs[_k], _flt) if _ok else None
        _out.append("(%d, %d) %s" % (_x, _y, "no floor here" if not _ok else "%.0f m" % (_r.get_path_length() / 100) if _r and _r.is_valid() and not _r.is_partial() else "NO WAY"))
    print(_k, "; ".join(_out))
