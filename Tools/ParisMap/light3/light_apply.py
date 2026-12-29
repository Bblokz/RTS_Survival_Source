"""Puts light design B, "Violet dusk", on a loaded Paris map: apply(), then read() and faults(). The caller saves.
The real map: go_live_dusk.sh.  As a commandlet it works on a private copy only, and that copy loses its navmesh:
   bash ../atmosphere/run_cmdlet.sh <this file> light_apply TMP_ParisDusk
MPC_ParisAtmosphere (smoke and fog colours) is an asset of its own: colours()."""
import sys
import unreal as U
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain")
import light_plan as plan
import paris_common as pc
B = plan.DESIGNS["B"]
F = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"
MAPS = "/Game/RTS_Survival/Maps/COOP/"
OMEN = ("Tower", "Arc", "Invalides")
sub = U.get_editor_subsystem(U.EditorActorSubsystem)


def say(*a): U.log_warning("PARATMO DUSK " + " ".join(str(x) for x in a))
def mi(name): return U.load_asset(F + "Light/MI_ParisLight_%s_Dusk" % name)
def colour(c): return U.LinearColor(c[0], c[1], c[2], 1.0)
def one(cls): found = [a for a in sub.get_all_level_actors() if isinstance(a, cls)]; assert len(found) == 1, (cls, len(found)); return found[0]
def fires(): return [(a, c) for a in sub.get_all_level_actors() if a.get_actor_label().startswith(("PAR_ATMO_Fire_", "PAR_ATMO_Inside_")) for c in a.get_components_by_class(U.PointLightComponent)]


def apply():
    sun, row = one(U.DirectionalLight), B["sun"]
    c = sun.light_component
    sun.set_actor_rotation(U.Rotator(roll=0, pitch=row["pitch"], yaw=row["yaw"]), False)
    for key, value in (("intensity", row["intensity"]), ("light_source_angle", row["angle"]), ("light_function_fade_distance", 60000.0)):
        c.set_editor_property(key, value)
    c.set_light_color(colour(row["color"]))
    c.set_light_function_material(mi("Clouds"))
    sky = one(U.SkyLight).light_component
    sky.set_intensity(B["sky_light"]["intensity"])
    sky.set_light_color(colour(B["sky_light"]["color"]))
    volume, p = one(U.PostProcessVolume), B["pp"]
    s = volume.get_editor_property("settings")
    for key, value in (("color_saturation", U.Vector4(p["saturation"], p["saturation"], p["saturation"], 1)), ("color_contrast", U.Vector4(p["contrast"], p["contrast"], p["contrast"], 1)), ("white_temp", p["white_temp"]),
                       ("auto_exposure_min_brightness", p["exposure"][0]), ("auto_exposure_max_brightness", p["exposure"][1]), ("vignette_intensity", p["vignette"])):
        s.set_editor_property("override_" + key, True)
        s.set_editor_property(key, value)
    volume.set_editor_property("settings", s)
    volume.add_or_update_blendable(mi("Haze"), 1.0)
    dome = [a for a in sub.get_all_level_actors() if a.get_actor_label() == "SKIRT_Sky"]
    assert len(dome) == 1
    dome[0].static_mesh_component.set_material(0, mi("Sky"))
    for a, c in fires():
        if "LightDusk" not in [str(t) for t in a.tags]:                       # never twice
            c.set_intensity(c.get_editor_property("intensity") * B["fires"])
    for a in {a for a, _c in fires()}:
        a.tags = list(a.tags) + ([] if "LightDusk" in [str(t) for t in a.tags] else [U.Name("LightDusk")])
    sub.destroy_actors([a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("PAR_ATMO_Omen_")])
    o = B["omen_lights"]
    for name, at in zip(OMEN, plan.OMEN_PLACES):
        a = pc._NullSpawner(sub).spawn_actor_from_class(U.PointLight, U.Vector(*at), U.Rotator())      # the plain spawn crashes in an editor without graphics
        a.set_actor_label("PAR_ATMO_Omen_" + name)
        a.set_folder_path("Atmosphere")
        c = a.point_light_component
        c.set_mobility(U.ComponentMobility.MOVABLE)
        c.set_editor_property("use_inverse_squared_falloff", False)
        c.set_cast_shadows(False)
        c.set_attenuation_radius(o["radius"])
        c.set_light_color(colour(o["color"]))
        c.set_intensity(o["intensity"])


def read():
    c = one(U.DirectionalLight).light_component
    say("sun", one(U.DirectionalLight).get_actor_rotation().to_tuple(), *[str(c.get_editor_property(k)) for k in ("intensity", "light_color", "light_source_angle", "light_function_material", "atmosphere_sun_light")])
    c = one(U.SkyLight).light_component
    say("sky light", c.get_editor_property("intensity"), c.get_editor_property("light_color"))
    s = one(U.PostProcessVolume).get_editor_property("settings")
    say("post", s.get_editor_property("auto_exposure_min_brightness"), s.get_editor_property("auto_exposure_max_brightness"), s.get_editor_property("color_contrast"), [str(b.get_editor_property("object")) for b in s.get_editor_property("weighted_blendables").get_editor_property("array")])
    say("dome", [a.static_mesh_component.get_material(0).get_name() for a in sub.get_all_level_actors() if a.get_actor_label() == "SKIRT_Sky"])
    say("fires", [round(c.get_editor_property("intensity"), 1) for _a, c in fires()])
    say("omen", [(a.get_actor_label(), a.point_light_component.get_editor_property("intensity"), a.point_light_component.get_editor_property("cast_shadows")) for a in sub.get_all_level_actors() if a.get_actor_label().startswith("PAR_ATMO_Omen_")])
    say("actors", len(sub.get_all_level_actors()), "PAR_ATMO", sum(a.get_actor_label().startswith("PAR_ATMO_") for a in sub.get_all_level_actors()))


def faults():
    """What differs from the plan on the open map (empty = all of B is there)."""
    bad = []

    def same(name, got, want):
        if not all(abs(g - w) <= 0.01 for g, w in zip(got, want)): bad.append((name, got, want))

    def linear(light):
        q = light.get_editor_property("light_color")
        return q.r / 255.0, q.g / 255.0, q.b / 255.0

    def srgb(q): return [12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055 for v in q]

    actor = one(U.DirectionalLight)
    c, r = actor.light_component, actor.get_actor_rotation()
    same("sun", (r.pitch, r.yaw, c.get_editor_property("intensity"), c.get_editor_property("light_source_angle"), c.get_editor_property("light_function_fade_distance")), (B["sun"]["pitch"], B["sun"]["yaw"], B["sun"]["intensity"], B["sun"]["angle"], 60000.0))
    same("sun colour", linear(c), srgb(B["sun"]["color"]))
    if c.get_editor_property("light_function_material") != mi("Clouds"): bad.append("clouds")
    c = one(U.SkyLight).light_component
    same("sky light", (c.get_editor_property("intensity"),) + linear(c), [B["sky_light"]["intensity"]] + srgb(B["sky_light"]["color"]))
    s, p = one(U.PostProcessVolume).get_editor_property("settings"), B["pp"]
    same("post", [s.get_editor_property(k) for k in ("white_temp", "auto_exposure_min_brightness", "auto_exposure_max_brightness", "vignette_intensity")] + [s.get_editor_property("color_saturation").x, s.get_editor_property("color_contrast").x],
         [p["white_temp"], p["exposure"][0], p["exposure"][1], p["vignette"], p["saturation"], p["contrast"]])
    if not live(): bad.append("haze")
    if [a.static_mesh_component.get_material(0) for a in sub.get_all_level_actors() if a.get_actor_label() == "SKIRT_Sky"] != [mi("Sky")]: bad.append("sky dome")
    if not fires() or any("LightDusk" not in [str(t) for t in a.tags] for a, _c in fires()): bad.append("fires")
    omen = {a.get_actor_label(): a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("PAR_ATMO_Omen_")}
    if sorted(omen) != sorted("PAR_ATMO_Omen_" + n for n in OMEN): bad.append(("shaft lights", sorted(omen)))
    for n, at in zip(OMEN, plan.OMEN_PLACES):
        a = omen.get("PAR_ATMO_Omen_" + n)
        if a:
            q, c = a.get_actor_location(), a.point_light_component
            same(n, (q.x, q.y, q.z, c.get_editor_property("intensity"), c.get_editor_property("attenuation_radius"), float(c.get_editor_property("cast_shadows"))), (*at, B["omen_lights"]["intensity"], B["omen_lights"]["radius"], 0.0))
    return bad


def live():
    """Does the open map carry the light of B?"""
    s = one(U.PostProcessVolume).get_editor_property("settings")
    return mi("Haze") in [b.get_editor_property("object") for b in s.get_editor_property("weighted_blendables").get_editor_property("array")]


def colours(save=False):
    """The four smoke and fog colours of B, always counted from today's values, so it can run again."""
    today = dict(RuinSmokeColor=(0.210, 0.198, 0.180), FireSmokeColor=(0.013, 0.012, 0.011), GroundFogColor=(0.180, 0.176, 0.166), GroundFogColorLow=(0.188, 0.185, 0.178))
    ruin, fire, ground = B["mpc"]
    k = dict(RuinSmokeColor=ruin, FireSmokeColor=fire, GroundFogColor=ground, GroundFogColorLow=ground)
    mpc = U.load_asset(F + "MPC_ParisAtmosphere")
    rows = mpc.get_editor_property("vector_parameters")
    for i in range(len(rows)):
        row = rows[i]
        name = str(row.get_editor_property("parameter_name"))
        if name not in today:
            continue
        old = row.get_editor_property("default_value")
        new = [v * k[name] * w for v, w in zip(today.pop(name), plan.VIOLET)]
        say("colour", name, [round(v, 4) for v in (old.r, old.g, old.b)], "->", [round(v, 4) for v in new])
        row.set_editor_property("default_value", U.LinearColor(*new, old.a))
        rows[i] = row
    assert not today, today
    if save:
        mpc.set_editor_property("vector_parameters", rows)
        say("colours saved", U.EditorAssetLibrary.save_loaded_asset(mpc, False))


if __name__ == "__main__" and len(sys.argv) > 1 and sys.argv[1] in ("colours", "colours_try"):
    colours(sys.argv[1] == "colours")
    say("DONE")
elif __name__ == "__main__" and len(sys.argv) > 1:
    assert sys.argv[1].startswith("TMP_"), "only private copies here"
    levels = U.get_editor_subsystem(U.LevelEditorSubsystem)
    assert levels.load_level(MAPS + sys.argv[1])
    say("before"); read()
    apply()
    say("saved", levels.save_current_level())
    levels.load_level("/Engine/Maps/Templates/Template_Default")
    assert levels.load_level(MAPS + sys.argv[1])
    say("read back"); read(); say("faults", faults())
    say("DONE")
