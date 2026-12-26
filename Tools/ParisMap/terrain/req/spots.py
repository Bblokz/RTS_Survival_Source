# After load.py: what stands round the new places of the loose Tower pieces, and which parts stop a tank at the north end of the wreck. Reads only
import math, unreal
_w = pc.world()
for _n, _x, _y, _r in (("A_1 new", -3500, -300, 900), ("A_3 new", -11400, -950, 900), ("B_1 new", -3850, -9800, 900), ("B_2 now", 4700, -2350, 900), ("B_2 new", 4500, -800, 900)):
    print("==", _n, _x, _y, "ground %.0f" % pc.ground_z(_x, _y), "ground 5 m each way", [round(pc.ground_z(_x + dx, _y + dy)) for dx, dy in ((500, 0), (-500, 0), (0, 500), (0, -500))])
    _seen = {}
    for _a in pc.all_actors():
        _l = _a.get_actor_label()
        if _l.startswith(("PNAV", "Recast", "RVT", "MARK", "Paris_Land", "SKIRT")) or isinstance(_a, (unreal.Volume, unreal.LandscapeProxy, unreal.Light)): continue
        _p = _a.get_actor_location(); _d = math.hypot(_p.x - _x, _p.y - _y)
        if 0 < _d < _r and (_p.x or _p.y): _seen[_l] = (round(_d), round(_p.x), round(_p.y))
    print("  ", sorted(_seen.items(), key=lambda e: e[1])[:14])
_types = [getattr(unreal.ObjectTypeQuery, 'OBJECT_TYPE_QUERY%d' % k) for k in (1, 2)]
for _y in range(-5400, -2399, 100):
    _row = ""
    for _x in range(4000, 7001, 100):
        _c = unreal.SystemLibrary.sphere_overlap_components(_w, unreal.Vector(_x, _y, 120), 50.0, _types, None, []) or []
        _ls = [c.get_owner().get_actor_label() for c in _c if "Landscape" not in c.get_owner().get_actor_label()]
        _row += "." if not _ls else "W" if any("PAR_TOWER_Wreck" in l for l in _ls) else "g" if any("Girder" in l for l in _ls) else "p" if any("Plates" in l for l in _ls) else "s" if any("SEINE" in l for l in _ls) else "o"
    print("y %6d %s" % (_y, _row))
