"""Proposal of 25-12-2026: own stork + street lamps and cables at the kerb. Builds the NEW stork assets, a TMP copy of the stork flock, and a TMP map with the new placement.
Touches nothing that Coop_Paris uses. Run: LIV2_NAME=stork LIV2_KEEP=1 bash session.sh ue 900 req_stork.py   then stork_shots.sh in a gpu slot."""
import os, sys, json, shutil, importlib
_R = "D:/UE5Projects/RTS_Survival/"; _D = _R + "Saved/Paris/living2/"; _T = _D + "stork/"; os.makedirs(_T, exist_ok=True)
def _free():
    f = _R + "Saved/Paris/locks/build.owner"; owner = open(f, errors="ignore").read().strip() if os.path.exists(f) else ""
    if "shield-rails-ship" in owner: raise RuntimeError("STOP: the Shipping build runs, nothing more is saved: " + owner)
    return True
_free(); os.environ["LIV2_IMPORT"] = "1"
for _p in (_R + "Source/Tools/ParisMap", _R + "Source/Tools/ParisMap/living", _R + "Source/Tools/ParisMap/living2"):
    if _p not in sys.path: sys.path.insert(0, _p)
import living2_build as V; import living2_place as L
_save = V.save; V.save = lambda path: _free() and _save(path)
assert W2.get_path_name().split(".")[0].endswith("/TMP_Paris_stork"), W2.get_path_name()
V.build_stork()
_A = unreal.EditorAssetLibrary; _tmp = V.HOME + "/TMP_BP_FlockStork"
if _A.does_asset_exist(_tmp): _A.delete_asset(_tmp)
_A.duplicate_asset(V.HOME + "/BP_PAR_LIV2_FlockStork", _tmp); unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(_tmp))
_c = unreal.get_default_object(V.generated(_tmp)); _c.set_editor_property("BirdMesh", unreal.load_asset(V.MESHES + "/" + V.STORK[0])); V.dress(_tmp, V.STORK[1], None)
_fs = _c.get_editor_property("FlightSettings"); print("flock", {k: _fs.get_editor_property(k) for k in ("bird_count", "min_scale", "max_scale", "speed", "bank_per_turn_rate", "max_bank_degrees", "play_rate_variation")})
_E = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
_by = lambda: {a.get_actor_label(): a for a in _E.get_all_level_actors() if a.get_actor_label().startswith("PAR_LIV2_")}
_was = {n: a.get_actor_location().to_tuple() for n, a in _by().items()}
for _f in ("survey.json", "heights.f32", "heights_who.i32"): shutil.copy2(_D + _f, _T + _f)
L.SAVED = _T; L.MORE_FIRES.clear(); _spawn = lambda cls, loc, rot: unreal.MissionMapTestLibrary.map_test_spawn_actor(W2, cls, loc, rot)
L.run(W2, _spawn); _now = _by(); _views = []
for _n in sorted(set(_was) | set(_now)):
    _p = _now[_n].get_actor_location() if _n in _now else None; _o = _was.get(_n); _kind = _n[9:].rsplit("_", 1)[0]; _s = _now[_n].get_actor_scale3d().x if _p else 0
    if _p is None or _o is None or abs(_p.x - _o[0]) + abs(_p.y - _o[1]) > 20 or _kind in ("LampCluster", "LiveCable"):
        print("MOVED", _n, [round(v) for v in _o] if _o else "new", "walls", L.walls_around(*_o[:2]) if _o else "-", "->", [round(v) for v in _p.to_tuple()] if _p else "gone", "walls", L.walls_around(_p.x, _p.y) if _p else "-", "scale", round(_s, 2))
    if _p and _kind in ("LampCluster", "LiveCable"): _views.append((_n, "%d,%d,%d,-70,-90" % (_p.x, _p.y + 1000, _p.z + 2819)))
# the two real stork flocks with the new bird, and two rings side by side over base 2: old stork left (south), new stork right (north)
_new = _A.load_blueprint_class(_tmp)
def _flock(cls, at, label, like=None, **more):
    a = _spawn(cls, unreal.Vector(*at), unreal.Rotator(0, 0, 0)); a.set_actor_location(unreal.Vector(*at), False, True); a.set_actor_label(label)
    if like: [a.set_editor_property(k, like.get_editor_property(k)) for k in ("Ellipse", "FlightSettings")]
    e, f = a.get_editor_property("Ellipse"), a.get_editor_property("FlightSettings")
    for k, v in more.items(): (e if k.startswith("semi") or k == "clockwise" else f).set_editor_property(k, v)
    a.set_editor_property("Ellipse", e); a.set_editor_property("FlightSettings", f); print(label, a.get_editor_property("BirdMesh").get_name(), a.get_editor_property("BirdInstances").get_material(0).get_name()); return a
for _n in [n for n in _now if n.startswith("PAR_LIV2_FlockStork")]:
    _a = _now[_n]; _p = _a.get_actor_location(); _flock(_new, (_p.x, _p.y, _p.z), "TMP_New_" + _n, _a); _E.destroy_actor(_a); _views.append((_n, "%d,%d,%d,-70,-90" % (_p.x, _p.y + 1000, max(2819, _p.z + 1400))))
for _n, _a in _by().items():
    if "Flock" in _n and abs(_a.get_actor_location().x - 13000) < 2500 and abs(_a.get_actor_location().y - 23300) < 2500: print("removed", _n); _E.destroy_actor(_a)
for _i, (_cls, _x) in enumerate(((_A.load_blueprint_class(V.HOME + "/BP_PAR_LIV2_FlockStork"), 12150), (_new, 13850))):
    _flock(_cls, (_x, 21700, 1450), "TMP_Lane_%d" % _i, None, semi_axis_x=430.0, semi_axis_y=380.0, clockwise=True, bird_count=4, flight_height=0.0, height_spread=30.0, height_drift_amplitude=0.0, formation_width=60.0, formation_length=6.0, follow_terrain=False, seed=7)
_views.insert(0, ("lanes", "13000,22150,2700,-70,-90")); _views.insert(1, ("lanes, usual zoom", "13000,22700,2830,-70,-90"))
print("errors", V.B.REPORT["errors"], "left out", L.P.REPORT["skipped"]); _free(); print("save copy", unreal.EditorLoadingAndSavingUtils.save_map(W2, W2.get_path_name().split(".")[0]))
json.dump(_views, open(_T + "views.json", "w"), indent=1); print("views", len(_views))
