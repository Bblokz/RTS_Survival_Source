"""Read-only probe of Ger_Berlin's look setup (lights, sky, post process exposure, decals, dressing classes), so
Field_BerlinKanal can match it. Headless, no renderer:

    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
        -script=D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps/bku_probe_berlin.py
        -unattended -nosplash -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate

Writes Saved/FieldMaps/BerlinKanal/probe_ger_berlin.json.
"""
import collections
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/probe_ger_berlin.json"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"


def _p(obj, name):
    try:
        v = obj.get_editor_property(name)
    except Exception:
        return None
    if isinstance(v, (int, float, bool, str)) or v is None:
        return v
    if isinstance(v, unreal.Object):
        return v.get_path_name()
    return str(v)


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    rep = {"classes": collections.Counter(), "prefixes": collections.Counter(), "decal_materials": collections.Counter(),
           "post": [], "lights": [], "sky": [], "other": []}
    pp_keys = ["auto_exposure_method", "auto_exposure_bias", "auto_exposure_min_brightness",
               "auto_exposure_max_brightness", "auto_exposure_apply_physical_camera_exposure", "auto_exposure_speed_up",
               "auto_exposure_speed_down", "auto_exposure_low_percent", "auto_exposure_high_percent",
               "color_saturation", "color_contrast", "color_gamma", "color_gain", "white_temp", "vignette_intensity",
               "bloom_intensity", "film_grain_intensity", "scene_color_tint", "ambient_occlusion_intensity",
               "local_exposure_highlight_contrast_scale", "local_exposure_shadow_contrast_scale"]
    for a in actors:
        cls = a.get_class().get_name()
        rep["classes"][cls] += 1
        label = a.get_actor_label()
        rep["prefixes"][label.split("_")[0] + "_" if "_" in label else label] += 1
        if cls == "PostProcessVolume":
            st = a.settings
            entry = {"label": label, "unbound": _p(a, "unbound"), "priority": _p(a, "priority")}
            for k in pp_keys:
                entry[k] = _p(st, k)
                entry["override_" + k] = _p(st, "override_" + k)
            mats = st.get_editor_property("weighted_blendables")
            entry["blendables"] = str(mats)
            rep["post"].append(entry)
        elif cls == "DirectionalLight":
            c = a.light_component
            rep["lights"].append({"label": label, "intensity": _p(c, "intensity"), "color": _p(c, "light_color"),
                                  "rot": str(a.get_actor_rotation()), "lf": _p(c, "light_function_material"),
                                  "atmosphere_sun": _p(c, "atmosphere_sun_light"), "temp": _p(c, "temperature"),
                                  "use_temp": _p(c, "use_temperature")})
        elif cls == "SkyLight":
            c = a.light_component
            rep["sky"].append({"label": label, "intensity": _p(c, "intensity"), "cubemap": _p(c, "cubemap"),
                               "color": _p(c, "light_color"), "source": _p(c, "source_type"),
                               "real_time": _p(c, "real_time_capture")})
        elif cls in ("SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud", "SkyLight"):
            rep["other"].append(cls + ":" + label)
        elif cls == "DecalActor":
            m = a.decal.get_decal_material()
            rep["decal_materials"][m.get_path_name().split(".")[0] if m else "None"] += 1
        elif cls == "Landscape" or cls == "LandscapeStreamingProxy":
            rep.setdefault("landscape", _p(a, "landscape_material"))
    rep["classes"] = dict(rep["classes"].most_common(80))
    rep["prefixes"] = dict(rep["prefixes"].most_common(60))
    rep["decal_materials"] = dict(rep["decal_materials"].most_common(60))
    with open(OUT, "w") as handle:
        json.dump(rep, handle, indent=1)
    unreal.log_warning("BKU_PROBE wrote " + OUT)


main()
