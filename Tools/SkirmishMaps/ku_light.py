"""SK_Kursk light: a low amber sun under a bruised cloud deck, long hill shadows, cool ambient. apply() on the open map.

One place for every light number (LOOK). No height fog (it greys the ground at RTS distance; same rule as Berlin and Wrack).
The sun stands low in the west north west, so the two hills, trench parapets, tree rows and wrecks all throw long shadows
across the open fields. Warm key against a cool violet-grey sky light gives the colour contrast; the grade only finishes it."""
import unreal

import ku_map_build as G

SKY = "/Game/RTS_Survival/Materials/Sky/"
LOOK = {
    "sun_pitch": -25.0, "sun_yaw": 118.0,            # light travels to the east south east and down
    "sun_lux": 5.5, "sun_color": (1.0, 0.84, 0.62),
    "sky_cube": "/Game/RTS_Survival/Materials/CubeMaps/RTS_AshfallCube_Tex", "sky_intensity": 2.3, "sky_color": (0.72, 0.84, 1.0),
    "saturation": 0.95, "contrast": 1.04, "gain": (1.0, 1.0, 1.0), "shadow_tint": (0.95, 1.0, 1.08),
    "bias": -0.30, "vignette": 0.30, "bloom": 0.55,      # auto exposure lifts any ground to mid grey: the bias sets the key
}
GROUND_MI = "/Game/RTS_Survival/Materials/ground/Landscape/Kursk/MI_LS_Kursk"
GROUND = {"KU_DeadSteppe_Tint": (1.95, 1.98, 1.72), "KU_SteppeMat_Tint": (1.45, 1.52, 1.36), "KU_Chernozem_Tint": (0.60, 0.55, 0.48), "KU_Ash_Tint": (1.75, 1.68, 1.58),
          "KU_DeadSteppe_Contrast": 0.6, "KU_CombNormal": 0.85, "KU_CombColor": 0.42, "KU_MacroValue": 0.42, "KU_ThinSoilGain": 1.3,
          "KU_MacroCool": (0.80, 0.98, 0.92), "KU_MacroWarm": (1.10, 1.0, 0.86), "KU_LowTint": (0.72, 0.82, 0.62), "KU_HighTint": (1.26, 1.22, 1.14),
          # the shared blight disc round crystals only softens; the shape comes from the painted, lobed ash
          "Blight_EdgeNoise": 0.70, "Blight_EdgeWidth": 0.70, "Blight_Darken": 0.94, "Blight_SoilAmount": 0.10}


def apply_ground(save=True, **changes):
    """Ground colours tuned in the lit map (the landscape builder's own values are its start point)."""
    mel, mi = unreal.MaterialEditingLibrary, unreal.load_asset(GROUND_MI)
    for name, v in dict(GROUND, **changes).items():
        if isinstance(v, tuple):
            mel.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(*v, 1.0))
        else:
            mel.set_material_instance_scalar_parameter_value(mi, name, v)
    mel.update_material_instance(mi)
    if save:
        unreal.EditorAssetLibrary.save_loaded_asset(mi, False)


def _pp(st, name, value):
    st.set_editor_property("override_" + name, True)
    st.set_editor_property(name, value)


def apply(**changes):
    look = dict(LOOK, **changes)
    G.W.require_map()
    done = []
    for actor in G.W.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            c = actor.light_component
            c.set_intensity(look["sun_lux"])
            c.set_editor_property("use_temperature", False)
            c.set_light_color(unreal.LinearColor(*look["sun_color"], 1.0))
            c.set_editor_property("atmosphere_sun_light", True)
            c.set_editor_property("cast_shadows", True)
            c.set_editor_property("light_source_angle", 1.1)
            lf = unreal.load_asset(SKY + "M_LF_KurskSky") if unreal.EditorAssetLibrary.does_asset_exist(SKY + "M_LF_KurskSky") else None
            c.set_light_function_material(lf)
            c.set_light_function_fade_distance(150000.0)
            c.set_light_function_disabled_brightness(1.0)
            actor.set_actor_rotation(unreal.Rotator(0.0, look["sun_pitch"], look["sun_yaw"]), False)
            done.append("sun" + ("" if lf else " (NO light function)"))
        elif name == "SkyLight":
            c = actor.light_component
            c.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
            c.set_editor_property("cubemap", unreal.load_asset(look["sky_cube"]))
            c.set_intensity(look["sky_intensity"])
            c.set_light_color(unreal.LinearColor(*look["sky_color"], 1.0))
            c.recapture_sky()
            done.append("sky")
        elif name == "ExponentialHeightFog":
            G.sub().destroy_actor(actor)
            done.append("fog removed")
        elif name == "PostProcessVolume":
            st = actor.settings
            _pp(st, "color_saturation", unreal.Vector4(1.0, 1.0, 1.0, look["saturation"]))
            _pp(st, "color_contrast", unreal.Vector4(1.0, 1.0, 1.0, look["contrast"]))
            _pp(st, "color_gain", unreal.Vector4(*look["gain"], 1.0))
            _pp(st, "color_gain_shadows", unreal.Vector4(*look["shadow_tint"], 1.0))
            _pp(st, "vignette_intensity", look["vignette"])
            _pp(st, "bloom_intensity", look["bloom"])
            # the template clamps auto exposure to 0.7..1.0: off, as on the other skirmish maps
            st.set_editor_property("override_auto_exposure_min_brightness", False)
            st.set_editor_property("override_auto_exposure_max_brightness", False)
            _pp(st, "auto_exposure_bias", look["bias"])
            actor.set_editor_property("settings", st)
            actor.set_editor_property("unbound", True)
            done.append("post")
    if not [a for a in G.W.all_actors() if a.get_class().get_name() == "SkyAtmosphere"]:
        sky = G.sub().spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0))
        sky.set_actor_label("SkyAtmosphere")
        done.append("sky atmosphere added")
    G.log("light %s" % done)
    return done
