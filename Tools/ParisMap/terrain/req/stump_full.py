# After load.py, settle.py: the whole drive list of drive.py, where the Tiger's order "back" failed twice; the first seconds of every order, what touches the tank when it stands, and the order given again
import importlib, math, os, unreal, paris_play; importlib.reload(paris_play)
_n = (-3700.0, -5000.0)
_legs = [("under the stump", (-12000.0, -5000.0)), ("back", _n), ("again", _n), ("again 2", _n)]
paris_play.DRIVES["tiger stump"] = ("tiger", 1, _n, _legs)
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
        sq = None
        unreal.log("STUMP %s %s: t+%.2f at %.0f, %.0f, %.0f yaw %.0f speed %.0f | answer %s | ai %s status %s | path %s partial %s %.0f m | squad %s" % (
            tag, name, now - _st["t"], p.x, p.y, p.z, u.get_actor_rotation().yaw, v.length(), run.get("answer"), ai.get_class().get_name() if ai else None,
            ai.get_move_status() if ai and hasattr(ai, "get_move_status") else "-", path and path.is_valid(), path and path.is_partial(), path.get_path_length() / 100 if path else -1,
            "%.0f, %.0f" % sq if sq else None))
        pp.log("%s %s: t+%.2f at %.0f, %.0f speed %.0f answer %s status %s path valid %s partial %s %.0f m squad %s" % (tag, name, now - _st["t"], p.x, p.y, v.length(), run.get("answer"),
            ai.get_move_status() if ai and hasattr(ai, "get_move_status") else "-", path and path.is_valid(), path and path.is_partial(), path.get_path_length() / 100 if path else -1, "%.0f, %.0f" % sq if sq else None))
    if run["i"] != _st["i"]:
        _st.update(i=run["i"], t=now, n=0, stood=False)
    if now - _st["t"] < 2.5 and _st["n"] < 24 and now - _st["t"] >= _st["n"] * 0.1:
        _st["n"] += 1
        look("ORDER")
    elif not _st["stood"] and now - _st["t"] > 6.0 and run["still"] > 8:
        _st["stood"] = True
        hit = unreal.SystemLibrary.sphere_overlap_components(pp.S["world"], p, 450.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY3], None, [u]) or []
        look("STANDS")
        pp.log("   near: %s" % sorted({"%s/%s" % (c.get_owner().get_actor_label(), c.get_collision_profile_name()) for c in hit})[:14])
        others = sorted((math.hypot(o.get_actor_location().x - p.x, o.get_actor_location().y - p.y) / 100, l) for l, o in pp.S["units"].items() if o and l != "tiger stump" and "squad" not in l and unreal.SystemLibrary.is_valid(o))
        pp.log("   nearest vehicles: %s" % ["%s %.0f m" % (l, d) for d, l in others[:4]])
    return done
paris_play._drive = _watch
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r6") + "/stumpfull")
