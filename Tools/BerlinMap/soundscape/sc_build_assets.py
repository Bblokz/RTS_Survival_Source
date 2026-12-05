"""Assets of the Ger_Berlin soundscape spots (idempotent). Headless only, with no editor holding the assets:
    sh Source/Tools/BerlinMap/soundscape/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape/sc_build_assets.py
Docs: Source/Docs/Audio/BerlinSoundscape.md.

Sounds  /Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_<Name>   looping mono SoundWaves, class RTS_SClass_Ambience
        (so the Ambience slider and the Shorts mute cover them), attenuation Att_BerlinSpot or Att_BerlinSpot_Large.
        Source WAVs: D:/RTS_Soundscape_Berlin/wav (sc_gen_sounds.py, ElevenLabs loop mode), picks in PICKS.
        /Game/RTS_Survival/Sounds/Settings/Ambience/Att_BerlinSpot(_Large): copies of Att_Collapse, radii from the camera
        (distance is measured from the ground ear of URTSAudioMixSubsystem: 6-15 m above the camera pawn,
        i.e. over the middle of the screen; full volume within 30 / 42 m of it, silent past 70 / 92 m).
Effects /Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape:
        M_BerlinSnd_Glow (additive dot), M_BerlinSnd_Grit (dark translucent dot), M_BerlinSnd_Dust (puff sheet)
        NS_BerlinSnd_PowerArc, NS_BerlinSnd_RubbleTrickle, NS_BerlinSnd_CrystalMotes: stateless emitters only, effect type
        NET_BerlinAtmosphere (pause/resume beyond 150 m), built with RTS.ImpactVfx.BuildFromRecipe.
"""
import json
import os

import unreal

SOUND_FOLDER = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots"
ATT_FOLDER = "/Game/RTS_Survival/Sounds/Settings/Ambience"
FX_FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape"
WAV_DIR = "D:/RTS_Soundscape_Berlin/wav"
RECIPE_FILE = "D:/UE5Projects/RTS_Survival/Saved/BerlinSoundscape/soundscape_recipe.json"
SOUND_CLASS = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
ATT_TEMPLATE = "/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse"
EFFECT_TYPE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NET_BerlinAtmosphere"
FOUNTAIN = "/Niagara/DefaultAssets/Templates/Systems/FountainLightweight"
PUFFS = "/Game/RTS_Survival/Blueprints/Environment/AmbientFx/T_AmbientDust_Puffs"

# Asset name -> (take wav, attenuation). Large = tall hosts heard from further off (bell, girder, flak tower).
PICKS = {
    "PowerArc": ("PowerLineArc_t1", "Att_BerlinSpot"),
    "BusFire": ("WreckFire_t2", "Att_BerlinSpot"),
    "RubbleTrickle": ("RubbleTrickle_t1", "Att_BerlinSpot_Large"),
    "GirderGroan": ("GirderGroan_t2", "Att_BerlinSpot_Large"),
    "HarbourLap": ("HarbourLap_t1", "Att_BerlinSpot"),
    "BellSway": ("BellSway_t2", "Att_BerlinSpot_Large"),
    "RadioStatic": ("RadioStatic_t1", "Att_BerlinSpot"),
    "CrystalHum": ("CrystalHum_t2", "Att_BerlinSpot"),
    "Crows": ("CemeteryCrows_t1", "Att_BerlinSpot"),
    "FuselageRattle": ("FuselageRattle_t2", "Att_BerlinSpot"),
}
# Attenuation: full volume inside the inner radius, silent at inner + falloff (cm, from the camera).
ATTENUATIONS = {"Att_BerlinSpot": (3000.0, 4000.0), "Att_BerlinSpot_Large": (4200.0, 5000.0)}

ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary


def log(text):
    unreal.log_warning("SND_BUILD " + str(text))


def save(asset):
    ok = ASSETS.save_loaded_asset(asset, False)
    log("saved %s %s" % (asset.get_path_name().split(".")[0], ok))
    return ok


# ---- sounds --------------------------------------------------------------------------------------------------------
def build_attenuations():
    result = {}
    for name, (inner, falloff) in ATTENUATIONS.items():
        path = ATT_FOLDER + "/" + name
        if not ASSETS.does_asset_exist(path):
            ASSETS.duplicate_asset(ATT_TEMPLATE, path)
        att = unreal.load_asset(path)
        settings = att.get_editor_property("attenuation")
        settings.set_editor_property("attenuate", True)
        settings.set_editor_property("spatialize", True)
        settings.set_editor_property("attenuation_shape", unreal.AttenuationShape.SPHERE)
        settings.set_editor_property("attenuation_shape_extents", unreal.Vector(inner, 0.0, 0.0))
        settings.set_editor_property("falloff_distance", falloff)
        settings.set_editor_property("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND)
        # Silent past the edge (the template's Continues never leaves range: a looping spot would never virtualise and,
        # on the Always Play ambience class, would hold a voice all match).
        settings.set_editor_property("falloff_mode", unreal.NaturalSoundFalloffMode.SILENT)
        settings.set_editor_property("attenuate_with_lpf", True)
        settings.set_editor_property("lpf_radius_min", inner)
        settings.set_editor_property("lpf_radius_max", inner + falloff)
        settings.set_editor_property("lpf_frequency_at_min", 20000.0)
        settings.set_editor_property("lpf_frequency_at_max", 4000.0)
        att.set_editor_property("attenuation", settings)
        save(att)
        result[name] = att
        log("%s inner %.0f falloff %.0f" % (name, inner, falloff))
    return result


def import_sounds(attenuations):
    sound_class = unreal.load_asset(SOUND_CLASS)
    tasks = []
    for name, (take, _att) in PICKS.items():
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(WAV_DIR, take + ".wav"))
        task.set_editor_property("destination_path", SOUND_FOLDER)
        task.set_editor_property("destination_name", "S_BerlinSpot_" + name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", False)
        tasks.append(task)
    TOOLS.import_asset_tasks(tasks)
    for name, (take, att_name) in PICKS.items():
        wave = unreal.load_asset(SOUND_FOLDER + "/S_BerlinSpot_" + name)
        if wave is None:
            log("IMPORT FAILED " + name)
            continue
        wave.set_editor_property("looping", True)
        wave.set_editor_property("sound_class_object", sound_class)
        wave.set_editor_property("attenuation_settings", attenuations[att_name])
        wave.set_editor_property("virtualization_mode", unreal.VirtualizationMode.RESTART)
        save(wave)
        log("sound %s <- %s (%.1f s, %s)" % (name, take, wave.get_editor_property("duration"), att_name))


# ---- materials -----------------------------------------------------------------------------------------------------
def fresh_material(name):
    path = FX_FOLDER + "/" + name
    if ASSETS.does_asset_exist(path):
        material = unreal.load_asset(path)
        for _ in range(20):
            if MEL.get_num_material_expressions(material) == 0:
                break
            MEL.delete_all_material_expressions(material)
        return material
    return TOOLS.create_asset(name, FX_FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def node(material, cls, x, y, **props):
    e = MEL.create_material_expression(material, getattr(unreal, "MaterialExpression" + cls), x, y)
    for key, value in props.items():
        e.set_editor_property(key, value)
    return e


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def out(a, a_out, material_property):
    if not MEL.connect_material_property(a, a_out, material_property):
        raise RuntimeError("output link failed %s -> %s" % (a.get_name(), material_property))


def base_sprite_material(name, blend):
    m = fresh_material(name)
    m.set_editor_property("blend_mode", blend)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_niagara_sprites", True)
    m.set_editor_property("use_translucency_vertex_fog", False)
    return m


def radial_dot(m, x, y, density):
    """Round soft dot from the sprite UVs: 1 in the middle, 0 at the rim (exponent density)."""
    coords = node(m, "TextureCoordinate", x - 400, y)
    dot = node(m, "Custom", x, y)
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", "UV")
    dot.set_editor_property("inputs", [entry])
    dot.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    dot.set_editor_property("code", "return pow(saturate(1.0 - length(UV - 0.5) * 2.0), %s);" % num(density))
    dot.set_editor_property("description", "RoundDot")
    link(coords, "", dot, "UV")
    return dot


def build_glow_material():
    """Additive: emissive = particle colour x particle alpha x a round dot. Sparks, the arc flash and the crystal motes."""
    m = base_sprite_material("M_BerlinSnd_Glow", unreal.BlendMode.BLEND_ADDITIVE)
    dot = radial_dot(m, -700, 200, 2.5)
    particle = node(m, "ParticleColor", -700, -100)
    rgb_a = node(m, "Multiply", -450, -50)
    link(particle, "RGB", rgb_a, "A")
    link(particle, "A", rgb_a, "B")
    colour = node(m, "Multiply", -250, 50)
    link(rgb_a, "", colour, "A")
    link(dot, "", colour, "B")
    out(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    save(m)
    return m


def build_grit_material():
    """Translucent dark chip: colour = particle colour, opacity = hard dot x particle alpha (the falling grit)."""
    m = base_sprite_material("M_BerlinSnd_Grit", unreal.BlendMode.BLEND_TRANSLUCENT)
    dot = radial_dot(m, -700, 200, 6.0)
    hard = node(m, "Multiply", -450, 200, const_b=2.5)
    link(dot, "", hard, "A")
    sat = node(m, "Saturate", -300, 200)
    link(hard, "", sat, "")
    particle = node(m, "ParticleColor", -700, -100)
    alpha = node(m, "Multiply", -150, 200)
    link(sat, "", alpha, "A")
    link(particle, "A", alpha, "B")
    out(particle, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    out(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(m)
    save(m)
    return m


def build_dust_material():
    """Soft dust puff on the project's dust sheet (2x2 puffs, R = density): colour = particle colour, opacity = R x alpha,
    depth-faded against the ground and walls."""
    m = base_sprite_material("M_BerlinSnd_Dust", unreal.BlendMode.BLEND_TRANSLUCENT)
    sample = node(m, "ParticleSubUV", -900, 100, texture=unreal.load_asset(PUFFS), blend=False,
                  sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    particle = node(m, "ParticleColor", -900, -150)
    alpha = node(m, "Multiply", -600, 150)
    link(sample, "R", alpha, "A")
    link(particle, "A", alpha, "B")
    sat = node(m, "Saturate", -450, 150)
    link(alpha, "", sat, "")
    fade = node(m, "DepthFade", -250, 150, fade_distance_default=120.0)
    if not MEL.connect_material_expressions(sat, "", fade, "Opacity"):
        link(sat, "", fade, "InOpacity")
    out(particle, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    out(fade, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(m)
    save(m)
    return m


# ---- Niagara recipe (import text, see ImpactVfxNiagaraAuthoring.cpp) ---------------------------------------------------
def num(value):
    return "%.6g" % float(value)


def frange(low, high=None):
    high = low if high is None else high
    if low == high:
        return "(Mode=UniformConstant,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (num(low), num(low), num(high))
    return "(Mode=UniformRange,ChannelConstantsAndRanges=(%s,%s),Min=%s,Max=%s)" % (num(low), num(high), num(low), num(high))


def v3(xyz):
    return "(X=%s,Y=%s,Z=%s)" % tuple(num(v) for v in xyz)


def v3range(low, high):
    channels = ",".join(num(v) for v in list(low) + list(high))
    return "(Mode=NonUniformRange,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (channels, v3(low), v3(high))


def v2range(low, high):
    """low / high: (x, y) pairs; a uniform range when both axes match."""
    if low[0] == low[1] and high[0] == high[1]:
        return "(Mode=UniformRange,ChannelConstantsAndRanges=(%s,%s),Min=(X=%s,Y=%s),Max=(X=%s,Y=%s))" % (
            num(low[0]), num(high[0]), num(low[0]), num(low[0]), num(high[0]), num(high[0]))
    channels = ",".join(num(v) for v in (low[0], low[1], high[0], high[1]))
    return "(Mode=NonUniformRange,ChannelConstantsAndRanges=(%s),Min=(X=%s,Y=%s),Max=(X=%s,Y=%s))" % (
        channels, num(low[0]), num(low[1]), num(high[0]), num(high[1]))


def rgba(c):
    return "(R=%s,G=%s,B=%s,A=%s)" % tuple(num(v) for v in c)


def colour_range(low, high):
    channels = ",".join(num(v) for v in list(low) + list(high))
    return "(Mode=NonUniformRange,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (channels, rgba(low), rgba(high))


def curve(keys):
    return "(Keys=(%s))" % ",".join("(Time=%s,Value=%s)" % (num(t), num(v)) for t, v in keys)


def alpha_curves(alpha):
    unit = curve([(0, 1), (1, 1)])
    return "(Mode=NonUniformCurve,ChannelCurves=(%s,%s,%s,%s))" % (unit, unit, unit, curve(alpha))


def spawn_rate(rate):
    return "((Type=Rate,Rate=%s,bEnabled=True))" % frange(rate)


def spawn_bursts(entries):
    """entries: (time, min, max) within one loop."""
    return "(%s)" % ",".join("(Type=Burst,SpawnTime=%s,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True)" % (
        num(t), lo, hi) for t, lo, hi in entries)


def layer(name, material, spawn, lifetime, size, colour_low, colour_high, velocity, box, centre, alpha, size_curve,
          bounds, loop=20.0, drag=0.0, acceleration=None, rotation_rate=(-5, 5), aligned=False, subuv=False):
    modules = {
        "InitializeParticle": {
            "LifetimeDistribution": frange(*lifetime),
            "SpriteSizeDistribution": v2range(*size),
            "SpriteRotationDistribution": frange(0, 0) if aligned else frange(0, 360),
            "ColorDistribution": colour_range(colour_low, colour_high),
            "InitialPositionDistribution": "(Mode=NonUniformConstant,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (
                ",".join(num(v) for v in centre), v3(centre), v3(centre)),
        },
        "ShapeLocation": {"ShapePrimitive": "Box", "BoxSize": v3(box)},
        "AddVelocity": {"VelocityType": "Linear", "CoordinateSpace": "Local", "LinearVelocityDistribution": velocity},
        "Drag": {"DragDistribution": frange(drag)},
        "GravityForce": {"bModuleEnabled": "False"},
        "CurlNoiseForce": {"bModuleEnabled": "False"},
        "SpriteRotationRate": {"bModuleEnabled": "False" if aligned else "True", "RotationRateDistribution": frange(*rotation_rate)},
        "ScaleColor": {"bModuleEnabled": "True", "ScaleDistribution": alpha_curves(alpha)},
        "ScaleSpriteSize": {"bModuleEnabled": "True", "ScaleDistribution": "(Mode=UniformCurve,ChannelCurves=(%s))" % curve(size_curve)},
        "SubUVAnimation": {"bModuleEnabled": "True" if subuv else "False", "NumFrames": "4", "AnimationMode": "Random",
                           "RandomChangeInterval": "1000"},
    }
    if acceleration is not None:
        modules["AccelerationForce"] = {"bModuleEnabled": "True", "CoordinateSpace": "Local",
                                        "AccelerationDistribution": v3range(acceleration[0], acceleration[1])}
    return {
        "name": name, "from": FOUNTAIN + ".FountainLightweight", "emitter": "Fountain",
        "emitter_properties": {
            "EmitterState": "(LoopBehavior=Infinite,LoopDurationMode=Fixed,LoopDuration=%s,bRecalculateDurationEachLoop=False,"
                            "bEnableDistanceCulling=True,bMaxDistanceEnabled=True,MaxDistance=15000,"
                            "MaxDistanceReaction=SleepAndLetParticlesFinish,bResetAgeOnAwaken=True)" % frange(loop),
            "SpawnInfos": spawn,
            "FixedBounds": "(Min=%s,Max=%s,IsValid=True)" % (v3(bounds[0]), v3(bounds[1])),
        },
        "modules": modules,
        "renderer": {
            "Material": material + "." + material.rsplit("/", 1)[1],
            "SubImageSize": "(X=2,Y=2)" if subuv else "(X=1,Y=1)",
            "bSubImageBlend": "False",
            "Alignment": "VelocityAligned" if aligned else "Unaligned",
            "FacingMode": "FaceCamera",
            "bCastShadows": "False",
            "SortMode": "None",
        },
    }


GRAVITY = ((0.0, 0.0, -980.0), (0.0, 0.0, -980.0))
# Arc times within the 7.9 s loop of the power arc: irregular on purpose (the loop's crackle is irregular too).
ARC_TIMES = [(0.0, 14, 24), (0.35, 5, 9), (2.1, 9, 18), (4.6, 15, 26), (4.8, 5, 9), (6.3, 6, 12)]
FLASH_TIMES = [(t, 1, 1) for t, _lo, _hi in ARC_TIMES]
# Rubble: a thin steady trickle plus a few clumps, falling from the top of the system (it stands at the breach, the
# effect falls RUBBLE_DROP cm to the foot of the wall: the actor sits at the ground, the spawn box at the breach height).
RUBBLE_DROP = 900.0
CLUMP_TIMES = [(1.2, 14, 22), (6.5, 8, 14), (10.9, 18, 28)]


def write_recipe():
    glow = FX_FOLDER + "/M_BerlinSnd_Glow"
    grit = FX_FOLDER + "/M_BerlinSnd_Grit"
    dust = FX_FOLDER + "/M_BerlinSnd_Dust"
    top = RUBBLE_DROP
    systems = [
        # A downed cable on the ground: sparks thrown up in bursts that fall back, and a short blue-white arc flash.
        {"target": FX_FOLDER + "/NS_BerlinSnd_PowerArc", "base": FOUNTAIN, "disable": ["Fountain"], "stateless": [
            layer("Sparks", glow, spawn_bursts(ARC_TIMES), lifetime=(0.4, 1.0), size=((9, 26), (14, 44)),
                  colour_low=(6.0, 3.2, 1.1, 1.0), colour_high=(9.0, 6.0, 2.6, 1.0),
                  velocity=v3range((-260, -260, 120), (260, 260, 520)), box=(60, 20, 10), centre=(0, 0, 25),
                  alpha=[(0, 1), (0.7, 0.8), (1, 0)], size_curve=[(0, 1), (1, 0.4)],
                  bounds=((-500, -500, -50), (500, 500, 450)), loop=7.9, drag=0.6, acceleration=GRAVITY, aligned=True),
            layer("Flash", glow, spawn_bursts(FLASH_TIMES), lifetime=(0.08, 0.16), size=((90, 90), (140, 140)),
                  colour_low=(1.8, 2.6, 5.5, 1.0), colour_high=(2.2, 3.0, 6.5, 1.0),
                  velocity=v3range((0, 0, 0), (0, 0, 0)), box=(40, 10, 4), centre=(0, 0, 30),
                  alpha=[(0, 1), (1, 0)], size_curve=[(0, 1), (1, 0.6)],
                  bounds=((-200, -200, -50), (200, 200, 200)), loop=7.9),
            layer("Glow", glow, spawn_rate(4.0), lifetime=(0.25, 0.5), size=((20, 20), (35, 35)),
                  colour_low=(1.2, 1.5, 2.4, 0.6), colour_high=(1.6, 1.9, 3.0, 0.9),
                  velocity=v3range((0, 0, 0), (0, 0, 20)), box=(80, 20, 6), centre=(0, 0, 15),
                  alpha=[(0, 0), (0.3, 1), (1, 0)], size_curve=[(0, 1), (1, 1.2)],
                  bounds=((-150, -150, -50), (150, 150, 150))),
        ]},
        # Grit trickling down a damaged wall from a breach RUBBLE_DROP cm up, clumps now and then, dust at the foot and a
        # faint dust veil along the fall. The system stands at the foot of the wall; +X points away from the wall.
        {"target": FX_FOLDER + "/NS_BerlinSnd_RubbleTrickle", "base": FOUNTAIN, "disable": ["Fountain"], "stateless": [
            layer("Grit", grit, spawn_rate(22.0), lifetime=(1.3, 1.5), size=((5, 5), (11, 11)),
                  colour_low=(0.045, 0.040, 0.036, 1.0), colour_high=(0.10, 0.09, 0.08, 1.0),
                  velocity=v3range((8, -25, -60), (40, 25, -10)), box=(30, 70, 20), centre=(20, 0, top),
                  alpha=[(0, 1), (0.9, 1), (1, 0)], size_curve=[(0, 1), (1, 1)],
                  bounds=((-300, -300, -50), (400, 300, top + 200)), acceleration=GRAVITY, rotation_rate=(-90, 90)),
            layer("Clumps", grit, spawn_bursts(CLUMP_TIMES), lifetime=(1.3, 1.5), size=((12, 12), (26, 26)),
                  colour_low=(0.05, 0.045, 0.04, 1.0), colour_high=(0.12, 0.10, 0.09, 1.0),
                  velocity=v3range((10, -60, -40), (90, 60, 30)), box=(40, 110, 30), centre=(25, 0, top),
                  alpha=[(0, 1), (0.9, 1), (1, 0)], size_curve=[(0, 1), (1, 1)],
                  bounds=((-300, -300, -50), (500, 300, top + 200)), loop=14.0, acceleration=GRAVITY, rotation_rate=(-180, 180)),
            layer("Veil", dust, spawn_rate(1.6), lifetime=(4.5, 6.5), size=((70, 70), (130, 130)),
                  colour_low=(0.080, 0.077, 0.073, 0.4), colour_high=(0.095, 0.091, 0.086, 0.55),
                  velocity=v3range((5, -12, -140), (25, 12, -70)), box=(40, 90, 120), centre=(35, 0, top - 80),
                  alpha=[(0, 0), (0.15, 0.6), (0.7, 0.35), (1, 0)], size_curve=[(0, 0.6), (1, 2.2)],
                  bounds=((-400, -400, -100), (600, 400, top + 300)), drag=0.5, subuv=True),
            layer("FootDust", dust, spawn_rate(1.4), lifetime=(4.0, 6.0), size=((150, 150), (260, 260)),
                  colour_low=(0.085, 0.081, 0.076, 0.5), colour_high=(0.100, 0.096, 0.090, 0.65),
                  velocity=v3range((15, -30, 10), (70, 30, 45)), box=(80, 160, 20), centre=(60, 0, 30),
                  alpha=[(0, 0), (0.2, 0.7), (0.6, 0.4), (1, 0)], size_curve=[(0, 0.7), (1, 2.0)],
                  bounds=((-400, -500, -100), (900, 500, 700)), drag=0.3, subuv=True),
        ]},
        # Radixite motes drifting up off the Glasherz crystal, and slow glints on its faces.
        {"target": FX_FOLDER + "/NS_BerlinSnd_CrystalMotes", "base": FOUNTAIN, "disable": ["Fountain"], "stateless": [
            layer("Motes", glow, spawn_rate(12.0), lifetime=(6.0, 9.0), size=((10, 10), (22, 22)),
                  colour_low=(0.35, 1.9, 0.75, 1.0), colour_high=(0.6, 2.8, 1.3, 1.0),
                  velocity=v3range((-14, -14, 18), (14, 14, 45)), box=(900, 900, 500), centre=(0, 0, 350),
                  alpha=[(0, 0), (0.15, 1), (0.75, 0.8), (1, 0)], size_curve=[(0, 0.6), (0.3, 1), (1, 0.7)],
                  bounds=((-800, -800, -100), (800, 800, 1200)), acceleration=((-4, -4, 0), (4, 4, 6))),
            layer("Glints", glow, spawn_rate(1.2), lifetime=(0.5, 0.9), size=((40, 40), (90, 90)),
                  colour_low=(0.6, 2.4, 1.2, 1.0), colour_high=(1.0, 3.4, 1.8, 1.0),
                  velocity=v3range((0, 0, 0), (0, 0, 0)), box=(600, 600, 700), centre=(0, 0, 450),
                  alpha=[(0, 0), (0.4, 1), (1, 0)], size_curve=[(0, 0.4), (0.4, 1), (1, 0.6)],
                  bounds=((-500, -500, 0), (500, 500, 900))),
        ]},
    ]
    os.makedirs(os.path.dirname(RECIPE_FILE), exist_ok=True)
    with open(RECIPE_FILE, "w") as handle:
        json.dump({"systems": systems}, handle, indent=1)
    return [s["target"] for s in systems]


def build_systems():
    targets = write_recipe()
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + RECIPE_FILE)
    effect_type = unreal.load_asset(EFFECT_TYPE)
    for target in targets:
        system = unreal.load_asset(target)
        if system is None:
            log("SYSTEM NOT BUILT " + target)
            continue
        system.set_editor_property("effect_type", effect_type)
        save(system)
        log("system " + target)


def run(sounds=True, fx=True):
    if sounds:
        import_sounds(build_attenuations())
    if not fx:
        log("DONE (sounds only)")
        return
    build_glow_material()
    build_grit_material()
    build_dust_material()
    build_systems()
    log("DONE")


if __name__ == "__main__":
    import sys
    # "<this file> fx" / "<this file> sounds" builds only that half.
    run(sounds="fx" not in sys.argv, fx="sounds" not in sys.argv)
