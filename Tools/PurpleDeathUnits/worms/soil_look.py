"""The look of the Burrower's soil, for build_blueprints.py (its steps "earth" and "dust"): nothing here has a colour of its own.
  M_PD_RippleEarth    the mound: the ground's own colour and relief from the virtual texture of the landscape (RVT_Environment, as the banks of the
                      field trenches), darker and broken where it is turned up. Vertex colour R = turned up, G = the rim, which is lit as the ground.
  MI_PD_RippleStone   rubble on it: the same, pulled towards grey stone
  M_PD_SoilDust       the dust: a lit puff in the ground's own colour at that place
  MI_PD_SoilClod      the same as a small hard lump
  NS_PD_SoilBurst     one burst of both, that ends by itself
Where a map has no such texture everything is dark wet earth (Fallback).
Its helpers are those of the Berlin atmosphere (atmosphere_build.py), whose assets are only read."""
import json
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/atmosphere")
import atmosphere_build as ab      # noqa: E402

HOME = "/Game/RTS_Survival/Units/PurpleDeath/Burrower"
RECIPE = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/worms/soil_recipe.json"
GROUND = "/Game/RTS_Survival/Meshes/RVTs/RVT_Environment"
NOISE = "/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise"
FALLBACK = (0.060, 0.050, 0.040, 1.0)
MP = unreal.MaterialProperty
ab.FOLDER = HOME


def ground_colour(m, y, mip=None, place=None):
    """@return The sampled ground, and a node with its colour or the fallback."""
    ground = ab.node(m, "RuntimeVirtualTextureSample", -1700, y, virtual_texture=unreal.load_asset(GROUND),
                     material_type=unreal.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_SPECULAR)
    if place:
        ab.link(place, "", ground, str(ab.MEL.get_material_expression_input_names(ground)[1]))
    if mip is not None:
        ground.set_editor_property("mip_value_mode", unreal.RuntimeVirtualTextureMipValueMode.RVTMVM_MIP_LEVEL)
        ab.link(ab.node(m, "Constant", -1900, y + 80, r=mip), "", ground, "Mip Level")
    fallback = ab.node(m, "VectorParameter", -1700, y + 250, parameter_name="Fallback", default_value=unreal.LinearColor(*FALLBACK))
    known = ab.custom(m, -1350, y, "float Has = saturate(dot(Ground, 1.0) * 400.0);\nreturn float4(lerp(Otherwise, Ground, Has), Has);", ["Ground", "Otherwise"],
                      unreal.CustomMaterialOutputType.CMOT_FLOAT4, "ground or fallback")
    ab.link(ground, "BaseColor", known, "Ground")
    ab.link(fallback, "", known, "Otherwise")
    return ground, known


def scalar(m, name, value, y):
    return ab.node(m, "ScalarParameter", -1350, y, parameter_name=name, default_value=value)


EARTH = """
float Up = Vertex.r;
// Large clods and small crumbs, so that the slopes catch the light unevenly.
float Clods = saturate((Noise.r - 0.5) * 1.8 + 0.5);
float Turned = saturate(Up * (0.55 + 0.9 * Noise2.r)) * Strength;
float Grey = dot(Ground.rgb, float3(0.30, 0.59, 0.11));
float3 Fresh = lerp(Ground.rgb * Darker, lerp(Soil, Grey.xxx * 0.8, 0.35), Own) * lerp(0.45, 1.55, Clods);
return float4(lerp(Ground.rgb, Fresh, Turned), Turned);"""

NORMAL = """
float Foot = Vertex.g * Has;
float3 Own = normalize(Up3 + float3(GroundNormal.xy * Has + (Bumps.rg - 0.5) * 0.9 * (1.0 - Vertex.g), 0.0));
return normalize(lerp(Own, GroundNormal, Foot));"""


def noise(m, size, y):
    place = ab.node(m, "WorldPosition", -2100, y)
    flat = ab.node(m, "ComponentMask", -1950, y, r=True, g=True, b=False, a=False)
    ab.link(place, "", flat, "")
    scaled = ab.node(m, "Multiply", -1800, y, const_b=1.0 / size)
    ab.link(flat, "", scaled, "A")
    sample = ab.node(m, "TextureSample", -1650, y, texture=unreal.load_asset(NOISE), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    ab.link(scaled, "", sample, "UVs")
    return sample


def child(name, parent, vectors, scalars):
    path = HOME + "/" + name
    made = unreal.load_asset(path) if ab.ASSETS.does_asset_exist(path) else ab.TOOLS.create_asset(
        name, HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    ab.MEL.set_material_instance_parent(made, parent)
    for key, value in vectors.items():
        ab.MEL.set_material_instance_vector_parameter_value(made, key, unreal.LinearColor(*value))
    for key, value in scalars.items():
        ab.MEL.set_material_instance_scalar_parameter_value(made, key, value)
    ab.MEL.update_material_instance(made)
    ab.save(made)


def earth():
    m = ab.fresh_material("M_PD_RippleEarth")
    for key, value in (("tangent_space_normal", False), ("used_with_instanced_static_meshes", True)):
        m.set_editor_property(key, value)
    float3, float4 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4
    ground, known = ground_colour(m, -200)
    vertex = ab.node(m, "VertexColor", -1350, 250)
    vertex4 = ab.node(m, "AppendVector", -1150, 250)
    ab.link(vertex, "", vertex4, "A")
    ab.link(vertex, "A", vertex4, "B")
    clods, crumbs = noise(m, 310.0, 500), noise(m, 85.0, 750)
    colour = ab.custom(m, -800, -100, EARTH, ["Ground", "Vertex", "Noise", "Noise2", "Strength", "Darker", "Soil", "Own"], float4, "turned up ground")
    darker = ab.node(m, "VectorParameter", -1350, 1000, parameter_name="Darker", default_value=unreal.LinearColor(0.50, 0.465, 0.44, 1.0))
    soil = ab.node(m, "VectorParameter", -1350, 1200, parameter_name="Soil", default_value=unreal.LinearColor(0.052, 0.043, 0.035, 1.0))
    for source, pin, inlet in ((known, "", "Ground"), (vertex4, "", "Vertex"), (clods, "", "Noise"), (crumbs, "", "Noise2"), (darker, "", "Darker"), (soil, "", "Soil"),
                               (scalar(m, "Strength", 1.0, 1400), "", "Strength"), (scalar(m, "OwnSoil", 0.35, 1500), "", "Own")):
        ab.link(source, pin, colour, inlet)
    rgb = ab.node(m, "ComponentMask", -500, -100, r=True, g=True, b=True, a=False)
    ab.link(colour, "", rgb, "")
    has = ab.node(m, "ComponentMask", -1100, 60, r=False, g=False, b=False, a=True)
    ab.link(known, "", has, "")
    normal = ab.custom(m, -800, 400, NORMAL, ["Up3", "GroundNormal", "Bumps", "Vertex", "Has"], float3, "own slope, the ground's at the rim")
    for source, pin, inlet in ((ab.node(m, "VertexNormalWS", -1350, 400), "", "Up3"), (ground, "Normal", "GroundNormal"), (crumbs, "", "Bumps"), (vertex4, "", "Vertex"),
                               (has, "", "Has")):
        ab.link(source, pin, normal, inlet)
    rough = ab.custom(m, -500, 200, "return lerp(lerp(0.9, GroundRough, Has), Wet, Turned.a);", ["GroundRough", "Has", "Wet", "Turned"],
                      unreal.CustomMaterialOutputType.CMOT_FLOAT1, "damp where it is turned up")
    for source, pin, inlet in ((ground, "Roughness", "GroundRough"), (has, "", "Has"), (scalar(m, "Roughness", 0.78, 1600), "", "Wet"), (colour, "", "Turned")):
        ab.link(source, pin, rough, inlet)
    ab.out(rgb, "", MP.MP_BASE_COLOR)
    ab.out(normal, "", MP.MP_NORMAL)
    ab.out(rough, "", MP.MP_ROUGHNESS)
    ab.out(ab.node(m, "Constant", -300, 300, r=0.25), "", MP.MP_SPECULAR)
    ab.MEL.recompile_material(m)
    ab.save(m)
    child("MI_PD_RippleStone", m, {"Darker": (1.25, 1.25, 1.27, 1.0), "Soil": (0.260, 0.245, 0.222, 1.0)}, {"OwnSoil": 0.65, "Roughness": 0.85})


# ---------------------------------------------------------------------------------------------------- dust
def dust_material():
    m = ab.fresh_material("M_PD_SoilDust")
    # Lit by the lights of the map as a surface that looks up, as the ground does: only so it has the brightness of the ground on every map.
    # (The volumetric modes made it half as bright.)
    for key, value in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT), ("two_sided", True),
                       ("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING), ("tangent_space_normal", False),
                       ("used_with_niagara_sprites", True), ("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)):
        m.set_editor_property(key, value)
    # One colour for a whole puff: the mean of some decimetres of ground under its middle.
    _, known = ground_colour(m, -100, mip=5.0, place=ab.node(m, "ParticlePositionWS", -1950, -100))
    puff = ab.node(m, "ParticleSubUV", -1700, 400, texture=unreal.load_asset(ab.PUFFS), blend=False, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    particle = ab.node(m, "ParticleColor", -1700, 650)
    colour = ab.custom(m, -800, 0, """
float Grey = dot(Ground.rgb, float3(0.30, 0.59, 0.11));
// Dry dust is paler than the ground it comes from, or nobody would see it above that ground.
return saturate((lerp(Ground.rgb, Grey.xxx, 0.30) * Brightness + Paler) * Tint * lerp(1.0, 0.72, Billow));""", ["Ground", "Tint", "Billow", "Brightness", "Paler"],
                       unreal.CustomMaterialOutputType.CMOT_FLOAT3, "dust of this ground")
    for source, pin, inlet in ((known, "", "Ground"), (particle, "RGB", "Tint"), (puff, "G", "Billow"), (scalar(m, "Brightness", 1.8, 800), "", "Brightness"),
                               (scalar(m, "Paler", 0.035, 1100), "", "Paler")):
        ab.link(source, pin, colour, inlet)
    alpha = ab.custom(m, -800, 400, "return saturate(Puff * Hardness) * Alpha;", ["Puff", "Alpha", "Hardness"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, "opacity")
    for source, pin, inlet in ((puff, "R", "Puff"), (particle, "A", "Alpha"), (scalar(m, "Hardness", 2.4, 900), "", "Hardness")):
        ab.link(source, pin, alpha, inlet)
    clamp = ab.node(m, "Saturate", -550, 400)
    ab.link(alpha, "", clamp, "")
    fade = ab.depth_fade(m, -350, 400, clamp, 60.0)
    ab.link(scalar(m, "FadeCm", 60.0, 1000), "", fade, "FadeDistance")
    ab.out(colour, "", MP.MP_BASE_COLOR)
    ab.out(fade, "", MP.MP_OPACITY)
    up = ab.node(m, "Constant3Vector", -350, 800, constant=unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
    ab.out(up, "", MP.MP_NORMAL)
    ab.out(ab.node(m, "Constant", -350, 600, r=1.0), "", MP.MP_ROUGHNESS)
    ab.out(ab.node(m, "Constant", -350, 700, r=0.0), "", MP.MP_SPECULAR)
    ab.MEL.recompile_material(m)
    ab.save(m)
    child("MI_PD_SoilClod", m, {}, {"Hardness": 6.0, "FadeCm": 6.0, "Brightness": 0.75, "Paler": 0.0})


def once(entry, least, most, last):
    """One burst, then the end: the component is given back when the last particle is gone."""
    p = entry["emitter_properties"]
    p["EmitterState"] = "(InactiveResponse=Complete,LoopBehavior=Once,LoopCount=1,LoopDurationMode=Fixed,LoopDuration=%s)" % ab.frange(last)
    p["SpawnInfos"] = "((Type=Burst,SpawnTime=0.0,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True))" % (least, most)
    return entry


def burst():
    white = ((0.85, 0.85, 0.85, 1.0), (1.0, 1.0, 1.0, 1.0))
    cloud = once(ab.layer("Cloud", HOME + "/M_PD_SoilDust", 1.0, (1.4, 2.6), (120, 220), *white, ab.v3range((-170, -170, 60), (170, 170, 400)), (120, 120, 40), 40.0,
                          [(0, 0.0), (0.06, 1.0), (0.4, 0.62), (1, 0.0)], [(0, 1.0), (0.3, 1.6), (1, 2.3)], ((-900, -900, -200), (900, 900, 1100)), 1.2,
                          ((-12, -12, -30), (12, 12, 10)), (-14, 14)), 4, 5, 2.8)
    clods = once(ab.layer("Clods", HOME + "/MI_PD_SoilClod", 1.0, (0.7, 1.15), (8, 26), (0.75, 0.75, 0.75, 1.0), (1.25, 1.25, 1.25, 1.0),
                          ab.v3range((-230, -230, 280), (230, 230, 620)), (110, 110, 20), 15.0,
                          [(0, 1.0), (0.9, 1.0), (1, 0.0)], [(0, 1.0), (1, 1.0)], ((-500, -500, -200), (500, 500, 500)), 0.0,
                          ((0, 0, -980), (0, 0, -980)), (-250, 250)), 14, 20, 1.3)
    return [cloud, clods]


def dust():
    dust_material()
    target = HOME + "/NS_PD_SoilBurst"
    with open(RECIPE, "w") as handle:
        json.dump({"systems": [{"target": target, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": burst()}]}, handle, indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + RECIPE)
    system = unreal.load_asset(target)
    if system is None:
        raise RuntimeError("not built " + target)
    system.set_editor_property("warmup_time", 0.0)
    ab.save(system)
