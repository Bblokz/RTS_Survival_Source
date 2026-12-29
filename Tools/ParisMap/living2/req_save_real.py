"""Places the set on the REAL map and saves it. Only after the orchestrator wrote "the map is free for you". Run with kind `map`, LIV2_REAL=1."""
import sys
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if p not in sys.path: sys.path.insert(0, p)
import paris_common as pc, living2_place as L
_mode, _here = os.environ.get("LIV2_REAL"), W2.get_path_name().split(".")[0]; _copy = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_rehearsal"
if _mode == "rehearse" and _here == _copy:       # the same steps on a private copy: map, file and backups all point away from the real map
    pc.MAP_PATH, pc.UMAP, pc.BACKUPS = _copy, pc.ROOT + "Content/" + _copy[6:] + ".umap", pc.ROOT + "Saved/Paris/living2/rehearsal_backups/"
elif not (_mode == "1" and _here == "/Game/RTS_Survival/Maps/COOP/Coop_Paris"): raise RuntimeError("not the real map, or not allowed")
def others(): return {a.get_path_name().split('.', 1)[1]: (a.get_actor_label(), a.get_class().get_name(), tuple(round(v, 1) for v in a.get_actor_location().to_tuple()), tuple(round(v, 1) for v in a.get_actor_rotation().to_tuple()), tuple(round(v, 2) for v in a.get_actor_scale3d().to_tuple())) for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if not a.get_actor_label().startswith("PAR_LIV2_")}
import hashlib
def _is_agreed():
    """The real map must be the file that terrain announced (LIV2_MD5): asked when the work starts and again right before the save."""
    if _mode != "1": return True
    return hashlib.md5(open(pc.UMAP, "rb").read()).hexdigest() == os.environ.get("LIV2_MD5", "").lower()
if not _is_agreed(): raise RuntimeError("STOP: Coop_Paris is not the file with the agreed md5 (LIV2_MD5): nothing placed, nothing saved")
import subprocess
_owner = subprocess.run(["powershell", "-ExecutionPolicy", "Bypass", "-File", "D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1"], capture_output=True, text=True).stdout.split("\n")[0].strip()
print("owner now:", _owner)                      # again, because the queue may have taken long
if _owner != "AWAY": raise RuntimeError("the owner is not away: nothing placed, nothing saved")
if _mode == "1" and os.environ.get("LIV2_MD5", "").lower() == "c67ef25bdf516d4fd6d80e02d61192c1":      # the file of 26 Dec 03:55:49: is it what the rehearsal was made on?
    _all = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors(); _now = {v[0]: v[1:] for v in others().values()}; _reh = {v[0]: tuple(tuple(q) if isinstance(q, list) else q for q in v[1:]) for v in json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/rehearsal/others_before.json")).values()}
    _gone, _new = sorted(set(_reh) - set(_now)), sorted(set(_now) - set(_reh)); _moved = sorted(k for k in set(_now) & set(_reh) if _now[k] != _reh[k])
    print("terrain's file fresh from disk:", len(_all), "actors | against the rehearsal: gone", _gone, "new", _new, "other place", len(_moved), _moved[:12])
    if len(_all) != 2854 or _gone != ["PAR_ATMO_Smoke_Shell_14"] or _new or _moved: raise RuntimeError("STOP: the map is not as in the rehearsal: nothing placed, nothing saved")
_before = others(); _rep = L.run(W2, pc._NullSpawner(unreal.get_editor_subsystem(unreal.EditorActorSubsystem)).spawn_actor_from_class); _after = others()      # the plain spawn asks what is under the mouse and can crash
if any("FAILED" in s for s in _rep["skipped"]) or len(_rep["placed"]) < 80: raise RuntimeError("the placement is not complete (%d placed): not saved" % len(_rep["placed"]))
import living2_air as A
_air = A.check(W2, "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/air_before_save.json")
if _air: raise RuntimeError("STOP: %d pieces hang in the air or lost their house: not saved" % len(_air))
print("first set", sum(v[0].startswith("PAR_LIVING_") for v in _after.values()), "actors; other actors changed by the placement:", sorted(k for k in set(_before) | set(_after) if _before.get(k) != _after.get(k))[:20])
json.dump(_before, open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/others_before.json", "w")); print("others before", len(_before), "after", len(_after), "PAR_ATMO_", sum(v[0].startswith("PAR_ATMO_") for v in _after.values()))
def _shipping():
    try: return "shield-rails-ship" in open("D:/UE5Projects/RTS_Survival/Saved/Paris/locks/build.owner").read()
    except OSError: return False
_until = time.time() + 900.0
def _save_when_allowed():
    if time.time() > _until: raise RuntimeError("STOP: waited 15 minutes for the navigation or for the Shipping build, not saved")
    if _shipping() or pc.nav_busy(): return False      # nothing under Content is saved during the Shipping build
    if not _is_agreed(): raise RuntimeError("STOP: somebody saved Coop_Paris meanwhile: not saved")
    return bool(pc.save_map()) or True
_defer = _save_when_allowed
