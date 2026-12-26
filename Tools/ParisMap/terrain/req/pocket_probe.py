# After load.py, settle.py: can infantry leave the river bed beside every stair foot?  A grid of points on both sides, each asked for a path to the
# stair's own top.  Then, for a stair with cut off points: which collision boxes stand between them.
import math, sys
pc.rebuild_navigation()
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine")
import seine_line
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
_c = paris_nav_check
_k, _f = _c.AGENTS[0]
_flt = unreal.EditorAssetLibrary.load_blueprint_class(_c.FILTERS + _f)
for _n, _s in sorted(seine_line.stairs().items()):
    (_tx, _ty), (_fx, _fy) = _s["top"], _s["foot"]
    _l = math.hypot(_fx - _tx, _fy - _ty); _dx, _dy = (_fx - _tx) / _l, (_fy - _ty) / _l
    _bad, _all, _len = [], 0, []
    for _out in range(150, 1500, 100):
        for _al in list(range(-1150, -350, 100)) + list(range(450, 1200, 100)):
            _p = unreal.Vector(_tx + _dx * _out - _dy * _al, _ty + _dy * _out + _dx * _al, -480.0)
            _q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), _p, _navs[_k], _flt, unreal.Vector(30, 30, 60))
            if _q is None or (_q.x == 0 and _q.y == 0) or math.hypot(_q.x - _p.x, _q.y - _p.y) > 45: continue
            _all += 1
            _r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _q, unreal.Vector(_tx - _dx * 500, _ty - _dy * 500, 10.0), _navs[_k], _flt)
            if _r is None or not _r.is_valid() or _r.is_partial(): _bad.append((round(_q.x), round(_q.y), _out, _al))
            else: _len.append(_r.get_path_length() / 100)
    print(_n, "bed points", _all, "cut off", len(_bad), "longest way %.0f m" % max(_len or [0]), _bad[:14])
for _a in pc.all_actors():
    if "Station" in _a.get_actor_label():
        _o, _e = _a.get_actor_bounds(True); print(_a.get_actor_label(), [round(v) for v in (_o.x, _o.y, _o.z, _e.x, _e.y, _e.z)])
        for _m in _a.get_components_by_class(unreal.PrimitiveComponent):
            if _m.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                _b = unreal.SystemLibrary.get_component_bounds(_m); _o, _e = _b[0], _b[1]
                if abs(_o.y - 13450) < _e.y + 350: print("  ", _m.get_name(), str(_m.get_collision_profile_name()), [round(v) for v in (_o.x, _o.y, _o.z, _e.x, _e.y, _e.z)])
