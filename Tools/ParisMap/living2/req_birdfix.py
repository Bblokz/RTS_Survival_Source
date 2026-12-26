"""Bird repair, test on copies: three new flight materials in today's colours, TMP copies of the three flock Blueprints dressed with them, and a TMP map with old and new side by side.
Touches no asset that Coop_Paris uses. The real Blueprints are changed by req_birdreal.py, after the pictures."""
import os, sys, importlib
_R = "D:/UE5Projects/RTS_Survival/"
def _free():
    """Directly before every save: no save while the Shipping build is named as owner of the build."""
    f = _R + "Saved/Paris/locks/build.owner"; owner = open(f, errors="ignore").read().strip() if os.path.exists(f) else ""
    if "shield-rails-ship" in owner: raise RuntimeError("STOP: the Shipping build runs, nothing more is saved: " + owner)
    return True
_free()
os.environ["LIV2_IMPORT"] = "1"
for _p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if _p not in sys.path: sys.path.insert(0, _p)
import living2_build as V
_save = V.save; V.save = lambda path: _free() and _save(path)
assert W2.get_path_name().split(".")[0].endswith("/TMP_Paris_birdfix"), W2.get_path_name()
_A, _M = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
def _facts(mi):
    p = mi.get_editor_property("parent"); src = p.get_editor_property("has_pixel_animation")
    return mi.get_name(), p.get_name(), "pixel animation", src, "speed", _M.get_material_instance_scalar_parameter_value(mi, "FlightSpeed"), "tint", _M.get_material_instance_vector_parameter_value(mi, "Tint").to_tuple() if "Textured" in p.get_name() else "-"
_new = {}
for _kind, (_bird, _mat, *_rest) in V.FLOCKS.items():
    _old = unreal.load_asset(V.BIRDS + "%s/MI_%s_VAT" % (_bird, _bird)); _shared = _old.get_editor_property("parent")
    _mi = V.bird_look(_mat, unreal.load_asset(V.MATERIALS + "/M_PAR_LIV2_" + _shared.get_name()[2:])); print("material", *_facts(_mi))
    for _n in ("Tint",) if "Textured" in _shared.get_name() else ():
        print("   today's tint", _M.get_material_instance_vector_parameter_value(_old, _n).to_tuple())
    _tmp = V.HOME + "/TMP_BP_Flock" + _kind
    if _A.does_asset_exist(_tmp): _A.delete_asset(_tmp)
    _A.duplicate_asset(V.HOME + "/BP_PAR_LIV2_Flock" + _kind, _tmp); unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(_tmp)); V.dress(_tmp, _mat, _rest[3])
    _new[_kind] = _A.load_blueprint_class(_tmp); print("copy", _tmp, "material in the file:", V.on_disk(_tmp, _mat))
_E = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
def _spawn(cls, at, yaw=0.0):
    a = unreal.MissionMapTestLibrary.map_test_spawn_actor(W2, cls, unreal.Vector(*at), unreal.Rotator(0, 0, yaw)); a.set_actor_location(unreal.Vector(*at), False, True); return a
_was = lambda kind: _A.load_blueprint_class(V.HOME + "/BP_PAR_LIV2_Flock" + kind)
# real flocks with the new look on their real path: base 1, Champ de Mars, both storks, one river flock. The others stay as they are. Base 2 makes room for the lanes.
_all = {a.get_actor_label(): a for a in _E.get_all_level_actors() if "Flock" in a.get_actor_label()}
_swap = [n for n, a in _all.items() if n.startswith("PAR_LIV2_FlockStork") or n == "PAR_LIV2_FlockRiver_00" or (n.startswith("PAR_LIV2_FlockPigeons") and (abs(a.get_actor_location().x + 12300) < 1500 and abs(a.get_actor_location().y - 28200) < 1500 or abs(a.get_actor_location().x + 16700) < 1500 and abs(a.get_actor_location().y + 4000) < 1500))]
for _n in _swap:
    _a = _all[_n]; _kind = _n.split("Flock")[1].split("_")[0]; _p, _r = _a.get_actor_location(), _a.get_actor_rotation(); _b = _spawn(_new[_kind], (_p.x, _p.y, _p.z), _r.yaw)
    for _k in ("Ellipse", "FlightSettings"): _b.set_editor_property(_k, _a.get_editor_property(_k))
    _b.set_actor_label("TMP_New_" + _n); _E.destroy_actor(_a); print("swapped", _n, _b.get_actor_location().to_tuple(), _b.get_editor_property("FlightSettings").get_editor_property("bird_count"))
for _n, _a in _all.items():
    if _n not in _swap and abs(_a.get_actor_location().x - 13000) < 2500 and abs(_a.get_actor_location().y - 23300) < 2500: print("removed", _n); _E.destroy_actor(_a)
# lanes over base 2, old and new with the same seed: left to right, upper row pigeon old, pigeon new, stork old, stork new; lower row river old, river new
for _i, (_kind, _cls) in enumerate([("Pigeons", _was("Pigeons")), ("Pigeons", _new["Pigeons"]), ("Stork", _was("Stork")), ("Stork", _new["Stork"]), ("River", _was("River")), ("River", _new["River"])]):
    _x, _y = 13000 - 3450 + 2300 * (_i % 4), 21700 + 2000 * (_i // 4); _a = _spawn(_cls, (_x, _y, 1450)); _a.set_actor_label("TMP_Lane_%d" % _i)
    _e, _f = _a.get_editor_property("Ellipse"), _a.get_editor_property("FlightSettings")
    for _k, _v in (("semi_axis_x", 650.0), ("semi_axis_y", 500.0), ("clockwise", True)): _e.set_editor_property(_k, _v)
    for _k, _v in (("bird_count", 7 if _kind != "Stork" else 3), ("flight_height", 0.0), ("height_spread", 60.0), ("height_drift_amplitude", 0.0), ("formation_width", 350.0), ("formation_length", 6.0), ("follow_terrain", False), ("seed", 7)): _f.set_editor_property(_k, _v)
    _a.set_editor_property("Ellipse", _e); _a.set_editor_property("FlightSettings", _f); _c = _a.get_editor_property("BirdInstances")
    print("lane", _i, _kind, "new" if _i % 2 else "old", _a.get_actor_location().to_tuple(), _c.get_material(0).get_name(), "speed", _f.get_editor_property("speed"), "shadow", _c.get_editor_property("cast_shadow"))
for _kind, _v in V.FLOCKS.items(): print("in the saved files:", _kind, "TMP Blueprint names", _v[1], V.on_disk(V.HOME + "/TMP_BP_Flock" + _kind, _v[1]), "| material names its master", V.on_disk(V.MATERIALS + "/" + _v[1], "M_PAR_LIV2_Bird"))
print("errors", V.B.REPORT["errors"]); _free(); print("save copy", unreal.EditorLoadingAndSavingUtils.save_map(W2, W2.get_path_name().split(".")[0]))
if not V.B.REPORT["errors"]: open(_R + "Saved/Paris/living2/logs/birdfix_ready", "w").write("ok")
