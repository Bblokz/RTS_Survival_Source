"""Fresh editor, Coop_Paris only read: which material does each of the 14 flocks take?"""
_want = {"Pigeons": "MI_PAR_LIV2_PigeonFlight", "River": "MI_PAR_LIV2_RiverFlight", "Stork": "MI_PAR_LIV2_StorkParis"}; _n = _bad = 0
assert W2.get_path_name().split(".")[0].endswith(("/Maps/COOP/Coop_Paris", "/TMP_Paris_rehearsal")), W2.get_path_name()
for _a in sorted(unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors(), key=lambda a: a.get_actor_label()):
    _l = _a.get_actor_label()
    if not _l.startswith("PAR_LIV2_Flock"): continue
    _c = _a.get_editor_property("BirdInstances"); _m = _c.get_material(0); _ok = _m.get_name() == _want[_l.split("Flock")[1].split("_")[0]] or (_m.get_name(), _c.static_mesh.get_name()) == ("MI_PAR_LIV2_StorkParis", "SM_PAR_LIV2_StorkFlight") and "Stork" in _l; _n += 1; _bad += not _ok
    print(_l, _m.get_name(), "pixel animation", _m.get_base_material().get_editor_property("has_pixel_animation"), "ok" if _ok else "WRONG", "| birds", _c.get_instance_count(), "shadow", _c.get_editor_property("cast_shadow"), "mesh", _c.static_mesh.get_name())
print("CHECK flocks", _n, "wrong", _bad, "| map not saved")

