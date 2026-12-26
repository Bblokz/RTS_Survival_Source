# After load.py, before drive.py: moves one metal pile in the loaded map only (nothing is saved).  PARIS_PILE="x,y,newx,newy"
_x, _y, _nx, _ny = [float(v) for v in __import__("os").environ["PARIS_PILE"].split(",")]
_p = min((a for a in pc.all_actors() if a.get_class().get_name().startswith("Resource_Metal")), key=lambda a: math.hypot(a.get_actor_location().x - _x, a.get_actor_location().y - _y)) if "math" in globals() else None
_p = min((a for a in pc.all_actors() if a.get_class().get_name().startswith("Resource_Metal")), key=lambda a: math.hypot(a.get_actor_location().x - _x, a.get_actor_location().y - _y))
_l = _p.get_actor_location(); _p.set_actor_location(unreal.Vector(_nx, _ny, _l.z), False, False)
print("moved for this test", _p.get_actor_label(), (_l.x, _l.y), "->", (_nx, _ny))
_o = unreal.Vector(_nx, _ny, 60)
for _a in pc.all_actors():
    _c0, _e = _a.get_actor_bounds(True)
    if _a != _p and max(_e.x, _e.y) < 6000 and _e.z > 20 and abs(_c0.x - _nx) < _e.x + 500 and abs(_c0.y - _ny) < _e.y + 500: print("  near", _a.get_actor_label(), [round(v) for v in (_c0.x, _c0.y, _e.x, _e.y, _e.z)])
