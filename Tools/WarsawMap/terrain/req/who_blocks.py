# after load.py: what stands on the red patches (warsaw_red.py), and the stone steps point by point. Saves nothing.
import json, os, collections
_red = json.load(open(pc.WORK + os.environ.get("WARSAW_TAG", "r2") + "/red.json"))
_solid = []
for _a in pc.all_actors():
    if _a.get_actor_label().startswith(("WNAV_", "Bound", "Warsaw_", "NavMesh", "Recast")): continue
    for _c in _a.get_components_by_class(unreal.PrimitiveComponent):
        if not _c.get_editor_property("can_ever_affect_navigation"): continue
        _box = isinstance(_c, unreal.BoxComponent)
        if not _box and _c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION: continue
        if isinstance(_c, unreal.InstancedStaticMeshComponent):
            _m = _c.static_mesh
            if _m is None: continue
            _r = _m.get_bounds().sphere_radius
            for _i in range(_c.get_instance_count()):
                _t = _c.get_instance_transform(_i, True)
                _solid.append((_t.translation.x, _t.translation.y, min(_r, 900.0), _a.get_actor_label(), _m.get_name()))
            continue
        _o, _e, _s = unreal.SystemLibrary.get_component_bounds(_c)
        _solid.append((_o.x, _o.y, (_e.x, _e.y), _a.get_actor_label(), _c.get_name() + (" area " + str(_c.get_editor_property("area_class_override").get_name() if _box and _c.get_editor_property("area_class_override") else "") if _box else "")))
print("solid parts", len(_solid))
def _at(x, y, grow):
    out = []
    for sx, sy, r, lab, n in _solid:
        ex, ey = r if isinstance(r, tuple) else (r, r)
        if abs(x - sx) < ex + grow and abs(y - sy) < ey + grow and max(ex, ey) < 9000: out.append((lab, n))
    return out
_count = collections.Counter()
for agent, x, y, size in _red:
    hit = _at(x, y, 230.0 if agent == "HeavyTank" else 60.0)
    _count.update({"_".join(h[0].split("_")[:4]) for h in hit} or {"nothing"})
    if agent == "Character" or size >= 40: print(agent, x, y, size, sorted({h[0] + "/" + h[1] for h in hit})[:7])
print("on roads, by kind:", _count.most_common(60))
pc.rebuild_navigation()
_navs, _f = warsaw_nav_check.navs_and_filters()
import math
for _x, _y0, _y1 in ((-10300, -4300, -8600), (-1500, -5000, -9200), (8200, -5800, -10200)):
    row, last, y = [], None, _y0
    while y >= _y1:
        q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(_x, y, pc.ground_z(_x, y) + 60.0), _navs["Character"], None, unreal.Vector(60.0, 60.0, 320.0))
        row.append("%d:%s" % (y, "-" if q is None or (q.x, q.y, q.z) == (0, 0, 0) else "%d,%d" % (q.x - _x, q.z)))
        y -= 200
    print("steps", _x, row)
    print("   things:", sorted({h[0] + "/" + h[1] for yy in range(_y1, _y0, 300) for h in _at(_x, yy, 100.0)})[:12])
