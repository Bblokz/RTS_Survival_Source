# After load.py, settle.py, try_gap.py: which points over the closed metro corner have navigation at street level or in the bed, and what lies under them.  Nothing is saved.
import seine_line as _SL
pc.rebuild_navigation()
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
_data = _navs[paris_nav_check.AGENTS[0][0]]
_flt = unreal.EditorAssetLibrary.load_blueprint_class(paris_nav_check.FILTERS + paris_nav_check.AGENTS[0][1])
def _navz(x, y, z, half):
    p = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, z), _data, _flt, unreal.Vector(30.0, 30.0, half))
    return p is not None and (p.x or p.y) and abs(p.x - x) < 45 and abs(p.y - y) < 45
def _start(_state={"n": 0}):
    _state["n"] += 1
    if _state["n"] < 3: return False
    print("quay face x at y:", [(y, [round(v) for v in _SL.face_at_y(-1, y)[:2]]) for y in range(12800, 14001, 200)])
    print("S street navigation, b bed navigation, . none; rows y, columns x from -3100 to -1500 by 50")
    for y in range(12800, 13901, 50):
        print("%6d " % y + "".join("S" if _navz(x, y, 0.0, 120.0) else "b" if _navz(x, y, -430.0, 120.0) else "." for x in range(-3100, -1499, 50)))
    print("surface z:", {(x, y): round(_top(x, y)) for y in (12950, 13085, 13300, 13480, 13650, 13800) for x in (-2900, -2800, -2700, -2600, -2400, -2000, -1700)})
    return True
def _top(x, y):
    hit = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 600.0), unreal.Vector(x, y, -900.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return -999 if hit is None else hit.to_tuple()[4].z
_defer = _start
