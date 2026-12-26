# What hangs over or stands on the stairs and the strip: first thing hit from the sky that is not ours.
import math
import seine_line as SL
_seen = {}
_pts = [("strip", p) for p in SL.strip()[::2]]
for _k, _s in SL.stairs().items():
    _a = math.radians(_s["yaw"])
    _pts += [(_k, (_s["top"][0] + math.cos(_a) * d, _s["top"][1] + math.sin(_a) * d)) for d in range(-300, 3000, 150)]
for _k, (_x, _y) in _pts:
    _h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(_x, _y, 6000), unreal.Vector(_x, _y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    _t = _h.to_tuple() if _h else None
    if _t and _t[9] and not _t[9].get_actor_label().startswith("PAR_SEINE") and "Landscape" not in _t[9].get_actor_label():
        _seen.setdefault((_k, _t[9].get_actor_label()), []).append((round(_x), round(_y), round(_t[4].z)))
for _k, _v in _seen.items():
    print(_k, len(_v), _v[0], _v[-1])
