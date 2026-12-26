# After load.py, settle.py: walks a soldier's capsule along the paths from given bed points to a stair top and names what it touches.
import math
pc.rebuild_navigation()
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
_c = paris_nav_check
_k, _f = _c.AGENTS[0]
_flt = unreal.EditorAssetLibrary.load_blueprint_class(_c.FILTERS + _f)
_seen = {}
for _s, _top in (((-2409, 13358), (-3400, 14000)), ((-2553, 13497), (-3400, 14000)), ((-2266, 13351), (-3400, 14000)), ((3600, 14364), (4800, 14260)), ((2000, -11000), (3300, -11490))):
    _q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(*_s, -480.0), _navs[_k], _flt, unreal.Vector(80, 80, 150))
    if _q is None:
        print(_s, 'NOT on the navmesh'); continue
    _r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _q, unreal.Vector(*_top, 10.0), _navs[_k], _flt)
    _pts = list(_r.path_points)
    print(_s, "on nav", (round(_q.x), round(_q.y), round(_q.z)), "partial", _r.is_partial(), "%.0f m" % (_r.get_path_length() / 100), [(round(p.x), round(p.y), round(p.z)) for p in _pts])
    for _a, _b in zip(_pts[:-1], _pts[1:]):
        for _rad, _half in ((34.0, 88.0),):
            _up = unreal.Vector(0, 0, _half + 32.0)                                        # 32 cm step height free under the feet
            _h = unreal.SystemLibrary.capsule_trace_multi(pc.world(), _a + _up, _b + _up, _rad, _half - 20, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            for _x in (_h or []):
                _t = _x.to_tuple()
                _n = "%s.%s" % (_t[9].get_actor_label() if _t[9] else None, _t[10].get_name() if _t[10] else None)
                print("     touches", _n, "at", (round(_t[5].x), round(_t[5].y), round(_t[5].z)), "start inside", _t[1])
for _a in pc.all_actors():
    _c0, _e = _a.get_actor_bounds(True)
    if 5 < max(_e.x, _e.y) < 3000 and abs(_c0.x + 2350) < _e.x + 450 and abs(_c0.y - 13500) < _e.y + 350 and _c0.z - _e.z < -300: print("  solid near the pocket:", _a.get_actor_label(), [round(v) for v in (_c0.x, _c0.y, _c0.z, _e.x, _e.y, _e.z)])

print("map of the pocket: height above the bed in dm of what stands there (.. = open bed), * = no navmesh for infantry; x across, y down")
_ig = []
for _y in range(12850, 13900, 50):
    _row = "%6d " % _y
    for _x in range(-2850, -1600, 50):
        _h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(_x, _y, 300), unreal.Vector(_x, _y, -600), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, _ig, unreal.DrawDebugTrace.NONE, True)
        _z = _h.to_tuple()[5].z if _h else -999
        _q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(_x, _y, _z), _navs[_k], _flt, unreal.Vector(5, 5, 60))
        _row += ("%2d" % round((_z + 480) / 10) if _z > -465 else "..") + ("*" if _q is None else " ")
    print(_row)
