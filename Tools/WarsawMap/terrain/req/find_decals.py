# read only: every decal component near the two pale plates, with its material and owner
import math
for _a in pc.all_actors():
    for _c in _a.get_components_by_class(unreal.DecalComponent):
        _p = _c.get_world_location()
        if min(math.hypot(_p.x - 2500, _p.y - 6781), math.hypot(_p.x + 19000, _p.y - 32800)) > 5000:
            continue
        _m = _c.get_decal_material()
        _s = _c.get_editor_property("decal_size")
        if _m is None or max(_s.x, _s.y, _s.z) * max(_c.get_world_scale().x, _c.get_world_scale().y, _c.get_world_scale().z) > 900 or "DECAL_" not in _a.get_actor_label():
            print("%-40s %-26s (%d, %d, %d) half %d %d %d x%.1f %s vis %s hidden %s" % (_a.get_actor_label(), _c.get_name(), _p.x, _p.y, _p.z, _s.x, _s.y, _s.z, _c.get_world_scale().y, _m.get_path_name().split(".")[-1] if _m else "NO MATERIAL", _c.is_visible(), _a.get_editor_property("hidden")))
