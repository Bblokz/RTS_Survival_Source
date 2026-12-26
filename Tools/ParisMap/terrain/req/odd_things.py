# What are the odd spots of the pictures: materials of the Radixite pieces near radix_s, and every actor near a few ground points.
for _a in pc.all_actors():
    _l = _a.get_actor_location()
    for _n, _x, _y, _r in (("mint", -20300, 14300, 900), ("black square 02", 9500, 19600, 1100), ("letter N", 1493, -3214, 900)):
        if abs(_l.x - _x) < _r and abs(_l.y - _y) < _r:
            print(_n, _a.get_actor_label(), _a.get_class().get_name(), round(_l.x), round(_l.y), round(_l.z))
            for _c in _a.get_components_by_class(unreal.PrimitiveComponent):
                _m = [str(m.get_name()) if m else None for m in _c.get_materials()] if hasattr(_c, "get_materials") else []
                print("     ", _c.get_name(), _c.get_class().get_name(), getattr(_c.get_editor_property("static_mesh"), "get_name", lambda: None)() if isinstance(_c, unreal.StaticMeshComponent) else "", _m, "hidden" if _c.get_editor_property("hidden_in_game") else "")
