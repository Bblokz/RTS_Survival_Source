# After load.py, settle.py, nav_save.py (PARIS_NOSAVE=1): the loose girder south of the Tower stump: its box, its collision, and how near the navmesh of the tanks comes to it
import unreal, math
_g = [a for a in pc.all_actors() if a.get_actor_label().startswith("PAR_TOWER_") and math.hypot(a.get_actor_location().x + 12000, a.get_actor_location().y + 4900) < 2500]
for _a in _g:
    _o, _e = _a.get_actor_bounds(False); _p = _a.get_actor_location(); _r = _a.get_actor_rotation()
    for _c in _a.get_components_by_class(unreal.StaticMeshComponent):
        _m = _c.static_mesh; _b = _m.get_bounding_box() if _m else None
        print(_a.get_actor_label(), _m.get_name() if _m else None, "at %.0f %.0f %.0f" % (_p.x, _p.y, _p.z), "rot p%.0f y%.0f r%.0f" % (_r.pitch, _r.yaw, _r.roll), "scale", _a.get_actor_scale3d().to_tuple(), "bounds x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f" % (_o.x-_e.x, _o.x+_e.x, _o.y-_e.y, _o.y+_e.y, _o.z-_e.z, _o.z+_e.z),
              "profile", _c.get_collision_profile_name(), "nav", _c.get_editor_property("can_ever_affect_navigation"), "hulls", unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_convex_collision_count(_m) if _m else None)
_navs = {a.get_actor_label().replace('RecastNavMesh-', ''): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
_w = pc.world()
for _y in range(-4000, -5700, -100):
    _row = ""
    for _x in range(-13000, -11200, 100):
        _h = unreal.SystemLibrary.box_trace_single(_w, unreal.Vector(_x, _y, 420), unreal.Vector(_x, _y, 25), unreal.Vector(40, 40, 5), unreal.Rotator(0, 0, 0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        _hit = _h is not None and "GirderA_3" in str(_h.to_tuple()[9].get_actor_label() if _h.to_tuple()[9] else "")
        _n = {}
        for _k, _cls in (("H", "tiger"),):
            _q = unreal.NavigationSystemV1.project_point_to_navigation(_w, unreal.Vector(_x, _y, 10), _navs['HeavyTank'], None, unreal.Vector(45, 45, 300))
            _n[_k] = _q is not None
        _row += "G" if _hit else ("." if _n["H"] else "#")
    print("y %6d %s" % (_y, _row))
