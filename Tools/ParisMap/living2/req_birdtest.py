"""Test copy only: eight small flocks over the empty square of base 2 (its real flock makes room), all other real flocks stay; same path, same birds, eight materials. Writes TMP_ assets and a TMP_ map, nothing else."""
_A, _M, _L = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.NomadicDeployEditorLibrary
_H = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/"; _F = _H + "Materials/"
assert W2.get_path_name().split(".")[0].endswith("/TMP_Paris_birdtest"), W2.get_path_name()
def _fresh(source, name):
    if _A.does_asset_exist(_F + name): _A.delete_asset(_F + name)
    return _A.duplicate_asset(source if source.startswith("/") else _F + source, _F + name)
def _master(name, **props):
    m = _fresh("M_PAR_LIV2_BirdTextured_VAT", "TMP_M_Bird_" + name)
    for k, v in props.items(): m.set_editor_property(k, v)
    _L.refresh_material(m); _A.save_loaded_asset(m, False); return m
def _bird(name, speed, master=None):
    m = _fresh("MI_PAR_LIV2_Pigeon", "TMP_Bird_" + name); 
    if master: _M.set_material_instance_parent(m, master)
    _M.set_material_instance_scalar_parameter_value(m, "FlightSpeed", speed); _M.update_material_instance(m); _A.save_loaded_asset(m, False); return m
_T, _P, _S = unreal.BlendMode.BLEND_TRANSLUCENT, unreal.MaterialTranslucencyPass, unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL
_plain = _master("Plain", has_pixel_animation=False)
_after = _master("AfterBlur", has_pixel_animation=False, blend_mode=_T, translucency_pass=_P.MTP_AFTER_MOTION_BLUR, translucency_lighting_mode=_S)
_before = _master("BeforeDof", has_pixel_animation=False, blend_mode=_T, translucency_pass=_P.MTP_BEFORE_DOF, translucency_lighting_mode=_S)
_set = [("shared material", unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Animated/Birds/DesertFlocks/Dove/MI_Dove_VAT")), ("present: speed + option", unreal.load_asset(_F + "MI_PAR_LIV2_Pigeon")),
        ("speed only", _bird("Speed", 820.0, _plain)), ("option only, speed 0", _bird("Zero", 0.0)), ("speed backwards", _bird("Back", -820.0)), ("speed double", _bird("Double", 1640.0)),
        ("see-through, after blur", _bird("AfterBlur", 820.0, _after)), ("see-through, before DOF", _bird("BeforeDof", 820.0, _before))]
_E = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for _a in list(_E.get_all_level_actors()):
    if _a.get_actor_label() == "PAR_LIV2_FlockPigeons_03" or _a.get_actor_label().startswith("TMP_Flock"): _E.destroy_actor(_a)
_spawn = lambda cls, loc, rot: unreal.MissionMapTestLibrary.map_test_spawn_actor(W2, cls, loc, rot); _cls = _A.load_blueprint_class(_H + "BP_PAR_LIV2_FlockPigeons")
for _i, (_n, _m) in enumerate(_set):
    _x, _y = 13000 - 3450 + 2300 * (_i % 4), 21700 + 2000 * (_i // 4); _a = _spawn(_cls, unreal.Vector(_x, _y, 1450), unreal.Rotator(0, 0, 0)); _a.set_actor_label("TMP_Flock_%d" % _i); _a.set_actor_location(unreal.Vector(_x, _y, 1450), False, True)
    _e, _f = _a.get_editor_property("Ellipse"), _a.get_editor_property("FlightSettings")
    for _k, _v in (("semi_axis_x", 650.0), ("semi_axis_y", 500.0), ("clockwise", True)): _e.set_editor_property(_k, _v)
    for _k, _v in (("bird_count", 7), ("flight_height", 0.0), ("height_spread", 60.0), ("height_drift_amplitude", 0.0), ("formation_width", 350.0), ("formation_length", 6.0), ("follow_terrain", False), ("seed", 7)): _f.set_editor_property(_k, _v)
    _a.set_editor_property("Ellipse", _e); _a.set_editor_property("FlightSettings", _f); _c = _a.get_editor_property("BirdInstances"); _c.set_material(0, _m)
    print(_i, _n, _a.get_actor_location().to_tuple(), _c.get_material(0).get_name(), "birds", _f.get_editor_property("bird_count"), "speed", _f.get_editor_property("speed"))
print("save copy", unreal.EditorLoadingAndSavingUtils.save_map(W2, W2.get_path_name().split(".")[0]))
