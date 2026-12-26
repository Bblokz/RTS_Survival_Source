# Opens the saved Coop_Paris as it is and lists what other packages have on the two decks (box of each actor against the lane).
import math
import paris_common as pc
pc.open_map(); pc.load_layout()
_n = 0
for _a in pc.all_actors():
    _l = _a.get_actor_label()
    if _l.startswith(("PAR_SEINE", "PNAV_")) or not isinstance(_a, (unreal.StaticMeshActor, unreal.Actor)):
        continue
    for _c in _a.get_components_by_class(unreal.StaticMeshComponent):
        _ts = [_c.get_instance_transform(i, True) for i in range(_c.get_instance_count())] if isinstance(_c, unreal.InstancedStaticMeshComponent) else [_c.get_world_transform()]
        for _t in _ts:
            _t = _t if isinstance(_t, unreal.Transform) else _t[-1]
            _p = _t.translation
            for _name, (_x, _y), _yaw, _half in (("BirHakeim", (-3850, -20000), 7, 500), ("Concorde", (-140, 25000), 5, 350)):
                _r = math.radians(_yaw)
                _u = (_p.x - _x) * math.cos(_r) + (_p.y - _y) * math.sin(_r); _v = -(_p.x - _x) * math.sin(_r) + (_p.y - _y) * math.cos(_r)
                if abs(_u) < 5000 and abs(_v) < _half + 60 and -150 < _p.z < 400:
                    _n += 1
                    print(_name, _l, _c.static_mesh.get_name() if _c.static_mesh else None, "along %d across %d z %d" % (_u, _v, _p.z), _c.get_collision_enabled())
print("on the decks:", _n)
