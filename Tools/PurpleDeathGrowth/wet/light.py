"""Inside a game of ours: light.py today|A|B|C [key=value ...]   Puts one of the light designs of paris-atmosphere (ParisMap/light3/light_plan.py) on the running map, for pictures only; nothing is saved.
Same steps as light_shots.py, but the sky light is set here too, because this test map is no match. The omen lights are left out."""
import importlib, sys
import unreal as E
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3")
import light_plan as plan
importlib.reload(plan)
F = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
GS, ML = E.GameplayStatics, E.MaterialLibrary
w = next(c.get_world() for c in E.ObjectIterator(E.StaticMeshComponent) if c.get_world() and c.get_owner() and c.get_owner().get_class().get_name() == "PurpleDeathGround")
d = plan.DESIGNS[sys.argv[1] if sys.argv[1] != "dusk" else "B2" if "B2" in plan.DESIGNS else "B"]          # dusk = the owner's choice, the newest version of it
col = lambda c: E.LinearColor(c[0], c[1], c[2], c[3] if len(c) > 3 else 1.0)


def mid(name, values):
    m = ML.create_dynamic_material_instance(w, E.load_asset(F + "Light3/" + name))
    for k, v in values.items():
        m.set_vector_parameter_value(k, E.LinearColor(*v))
    return m


# The haze of the designs is a post process material, so only the picture of the fog of war goes, not all of them.
for a in GS.get_all_actors_of_class(w, E.Actor):
    if "FogOfWar_Manager" in a.get_class().get_name():
        for pp in a.get_components_by_class(E.PostProcessComponent):
            pp.set_editor_property("enabled", False)
E.SystemLibrary.execute_console_command(w, "ShowFlag.PostProcessMaterial 1")
for a in GS.get_all_actors_of_class(w, E.DirectionalLight):
    q = a.light_component
    E.log("PD_LIGHT sun light %s atmosphere %s index %s rotation %s" % (a.get_name(), q.get_editor_property("atmosphere_sun_light"), q.get_editor_property("atmosphere_sun_light_index"), a.get_actor_rotation()))
if d:
    for sky in GS.get_all_actors_of_class(w, E.SkyLight):
        sky.light_component.set_light_color(col(d["sky_light"]["color"])); sky.light_component.set_intensity(d["sky_light"]["intensity"])
    sun, row = GS.get_all_actors_of_class(w, E.DirectionalLight)[0], d["sun"]
    c = sun.light_component
    sun.set_actor_rotation(E.Rotator(roll=0, pitch=row["pitch"], yaw=row["yaw"]), False)
    c.set_intensity(row["intensity"]); c.set_light_color(col(row["color"])); c.set_light_source_angle(row["angle"])
    c.set_light_function_material(mid("TMP_M_ParisLight_Clouds", {"Pattern": d["clouds"]})); c.set_light_function_fade_distance(60000.0)
    p, volume = d["pp"], GS.get_all_actors_of_class(w, E.PostProcessVolume)[0]
    s = volume.get_editor_property("settings")
    v4 = lambda x: E.Vector4(x, x, x, 1)
    for k, x in (("color_saturation", v4(p["saturation"])), ("color_contrast", v4(p["contrast"])), ("white_temp", p["white_temp"]), ("auto_exposure_min_brightness", p["exposure"][0]), ("auto_exposure_max_brightness", p["exposure"][1]),
                 ("vignette_intensity", p["vignette"])):
        s.set_editor_property("override_" + k, True); s.set_editor_property(k, x)
    # a second design in the same game: the haze of the first one goes
    old = s.get_editor_property("weighted_blendables")
    old.set_editor_property("array", [b for b in old.get_editor_property("array") if not (b.object and isinstance(b.object, E.MaterialInstanceDynamic) and "ParisLight_Haze" in b.object.get_base_material().get_name())])
    s.set_editor_property("weighted_blendables", old)
    volume.set_editor_property("settings", s)
    volume.add_or_update_blendable(mid("TMP_M_ParisLight_Haze", d["haze"]), 1.0)
    sky, dome = mid("TMP_M_ParisLight_Sky", d["sky"]), 0
    for a in GS.get_all_actors_of_class(w, E.StaticMeshActor):
        m = a.static_mesh_component.get_material(0)
        if m and m.get_name() == "M_Paris_SkyDust":
            a.static_mesh_component.set_material(0, sky); dome += 1
    E.log("PD_LIGHT %s set, sun %s, sky dome %d" % (sys.argv[1], row, dome))
