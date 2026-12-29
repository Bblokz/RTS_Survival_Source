"""The dust of falling ruins (Docs/Environment/ParisRuinFall.md): one material and three effects that run once and end.
    ruinfall_cmd.sh dust_build.py <log> [ONLY=Bank,Veil]          (status.ps1 first; these are only ruins-fall's own assets)
Built with the recipe helpers of the Berlin atmosphere and after the Paris ruin smoke (atmo_build.py), whose assets are neither read for
writing nor changed. No stones, no light, no sound.
  M_ParisRuinDust          soft unlit puff, lighter on the side of the sun; colour and sun are parameters, custom primitive data 0-3 can give each fall its own colour
  NS_ParisRuinDust_Crack   thin threads and grains that run down a joint
  NS_ParisRuinDust_Veil    a few thin wide puffs behind the falling wall
  NS_ParisRuinDust_Bank    a low bank that rolls outwards along the ground, one every 2.5 m along the fallen wall
The wind is in local space: spawn all of them with rotation 0."""
import json
import math
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/atmosphere")
import atmosphere_build as ab      # noqa: E402

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/Dust"
RECIPE = "D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/dust_recipe.json"
SUN = (0.4145, 0.7180, 0.5592)                    # towards the sun of Coop_Paris (yaw -120, pitch -34)
COLOUR = (0.290, 0.238, 0.178, 1.0)               # pale warm beige, towards the limestone; times 0.62 to 1.3 by the side of the sun
WIND = (math.cos(math.radians(35.0)), math.sin(math.radians(35.0)))
ab.FOLDER = HOME
FLAT = [(0, 1), (1, 1)]


def dust_material():
    m = ab.fresh_material("M_ParisRuinDust")
    for key, value in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT), ("two_sided", True),
                       ("used_with_niagara_sprites", True), ("use_translucency_vertex_fog", False),
                       ("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)):      # before the dark of unexplored ground
        m.set_editor_property(key, value)
    puff = ab.node(m, "ParticleSubUV", -1300, 0, texture=unreal.load_asset(ab.PUFFS), blend=False, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    particle = ab.node(m, "ParticleColor", -1300, 300)
    code = """
float3 D = (P - C) / max(R, 1.0);
float Lit = saturate(0.5 + 0.62 * dot(D, normalize(Sun)));
float3 Dust = Given > 0.0 ? Own : K;
return Dust * Tint * lerp(0.62, 1.30, Lit) * lerp(1.0, 0.78, Billow);"""
    c = ab.custom(m, -700, 100, code, ["P", "C", "R", "K", "Sun", "Tint", "Billow", "Own", "Given"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "dust puff in the sun")
    for name, default, y, pin in (("DustColour", COLOUR, 800, "K"), ("TowardsSun", SUN + (0.0,), 950, "Sun")):
        value = ab.node(m, "VectorParameter", -1300, y, parameter_name=name, default_value=unreal.LinearColor(*default))
        ab.link(value, "", c, pin)
    # the game gives the colour of each fall as custom primitive data 0 to 3 (URuinFallSettings DustColour, WornDustColour); w = 0 means not given.
    data = ab.node(m, "VectorParameter", -1300, 1100, parameter_name="DustColourOfFall", default_value=unreal.LinearColor(0, 0, 0, 0),
                   use_custom_primitive_data=True, primitive_data_index=0)
    ab.link(data, "", c, "Own")
    ab.link(data, "A", c, "Given")
    ab.link(ab.node(m, "WorldPosition", -1300, 500), "", c, "P")
    ab.link(ab.node(m, "ParticlePositionWS", -1300, 600), "", c, "C")
    ab.link(ab.node(m, "ParticleRadius", -1300, 700), "", c, "R")
    ab.link(particle, "RGB", c, "Tint")
    ab.link(puff, "G", c, "Billow")
    alpha = ab.node(m, "Multiply", -900, 350)
    ab.link(puff, "R", alpha, "A")
    ab.link(particle, "A", alpha, "B")
    near = ab.node(m, "Subtract", -700, 600, const_b=300.0)
    ab.link(ab.node(m, "PixelDepth", -900, 600), "", near, "A")
    ramp = ab.node(m, "Divide", -550, 600, const_b=900.0)
    ab.link(near, "", ramp, "A")
    clamp = ab.node(m, "Saturate", -400, 600)
    ab.link(ramp, "", clamp, "")
    faded = ab.node(m, "Multiply", -400, 400)
    ab.link(alpha, "", faded, "A")
    ab.link(clamp, "", faded, "B")
    sat = ab.node(m, "Saturate", -250, 400)
    ab.link(faded, "", sat, "")
    ab.out(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ab.out(ab.depth_fade(m, -50, 400, sat, 90.0), "", unreal.MaterialProperty.MP_OPACITY)
    ab.MEL.recompile_material(m)
    ab.save(m)


def once(entry, bursts, last):
    """Particles at these times (s, least, most), then the end: the component is given back when the last one is gone."""
    p = entry["emitter_properties"]
    p["EmitterState"] = "(InactiveResponse=Complete,LoopBehavior=Once,LoopCount=1,LoopDurationMode=Fixed,LoopDuration=%s)" % ab.frange(last)
    p["SpawnInfos"] = "(%s)" % ",".join("(Type=Burst,SpawnTime=%s,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True)" % (ab.num(t), a, b) for t, a, b in bursts)
    return entry


def reach(speed, drag, life, wind):
    far = speed / drag if drag else speed * life
    return far + 0.5 * wind * life * life / (1.0 + 0.5 * drag * life)


def crack():
    life = (0.5, 1.1)
    e = ab.layer("Threads", HOME + "/M_ParisRuinDust", 1.0, life, (10, 20), (0.80, 0.80, 0.80, 0.7), (1.0, 1.0, 1.0, 1.0),
                 ab.v3range((-14, -14, -160), (14, 14, -40)), (56, 56, 70), 0.0, [(0, 0.0), (0.12, 1.5), (0.6, 0.95), (1, 0.0)], [(0, 1.0), (1, 1.5)],
                 ((-120, -120, -700), (120, 120, 90)), 0.0, ((0, 0, -420), (10, 10, -300)), (0, 0))
    # long and thin along the way they fall
    e["modules"]["InitializeParticle"]["SpriteSizeDistribution"] = "(Mode=NonUniformRange,ChannelConstantsAndRanges=(7,40,15,120),Min=(X=7,Y=40),Max=(X=15,Y=120))"
    e["modules"]["InitializeParticle"]["SpriteRotationDistribution"] = ab.frange(0, 0)
    e["renderer"]["Alignment"] = "VelocityAligned"
    return once(e, [(0.05 * k, 1, 3) for k in range(8)], 1.6)


def veil():
    life, wind = (1.5, 2.4), (25, 45)
    far = reach(40, 0.6, life[1], wind[1]) + 330
    e = ab.layer("Veil", HOME + "/M_ParisRuinDust", 1.0, life, (110, 230), (0.92, 0.92, 0.92, 1.0), (1.0, 1.0, 1.0, 1.0),
                 ab.v3range((-40, -40, 5), (40, 40, 45)), (160, 160, 120), 0.0, [(0, 0.0), (0.18, 0.68), (0.5, 0.46), (1, 0.0)], [(0, 1.0), (1, 2.1)],
                 ((-far, -far, -300), (far, far, 420)), 0.6, ((WIND[0] * wind[0], WIND[1] * wind[0], 0), (WIND[0] * wind[1], WIND[1] * wind[1], 0)), (-10, 10))
    return once(e, [(0.0, 2, 3)], 2.6)


def bank(dense=1.0):
    life, wind, speed, drag = (4.2, 6.6), (22, 42), 420, 1.5
    far = reach(speed, drag, life[1], wind[1]) + 520
    low = ab.layer("Bank", HOME + "/M_ParisRuinDust", 1.0, life, (150, 270), (0.90, 0.90, 0.90, 1.0), (1.0, 1.0, 1.0, 1.0),
                   ab.v3range((-speed, -speed, 5), (speed, speed, 60)), (230, 230, 50), 50.0,
                   [(0, 0.0), (0.04, 0.95 * dense), (0.25, 0.80 * dense), (0.55, 0.36 * dense), (1, 0.0)], [(0, 1.0), (0.25, 1.7), (1, 2.6)],
                   ((-far, -far, -150), (far, far, 900)), drag, ((WIND[0] * wind[0], WIND[1] * wind[0], 4), (WIND[0] * wind[1], WIND[1] * wind[1], 16)), (-9, 9))
    top = ab.layer("Torn", HOME + "/M_ParisRuinDust", 1.0, (3.8, 5.8), (120, 260), (0.94, 0.94, 0.94, 1.0), (1.0, 1.0, 1.0, 1.0),
                   ab.v3range((-190, -190, 90), (190, 190, 230)), (240, 240, 60), 80.0,
                   [(0, 0.0), (0.08, 0.55 * dense), (0.35, 0.36 * dense), (1, 0.0)], [(0, 1.0), (0.3, 1.6), (1, 2.7)],
                   ((-far, -far, -150), (far, far, 1100)), 0.9, ((WIND[0] * 30, WIND[1] * 30, 0), (WIND[0] * 55, WIND[1] * 55, 6)), (-12, 12))
    core = ab.layer("Core", HOME + "/M_ParisRuinDust", 1.0, (2.2, 3.0), (190, 280), (0.92, 0.92, 0.92, 1.0), (1.0, 1.0, 1.0, 1.0),
                    ab.v3range((-90, -90, 5), (90, 90, 45)), (250, 250, 40), 50.0,
                    [(0, 0.0), (0.05, 1.25 * dense), (0.45, 0.85 * dense), (1, 0.0)], [(0, 1.0), (0.3, 1.5), (1, 2.0)],
                    ((-far, -far, -150), (far, far, 800)), 1.2, ((WIND[0] * wind[0], WIND[1] * wind[0], 0), (WIND[0] * wind[1], WIND[1] * wind[1], 8)), (-8, 8))
    return [once(low, [(0.0, 4, 5), (0.12, 2, 2)], life[1] + 0.4), once(core, [(0.0, 2, 3)], 3.4), once(top, [(0.05, 2, 3)], 6.4)]


def build():
    layers = {"Crack": [crack()], "Veil": [veil()], "Bank": bank()}
    only = [n for n in os.environ.get("ONLY", "").split(",") if n]
    systems = [{"target": HOME + "/NS_ParisRuinDust_" + n, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": e}
               for n, e in layers.items() if not only or n in only]
    if not only:
        dust_material()
    with open(RECIPE, "w") as handle:
        json.dump({"systems": systems}, handle, indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + RECIPE)
    for s in systems:
        system = unreal.load_asset(s["target"])
        if system is None:
            raise RuntimeError("RUINFALL not built " + s["target"])
        system.set_editor_property("warmup_time", 0.0)
        ab.save(system)
        unreal.log("RUINFALL DUSTBUILD " + s["target"].rsplit("/", 1)[1])


build()
