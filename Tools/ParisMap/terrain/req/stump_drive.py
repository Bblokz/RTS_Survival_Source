# After load.py, settle.py: tanks through the Tower stump both ways, several of each, one after the other; a tank that stops is listed with what touches it
import importlib, math, os, unreal, paris_play; importlib.reload(paris_play)
paris_play.DRIVES = {}
_n, _s = (-3700.0, -5000.0), (-12000.0, -5000.0)
paris_play.DRIVES["tiger stump"] = ("tiger", 1, _n, [("south", _s), ("back", _n)] * 3)                       # the order that failed at 19:10
paris_play.DRIVES["t34 1"] = ("t34", 1, (-12200.0, -6300.0), [("north", (-3900.0, -6300.0)), ("south", (-12200.0, -6300.0))] * 2)
paris_play.DRIVES["t34 2"] = ("t34", 1, (-11800.0, -3900.0), [("north", (-3900.0, -4000.0)), ("south", (-11800.0, -3900.0))] * 2)
paris_play.DELAY = {}
_real = paris_play._drive
def _watch(now, _seen={}, math=math, unreal=unreal, paris_play=paris_play, _real=_real):
    for _l, _u in paris_play.S["units"].items():
        if not _u or not unreal.SystemLibrary.is_valid(_u): continue
        _p = _u.get_actor_location(); _o = _seen.get(_l)
        if _o is None or math.hypot(_p.x - _o[0], _p.y - _o[1]) > 60: _seen[_l] = [_p.x, _p.y, now, False]
        elif now - _o[2] > 5 and not _o[3]:
            _o[3] = True
            _hit = unreal.SystemLibrary.sphere_overlap_components(paris_play.S["world"], _p, 420.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, [_u]) or []
            _ai, _goal = _u.get_controller(), paris_play.DRIVES[_l][3][min(paris_play.S["runs"][_l]["i"], len(paris_play.DRIVES[_l][3]) - 1)]
            _r = unreal.NavigationSystemV1.find_path_to_location_synchronously(paris_play.S["world"], _p, unreal.Vector(_goal[1][0], _goal[1][1], 10.0), _u)
            print("      order %s, move status %s, path valid %s partial %s %.0f m" % (_goal, _ai.get_move_status() if _ai and hasattr(_ai, "get_move_status") else _ai, _r and _r.is_valid(), _r and _r.is_partial(), _r.get_path_length() / 100 if _r else -1))
            print("%.0f s  STANDS %s at %.0f, %.0f, %.0f yaw %.0f near %s" % (now, _l, _p.x, _p.y, _p.z, _u.get_actor_rotation().yaw, sorted({c.get_owner().get_actor_label() + "/" + c.get_name() for c in _hit})[:10]))
    return _real(now)
paris_play._drive = _watch
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r5") + "/stump")
