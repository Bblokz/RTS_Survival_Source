"""Assets of the Paris fires and smoke, under /Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere (Docs/Environment/ParisAtmosphere.md).
    bash run_cmdlet.sh <this file> build            everything            ... build "only=systems"   one of: knobs, materials, systems, sound, blueprint, fog, fogmat; alone: fogtry, fogtryshape, smoketry
Uses the recipe helpers of the Berlin atmosphere (atmosphere_build.py) with every output path pointed at the Paris folder; no Berlin asset is written.

  MPC_ParisAtmosphere            the knobs: RuinSmoke, FireSmoke (1 = as built, 0 = off) and their colours
  M_ParisAtmo_Smoulder / _Column / _Spark  soft unlit sprites, lighter on the side of the Paris sun; Berlin's versions read a colour mask of Berlin's map
  NS_ParisAtmo_Flames            the project's flame alone, gone at once when stopped (one window, a roof edge, a beam heap: by scale)
  NS_ParisAtmo_Column_Big / _Mid / _Thin   the dark leaning smoke of a burning house;  _Big and _Mid also throw sparks
  NS_ParisAtmo_Smoulder_Wisp / _Shell / _Heavy   smoke round the ruins
  M_ParisAtmo_Fog + MI_.._Low/_High, SM_ParisAtmo_Fog_Low/_High   the drifting ground fog: two cloths over the ground (shape: atmo_fog_gen.py, run it first)
  BP_PAR_ATMO_Fire               a fire's flames, shadowless flickering light and sound (a copy of the living package's barrel without the barrel)
Reused unchanged: the flame light functions MI_LF_BerlinAtmo_Flame_0..5, NET_BerlinAtmosphere (pauses beyond 150 m), S_BerlinSpot_BusFire."""
import math
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/atmosphere")
import atmosphere_build as ab      # noqa: E402

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere"
BERLIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"
BARREL = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/BP_PAR_LIV_FireBarrel"
BERLIN_SPARK = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/M_BerlinSnd_Glow"
SPARK = HOME + "/M_ParisAtmo_Spark"
FLAME = "/Game/RTS_Survival/SpecialEffects/Dependencies/M5VFXVOL2/Materials/Fire_Inst/MI_RTS_BigFire2_DitherAA"
WIND_YAW = 35.0                   # the project's WindYawDegrees; the flags of the living package stream the same way
SUN = (0.4145, 0.7180, 0.5592)    # towards the sun: the map's sun has yaw -120, pitch -34

ab.FOLDER = HOME
ab.MPC = HOME + "/MPC_ParisAtmosphere"
ab.RECIPE_FILE = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/recipe.json"
ab.WIND = (math.cos(math.radians(WIND_YAW)), math.sin(math.radians(WIND_YAW)))
ab.KNOB_SCALARS = [("RuinSmoke", 1.0), ("FireSmoke", 1.0), ("GroundFog", 1.0)]
ab.KNOB_COLOURS = [("RuinSmokeColor", (0.210, 0.198, 0.180, 1.0)), ("FireSmokeColor", (0.013, 0.012, 0.011, 1.0)),
                   ("GroundFogColor", (0.180, 0.176, 0.166, 1.0)), ("GroundFogColorLow", (0.188, 0.185, 0.178, 1.0)),      # Low: the lowest effect setting, where the ground is drawn brighter
                   ("NestFogColor", (0.97, 0.92, 0.99, 1.0))]                    # a tint, times the fog colour: only a hint of violet


def log(*a):
    unreal.log_warning("PARATMO " + " ".join(str(x) for x in a))


def build_knobs():
    path = ab.MPC
    collection = unreal.load_asset(path) if ab.ASSETS.does_asset_exist(path) else ab.TOOLS.create_asset(
        "MPC_ParisAtmosphere", HOME, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    if not collection.get_editor_property("scalar_parameters"):
        ab.save(collection)
    for kind, wanted in (("scalar_parameters", ab.KNOB_SCALARS), ("vector_parameters", ab.KNOB_COLOURS)):      # knobs that are no longer used
        now = list(collection.get_editor_property(kind))
        keep = [q for q in now if str(q.get_editor_property("parameter_name")) in dict(wanted)]
        if len(keep) != len(now):
            collection.set_editor_property(kind, keep)
    return ab.build_collection("reset" in sys.argv)


def sprite_material(name, collection, knob_name, colour_name, fade_distance, camera_fade, shade=(0.62, 1.30)):
    """Berlin's puff sprite plus sunlight: each puff is a soft ball, brighter towards the sun, darker away from it."""
    m = ab.fresh_material(name)
    for key, value in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT), ("two_sided", True),
                       ("used_with_niagara_sprites", True), ("use_translucency_vertex_fog", False),
                       # drawn before the fog of war's post process; the default pass comes after it and shone through unexplored ground
                       ("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)):
        m.set_editor_property(key, value)
    puff = ab.node(m, "ParticleSubUV", -1300, 0, texture=unreal.load_asset(ab.PUFFS), blend=False, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    particle = ab.node(m, "ParticleColor", -1300, 300)
    code = """
float3 D = (P - C) / max(R, 1.0);
float Lit = saturate(0.5 + 0.62 * dot(D, float3(%.4f, %.4f, %.4f)));
return K * Tint * lerp(%.3f, %.3f, Lit) * lerp(1.0, 0.74, Billow);""" % (SUN + shade)
    c = ab.custom(m, -700, 100, code, ["P", "C", "R", "K", "Tint", "Billow"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "smoke puff in the Paris sun")
    ab.link(ab.node(m, "WorldPosition", -1300, 500), "", c, "P")
    ab.link(ab.node(m, "ParticlePositionWS", -1300, 600), "", c, "C")
    ab.link(ab.node(m, "ParticleRadius", -1300, 700), "", c, "R")
    ab.link(ab.knob_colour(m, collection, colour_name, -1300, 800), "", c, "K")
    ab.link(particle, "RGB", c, "Tint")
    ab.link(puff, "G", c, "Billow")
    alpha = ab.node(m, "Multiply", -900, 350)
    ab.link(puff, "R", alpha, "A")
    ab.link(particle, "A", alpha, "B")
    scaled = ab.node(m, "Multiply", -700, 350)
    ab.link(alpha, "", scaled, "A")
    ab.link(ab.knob(m, collection, knob_name, -900, 480), "", scaled, "B")
    near = ab.node(m, "Subtract", -700, 600, const_b=camera_fade[0])
    ab.link(ab.node(m, "PixelDepth", -900, 600), "", near, "A")
    ramp = ab.node(m, "Divide", -550, 600, const_b=camera_fade[1] - camera_fade[0])
    ab.link(near, "", ramp, "A")
    clamp = ab.node(m, "Saturate", -400, 600)
    ab.link(ramp, "", clamp, "")
    faded = ab.node(m, "Multiply", -400, 400)
    ab.link(scaled, "", faded, "A")
    ab.link(clamp, "", faded, "B")
    sat = ab.node(m, "Saturate", -250, 400)
    ab.link(faded, "", sat, "")
    ab.out(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ab.out(ab.depth_fade(m, -50, 400, sat, fade_distance), "", unreal.MaterialProperty.MP_OPACITY)
    ab.MEL.recompile_material(m)
    ab.save(m)


def build_materials(collection):
    sprite_material("M_ParisAtmo_Smoulder", collection, "RuinSmoke", "RuinSmokeColor", 140.0, (600.0, 2000.0))
    sprite_material("M_ParisAtmo_Column", collection, "FireSmoke", "FireSmokeColor", 150.0, (500.0, 1500.0), (0.60, 1.90))
    if not ab.ASSETS.does_asset_exist(SPARK):
        ab.ASSETS.duplicate_asset(BERLIN_SPARK, SPARK)
    spark = unreal.load_asset(SPARK)
    log("Berlin's spark: pass", spark.get_editor_property("translucency_pass"), "blend", spark.get_editor_property("blend_mode"))
    spark.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    ab.MEL.recompile_material(spark)
    ab.save(spark)
    fow = unreal.load_asset("/Game/RTS_Survival/Blueprints/FowSystem/Materials/PostProcess/MPP_FogOfWar_01")
    log("fog of war material runs at", fow.get_editor_property("blendable_location"))


def rising(name, material, rate, lifetime, size, rise, lean, alpha, grow, box, glow=0.0, centre=30.0, sooty=False, torn=None):
    """Smoke that rises, slows down, leans with the wind and widens.  glow: the first moment is lit by the fire under it.
    torn: (width of the source along x, along y), its own alpha curve: thin puffs of very different size, so that the outline breaks up and the middle stays open."""
    drag, (wx, wy) = 0.2, ab.WIND
    end = lifetime[1]
    far = lean[1] / drag * (end - (1.0 - math.exp(-drag * end)) / drag) + 300.0
    top = rise[1] / drag + 400.0
    wide = box + size[1] * grow * 0.6
    one = [(0, 1), (1, 1)]
    colours = ([(0, 1 + 9 * glow), (0.05, 1 + 1.6 * glow), (0.12, 1.0), (1, 1.0)], [(0, 1 + 2.6 * glow), (0.05, 1 + 0.4 * glow), (0.12, 1.0), (1, 1.0)], one) if glow else None
    if sooty:                                  # as grey as the ground fog from the start: every darker start was a ball at the lowest settings
        tone = [(0, 0.90), (0.3, 0.94), (1, 1.05)]
        colours = (tone, tone, tone)
    if torn:
        (long, short), fade = torn
    return ab.layer(name, material, rate=rate, lifetime=lifetime, size=size, color_low=(0.94, 0.94, 0.94, 1.0), color_high=(1.0, 1.0, 1.0, 1.0),
                    velocity=ab.v3range((-20.0, -20.0, rise[0]), (20.0, 20.0, rise[1])), box=(long, short, 40.0) if torn else (box, box, 40.0), centre_z=centre,
                    alpha_curve=fade if torn else [(0, 0.0), (0.12, alpha * 0.36), (0.3, alpha * 0.70), (0.7, alpha * 0.30), (1, 0.0)] if sooty else [(0, 0.0), (0.06, alpha), (0.35, alpha * 0.62), (0.7, alpha * 0.24), (1, 0.0)],
                    size_curve=[(0, 1.0), (0.3, 1.0 + (grow - 1.0) * 0.5), (1, grow)],
                    bounds=((-wide - 300.0, -wide - 300.0, -150.0), (wide + wx * far, wide + wy * far, top)),
                    drag=drag, acceleration=((wx * lean[0], wy * lean[0], 0.0), (wx * lean[1], wy * lean[1], 0.0)), rotation_rate=(-8, 8), colour_curves=colours)


def sparks(rate):
    """A few embers that fly up out of the fire and go with the wind."""
    wx, wy = ab.WIND
    e = ab.layer("Sparks", SPARK, rate=rate, lifetime=(1.4, 3.2), size=(7, 14), color_low=(6.0, 1.7, 0.30, 1.0), color_high=(9.0, 3.0, 0.60, 1.0),
                 velocity=ab.v3range((-70.0, -70.0, 220.0), (110.0, 110.0, 520.0)), box=(130.0, 130.0, 60.0), centre_z=40.0,
                 alpha_curve=[(0, 0.0), (0.05, 1.0), (0.7, 0.8), (1, 0.0)], size_curve=[(0, 1.0), (1, 0.5)],
                 bounds=((-600.0, -600.0, -100.0), (1400.0, 1200.0, 1500.0)), drag=0.5,
                 acceleration=((wx * 60.0, wy * 60.0, 0.0), (wx * 190.0, wy * 190.0, 60.0)), rotation_rate=(0, 0))
    e["renderer"]["SubImageSize"] = "(X=1,Y=1)"
    e["modules"]["SubUVAnimation"] = {"bModuleEnabled": "False"}
    return ends_at_once(e)


def ends_at_once(e):
    """Stopped = gone.  URTSHostBoundSpotSubsystem stops the effects of a dead house; by default living particles burn on, for flames 3 to 5 s in the empty air."""
    e["emitter_properties"]["EmitterState"] = e["emitter_properties"]["EmitterState"].replace("(LoopBehavior", "(InactiveResponse=Kill,LoopBehavior")
    return e


def flames():
    """The flame of the project's N_RTS_Fire05_DitherAA (same material, sizes, colours, film speed), as an emitter that can end at once.  Its own numbers: width 15-20 x 6-7,
    height 8-12 x 6-8 x 1.2-3.1 (its scale by speed), 3 a second, life 3-5 s, in a ring of 1 m."""
    e = ab.layer("Flames", FLAME, rate=3.0, lifetime=(3.0, 5.0), size=(1, 1), color_low=(1, 1, 1, 1), color_high=(1, 1, 1, 1),
                 velocity=ab.v3range((-10.0, -10.0, 1.0), (10.0, 10.0, 5.0)), box=(1.0, 1.0, 1.0), centre_z=0.0,
                 alpha_curve=[(0, 0.0), (0.5, 1.0), (0.8, 1.0), (1, 0.0)], size_curve=[(0, 1.0), (1, 1.0)], bounds=((-320.0, -320.0, -60.0), (320.0, 320.0, 460.0)),
                 colour_curves=([(0, 10.0), (1, 10.0)], [(0, 2.0), (1, 5.0)], [(0, 1.0), (1, 2.0)]))
    m = e["modules"]
    m["InitializeParticle"]["SpriteSizeDistribution"] = "(Mode=NonUniformRange,ChannelConstantsAndRanges=(17,11,22,32),Min=(X=17,Y=11),Max=(X=22,Y=32))"
    m["InitializeParticle"]["SpriteRotationDistribution"] = ab.frange(0)
    m["ShapeLocation"] = {"ShapePrimitive": "Cylinder", "CylinderHeight": "0", "CylinderRadius": "100"}
    m["Drag"] = {"bModuleEnabled": "False"}
    m["SpriteRotationRate"] = {"bModuleEnabled": "False"}
    m["ScaleSpriteSize"]["ScaleDistribution"] = "(Mode=NonUniformCurve,ChannelCurves=(%s,%s))" % (ab.curve([(0, 6.0), (1, 7.0)]), ab.curve([(0, 6.0), (1, 8.0)]))
    m["SubUVAnimation"] = {"bModuleEnabled": "True", "NumFrames": "64", "AnimationMode": "InfiniteLoop", "LoopsPerSecond": "0.46875"}
    m["SpriteFacingAndAlignment"] = {"bModuleEnabled": "True", "bSpriteFacingEnabled": "False", "bSpriteAlignmentEnabled": "True", "SpriteAlignment": "(X=0,Y=0,Z=1)"}
    e["renderer"].update(SubImageSize="(X=8,Y=8)", Alignment="CustomAlignment", FacingMode="FaceCameraPosition", PivotInUVSpace="(X=0.5,Y=1.0)")
    return ends_at_once(e)


def recipe():
    smoulder, column = (HOME + "/M_ParisAtmo_" + n for n in ("Smoulder", "Column"))
    base = ab.FOUNTAIN.split(".")[0]

    def system(name, *layers):
        return {"target": HOME + "/NS_ParisAtmo_" + name, "base": base, "disable": ["Fountain"], "stateless": list(layers)}
    return [
        system("Flames", flames()),
        system("Column_Big", rising("Column", column, 4.6, (5.5, 8), (200, 310), (230, 330), (42, 58), 2.3, 3.0, 170, 0.42), sparks(12.0)),
        system("Column_Mid", rising("Column", column, 3.4, (7, 9.5), (145, 225), (160, 230), (38, 54), 2.4, 3.4, 90, 0.42), sparks(6.0)),
        system("Column_Thin", rising("Column", column, 2.2, (6, 8.5), (90, 150), (110, 170), (36, 50), 2.2, 3.4, 60, 0.3)),
        system("Smoulder_Wisp", rising("Smoke", smoulder, 1.8, (8, 11), (210, 320), (100, 150), (24, 34), 4.4, 3.3, 150, sooty=True)),
        system("Smoulder_Shell", rising("Smoke", smoulder, 2.2, (9, 13), (290, 430), (140, 210), (28, 40), 4.0, 3.5, 250, sooty=True)),
        system("Smoulder_Heavy", rising("Smoke", smoulder, 2.8, (10, 14), (340, 490), (180, 260), (32, 46), 3.0, 3.6, 320, sooty=True)),
    ]


def torn_smoke():
    """The coordinator's wish of 25 Dec: no round white balls.  Numbers chosen with atmo_smoke_sim.py; the plume reaches 1.15 times as far and is two thirds as wide."""
    smoulder = HOME + "/M_ParisAtmo_Smoulder"
    shell = rising("Smoke", smoulder, 2.0, (7, 11), (150, 340), (80, 170), (40, 60), 1.4, 2.9, 320, sooty=True, torn=((320, 160), [(0, 0.0), (0.1, 0.9), (0.3, 1.4), (0.65, 0.6), (1, 0.0)]))
    # these two: few wide puffs over a wide source, so gaps open between them.  Picture turn 3 had more and thicker ones (peak 2.0 and 2.5): fine from far, but a squad inside was gone
    heavy = rising("Smoke", smoulder, 1.7, (9, 13), (220, 600), (120, 250), (40, 60), 1.3, 2.7, 1050, sooty=True, torn=((1050, 600), [(0, 0.0), (0.1, 0.91), (0.3, 1.3), (0.65, 0.65), (1, 0.0)]))
    wisp = rising("Smoke", smoulder, 1.4, (7, 10), (160, 380), (85, 145), (28, 42), 1.1, 3.1, 340, sooty=True, torn=((340, 200), [(0, 0.0), (0.1, 0.77), (0.3, 1.1), (0.65, 0.55), (1, 0.0)]))
    new = {"Smoulder_Shell": shell, "Smoulder_Heavy": heavy}
    return dict(new, Smoulder_Wisp=wisp) if TORN_WISP else new


TORN_WISP = True                           # wished by the coordinator, mild


def build_systems(trial=False):
    import json
    only = [a[8:].split(",") for a in sys.argv if a.startswith("systems=")]
    systems = [s for s in recipe() if not only or s["target"].rsplit("_", 1)[1] in only[0] or s["target"].split("NS_ParisAtmo_")[1] in only[0]]
    new = torn_smoke()
    if trial:
        ab.RECIPE_FILE = ab.RECIPE_FILE.replace("recipe.json", "recipe_try.json")
        systems = [s for s in systems if s["target"].split("NS_ParisAtmo_")[1] in new]
    if trial or GOLIVE:
        for s in systems:
            if s["target"].split("NS_ParisAtmo_")[1] in new:
                s["stateless"] = [new[s["target"].split("NS_ParisAtmo_")[1]]]
                s["target"] = s["target"].replace("NS_ParisAtmo", "TMP_NS_ParisAtmo") if trial else s["target"]
    with open(ab.RECIPE_FILE, "w") as handle:
        json.dump({"systems": systems}, handle, indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + ab.RECIPE_FILE)
    effect_type = unreal.load_asset(BERLIN + "NET_BerlinAtmosphere")
    for s in systems:
        system = unreal.load_asset(s["target"])
        if system is None:
            raise RuntimeError("not built " + s["target"])
        system.set_editor_property("effect_type", effect_type)
        if "Flames" not in s["target"]:             # far smoke is paused; without this it would grow from nothing when a camera jumps to it
            system.set_editor_property("warmup_time", 12.0)
            system.set_editor_property("warmup_tick_delta", 0.1)
            log("warm-up", s["target"].rsplit("/", 1)[1], system.get_editor_property("warmup_time"), system.get_editor_property("warmup_tick_count"))
        ab.save(system)


def templates(path):
    sds, lib, result = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary, {}
    blueprint = unreal.load_asset(path)
    for h in sds.k2_gather_subobject_data_for_blueprint(blueprint):
        data = lib.get_data(h)
        obj = lib.get_object_for_blueprint(data, blueprint)
        if obj is not None:
            result[str(lib.get_variable_name(data))] = obj
    return result


def build_blueprint():
    path = HOME + "/BP_PAR_ATMO_Fire"
    if not ab.ASSETS.does_asset_exist(path):
        ab.ASSETS.duplicate_asset(BARREL, path)
    t = templates(path)
    log("parts", {k: v.get_class().get_name() for k, v in t.items()})
    t["Mesh"].set_editor_property("static_mesh", None)
    t["Mesh"].set_editor_property("visible", False)
    t["Mesh"].set_editor_property("cast_shadow", False)
    t["Mesh"].set_editor_property("can_ever_affect_navigation", False)
    t["Mesh"].set_collision_profile_name("NoCollision")
    fire, light, sound = t["Fire"], t["FireLight"], t["Sound"]
    fire.set_editor_property("asset", unreal.load_asset(HOME + "/NS_ParisAtmo_Flames"))
    fire.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
    fire.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
    fire.set_editor_property("ld_max_draw_distance", 15000.0)
    # low shadow quality halves the light distance (r.LightMaxDrawDistanceScale 0.5): 300 m here is 150 m there
    for k, v in (("max_draw_distance", 30000.0), ("max_distance_fade_range", 3000.0), ("light_falloff_exponent", 2.4), ("relative_location", unreal.Vector(0, 0, 120))):
        light.set_editor_property(k, v)
    sound.set_editor_property("relative_location", unreal.Vector(0, 0, 50))
    log("sound", sound.get_editor_property("sound").get_name(), "attenuation", sound.get_editor_property("attenuation_settings").get_name(),
        "voices", [(c.get_name(), c.get_editor_property("concurrency").get_editor_property("max_count")) for c in sound.get_editor_property("concurrency_set")])
    unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path))
    ab.save(unreal.load_asset(path))


def build_sound_settings():
    """At most 3 fires sound at once (the farthest stops first); full and silent distance from the ground ear, cm.  Big fires use Berlin's Att_BerlinSpot (30 / 70 m)."""
    living = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/Sounds/"
    for source, name, near, fade in (("Att_ParisLiving_Large", "Att_ParisAtmo_Fire", 1800.0, 3200.0), ("Att_ParisLiving", "Att_ParisAtmo_FireSmall", 1000.0, 2400.0)):
        path = HOME + "/" + name
        if not ab.ASSETS.does_asset_exist(path):
            ab.ASSETS.duplicate_asset(living + source, path)
        a = unreal.load_asset(path)
        settings = a.get_editor_property("attenuation")
        settings.set_editor_property("attenuation_shape_extents", unreal.Vector(near, 0, 0))
        settings.set_editor_property("falloff_distance", fade)
        a.set_editor_property("attenuation", settings)
        ab.save(a)
    path = HOME + "/SC_ParisAtmo_Fire"
    if not ab.ASSETS.does_asset_exist(path):
        ab.ASSETS.duplicate_asset(living + "SC_ParisLiving_Fire", path)
    c = unreal.load_asset(path)
    rules = c.get_editor_property("concurrency")
    rules.set_editor_property("max_count", 3)
    c.set_editor_property("concurrency", rules)
    ab.save(c)
    log("sound settings", rules.get_editor_property("max_count"), rules.get_editor_property("resolution_rule"))


# ---- ground fog ------------------------------------------------------------------------------------------------------------
# The noise and the drift are those of M_WB_LocalFog and Berlin's sheet (their code is read, the assets are not used); the place of the fog comes from the mesh.
FOG_CODE = """
%s
FFogNoise N;
float2 Across = float2(-WindDir.y, WindDir.x);
float Lift = 1.2 + 1.4 * Sheet;                              // each cloth has its own clouds and speed
float2 G1 = P.xy - T * Speed * (1.0 + 0.2 * Lift) * WindDir;
float2 G2 = P.xy - T * Speed * 1.7 * WindDir;
float Bank = N.Soft2(float2(dot(G1, WindDir), dot(G1, Across) * 1.5) / 4200.0 + Lift * 7.3);
float Wisp = N.Soft2(float2(dot(G2, WindDir), dot(G2, Across) * 1.9) / 1430.0 + Lift * 3.1 + 31.7);
float Body = Bank * 0.72 + Wisp * 0.28;
float Thick = saturate(Place.x + (Wisp - 0.5) * 1.4 * Place.x * (1.0 - Place.x));   // wisps fray the edges
float Bed = smoothstep(0.0, -200.0, P.z - 170.0 * Sheet);     // 1 in the river bed
float Court = (1.0 - Bed) * smoothstep(0.40, 0.75, Place.x) * Place.y;               // 1 between the ruins; 0 in the bed, on open squares and in the violet rings (Place.y = 1 - violet)
float Low = lerp(0.47, 0.30, Thick) + CourtOpen * Court;      // where it lies thick the clouds nearly close; CourtOpen tears holes into them
float Dense = lerp(Thick, min(Thick, CourtMost), Court);
return smoothstep(Low, Low + 0.30, Body) * lerp(0.6, 1.0, Wisp) * smoothstep(0.0, 0.85, Dense) * SheetOpacity * lerp(City, 1.0, Bed);"""
FOG_SPEED, FOG_OPACITY, FOG_FADE = 130.0, {"Low": 0.50, "High": 0.46}, 480.0
FOG_CITY = {"Default": 0.58, "Low": 0.52}       # share of the river bed's density everywhere else (Low: the lowest settings): units in a court must read as well as in the bed

# The courts between the ruins: (how far the clouds are torn open, the most thickness that counts).  (0, 1) = as on the map since round 6: an even sheet between the walls.
GOLIVE = True                                # since round 8 (25 Dec): the open fog and the torn smoke are what the map has.  False = the even sheet and round smoke of round 6
FOG_COURT = (0.14, 0.55) if GOLIVE else (0.0, 1.0)
FOG_COURT_TRY = {"Mild": (0.10, 0.70), "Open": (0.14, 0.55)}      # only=fogtry: TMP_ copies for pictures side by side; the real material is not touched


def fog_material(collection, name="M_ParisAtmo_Fog", versions=None):
    versions = versions or {"": FOG_COURT}
    source = open("D:/UE5Projects/RTS_Survival/Source/Tools/WorldBuilder/wb_fog_material.py").read()
    noise = source[source.index("struct FFogNoise"):source.index("FFogNoise N;")]
    m = ab.fresh_material(name)
    for key, value in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT), ("two_sided", True),
                       ("use_translucency_vertex_fog", False), ("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)):      # under the fog of war
        m.set_editor_property(key, value)
    place = ab.node(m, "TextureCoordinate", -1300, 200)
    c = ab.custom(m, -700, 100, FOG_CODE % noise, ["P", "T", "Place", "Sheet", "SheetOpacity", "WindDir", "Speed", "City", "CourtOpen", "CourtMost"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, "drifting ground fog")
    ab.link(ab.node(m, "WorldPosition", -1300, 0), "", c, "P")
    ab.link(ab.node(m, "Time", -1300, 100), "", c, "T")
    ab.link(place, "", c, "Place")
    ab.link(ab.node(m, "ScalarParameter", -1300, 300, parameter_name="Sheet", default_value=0.0), "", c, "Sheet")
    ab.link(ab.node(m, "ScalarParameter", -1300, 400, parameter_name="SheetOpacity", default_value=0.46), "", c, "SheetOpacity")
    ab.link(ab.node(m, "Constant2Vector", -1300, 500, r=ab.WIND[0], g=ab.WIND[1]), "", c, "WindDir")
    ab.link(ab.node(m, "ScalarParameter", -1300, 600, parameter_name="Speed", default_value=FOG_SPEED), "", c, "Speed")
    city = ab.node(m, "QualitySwitch", -1100, 700)
    for k, pin in enumerate(("Default", "Low")):
        ab.link(ab.node(m, "Constant", -1300, 700 + 80 * k, r=FOG_CITY[pin]), "", city, pin)
    ab.link(city, "", c, "City")
    for k, pin in enumerate(("CourtOpen", "CourtMost")):
        ab.link(ab.node(m, "ScalarParameter", -1300, 900 + 80 * k, parameter_name=pin, default_value=FOG_COURT[k]), "", c, pin)
    violet = ab.node(m, "ComponentMask", -1000, 800, r=False, g=True, b=False, a=False)
    ab.link(place, "", violet, "")
    share = ab.node(m, "OneMinus", -850, 800)                # the fbx import turns V over
    ab.link(violet, "", share, "")
    # without shadows and with full light the ground is pale at the lowest settings; the same fog looked lit from inside beside the dark shadows of the normal ones
    base = ab.node(m, "QualitySwitch", -750, 900)
    fine, low = ab.knob_colour(m, collection, "GroundFogColor", -1000, 900), ab.knob_colour(m, collection, "GroundFogColorLow", -1000, 1000)
    ab.link(fine, "", base, "Default")
    ab.link(low, "", base, "Low")
    tint = ab.node(m, "LinearInterpolate", -650, 1100, const_a=1.0)
    ab.link(ab.knob_colour(m, collection, "NestFogColor", -1000, 1100), "", tint, "B")
    ab.link(share, "", tint, "Alpha")
    colour = ab.node(m, "Multiply", -500, 900)
    ab.link(base, "", colour, "A")
    ab.link(tint, "", colour, "B")
    scaled = ab.node(m, "Multiply", -400, 200)
    ab.link(c, "", scaled, "A")
    ab.link(ab.knob(m, collection, "GroundFog", -700, 400), "", scaled, "B")
    ab.out(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ab.out(ab.depth_fade(m, -150, 200, scaled, FOG_FADE), "", unreal.MaterialProperty.MP_OPACITY)
    ab.MEL.recompile_material(m)
    ab.save(m)
    for tail, court in versions.items():
        for level, sheet in (("Low", 0.0), ("High", 1.0)):
            short = name.replace("M_ParisAtmo", "MI_ParisAtmo") + tail + "_" + level
            path = HOME + "/" + short
            mi = unreal.load_asset(path) if ab.ASSETS.does_asset_exist(path) else ab.TOOLS.create_asset(short, HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            ab.MEL.set_material_instance_parent(mi, m)
            for key, value in (("Sheet", sheet), ("SheetOpacity", FOG_OPACITY[level]), ("CourtOpen", court[0]), ("CourtMost", court[1])):
                ab.MEL.set_material_instance_scalar_parameter_value(mi, key, value)
            ab.MEL.update_material_instance(mi)
            ab.save(mi)
            log("fog instance", short, {q: round(ab.MEL.get_material_instance_scalar_parameter_value(mi, q), 3) for q in ("Sheet", "SheetOpacity", "CourtOpen", "CourtMost")})


def fog_mesh(level):
    """Imports a cloth.  Which way round Blender's fbx arrives depends on both programs, so the file that puts nine known points right is searched."""
    for way in "abcd":
        worst = import_fog(level, way)
        if worst[0] < 2.0 and max(worst[1:]) < 0.01:
            return
    raise RuntimeError("the imported fog mesh is not the planned one")


def import_fog(level, way):
    import json
    trial = STEPS == ["fogtryshape"]
    name, folder = "SM_ParisAtmo_Fog_" + level, "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/%s/" % ("fog_try" if trial else "fog")
    want = json.load(open(folder + "fog.json"))[level]
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        d.set_editor_property(k, v)
    task = unreal.AssetImportTask()
    task.filename = folder + name + "_" + way + ".fbx"
    name = "TMP_" + name if trial else name
    task.destination_path, task.destination_name = HOME, name
    task.automated, task.replace_existing, task.save, task.options = True, True, False, ui
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        ab.TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(HOME + "/" + name)
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", nanite)
    mesh.set_material(0, unreal.load_asset(HOME + "/MI_ParisAtmo_Fog_" + level))
    body = mesh.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)      # there is no simple shape: nothing to hit
    ab.save(mesh)
    # the import against the plan: place, thickness and violet of nine points
    verts, tris, _n, uvs, _t = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, 0)
    worst = [0.0, 0.0, 0.0]
    for x, y, z, thick, violet in want["sample"]:
        k = min(range(len(verts)), key=lambda q: abs(verts[q].x - x) + abs(verts[q].y - y) + abs(verts[q].z - z))
        off = (abs(verts[k].x - x) + abs(verts[k].y - y) + abs(verts[k].z - z), abs(uvs[k].x - thick), abs(1.0 - uvs[k].y - violet))
        worst = [max(a, b) for a, b in zip(worst, off)]
    box = mesh.get_bounding_box()
    log("fog mesh", name, "file", way, "points", len(verts), "triangles", len(tris) // 3, "box", [round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)],
        "largest error: place cm %.2f, thickness %.4f, violet %.4f" % tuple(worst))
    return worst


STEPS = [a[5:].split(",") for a in sys.argv if a.startswith("only=")]
STEPS = STEPS[0] if STEPS else ["knobs", "materials", "systems", "sound", "blueprint", "fog"]
assert ab.FOLDER == HOME and "/Paris/" in ab.MPC
if STEPS == ["fogtry"]:                   # new TMP_ assets only; nothing that the map uses is written
    fog_material(unreal.load_asset(ab.MPC), "TMP_M_ParisAtmo_Fog", FOG_COURT_TRY)
    log("DONE", STEPS)
    sys.exit(0)
if STEPS == ["fogtryshape"]:              # the shape from atmo_fog_gen.py try -> TMP_SM_ParisAtmo_Fog_*; the meshes of the map stay
    for cloth in ("Low", "High"):
        fog_mesh(cloth)
    log("DONE", STEPS)
    sys.exit(0)
if STEPS == ["smoketry"]:                 # the torn plumes as TMP_NS_ parts; the parts of the map stay
    build_systems(True)
    log("DONE", STEPS)
    sys.exit(0)
mpc = build_knobs()
if "materials" in STEPS:
    build_materials(mpc)
if "systems" in STEPS:
    build_systems()
if "sound" in STEPS:
    build_sound_settings()
if "blueprint" in STEPS:
    build_blueprint()
if "fog" in STEPS or "fogmat" in STEPS:   # fogmat: the look alone, the meshes stay
    fog_material(mpc)
if "fog" in STEPS:
    for cloth in ("Low", "High"):
        fog_mesh(cloth)
log("DONE", STEPS)
for stale in ("NS_ParisAtmo_Bank", "M_ParisAtmo_Bank"):          # low banks looked like any other smoke and were left out
    if ab.ASSETS.does_asset_exist(HOME + "/" + stale):
        log("removed", stale, ab.ASSETS.delete_asset(HOME + "/" + stale))
