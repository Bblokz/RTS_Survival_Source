"""Drops both tags of every piece (both living sets) that hangs on something that cannot fall: Tower, bridges, quays, houses at the map edge, and the landmarks, which never die since landmark_health.py.
Changes nothing but tags. LIV2_REAL=rehearse on a private copy, LIV2_REAL=1 (kind map, agreed LIV2_MD5) on the real map; run by untie_real.sh."""
import hashlib, subprocess, sys
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if p not in sys.path: sys.path.insert(0, p)
import paris_common as pc, living2_place as L, living2_air as A
P = L.P; _mode, _here = os.environ.get("LIV2_REAL"), W2.get_path_name().split(".")[0]; _copy = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_rehearsal"; LIV = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/"
if _mode == "rehearse" and _here == _copy: pc.MAP_PATH, pc.UMAP, pc.BACKUPS = _copy, pc.ROOT + "Content/" + _copy[6:] + ".umap", pc.ROOT + "Saved/Paris/living2/rehearsal_backups/"
elif not (_mode == "1" and _here == "/Game/RTS_Survival/Maps/COOP/Coop_Paris"): raise RuntimeError("STOP: not the real map, or not allowed")
def _is_agreed(): return _mode != "1" or hashlib.md5(open(pc.UMAP, "rb").read()).hexdigest() == os.environ.get("LIV2_MD5", "").lower()
if not _is_agreed(): raise RuntimeError("STOP: Coop_Paris is not the file with the agreed md5: nothing changed, nothing saved")
_owner = subprocess.run(["powershell", "-ExecutionPolicy", "Bypass", "-File", "D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1"], capture_output=True, text=True).stdout.split("\n")[0].strip(); print("owner now:", _owner)
if _owner != "AWAY": raise RuntimeError("STOP: the owner is not away: nothing changed, nothing saved")
def _all(): return unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
def _tags(a): return [str(t) for t in a.get_editor_property("tags")]
def _state(): return {a.get_path_name().split(".", 1)[1]: [a.get_actor_label(), a.get_class().get_name(), [round(v, 1) for v in a.get_actor_transform().translation.to_tuple()], [round(v, 1) for v in a.get_actor_rotation().to_tuple()], [round(v, 2) for v in a.get_actor_scale3d().to_tuple()], sorted(_tags(a))] for a in _all()}
_was = _state(); _keys = {}
for a in _all():
    for t in _tags(a):
        if t.startswith("SpotHost_PARLIV") and not P.can_fall(a): _keys[t[9:]] = a.get_actor_label()
_left, _done = set(_keys), []
for a in _all():
    t = _tags(a); keep = [x for x in t if not (x.split("_", 1)[0] in ("SpotHost", "SpotOf") and x.split("_", 1)[-1] in _keys)]
    if keep != t:
        a.modify(); a.set_editor_property("tags", keep)
        if any(x.startswith("SpotOf_") for x in t): _left.discard(t[[x.startswith("SpotOf_") for x in t].index(True)][7:]); _done.append("%s off %s" % (a.get_actor_label(), _keys[[x for x in t if x.startswith("SpotOf_")][0][7:]]))
_now = _state(); _other = [k for k in set(_was) | set(_now) if k not in _was or k not in _now or _was[k][:5] != _now[k][:5]]
print("UNTIED", len(_done), "pieces:", "; ".join(sorted(_done))); print("host tags without a piece", sorted(_left), "| actors", len(_now), "| anything else changed", _other[:5], len(_other))
if _left or _other or len(_done) != len(_keys): raise RuntimeError("STOP: not as expected, nothing saved")
_air = A.check(W2, LIV + "air_before_save.json")
if _air: raise RuntimeError("STOP: %d pieces have a fault: not saved" % len(_air))
json.dump(_now, open(LIV + "untie_expected.json", "w"))
def _shipping():
    try: return "shield-rails-ship" in open("D:/UE5Projects/RTS_Survival/Saved/Paris/locks/build.owner").read()
    except OSError: return False
_until = time.time() + 900.0
def _save_when_allowed():
    if time.time() > _until: raise RuntimeError("STOP: waited 15 minutes for the navigation or for the Shipping build, not saved")
    if _shipping() or pc.nav_busy(): return False
    if not _is_agreed(): raise RuntimeError("STOP: somebody saved Coop_Paris meanwhile: not saved")
    return bool(pc.save_map()) or True
_defer = _save_when_allowed
