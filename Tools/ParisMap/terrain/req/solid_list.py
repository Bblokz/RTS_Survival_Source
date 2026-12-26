# Every piece with collision in the Soviet base area of the open map -> Saved/Paris/terrain/solid_base.json, for the mission's search for building places.
# Outline: convex hull of the mesh points between 0.3 m and 4 m above the piece's lowest point (all points when it has none there), in world centimetres.
import json, math, os
AREA = (-6000, -36500, 23000, -14000)
def _hull(P):
    P = sorted(set(P))
    if len(P) < 3: return P
    def half(Q):
        h = []
        for p in Q:
            while len(h) > 1 and (h[-1][0]-h[-2][0])*(p[1]-h[-2][1]) - (h[-1][1]-h[-2][1])*(p[0]-h[-2][0]) <= 0: h.pop()
            h.append(p)
        return h[:-1]
    return half(P) + half(P[::-1])
_pts, _rows, _bad = {}, [], []
def _points(m):
    k = m.get_path_name()
    if k not in _pts:
        d = m.get_static_mesh_description(0); n = d.get_vertex_count() if d else 0; out = []
        for i in range(n):
            v = unreal.VertexID(); v.set_editor_property("id_value", i)
            if d.is_vertex_valid(v): q = d.get_vertex_position(v); out.append((q.x, q.y, q.z))
        if not out:
            b = m.get_bounding_box(); out = [(x, y, z) for x in (b.min.x, b.max.x) for y in (b.min.y, b.max.y) for z in (b.min.z, b.min.z + 100, b.max.z)]; _bad.append(k)
        _pts[k] = out
    return _pts[k]
for a in pc.all_actors():
    n = a.get_actor_label()
    if isinstance(a, unreal.LandscapeProxy): continue
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        m = c.static_mesh
        if m is None or "NO_COLLISION" in str(c.get_collision_enabled()): continue
        ts = [c.get_instance_transform(i, True) for i in range(c.get_instance_count())] if isinstance(c, unreal.InstancedStaticMeshComponent) else [c.get_world_transform()]
        for i, t in enumerate(ts):
            t = t[1] if isinstance(t, tuple) else t; q = t.translation
            if not (AREA[0] < q.x < AREA[2] and AREA[1] < q.y < AREA[3]): continue
            w = [t.transform_location(unreal.Vector(*p)) for p in _points(m)]; z0, z1 = min(p.z for p in w), max(p.z for p in w)
            low = [(round(p.x), round(p.y)) for p in w if z0 + 30 <= p.z <= z0 + 400] or []
            h = _hull(low)
            if len(h) < 3: h = _hull([(round(p.x), round(p.y)) for p in w])
            _rows.append(dict(name=n, instance=i, kind=n.split("_")[0] + "_" + n.split("_")[1] if "_" in n else n, mesh=m.get_name(), centre=[round(sum(p[0] for p in h) / len(h)), round(sum(p[1] for p in h) / len(h))], origin=[round(q.x), round(q.y), round(q.z)], yaw=round(t.rotation.rotator().yaw, 1),
                              outline=[list(p) for p in h], bottom=round(z0), top=round(z1), destructible=isinstance(a, unreal.DestructableEnvActor), collision=str(c.get_collision_enabled()).split(".")[1].split(":")[0], object_type=str(c.get_collision_object_type()).split(".")[1].split(":")[0]))
json.dump(dict(map="Coop_Paris, 26 Dec 00:20, 34072687 bytes, 2858 actors", area=AREA, unit="cm", pieces=_rows), open(pc.WORK + "solid_base.json", "w"))
from collections import Counter
print("solid pieces", len(_rows), Counter((r["kind"].split("_")[0], r["destructible"], r["object_type"], r["collision"]) for r in _rows)); print("outline from the box only:", _bad)
