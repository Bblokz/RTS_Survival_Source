# Look variants side by side, everything in memory, nothing saved -> tune_<variant>/. Run by req/shots.py while terrain/tune.flag exists.
_mel, _mi = unreal.MaterialEditingLibrary, unreal.load_asset(pc.ASSETS + "/MI_WAR_Landscape")
_V = ["01_", "04_", "05_", "11_", "14_", "22_", "30_riverbed_wide", "32_avenue_usual"]


def _params(scalars, vectors):
    for k, v in scalars.items(): _mel.set_material_instance_scalar_parameter_value(_mi, k, v)
    for k, v in vectors.items(): _mel.set_material_instance_vector_parameter_value(_mi, k, unreal.LinearColor(*v))
    _mel.update_material_instance(_mi)


def _post(saturation, temp):
    for a in pc.all_actors():
        if a.get_class().get_name() == "PostProcessVolume":
            s = a.settings
            for k, v in (("color_saturation", unreal.Vector4(saturation, saturation, saturation, 1.0)), ("white_temp", temp)):
                s.set_editor_property("override_" + k, True); s.set_editor_property(k, v)
            a.set_editor_property("settings", s)


def _clouds(on):
    for a in pc.all_actors():
        if a.get_class().get_name() == "DirectionalLight":
            a.light_component.set_light_function_material(unreal.load_asset("/Game/RTS_Survival/Materials/Sky/M_Clouds_Default") if on else None)


def _sky(tint):
    for a in pc.all_actors():
        if a.get_class().get_name() == "SkyLight":
            a.light_component.set_light_color(unreal.LinearColor(*tint, 1.0)); a.light_component.recapture_sky()


def _a():                # brighter ground, streets a step darker than the verge
    _params(dict(Film_Brightness=0.60), dict(BerlinGlass_Tint=(0.80, 0.80, 0.82, 1.0)))


def _b():                # darker ground, large shapes nearly gone
    _params(dict(Film_Brightness=0.45, Film_LargeShapes=0.12), {})


def _c():                # the saved ground with the browner sky light of r1_look
    _params(dict(Film_Brightness=0.52, Film_LargeShapes=0.24), {})
    _sky((1.0, 0.74, 0.70))


_steps, _run = [("a", _a), ("b", _b), ("c", _c)], {"tick": None}
print("parameters", [str(n) for n in _mel.get_vector_parameter_names(_mi)])
def _defer():
    if _run["tick"] and not _run["tick"]():
        return False
    if not _steps:
        print("tuning pictures done, nothing saved")
        return True
    name, do = _steps.pop(0)
    do()
    _run["tick"] = warsaw_shots.start("tune_" + name, _V)
    return False
