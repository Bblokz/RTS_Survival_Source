# How bright is the map with the game's clouds, and what does a darker ground do? base = as saved; g1 to g3 = darker ground, in memory only. -> look_base/, look_g1..3/
_mel, _mi = unreal.MaterialEditingLibrary, unreal.load_asset(pc.ASSETS + "/MI_WAR_Landscape")
for _a in pc.all_actors():
    if _a.get_class().get_name() == "PostProcessVolume":
        print("exposure", {k: str(_a.settings.get_editor_property(k)) for k in ("override_auto_exposure_method", "auto_exposure_method", "override_auto_exposure_bias", "auto_exposure_bias",
              "override_auto_exposure_min_brightness", "auto_exposure_min_brightness", "override_auto_exposure_max_brightness", "auto_exposure_max_brightness")})
_steps, _run = [("base", None, ["01_", "04_", "05_", "08_", "10_", "11_", "14_", "22_"]), ("g1", (0.42, 0.32), ["01_", "05_", "10_"]),
                ("g2", (0.33, 0.26), ["01_", "05_", "10_"]), ("g3", (0.25, 0.20), ["01_", "05_", "10_"]), ("metal", None, ["90_"])], {"tick": None}


def _defer():
    if _run["tick"] and not _run["tick"]():
        return False
    if not _steps:
        print("ground steps done, nothing saved")
        return True
    name, value, views = _steps.pop(0)
    if name == "metal":                          # which scrap resource is dull? All of them side by side on the start square, in memory only
        warsaw_shots.VIEWS = list(warsaw_shots.VIEWS) + [("90_metal", 9500, 30500, 55, -90)]
        for _k, _n in enumerate(("Ruin1", "Rails", "BrokenWaterTank", "Barrels", "Tower")):
            _path = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/" + ("Resource_MetalTower" if "Tower" in _n else "Resource_Metal_" + _n)
            _y = 30900
            _c = unreal.EditorAssetLibrary.load_blueprint_class(_path)
            _act = pc.actors_sub().spawn_actor_from_class(_c, unreal.Vector(9500 - 2400 + 1200 * _k, _y, pc.ground_z(9500 - 2400 + 1200 * _k, _y)))
            _act.set_actor_label("TEST_metal %s" % _n)
    if value:
        _mel.set_material_instance_scalar_parameter_value(_mi, "Film_Brightness", value[0])
        _mel.set_material_instance_scalar_parameter_value(_mi, "Film_CobbleBrightness", value[1])
        _mel.set_material_instance_vector_parameter_value(_mi, "Film_CobbleTint", unreal.LinearColor(1.09, 0.99, 0.84, 1.0))
        _mel.update_material_instance(_mi)
    _run["tick"] = warsaw_shots.start("look_" + name, views)
    return False
