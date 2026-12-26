# After load.py, settle.py: why does the Tiger refuse the order "back" at the Tower?  (a) squad on the crown, (b) no squad, (c) squad, goal 25 m from it; every tick of the first 2.5 s after an order
import importlib, math, os, unreal, paris_play; importlib.reload(paris_play)
_n, _s, _c = (-3700.0, -5000.0), (-12000.0, -5000.0), (-3700.0, -7400.0)
_keep = paris_play.DRIVES["squad tower"]
_legs = [("south 1", _s), ("a back, squad on the crown", _n), ("south 2", _s), ("a again", _n), ("south 3", _s), ("c back, goal 25 m from the squad", _c), ("south 4", _s), ("b back, no squad", _n), ("south 5", _s), ("b again", _n)]
paris_play.DRIVES = {"tiger stump": ("tiger", 1, _n, _legs), "squad tower": _keep}
paris_play.DELAY = {}
_real = paris_play._drive
_st = {"i": -1, "t": 0.0, "n": 0, "gone": False, "stood": False}
def _watch(now, _st=_st, math=math, unreal=unreal, pp=paris_play, _real=_real, _legs=_legs):
    done = _real(now)
    u, run = pp.S["units"].get("tiger stump"), pp.S["runs"].get("tiger stump")
    if not u or not run or run["i"] >= len(_legs) or not unreal.SystemLibrary.is_valid(u):
        return done
    name, goal = _legs[run["i"]]
    p, v, ai = u.get_actor_location(), u.get_velocity(), u.get_controller()
    def look(tag):
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(pp.S["world"], p, unreal.Vector(goal[0], goal[1], 10.0), u)
        squad = pp.S["units"].get("squad tower")
        sq = pp._where(squad) if squad and unreal.SystemLibrary.is_valid(squad) else None
        unreal.log("STUMP %s %s: t+%.2f at %.0f, %.0f, %.0f yaw %.0f speed %.0f | answer %s | ai %s status %s | path %s partial %s %.0f m | squad %s" % (
            tag, name, now - _st["t"], p.x, p.y, p.z, u.get_actor_rotation().yaw, v.length(), run.get("answer"), ai.get_class().get_name() if ai else None,
            ai.get_move_status() if ai and hasattr(ai, "get_move_status") else "-", path and path.is_valid(), path and path.is_partial(), path.get_path_length() / 100 if path else -1,
            "%.0f, %.0f" % sq if sq else None))
        pp.log("%s %s: t+%.2f at %.0f, %.0f speed %.0f answer %s status %s path valid %s partial %s %.0f m squad %s" % (tag, name, now - _st["t"], p.x, p.y, v.length(), run.get("answer"),
            ai.get_move_status() if ai and hasattr(ai, "get_move_status") else "-", path and path.is_valid(), path and path.is_partial(), path.get_path_length() / 100 if path else -1, "%.0f, %.0f" % sq if sq else None))
    if run["i"] != _st["i"]:
        _st.update(i=run["i"], t=now, n=0, stood=False)
        if name == "south 4" and not _st["gone"]:                               # (b): the squad goes away
            for m in pp.S["men"].get(pp.S["units"]["squad tower"].get_name(), []):
                if unreal.SystemLibrary.is_valid(m):
                    m.destroy_actor()
            if unreal.SystemLibrary.is_valid(pp.S["units"]["squad tower"]):
                pp.S["units"]["squad tower"].destroy_actor()
            _st["gone"] = True
            pp.log("squad taken away")
    if now - _st["t"] < 2.5 and _st["n"] < 24 and now - _st["t"] >= _st["n"] * 0.1:
        _st["n"] += 1
        look("ORDER")
    elif not _st["stood"] and now - _st["t"] > 6.0 and run["still"] > 8:
        _st["stood"] = True
        hit = unreal.SystemLibrary.sphere_overlap_components(pp.S["world"], p, 450.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY3], None, [u]) or []
        look("STANDS")
        pp.log("   near: %s" % sorted({c.get_owner().get_actor_label() for c in hit})[:12])
    return done
paris_play._drive = _watch
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r6") + "/stumpabc")
