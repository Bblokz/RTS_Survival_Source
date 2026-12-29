"""The light rig of Ger_Velbert (contract section 4): a clear moon in the west-south-west, a blue-grey sky fill, a fixed exposure.

One table (PLAN) is the source. "python vel_light.py" writes V:/RR_Velbert/terrain/light_rig.json, the Blender set-up light_rig.py reads that file.
In the editor: apply() puts it on the open map, faults() lists what differs. No engine height fog: the haze in the ravines is cards (vel_haze_material.py).
"""
import json
import math

OUT = "V:/RR_Velbert/terrain/light_rig.json"
PLAN = {
    "version": 2, "validated": True,
    "moon": {"pitch": -41.0, "yaw": 58.0, "intensity_lux": 3.0, "color": [0.60, 0.76, 1.0], "source_angle": 0.6, "cast_shadows": True},
    "sky": {"cubemap": "/Engine/MapTemplates/Sky/DaylightAmbientCubemap", "intensity": 1.8, "color": [0.66, 0.63, 0.82]},
    "post": {"auto_exposure_min_brightness": 1.0, "auto_exposure_max_brightness": 1.0, "white_temp": 6500.0, "saturation": 0.92, "contrast": 1.04, "vignette_intensity": 0.40,
             "bloom_intensity": 0.9, "ambient_occlusion_intensity": 0.5},
    "lamps": {"amber": [1.0, 0.56, 0.20], "furnace": [1.0, 0.36, 0.10], "torch": [1.0, 0.86, 0.66], "note": "linear RGB. Emissive first; a real light: no shadows, reach at most 1200 cm, off with its object"},
}


def forward(pitch, yaw):
    p, y = math.radians(pitch), math.radians(yaw)
    return [round(math.cos(p) * math.cos(y), 4), round(math.cos(p) * math.sin(y), 4), round(math.sin(p), 4)]


def table():
    data = json.loads(json.dumps(PLAN))
    f = forward(PLAN["moon"]["pitch"], PLAN["moon"]["yaw"])
    data["moon"]["travels_unreal"] = f
    data["moon"]["travels_blender"] = [f[0], -f[1], f[2]]
    # measured 28 December with grey cards of 2 to 40 % in Unreal (tone curve included): pictures of Blender with view transform Standard then match
    data["blender"] = {"sun_per_lux": 2.65, "sky_per_unit": 0.34, "view_transform": "Standard"}
    data["sky"]["effective_color"] = [0.25, 0.46, 1.0]
    data["cards"] = {"note": "sRGB of a flat grey card in Unreal, moon 2.3 and sky 1.15 (version 1); version 2 is about a third brighter, shadows two thirds", "0.02": [26, 34, 48], "0.04": [40, 51, 67], "0.08": [66, 80, 100], "0.18": [113, 132, 155], "0.40": [171, 186, 204]}
    data["measured"] = "On real ground with houses (Warsaw's map) the mean of a play view is 50 to 64 of 255."
    data["note"] = "The moon stands west-south-west (left behind a camera that looks north), 41 degrees high. Unreal: +X north, +Y east. Blender with the usual export: +X north, +Y WEST."
    return data


def write(extra=None):
    data = table()
    data.update(extra or {})
    with open(OUT, "w") as handle:
        json.dump(data, handle, indent=1)


# ---- in the editor ---------------------------------------------------------------------------------------------------
def _actors(name):
    import unreal
    return [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if a.get_class().get_name() == name]


def _post(p):
    import unreal
    out = {k: p[k] for k in ("auto_exposure_min_brightness", "auto_exposure_max_brightness", "white_temp", "vignette_intensity", "bloom_intensity", "ambient_occlusion_intensity")}
    out["color_saturation"], out["color_contrast"] = unreal.Vector4(*[p["saturation"]] * 3, 1.0), unreal.Vector4(*[p["contrast"]] * 3, 1.0)
    return out


def apply(plan=None):
    import unreal
    plan = plan or PLAN
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for name in ("ExponentialHeightFog", "SkyAtmosphere", "VolumetricCloud"):
        for a in _actors(name):
            sub.destroy_actor(a)
    for a in _actors("DirectionalLight"):
        m, c = plan["moon"], a.light_component
        a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=m["pitch"], yaw=m["yaw"]), False)
        c.set_intensity(m["intensity_lux"])
        c.set_light_color(unreal.LinearColor(*m["color"], 1.0))
        c.set_editor_property("use_temperature", False)
        c.set_editor_property("light_source_angle", m["source_angle"])
        c.set_editor_property("cast_shadows", m["cast_shadows"])
        c.set_light_function_material(None)
    for a in _actors("SkyLight"):
        s, c = plan["sky"], a.light_component
        c.set_editor_property("cubemap", unreal.load_asset(s["cubemap"]))
        c.set_intensity(s["intensity"])
        c.set_light_color(unreal.LinearColor(*s["color"], 1.0))
        c.recapture_sky()
    for a in _actors("PostProcessVolume"):
        settings = a.settings
        for key, value in _post(plan["post"]).items():
            settings.set_editor_property("override_" + key, True)
            settings.set_editor_property(key, value)
        a.set_editor_property("settings", settings)
        a.set_editor_property("unbound", True)


def faults(plan=None):
    plan, bad = plan or PLAN, []
    near = lambda name, got, want: None if abs(got - want) < 0.02 else bad.append((name, got, want))
    for name in ("DirectionalLight", "SkyLight", "PostProcessVolume"):
        if len(_actors(name)) != 1:
            bad.append((name, len(_actors(name)), 1))
    if bad:
        return bad
    a = _actors("DirectionalLight")[0]
    near("moon pitch", a.get_actor_rotation().pitch, plan["moon"]["pitch"])
    near("moon yaw", a.get_actor_rotation().yaw, plan["moon"]["yaw"])
    near("moon", a.light_component.get_editor_property("intensity"), plan["moon"]["intensity_lux"])
    if a.light_component.get_editor_property("light_function_material"):
        bad.append(("clouds", 1, 0))
    near("sky", _actors("SkyLight")[0].light_component.get_editor_property("intensity"), plan["sky"]["intensity"])
    s = _actors("PostProcessVolume")[0].settings
    for key in ("auto_exposure_min_brightness", "auto_exposure_max_brightness", "white_temp", "vignette_intensity"):
        near(key, s.get_editor_property(key), plan["post"][key])
    return bad


if __name__ == "__main__":
    write()
    print(OUT)
