"""Part 3: measure, place my set again, check. All result files go to Saved/Paris/living2/r7/. Nothing is saved."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/req_survey.py").read().replace("Saved/Paris/living2/\"", "Saved/Paris/living2/r7/\""))
L.SAVED = R7
import re
L.MORE_FIRES[:] = [(float(m[0]), float(m[1]), 500.0) for m in re.findall(r"\| [^|]*\((-?\d+), (-?\d+), -?\d+\) \| \d+ m \|", open("D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/replan.md").read())]; print("new smokes and fire of paris-atmosphere", len(L.MORE_FIRES))
_rep = L.run(W2, pc._NullSpawner(unreal._paris_real_subsystem(unreal.EditorActorSubsystem)).spawn_actor_from_class)
_f = A.check(W2, R7 + "air_new_places.json")
_a = {x.get_actor_label(): x for x in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()}
_n = next(iter(L.P.REPORT["tied"])); _h = _a[L.P.REPORT["tied"][_n]]; _p, _q = _a[_n].get_actor_location(), _h.get_actor_location()
_h.set_actor_location(unreal.Vector(_q.x, _q.y, _q.z - 500.0), False, True); print("house down 5 m:", _n, "moved", round(_p.z - _a[_n].get_actor_location().z)); _h.set_actor_location(_q, False, True)
print("first set", sum(k.startswith("PAR_LIVING_") for k in _a), "mine", sum(k.startswith("PAR_LIV2_") for k in _a), "faults", len(_f), "| map not saved")

L.MORE_FIRES.clear()
