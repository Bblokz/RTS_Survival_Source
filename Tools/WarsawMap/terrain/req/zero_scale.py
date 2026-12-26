# Which components or instances have a scale of (nearly) zero or below zero on ONE axis, or no mesh? They make the renderer invert an empty matrix (NIL matrix errors). Reads only.
def _tiny(s): return min(abs(s.x), abs(s.y), abs(s.z)) < 1e-3
_neg, _empty, _flat = {}, {}, {}
_hits, _seen = {}, [0, 0]
def _hit(kind, a, c, n=1):
    k = (kind, a.get_class().get_name(), c.get_name(), getattr(c.get_editor_property("static_mesh"), "get_name", lambda: "-")() if isinstance(c, unreal.StaticMeshComponent) else type(c).__name__)
    e = _hits.setdefault(k, [0, a.get_actor_label(), c.get_editor_property("visible")]); e[0] += n
for _a in pc.all_actors():
    for _c in _a.get_components_by_class(unreal.PrimitiveComponent):
        _seen[0] += 1
        if _tiny(_c.get_world_scale()): _hit("component", _a, _c)
        _w, _k = _c.get_world_scale(), (_a.get_class().get_name(), _c.get_name())
        if min(_w.x, _w.y, _w.z) < 0: _neg[_k] = _neg.get(_k, 0) + 1
        if isinstance(_c, unreal.StaticMeshComponent):
            _m = _c.get_editor_property("static_mesh")
            if _m is None: _empty[_k] = _empty.get(_k, 0) + 1
            else:
                _e = _m.get_bounds().box_extent
                if min(_e.x, _e.y, _e.z) < 0.01: _flat[_m.get_name()] = _flat.get(_m.get_name(), 0) + 1
        elif type(_c).__name__ == "GeometryCollectionComponent" and _c.get_editor_property("rest_collection") is None: _empty[_k] = _empty.get(_k, 0) + 1
        if isinstance(_c, unreal.InstancedStaticMeshComponent):
            _n = 0
            for _i in range(_c.get_instance_count()):
                _t = _c.get_instance_transform(_i, False)
                _t = _t[1] if isinstance(_t, tuple) else _t
                _seen[1] += 1
                if _t is None or _tiny(_t.scale3d): _n += 1
            if _n: _hit("instances", _a, _c, _n)
print("ZERO SCALE: looked at %d components, %d instances, hits %d" % (_seen[0], _seen[1], len(_hits)))
for _k, _v in sorted(_hits.items()): print("  ", _k, _v)

for _t, _d in (("NEGATIVE", _neg), ("NO MESH", _empty), ("FLAT MESH", _flat)):
    print("%s SCALE CHECK: %d kinds" % (_t, len(_d)), sorted(_d.items(), key=lambda e: -e[1])[:25])
# Instanced components in the distance field scene: the renderer inverts one matrix per instance there (DistanceFieldObjectManagement.cpp:624), also while the instance buffer is still empty.
_df, _sum = {}, 0
for _a in pc.all_actors():
    for _c in _a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        if _c.get_editor_property("affect_distance_field_lighting") and _c.get_instance_count():
            _k = (type(_c).__name__, str(_a.get_folder_path()).split("/")[-1], getattr(_c.get_editor_property("static_mesh"), "get_name", lambda: "-")())
            _df[_k] = _df.get(_k, 0) + _c.get_instance_count(); _sum += _c.get_instance_count()
print("DISTANCE FIELD INSTANCES: %d in %d kinds" % (_sum, len(_df)), sorted(_df.items(), key=lambda e: -e[1])[:30])
