# After load.py: the placed mission manager as it comes from the saved file, with every stage it holds.
_m = [a for a in pc.all_actors() if "MissionManager" in a.get_class().get_name()]
print("managers on the map:", [(a.get_actor_label(), a.get_class().get_name()) for a in _m], "mission actors", sum(a.get_actor_label().startswith("PAR_MISSION_") for a in pc.all_actors()))
_ok = False
for _a in _m:
    for _p in ("M_Stages", "m_stages", "stages", "Missions", "missions"):
        try:
            _v = list(_a.get_editor_property(_p))
        except Exception as _e:
            print("  ", _p, "not readable:", str(_e)[:120])
            continue
        print("  ", _p, len(_v))
        for _s in _v:
            print("     ", _s.get_class().get_name() if _s else None, "outer", _s.get_outer().get_name() if _s else None)
        _ok = len(_v) == 9 and all(_v) and all(s.get_outer() == _a for s in _v) and len({s.get_class() for s in _v}) == 9
        break
print("NINE STAGES ON THE PLACED ACTOR:", _ok)
