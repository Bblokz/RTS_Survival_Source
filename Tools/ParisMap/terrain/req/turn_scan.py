# After load.py, settle.py, nav_save.py (PARIS_NOSAVE=1): where can a Tiger that turns on the spot hit something?  Writes <tag>/turn_scan.json; the map is not saved
import json, math, os, unreal, paris_play, paris_nav_check as pn
_w, _SL, _NS = pc.world(), unreal.SystemLibrary, unreal.NavigationSystemV1
paris_play.S.update(z=pc.ground_z, made={}, t=0.0)
_t = paris_play._put(paris_play.BP["tiger"], 13000, 19000, 0.0, "TEST_scan", 1)
_half = [0.0, 0.0]; _type = set()
for _c in _t.get_components_by_class(unreal.PrimitiveComponent):
    if _c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION: continue
    _o, _e, _r = _SL.get_component_bounds(_c); _rel = _o - _t.get_actor_location()
    print("tiger part %s %s profile %s type %s half %.0f %.0f %.0f offset %.0f %.0f %.0f enabled %s" % (_c.get_name(), _c.get_class().get_name(), _c.get_collision_profile_name(), _c.get_collision_object_type(), _e.x, _e.y, _e.z, _rel.x, _rel.y, _rel.z, _c.get_collision_enabled()))
_body = next(c for c in _t.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == "TrackMesh")
_answers = {}
_R = 360.0
_nav = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}["HeavyTank"]
_filt = unreal.EditorAssetLibrary.load_blueprint_class(pn.FILTERS + dict(pn.AGENTS)["HeavyTank"])
_types = [getattr(unreal.ObjectTypeQuery, 'OBJECT_TYPE_QUERY%d' % k) for k in range(1, 33) if hasattr(unreal.ObjectTypeQuery, 'OBJECT_TYPE_QUERY%d' % k)]
_ok, _out = {}, {}
def _blocks(c, _ok=_ok, _out=_out, _body=_body, unreal=unreal):
    k = c.get_path_name()
    if k not in _ok:
        a = c.get_owner(); l = a.get_actor_label() if a else ""
        phys = c.get_collision_enabled() in (unreal.CollisionEnabled.QUERY_AND_PHYSICS, unreal.CollisionEnabled.PHYSICS_ONLY)
        both = _body.get_collision_response_to_channel(c.get_collision_object_type()) == unreal.CollisionResponseType.ECR_BLOCK and c.get_collision_response_to_channel(_body.get_collision_object_type()) == unreal.CollisionResponseType.ECR_BLOCK
        _ok[k] = bool(a) and a != _body.get_owner() and "Landscape" not in l and phys and both
        key = (l.split("_")[0], str(c.get_collision_profile_name()), c.get_class().get_name(), str(c.get_collision_object_type()).split(":")[0], "phys" if phys else "query", "both" if both else "no")
        _out[key] = _out.get(key, 0) + 1
    return _ok[k]
_bad = set()
_drop = {'nobody': 0, 'low': 0, 'kept': 0}
def _near(p, _bad=_bad, _drop=_drop, _blocks=_blocks, math=math, unreal=unreal, _R=_R, _w=_w, _SL=_SL, _types=_types):
    out = []
    for c in _SL.sphere_overlap_components(_w, unreal.Vector(p[0], p[1], p[2] + 90.0), _R, _types, None, []) or []:
        if not _blocks(c): continue
        if isinstance(c, unreal.InstancedStaticMeshComponent):                       # instances answer "no body": distance to each instance's own box
            box = c.static_mesh.get_bounding_box()
            for i in c.get_instances_overlapping_sphere(unreal.Vector(p[0], p[1], p[2] + 90.0), _R, True):
                tr = c.get_instance_transform(i, True); tr = tr[1] if isinstance(tr, tuple) else tr
                l = tr.inverse_transform_location(unreal.Vector(p[0], p[1], p[2] + 90.0))
                q = tr.transform_location(unreal.Vector(min(max(l.x, box.min.x), box.max.x), min(max(l.y, box.min.y), box.max.y), min(max(l.z, box.min.z), box.max.z)))
                d = math.hypot(q.x - p[0], q.y - p[1])
                if d < _R: out.append((d, c, "#%d" % i))
            continue
        res = c.get_closest_point_on_collision(unreal.Vector(p[0], p[1], p[2] + 90.0))
        d, q = (res if isinstance(res, tuple) else (0.0, res))
        _drop['nobody' if d < 0 else 'low' if q.z < p[2] + 35.0 else 'kept'] += 1
        if d < 0: _bad.add(c.get_owner().get_actor_label() + "/" + c.get_class().get_name())
        if d < 0 or q.z < p[2] + 35.0: continue                              # no body, or a deck the tank stands on
        out.append((math.hypot(q.x - p[0], q.y - p[1]), c, ''))
    return out
_found, _routes = {}, {}
def _note(where, p, _found=_found):
    for d, c, inst in _near(p):
        a = c.get_owner(); k = a.get_actor_label() + inst
        e = _found.setdefault(k, {"d": 1e9, "at": None, "where": {}, "loc": [round(v) for v in a.get_actor_location().to_tuple()], "comp": c.get_class().get_name(), "cls": a.get_class().get_name()})
        if d < e["d"]: e["d"], e["at"] = d, [round(v) for v in p]
        e["where"][where] = min(e["where"].get(where, 1e9), round(d))
for _name, _pts, _want in pn.ROUTES:
    for _a, _b in zip(_pts[:-1], _pts[1:]):
        _r = _NS.find_path_to_location_synchronously(_w, pn._point(_a), pn._point(_b), _nav, _filt)
        if _r is None or not _r.is_valid() or _r.is_partial(): continue
        for _p, _q in zip(_r.path_points[:-1], _r.path_points[1:]):
            _n = max(1, int(math.hypot(_q.x - _p.x, _q.y - _p.y) / 100))
            for _k in range(_n):
                _note("route " + _name, (_p.x + (_q.x - _p.x) * _k / _n, _p.y + (_q.y - _p.y) * _k / _n, _p.z + (_q.z - _p.z) * _k / _n))
print("near the planned lines: %d objects" % len(_found))
_open, _seen = 0, {}
for _x in range(-22000, 22001, 200):
    for _y in range(-34000, 34001, 200):
        _z = pc.ground_z(_x, _y)
        _q = _NS.project_point_to_navigation(_w, unreal.Vector(_x, _y, _z), _nav, _filt, unreal.Vector(60, 60, 200))
        if _q is None: continue
        _open += 1
        for _d, _c, _i in _near((_x, _y, _z)):
            _l = _c.get_owner().get_actor_label() + _i; _s = _seen.setdefault(_l, [1e9, 0, None]); _s[1] += 1
            if _d < _s[0]: _s[0], _s[2] = round(_d), (_x, _y)
print("open cells of 2 m: %d, objects within %.0f cm of one: %d" % (_open, _R, len(_seen)))
json.dump({"routes": _found, "all": _seen, "open": _open}, open(pc.WORK + os.environ["PARIS_TAG"] + "/" + os.environ.get("PARIS_SCAN", "turn_scan") + ".json", "w"))
_t.destroy_actor()
print("dropped", _drop)
for _k, _v in sorted(_out.items(), key=lambda e: -e[1])[:40]: print(_v, _k)
print("no body:", len(_bad), sorted(_bad)[:12])
