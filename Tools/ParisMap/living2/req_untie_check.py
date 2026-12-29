"""Fresh from disk: is every actor of the map exactly as req_untie.py left it, and has every remaining tag its partner on a host that can fall?"""
import sys
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if p not in sys.path: sys.path.insert(0, p)
import living2_place as L, living2_air as A
_want = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/untie_expected.json")); _got, _h, _s, _bad = {}, set(), set(), []
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    t = sorted(str(x) for x in a.get_editor_property("tags")); _got[a.get_path_name().split(".", 1)[1]] = [a.get_actor_label(), a.get_class().get_name(), [round(v, 1) for v in a.get_actor_transform().translation.to_tuple()], [round(v, 1) for v in a.get_actor_rotation().to_tuple()], [round(v, 2) for v in a.get_actor_scale3d().to_tuple()], t]
    for x in t:
        if x.startswith("SpotHost_PARLIV"):
            _h.add(x[9:])
            if not L.P.can_fall(a): _bad.append(a.get_actor_label())
        if x.startswith("SpotOf_PARLIV"): _s.add(x[7:])
def _near(p, q): return p[:2] == q[:2] and p[5] == q[5] and all(abs(x - y) <= .11 for i in (2, 4) for x, y in zip(p[i], q[i])) and all(abs((x - y + 180) % 360 - 180) <= .11 for x, y in zip(p[3], q[3]))
_diff = [k for k in sorted(set(_want) | set(_got)) if k not in _want or k not in _got or not _near(_want[k], _got[k])]
print("READ BACK actors", len(_got), "of", len(_want), "different", len(_diff), [(_want.get(k), _got.get(k)) for k in _diff[:5]]); print("TAGS pairs", len(_h & _s), "without a partner", sorted(_h ^ _s), "on something that cannot fall", _bad)
_f = A.check(W2, "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/air_after_load.json")
print("UNTIE CHECK", "GOOD" if not (_diff or _h ^ _s or _bad or _f) else "FAULTS")
