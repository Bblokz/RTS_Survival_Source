"""Builds every asset of the Purple Death on Ger_Warschau. Runs headless: sh run_assets.sh <this file>.

    DEA_STEPS=textures,materials,meshes,blueprints     some steps (default all)
    DEA_ONLY=BP_WAR_DEA_TestBed                         saves only these Blueprints and data assets (default all)
Blueprints are changed in place: the mission's truck and other editors use them, so they are never deleted.

Sources: CustomMapItems/Environment/WarsawDeath (FBX, Textures, Work/*.json). Target: /Game/.../Environment/Warsaw/Death.
Meshes and materials are only made anew when missing or when DEA_AGAIN names them (comma list).
"""
import json
import math
import os
import sys
import time

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death")
import wait_free

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawDeath/"
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death"
TESTS = ROOT + "/Tests"
MESHES, MATS, TEX = ROOT + "/Meshes", ROOT + "/Materials", ROOT + "/Textures"
FARM = "/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops"
ZIL = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Meshes/"
STEPS = os.environ.get("DEA_STEPS", "textures,materials,meshes,blueprints").split(",")
ONLY = [a for a in os.environ.get("DEA_ONLY", "").split(",") if a]
AGAIN = [a for a in os.environ.get("DEA_AGAIN", "").split(",") if a]
NAMES = ["GrainHeap", "Mound", "Ears_A", "Ears_B", "Ears_C"]
LODS = {"GrainHeap": [(1, 1), (.4, .1)], "Mound": [(1, 1), (.42, .25), (.14, .1)], "Ears_A": [(1, 1), (.45, .09), (.17, .04)]}

mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
fails = []


def say(text):
    unreal.log("WARDEA " + str(text))


def check(ok, what):
    if not ok:
        fails.append(what)
        unreal.log_error("WARDEA_FAIL " + what)
    return ok


def save(path):
    """One more try after five seconds, for an editor that only looks at the file; an editor never waits longer than that."""
    if eal.save_asset(path, False):
        return True
    time.sleep(5)
    return eal.save_asset(path, False)


def wanted(path):
    name = path.rsplit("/", 1)[1]
    return not eal.does_asset_exist(path) or name in AGAIN or "all" in AGAIN


def files_are_free():
    """Nobody may have the named files open: a game on Ger_Warschau holds them, and half an import is worse than none. Tests once and never
    waits: an open editor keeps its slot. The waiting is done outside, by wait_free.py."""
    folder = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + ROOT[6:]
    held = wait_free.held_files(folder, AGAIN + ONLY)
    return check(not held, "files in use, nothing changed: %s" % held)


# ---------------------------------------------------------------------------------------------- textures
def textures():
    for name in NAMES:
        for kind in "NM":
            asset = "T_WAR_DEA_%s_%s" % (name, kind)
            if not wanted(TEX + "/" + asset):
                continue
            task = unreal.AssetImportTask()
            for k, v in dict(filename=SRC + "Textures/%s.png" % asset, destination_path=TEX, destination_name=asset, automated=True,
                             replace_existing=True, save=False).items():
                task.set_editor_property(k, v)
            tools.import_asset_tasks([task])
            t = unreal.load_asset(TEX + "/" + asset)
            if not check(t, "texture " + asset):
                continue
            C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
            t.set_editor_property("srgb", False)
            t.set_editor_property("compression_settings", C.TC_NORMALMAP if kind == "N" else C.TC_MASKS)
            t.set_editor_property("lod_group", G.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else G.TEXTUREGROUP_WORLD)
            check(eal.save_asset(TEX + "/" + asset, False), "save " + asset)
            say("texture " + asset)
    plot_texture()


def plot_texture():
    """Painted sign, wood, rags and cord of the trial plots."""
    asset = "T_WAR_DEA_Plot_D"
    if not wanted(TEX + "/" + asset):
        return
    task = unreal.AssetImportTask()
    for k, v in dict(filename=SRC + "Textures/%s.png" % asset, destination_path=TEX, destination_name=asset, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    tools.import_asset_tasks([task])
    if check(unreal.load_asset(TEX + "/" + asset), "texture " + asset):
        check(eal.save_asset(TEX + "/" + asset, False), "save " + asset)
        say("texture " + asset)


# ---------------------------------------------------------------------------------------------- materials
class Graph:
    """Small helper around one material: nodes, links and custom code by name."""

    def __init__(self, material):
        self.m = material

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.m, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, a, out, b, pin):
        check(mel.connect_material_expressions(a, out, b, pin), "link %s.%s to %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def scalar(self, name, value, group, y, x=-1700):
        return self.node("ScalarParameter", x, y, parameter_name=name, default_value=value, group=group)

    def vector(self, name, value, group, y, x=-1700):
        return self.node("VectorParameter", x, y, parameter_name=name, default_value=unreal.LinearColor(*value), group=group)

    def custom(self, code, kind, x, y, title, **sources):
        e = self.node("Custom", x, y, code=code, output_type=getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % kind), description=title)
        pins = []
        for name in sources:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        e.set_editor_property("inputs", pins)
        for name, source in sources.items():
            a, out = source if isinstance(source, tuple) else (source, "")
            self.link(a, out, e, name)
        return e

    def to_pixel(self, source, x, y):
        e = self.node("VertexInterpolator", x, y)
        self.link(source, "", e, "")
        return e

    def mask(self, source, channels, x, y):
        e = self.node("ComponentMask", x, y, **{c: c in channels for c in "rgba"})
        self.link(source, "", e, "")
        return e

    def out(self, source, pin, prop):
        check(mel.connect_material_property(source, pin, getattr(unreal.MaterialProperty, prop)), "output " + prop)


LIFE = """
// x = grown (0..1), y = withered (0..1). Times are world seconds, written once per instance by AWarsawGrainBloom.
return float2(saturate((T - Birth) / max(GrowSeconds, 0.01)), saturate((T - Death) / max(WitherSeconds, 0.01)));
"""
SHAPE = """
// Swells up out of its own root with a small overshoot, sinks and shrinks when it dries. Local axes, cm.
float g = smoothstep(0.0, 1.0, Life.x);
float w = smoothstep(0.0, 1.0, Life.y);
float up = g * (1.0 + 0.12 * sin(g * 3.1416)) * lerp(1.0, WitherHeight, w);
float wide = saturate(g * 1.6) * lerp(1.0, WitherWidth, w);
return P * (float3(wide, wide, up) - 1.0);
"""
BEAT = """
// A slow swell that climbs from root to tip; neighbours are out of step.
float x = frac(T * Rate + dot(Where.xy, float2(0.00071, 0.00053)) - Height * 0.25);
float beat = smoothstep(0.0, 0.3, x) * (1.0 - smoothstep(0.3, 0.95, x));
return beat * Life.x * (1.0 - Life.y);
"""
SURFACE = """
// The dry (or, for grain, the rotten) side creeps in from the furrows, so nothing changes colour all at once.
float w = saturate(Life.y * 1.7 - (1.0 - M.g) * 0.7);
float3 colour = lerp(lerp(Flesh, Vessel, M.g), lerp(DryFlesh, DryVessel, M.g), w) * lerp(0.3, 1.0, M.r);
return float4(colour, lerp(lerp(RoughFlesh, RoughVessel, M.g), RoughDry, w));
"""


def growth_master():
    path = MATS + "/M_WAR_DEA_Growth"
    if not wanted(path):
        return
    material = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset("M_WAR_DEA_Growth", MATS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(40):
        if mel.get_num_material_expressions(material) == 0:
            break
        mel.delete_all_material_expressions(material)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    g = Graph(material)
    look, move = "1 Look", "2 Movement"
    maps = [g.node("TextureSampleParameter2D", -1300, y, parameter_name=n, group=look, texture=unreal.load_asset(TEX + "/T_WAR_DEA_Mound_" + k),
                   sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + s)) for n, k, s, y in (("NormalMap", "N", "NORMAL", -900), ("MaskMap", "M", "MASKS", -600))]
    normal, masks = maps
    time, colour = g.node("Time", -1700, 900), g.node("VertexColor", -1700, 1700)
    data = [g.node("PerInstanceCustomData", -1700, 1000 + n * 90, data_index=n, const_default_value=v) for n, v in enumerate((-1000.0, 1.0, 1.0e7, 1.0))]
    life = g.custom(LIFE, 2, -1300, 1000, "grown, withered", T=time, Birth=data[0], GrowSeconds=data[1], Death=data[2], WitherSeconds=data[3])
    local = g.node("LocalPosition", -1700, 1450, local_origin=unreal.LocalPositionOrigin.INSTANCE, included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    shape = g.custom(SHAPE, 3, -1000, 1300, "grows and slumps", P=local, Life=life, WitherHeight=g.scalar("WitherHeight", .55, move, 1540),
                     WitherWidth=g.scalar("WitherWidth", .92, move, 1620))
    turn = g.node("Transform", -750, 1300, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(shape, "", turn, "")
    where = g.node("WorldPosition", -1700, 1850, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    beat = g.custom(BEAT, 1, -1000, 1700, "beat", T=time, Rate=g.scalar("SwellRate", .4, move, 1940), Where=where, Height=(colour, "A"), Life=life)
    swell = g.custom("return N * Beat * Amount * Weight;", 3, -750, 1700, "swell", N=g.node("VertexNormalWS", -1000, 1900), Beat=beat,
                     Amount=g.scalar("SwellAmount", 6.0, move, 2020), Weight=(colour, "R"))
    offset = g.node("Add", -500, 1450)
    g.link(turn, "", offset, "A")
    g.link(swell, "", offset, "B")
    check(unreal.NomadicDeployEditorLibrary.connect_world_position_offset(offset, ""), "world position offset")
    life_px, beat_px = g.to_pixel(life, -1000, 1050), g.to_pixel(beat, -750, 1850)
    surface = g.custom(SURFACE, 4, -800, -700, "wet to dry", M=(masks, "RGB"), Life=life_px,
                       Flesh=g.vector("FleshColor", (.016, .0070, .019, 1), look, -500), Vessel=g.vector("VesselColor", (.036, .0090, .032, 1), look, -400),
                       DryFlesh=g.vector("DryFleshColor", (.050, .042, .041, 1), look, -300), DryVessel=g.vector("DryVesselColor", (.034, .028, .029, 1), look, -200),
                       RoughFlesh=g.scalar("RoughnessFlesh", .42, look, -100), RoughVessel=g.scalar("RoughnessVessel", .21, look, -20),
                       RoughDry=g.scalar("RoughnessDry", .88, look, 60))
    g.out(g.mask(surface, "rgb", -500, -700), "", "MP_BASE_COLOR")
    g.out(g.mask(surface, "a", -500, -600), "", "MP_ROUGHNESS")
    g.out(g.scalar("Specular", .4, look, 140), "", "MP_SPECULAR")
    g.out(normal, "RGB", "MP_NORMAL")
    g.out(masks, "R", "MP_AMBIENT_OCCLUSION")
    glow = g.custom("return Colour * (M.b * Strength * (0.45 + 0.55 * Beat) * saturate(1.0 - Life.y * 1.5) * Life.x);", 3, -800, -200, "light in the cracks",
                    M=(masks, "RGB"), Colour=g.vector("GlowColor", (.25, .019, .225, 1), look, 220), Strength=g.scalar("GlowStrength", 1.0, look, 320), Beat=beat_px, Life=life_px)
    g.out(glow, "", "MP_EMISSIVE_COLOR")
    mel.recompile_material(material)
    check(eal.save_asset(path, False), "save " + path)
    say("master growth, nodes %d" % mel.get_num_material_expressions(material))


GOLD = {"FleshColor": (.225, .183, .122), "VesselColor": (.115, .088, .058), "DryFleshColor": (.022, .010, .021), "DryVesselColor": (.034, .010, .031)}
ROTTEN = {"FleshColor": (.058, .040, .023), "VesselColor": (.026, .016, .013), "DryFleshColor": (.022, .010, .021), "DryVesselColor": (.034, .010, .031)}
INSTANCES = {
    "GrainRotten": (dict(RoughnessFlesh=.7, RoughnessVessel=.5, RoughnessDry=.34, GlowStrength=0.0, SwellAmount=0.0, WitherHeight=1.25, WitherWidth=1.06), ROTTEN),
    "GrainHeap": (dict(RoughnessFlesh=.86, RoughnessVessel=.9, RoughnessDry=.34, GlowStrength=0.0, SwellAmount=0.0, WitherHeight=1.25, WitherWidth=1.06), GOLD),
    "Mound": (dict(SwellAmount=9.0, SwellRate=.32, GlowStrength=1.0, WitherHeight=.52, WitherWidth=.95), {}),
    "Ears_A": (dict(SwellAmount=2.5, SwellRate=.45, GlowStrength=1.0, WitherHeight=.62, WitherWidth=1.1), {}),
    "Ears_B": (dict(SwellAmount=2.5, SwellRate=.45, GlowStrength=1.0, WitherHeight=.55, WitherWidth=1.15), {}),
    "Ears_C": (dict(SwellAmount=2.5, SwellRate=.45, GlowStrength=1.0, WitherHeight=.5, WitherWidth=1.15), {})}


def make_instance(name, parent):
    path = MATS + "/" + name
    if not eal.does_asset_exist(path):
        tools.create_asset(name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    instance = unreal.load_asset(path)
    mel.set_material_instance_parent(instance, parent)
    return instance


def instances():
    parent = unreal.load_asset(MATS + "/M_WAR_DEA_Growth")
    for name, (scalars, colours) in INSTANCES.items():
        if not wanted(MATS + "/MI_WAR_DEA_" + name):
            continue
        instance = make_instance("MI_WAR_DEA_" + name, parent)
        for k, v in scalars.items():
            mel.set_material_instance_scalar_parameter_value(instance, k, v)
            check(abs(mel.get_material_instance_scalar_parameter_value(instance, k) - v) < 1e-4, "%s %s" % (name, k))
        for k, v in colours.items():
            mel.set_material_instance_vector_parameter_value(instance, k, unreal.LinearColor(*v, 1))
        for k, kind in (("NormalMap", "N"), ("MaskMap", "M")):
            mel.set_material_instance_texture_parameter_value(instance, k, unreal.load_asset("%s/T_WAR_DEA_%s_%s" % (TEX, "GrainHeap" if name == "GrainRotten" else name, kind)))
        mel.update_material_instance(instance)
        check(eal.save_asset(MATS + "/MI_WAR_DEA_" + name, False), "save MI " + name)
    say("instances %d" % len(INSTANCES))


PATCH = """
// How far the sickness is at this spot, 0 to 1: patches that grow and join.
float b = lerp(From, To, saturate((T - Start) / max(Seconds, 0.1)));
float patch = N1 * 0.6 + N2 * 0.4;
return smoothstep(patch - 0.13, patch + 0.13, b * 1.3 - 0.15);
"""
STRAW = """
// Old, grey straw instead of ripe wheat.
float light = dot(Base, float3(0.3, 0.55, 0.15));
// Light ears, dark inside: the blades read as strokes. Trampled straw lies dull.
float depth = lerp(LowShade, 1.2, smoothstep(5.0, 62.0, Height));
float3 colour = lerp(light.xxx, Base, Saturation) * Tint * Brightness * depth;
// Large soft differences inside a field: greener, greyer, thinner and paler. D1 and D2 are slow noises, 0 to 1.
colour *= lerp(1.0, float3(0.92, 0.95, 0.74), 0.6 * smoothstep(0.55, 0.80, D1));
colour *= lerp(1.0, float3(0.80, 0.80, 0.82), 0.7 * smoothstep(0.55, 0.80, D2));
colour *= lerp(0.74, 1.20, saturate(D2 * 0.6 + (1.0 - D1) * 0.4));
return lerp(Base, colour, Plant);
"""
BLIGHT = """
// Brown at the rim of a patch, dead black-brown ears inside. No purple: that belongs to the living growth.
float k = Patch * Plant;
float light = dot(Base, float3(0.3, 0.55, 0.15));
float3 colour = lerp(Base, light * float3(0.86, 0.56, 0.36), smoothstep(0.0, 0.45, k));
colour = lerp(colour, light * float3(0.20, 0.145, 0.115) + float3(0.004, 0.003, 0.002), smoothstep(0.35, 0.95, k));
return float4(colour, k);
"""
FURROWS = """
// Tilled ground in the rows of the plants; its edge is worn. W in cm, Size = half length, half width, row spacing.
float2 d = W.xy - Centre.xy;
float2 p = float2(dot(d, Axis.xy), dot(d, float2(-Axis.y, Axis.x)));
float ridge = 0.5 + 0.5 * cos((p.y - FirstRow + (N2 - 0.5) * 34.0) * 6.28318 / Size.z);
float3 colour = Soil * lerp(Furrow, Ridge, ridge) * lerp(0.86, 1.12, N1);
float2 room = Size.xy + 60.0 - abs(p);
float edge = smoothstep(0.0, 1.0, (min(room.x, room.y) - N2 * 70.0) / 190.0);
return float4(colour, edge * Strength);
"""


def wheat_material():
    path = MATS + "/M_WAR_DEA_Wheat"
    if not wanted(path):
        return
    old = TESTS + "/M_DEA_WheatRound5"
    if not eal.does_asset_exist(old):          # the wheat of round 5, kept to compare the frame time
        check(eal.duplicate_asset(path, old) and eal.save_asset(old, False), "keep the material of round 5")
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    material = eal.duplicate_asset(FARM + "/Materials/M_FarmCrops", path)
    if not check(material, "copy of M_FarmCrops"):
        return
    g, P = Graph(material), unreal.MaterialProperty
    base = mel.get_material_property_input_node(material, P.MP_BASE_COLOR)
    rough = mel.get_material_property_input_node(material, P.MP_ROUGHNESS)
    if not check(base and rough, "the outputs of the copy"):
        return
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)          # blades are real geometry, no mask to blur into a disc
    group = "Blight"
    world = g.node("WorldPosition", -1600, -2100, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    noise, noise_vertex = [], []
    for n, size in enumerate((1500.0, 380.0)):
        uv = g.custom("return P.xy / Size;", 2, -1300, -2100 + n * 150, "noise %d cm" % size, P=world, Size=g.scalar("BlightPatch%d" % (n + 1), size, group, -2100 + n * 150, -1600))
        s = g.node("TextureSampleParameter2D", -1000, -2100 + n * 150, parameter_name="BlightNoise%d" % (n + 1), group=group,
                   texture=unreal.load_asset(FARM + "/Textures/T_FarmCrops_FieldNoise"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        g.link(uv, "", s, "UVs")
        noise.append((s, "R"))
        s = g.node("TextureSampleParameter2D", -1000, -2700 + n * 150, parameter_name="BlightNoise%d" % (n + 1), group=group,
                   texture=unreal.load_asset(FARM + "/Textures/T_FarmCrops_FieldNoise"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE,
                   mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=0)
        g.link(uv, "", s, "UVs")
        noise_vertex.append((s, "R"))
    mar = [e for e in [mel.get_material_property_input_node(material, P.MP_METALLIC)] if e][0]
    plant = g.custom("return saturate(A * 2.0);", 1, -700, -1700, "only plants", A=(mar, "A"))
    clock = dict(T=g.node("Time", -700, -1600), From=g.scalar("BlightFrom", 0.0, group, -1500, -700), To=g.scalar("BlightTo", 0.0, group, -1420, -700),
                 Start=g.scalar("BlightStart", 0.0, group, -1340, -700), Seconds=g.scalar("BlightSeconds", 90.0, group, -1260, -700))
    patch = g.custom(PATCH, 1, -550, -2000, "patches", N1=noise[0], N2=noise[1], **clock)
    low = g.node("LocalPosition", -900, -1750, local_origin=unreal.LocalPositionOrigin.INSTANCE, included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    height = g.custom("return P.z;", 1, -750, -1750, "height on the plant", P=low)
    drift = []
    for n, size in enumerate((2700.0, 2100.0)):
        uv = g.custom("return P.xy / Size + %.2f;" % (.37 + .29 * n), 2, -1300, -2350 + n * 120, "drift %d cm" % size, P=world, Size=g.scalar("StrawDrift%d" % (n + 1), size, group, -2350 + n * 120, -1600))
        s = g.node("TextureSampleParameter2D", -1000, -2350 + n * 120, parameter_name="DriftNoise%d" % (n + 1), group=group,
                   texture=unreal.load_asset(FARM + "/Textures/T_FarmCrops_FieldNoise"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        g.link(uv, "", s, "UVs")
        drift.append((s, "R"))
    straw = g.custom(STRAW, 3, -550, -1800, "old straw", Base=base, Plant=plant, Height=height, D1=drift[0], D2=drift[1], LowShade=g.scalar("LowShade", .50, group, -900, -700), Tint=g.vector("StrawTint", (1.0, .93, .82, 1), group, -1180, -700),
                     Saturation=g.scalar("StrawSaturation", .60, group, -1060, -700), Brightness=g.scalar("StrawBrightness", .28, group, -980, -700))
    blight = g.custom(BLIGHT, 4, -400, -1900, "blight", Base=straw, Patch=patch, Plant=plant)
    colour = g.mask(blight, "rgb", -150, -1900)
    dead = g.mask(blight, "a", -150, -1800)
    g.out(colour, "", "MP_BASE_COLOR")
    # the light through a stalk follows its own colour, else the old straw glows like ripe wheat; dead straw lets none through
    lit = g.custom("return Colour * 0.35 * A * (1.0 - Dead);", 3, 50, -1700, "light through straw", Dead=dead, Colour=colour, A=(mar, "A"))
    g.out(lit, "", "MP_SUBSURFACE_COLOR")
    dull = g.custom("return lerp(Old, 0.95, Dead);", 1, 50, -1550, "dry and dull", Old=rough, Dead=dead)
    g.out(dull, "", "MP_ROUGHNESS")
    # dead plants sink and hang, each its own way, in the same patches
    local = g.node("LocalPosition", -700, -2900, local_origin=unreal.LocalPositionOrigin.INSTANCE, included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    seed = g.node("PerInstanceCustomData", -700, -2800, data_index=0, const_default_value=.5)
    patch_vertex = g.custom(PATCH, 1, -700, -2650, "patches, vertex stage", N1=noise_vertex[0], N2=noise_vertex[1], **clock)
    droop = g.custom("float d = Patch * (0.55 + 0.45 * Seed) * saturate(P.z / 110.0);\n"
                     "float a = Seed * 41.0;\nreturn float3(cos(a) * 20.0, sin(a) * 20.0, -30.0) * d;", 3, -400, -2800, "dead plants hang", P=local, Seed=seed, Patch=patch_vertex)
    check(unreal.NomadicDeployEditorLibrary.connect_world_position_offset(droop, ""), "wheat offset")
    mel.recompile_material(material)
    check(eal.save_asset(path, False), "save wheat master")
    instance = make_instance("MI_WAR_DEA_Wheat", material)
    for k in ("BlightFrom", "BlightTo"):
        mel.set_material_instance_scalar_parameter_value(instance, k, .3)                # what the editor view shows
    mel.update_material_instance(instance)
    check(eal.save_asset(MATS + "/MI_WAR_DEA_Wheat", False), "save MI wheat")
    say("wheat material, nodes %d" % mel.get_num_material_expressions(material))


def fresh(name):
    """An empty material of ours, made or emptied in place."""
    path = MATS + "/" + name
    material = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(40):
        if mel.get_num_material_expressions(material) == 0:
            break
        mel.delete_all_material_expressions(material)
    return material


def plot_materials():
    """Stakes, cord and sign; and the decal of tilled soil."""
    if wanted(MATS + "/M_WAR_DEA_Plot"):
        material = fresh("M_WAR_DEA_Plot")
        material.set_editor_property("used_with_instanced_static_meshes", True)
        material.set_editor_property("two_sided", True)
        g = Graph(material)
        d = g.node("TextureSampleParameter2D", -900, 0, parameter_name="Paint", texture=unreal.load_asset(TEX + "/T_WAR_DEA_Plot_D"))
        g.out(g.custom("return C * B;", 3, -500, 0, "worn", C=(d, "RGB"), B=g.scalar("Brightness", .8, "Look", 200, -900)), "", "MP_BASE_COLOR")
        g.out(g.scalar("Roughness", .88, "Look", 300, -900), "", "MP_ROUGHNESS")
        g.out(g.scalar("Specular", .25, "Look", 380, -900), "", "MP_SPECULAR")
        mel.recompile_material(material)
        check(eal.save_asset(MATS + "/M_WAR_DEA_Plot", False), "save plot material")
    if wanted(MATS + "/M_WAR_DEA_PlotSoil"):
        material = fresh("M_WAR_DEA_PlotSoil")
        material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        g, look = Graph(material), "Look"
        world = g.node("WorldPosition", -1700, 0)
        uv = [g.custom("return P.xy / %.1f;" % size, 2, -1400, n * 150, "%d cm" % size, P=world) for n, size in enumerate((1300.0, 260.0))]
        noise = [g.node("TextureSampleParameter2D", -1100, 250 * (n + 1), parameter_name="Noise%d" % (n + 1), texture=unreal.load_asset(FARM + "/Textures/T_FarmCrops_FieldNoise"),
                        sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE) for n in range(2)]
        for a, b in zip(uv, noise):
            g.link(a, "", b, "UVs")
        size = g.vector("PlotSize", (1000, 800, 150, 0), look, 900)
        ground = g.custom(FURROWS, 4, -600, 100, "furrows", W=world, Soil=g.vector("SoilColour", (.066, .054, .042, 1), look, 620), N1=(noise[0], "R"), N2=(noise[1], "R"),
                          Centre=g.vector("PlotCentre", (0, 0, 0, 0), look, 700), Axis=g.vector("PlotAxis", (1, 0, 0, 0), look, 800),
                          Size=size, FirstRow=(size, "A"), Furrow=g.scalar("FurrowBrightness", .86, look, 1000),
                          Ridge=g.scalar("RidgeBrightness", 1.06, look, 1080), Strength=g.scalar("SoilStrength", .92, look, 1160))
        g.out(g.mask(ground, "rgb", -300, 100), "", "MP_BASE_COLOR")
        g.out(g.mask(ground, "a", -300, 200), "", "MP_OPACITY")
        g.out(g.scalar("Specular", .1, look, 1300), "", "MP_SPECULAR")
        g.out(g.scalar("Roughness", .95, look, 1240), "", "MP_ROUGHNESS")
        mel.recompile_material(material)
        check(eal.save_asset(MATS + "/M_WAR_DEA_PlotSoil", False), "save soil material")
    say("plot materials")


# ---------------------------------------------------------------------------------------------- meshes
def options():
    o = unreal.FbxImportUI()
    for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True,
                     import_as_skeletal=False, import_materials=False, import_textures=False).items():
        o.set_editor_property(k, v)
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, import_uniform_scale=100.0,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        o.static_mesh_import_data.set_editor_property(k, v)
    return o


def meshes():
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for name in NAMES:
        path = "%s/SM_WAR_DEA_%s" % (MESHES, name)
        if not wanted(path):
            continue
        record = json.load(open(SRC + "Work/SM_WAR_DEA_%s.json" % name))
        if eal.does_asset_exist(path):                                      # never deleted: the frozen map and Blueprints point at it
            subsystem.remove_lods(unreal.load_asset(path))                  # importing over an asset with LODs leaves empty LODs
        task = unreal.AssetImportTask()
        for k, v in dict(filename=SRC + "FBX/SM_WAR_DEA_%s.FBX" % name, destination_path=MESHES, destination_name="SM_WAR_DEA_" + name, automated=True,
                         replace_existing=True, save=False, options=options()).items():
            task.set_editor_property(k, v)
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            tools.import_asset_tasks([task])
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
        mesh = unreal.load_asset(path)
        if not check(mesh, "mesh " + name):
            continue
        reduce = unreal.EditorScriptingMeshReductionOptions()
        reduce.set_editor_property("auto_compute_lod_screen_size", False)
        reduce.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(percent_triangles=p, screen_size=s)
                                                          for p, s in LODS.get(name, LODS["Ears_A"])])
        subsystem.set_lods(mesh, reduce)
        mesh.set_material(0, unreal.load_asset(MATS + "/MI_WAR_DEA_" + name))
        for side in ("positive_bounds_extension", "negative_bounds_extension"):
            mesh.set_editor_property(side, unreal.Vector(15, 15, 25 if name != "GrainHeap" else 5))
        subsystem.set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        triangles = [mesh.get_num_triangles(n) for n in range(subsystem.get_lod_count(mesh))]
        box = mesh.get_bounding_box()
        size = [round(box.max.x - box.min.x), round(box.max.y - box.min.y), round(box.max.z - box.min.z)]
        should = [round(record["max_cm"][n] - record["min_cm"][n]) for n in range(3)]
        check(all(abs(size[n] - should[n]) < 60 for n in range(3)), "%s size %s, Blender %s" % (name, size, should))
        check(len(triangles) == len(LODS.get(name, LODS["Ears_A"])) and all(b < a for a, b in zip(triangles, triangles[1:])), "%s LODs %s" % (name, triangles))
        check(subsystem.has_vertex_colors(mesh), name + " vertex colours")
        check(eal.save_asset(path, False), "save " + name)
        say("mesh %s tris %s size %s" % (name, triangles, size))


def trough():
    """The open bed of the wheat trials: the greenhouse kit's materials on a mesh of our own."""
    path, name = MESHES + "/SM_WAR_DEA_TestTrough", "SM_WAR_DEA_TestTrough"
    if not wanted(path):
        return
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    record = json.load(open(SRC + "Work/%s.json" % name))
    task = unreal.AssetImportTask()
    for k, v in dict(filename=SRC + "FBX/%s.FBX" % name, destination_path=MESHES, destination_name=name, automated=True, replace_existing=True,
                     save=False, options=options()).items():
        task.set_editor_property(k, v)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        tools.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(path)
    if not check(mesh, name):
        return
    slots = [str(s.material_slot_name) for s in mesh.static_materials]
    check(sorted(slots) == sorted(record["materials"]), "trough slots %s" % slots)
    for n, slot in enumerate(slots):
        kit = {"M_GH_Steel": "MI_GH_Steel"}.get(slot, slot)
        mesh.set_material(n, unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Kit/Materials/" + kit))
        check(mesh.get_material(n), "material of " + slot)
    box = mesh.get_bounding_box()
    size = [round(box.max.x - box.min.x), round(box.max.y - box.min.y), round(box.max.z - box.min.z)]
    check(abs(size[0] - 406) < 5 and abs(size[1] - 150) < 5, "trough size %s" % size)
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
    check(eal.save_asset(path, False), "save trough")
    say("trough size %s x %s..%s slots %s" % (size, round(box.min.x), round(box.max.x), slots))


def field_meshes():
    """Tufts, trampled straw, stake, cord and sign: one LOD each (about 100 triangles), no collision."""
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for short in ("WheatTuft_A", "WheatTuft_B", "WheatTuft_C", "WheatTrampled", "WheatLite_A", "WheatLite_B", "WheatLite_C", "PlotStake", "PlotCord", "PlotSign"):
        name = "SM_WAR_DEA_" + short
        path = MESHES + "/" + name
        if not wanted(path):
            continue
        record = json.load(open(SRC + "Work/%s.json" % name))
        task = unreal.AssetImportTask()
        for k, v in dict(filename=SRC + "FBX/%s.FBX" % name, destination_path=MESHES, destination_name=name, automated=True, replace_existing=True, save=False, options=options()).items():
            task.set_editor_property(k, v)
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            tools.import_asset_tasks([task])
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
        mesh = unreal.load_asset(path)
        if not check(mesh, name):
            continue
        mesh.set_material(0, unreal.load_asset(MATS + ("/MI_WAR_DEA_Wheat" if "Wheat" in short else "/M_WAR_DEA_Plot")))
        subsystem.set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        box = mesh.get_bounding_box()
        lo, hi = record["min_cm"], record["max_cm"]                         # the import mirrors Y
        off = max(abs(a - b) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), (lo[0], -hi[1], lo[2], hi[0], -lo[1], hi[2])))
        check(off < 3, "%s: %s..%s, Blender %s..%s" % (name, box.min, box.max, record["min_cm"], record["max_cm"]))
        check(eal.save_asset(path, False), "save " + name)
        say("mesh %s tris %d, off by %.1f cm" % (name, mesh.get_num_triangles(0), off))


# ---------------------------------------------------------------------------------------------- Blueprints and data
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def make_bp(name, parent, folder=ROOT):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        bp = unreal.load_asset(path)
        check(bp, "load " + name)
        return bp
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    bp = tools.create_asset(name, folder, unreal.Blueprint, factory)
    check(bp, "blueprint " + name)
    return bp


def component(bp, name):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDL.get_data(handle)
        found = SDL.get_object_for_blueprint(data, bp)
        # A native part is known by its variable (M_Grain) or by its own name (Grain, with a suffix in a template).
        if name in (str(SDL.get_variable_name(data)), "M_" + (found.get_name().split("_")[0] if found else "")):
            return found
    check(False, "component %s of %s" % (name, bp.get_name()))


def add_mesh(bp, name, mesh, at, turn=(0, 0, 0), scale=1.0, material=None, skeletal=False, collision=False, movable=False):
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    root = handles[0]
    known = [h for h in handles if str(SDL.get_variable_name(SDL.get_data(h))) == name]
    kind = unreal.SkeletalMeshComponent if skeletal else unreal.StaticMeshComponent
    if known:
        handle = known[0]
    else:
        handle, why = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=kind, blueprint_context=bp))
        if not check(SDL.is_handle_valid(handle), "add %s: %s" % (name, why)):
            return None
        SDS.rename_subobject(handle, unreal.Text(name))
    c = SDL.get_object_for_blueprint(SDL.get_data(handle), bp)
    asset = unreal.load_asset(mesh)
    check(asset, "mesh " + mesh)
    if skeletal:
        c.set_editor_property("skeletal_mesh_asset", asset)
    else:
        c.set_editor_property("static_mesh", asset)
        # a static part cannot hang on a movable root: it would stay at the map origin
        c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE if movable else unreal.ComponentMobility.STATIC)
    if material:
        c.set_editor_property("override_materials", [material])
    c.set_editor_property("relative_location", unreal.Vector(*at))
    c.set_editor_property("relative_rotation", unreal.Rotator(roll=turn[0], pitch=turn[1], yaw=turn[2]))
    c.set_editor_property("relative_scale3d", unreal.Vector(scale, scale, scale) if not isinstance(scale, tuple) else unreal.Vector(*scale))
    c.set_editor_property("can_ever_affect_navigation", collision)
    c.set_collision_profile_name("BlockAll" if collision else "NoCollision")
    return c


def finish_bp(bp, **defaults):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in defaults.items():
        cdo.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    path = bp.get_path_name().split(".")[0]
    if not ONLY or path.rsplit("/", 1)[1] in ONLY:
        check(save(path), "save " + path)
        say("blueprint " + path.rsplit("/", 1)[1])
    return unreal.load_object(None, path + "." + path.rsplit("/", 1)[1] + "_C")


def crop_layout(row, plant, jitter, inset, small, large, seed, missing=.02):
    l = unreal.CrushableCropLayout()
    for k, v in dict(row_spacing=row, plant_spacing=plant, position_jitter=jitter, edge_inset=inset, missing_plant_chance=missing, min_scale=small,
                     max_scale=large, random_yaw=True, flip_half_of_row_plants=False, yaw_jitter_degrees=6, random_seed=seed).items():
        l.set_editor_property(k, v)
    return l


def crop_variants(kind="WheatTuft"):
    """Fans of blades in three shapes; what is run over becomes loose straw."""
    out = []
    for letter, weight in (("A", 4.0), ("B", 4.0), ("C", 2.0)):
        v = unreal.CrushableCropVariant()
        v.set_editor_property("intact_mesh", unreal.load_asset(MESHES + "/SM_WAR_DEA_%s_%s" % (kind, letter)))
        v.set_editor_property("crushed_mesh", unreal.load_asset(MESHES + "/SM_WAR_DEA_WheatTrampled"))
        v.set_editor_property("weight", weight)
        out.append(v)
    return out


def plot_look():
    look = unreal.WarsawPlotLook()
    for k, v in dict(stake_mesh="PlotStake", cord_mesh="PlotCord", sign_mesh="PlotSign").items():
        look.set_editor_property(k, unreal.load_asset(MESHES + "/SM_WAR_DEA_" + v))
    look.set_editor_property("soil_material", unreal.load_asset(MATS + "/M_WAR_DEA_PlotSoil"))
    return look


def dead_ground():
    """The circles of WarsawPurpleDeath.md: Citadel, pocket yards, crossings, HQ, Radixite."""
    out = []
    for x, y, r in ((19500, -17000, 9000), (7300, -12600, 3500), (-13500, -27500, 3500), (-10800, -500, 3500), (-3500, 12635, 2000), (-14000, 14300, 2000),
                    (8500, 2263, 2000), (-5500, 4627, 2000), (-16500, 6966, 2000), (9500, 30500, 6000), (1500, 34800, 2500), (2500, 6781, 2500), (-1000, -23800, 2500)):
        d = unreal.WarsawDeadGround()
        d.set_editor_property("centre", unreal.Vector2D(x, y))
        d.set_editor_property("radius_cm", r)
        out.append(d)
    return out


def tuning():
    path = ROOT + "/DA_WAR_PurpleDeath"
    if not eal.does_asset_exist(path):
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.WarsawDeathTuning)
        tools.create_asset("DA_WAR_PurpleDeath", ROOT, unreal.WarsawDeathTuning, factory)
    return unreal.load_asset(path)


def lying(low, high, roll):
    """Height of the origin that lets a box rolled about X rest on the ground."""
    a = math.radians(roll)
    return -min(y * math.sin(-a) + z * math.cos(a) for y in (low[1], high[1]) for z in (low[2], high[2]))


def blueprints():
    data = tuning()
    bloom = make_bp("BP_WAR_DEA_Bloom", unreal.WarsawGrainBloom)
    component(bloom, "M_Grain").set_editor_property("static_mesh", unreal.load_asset(MESHES + "/SM_WAR_DEA_GrainHeap"))
    component(bloom, "M_Mound").set_editor_property("static_mesh", unreal.load_asset(MESHES + "/SM_WAR_DEA_Mound"))
    bloom_class = finish_bp(bloom, ear_meshes=[unreal.load_asset(MESHES + "/SM_WAR_DEA_Ears_" + l) for l in "ABC"])
    data.set_editor_property("bloom_class", bloom_class)
    data.set_editor_property("dead_ground", dead_ground())
    data.set_editor_property("bloom_hits", 8.0)
    if hasattr(data, "quiet_range_cm"):  # not in a game DLL from before this rule
        data.set_editor_property("quiet_range_cm", 9500.0)
    if not ONLY or "DA_WAR_PurpleDeath" in ONLY:
        check(save(ROOT + "/DA_WAR_PurpleDeath"), "save data asset")
        unreal.log("WARDEA data asset: bloom hits %s, quiet range %s" % (data.get_editor_property("bloom_hits"), getattr(data, "quiet_range_cm", "missing")))

    wheat = unreal.load_asset(MATS + "/MI_WAR_DEA_Wheat")
    crush = unreal.get_default_object(unreal.load_object(None, FARM + "/BP_CropField_Wheat.BP_CropField_Wheat_C"))
    common = dict(variants=crop_variants(), material_override=wheat, crush_destruction_type=crush.get_editor_property("crush_destruction_type"),
                  crush_fx=crush.get_editor_property("crush_fx"))
    finish_bp(make_bp("BP_WAR_DEA_TrialWheat", unreal.WarsawBlightField), layout=crop_layout(95, 34, .24, 15, .62, 1.3, 1976, .06), rectangle_cm=unreal.Vector2D(2400, 1700),
              edge_notch_cm=220.0, num_lanes=1, num_flat_spots=12, trampled_edge_cm=180.0, plot_look=plot_look(), **common)

    # For measuring only: the same field with half the blades, and the field of round 5 (crowns of the farm maps).
    field = dict(common, rectangle_cm=unreal.Vector2D(2400, 1700), plot_look=plot_look(), num_lanes=1, edge_notch_cm=220.0, trampled_edge_cm=180.0)
    finish_bp(make_bp("BP_DEA_WheatLite", unreal.WarsawBlightField, TESTS), layout=crop_layout(95, 34, .24, 15, .62, 1.3, 1976, .06), num_flat_spots=12, **dict(field, variants=crop_variants("WheatLite")))
    old = []
    for letter in "ABC":
        v = unreal.CrushableCropVariant()
        v.set_editor_property("intact_mesh", unreal.load_asset(FARM + "/Meshes/SM_Wheat_" + letter))
        v.set_editor_property("crushed_mesh", unreal.load_asset(FARM + "/Meshes/SM_Wheat_Crushed"))
        old.append(v)
    finish_bp(make_bp("BP_DEA_WheatRound5", unreal.WarsawBlightField, TESTS), layout=crop_layout(98, 46, .24, 15, .42, .76, 1976, .08), num_flat_spots=2,
              **dict(field, variants=old, material_override=unreal.load_asset(TESTS + "/M_DEA_WheatRound5")))

    bed = make_bp("BP_WAR_DEA_TestBed", unreal.WarsawBlightField)
    add_mesh(bed, "Tray", MESHES + "/SM_WAR_DEA_TestTrough", (0, 0, 0), movable=True)
    finish_bp(bed, layout=crop_layout(34, 26, .18, 22, .34, .52, 1945), rectangle_cm=unreal.Vector2D(380, 135), follows_mission=False, vehicle_scan_interval=10.0,
              standing_plants_cast_shadow=False, **common)

    wreck = unreal.load_asset(ZIL + "SM_Destroyed_Zil").get_bounding_box()
    say("Zil wreck box %s %s" % (wreck.min, wreck.max))
    height = lying((wreck.min.x, wreck.min.y, wreck.min.z), (wreck.max.x, wreck.max.y, wreck.max.z), 96) - 14
    truck = make_bp("BP_WAR_DEA_FirstTruck", unreal.WarsawDeathSite)
    add_mesh(truck, "Wreck", ZIL + "SM_Destroyed_Zil", (0, 0, height), (96, 0, 0), collision=True)
    finish_bp(truck, tuning=data, opens_in=unreal.WarsawDeathPhase.PRAGA, reach_cm=900.0, front_cm_per_second=90.0, grain_offset=unreal.Vector(-150, 430, 0))

    grain = unreal.load_asset(MATS + "/MI_WAR_DEA_GrainRotten")
    barge = make_bp("BP_WAR_DEA_BargeGrain", unreal.WarsawDeathSite)
    for n, (x, y, yaw, scale) in enumerate(((-420, 330, 80, 1.15), (480, 300, 110, .95), (60, 260, 95, 1.3))):
        add_mesh(barge, "Grain%d" % n, MESHES + "/SM_WAR_DEA_GrainHeap", (x, y, 0), (0, 0, yaw), scale, grain)
    finish_bp(barge, tuning=data, opens_in=unreal.WarsawDeathPhase.VISTULA, reach_cm=2000.0, front_cm_per_second=.6, grain_offset=unreal.Vector(0, 620, 0))


READY = files_are_free()
for step, work in (("textures", textures), ("materials", growth_master), ("materials", instances), ("materials", wheat_material), ("materials", plot_materials),
                   ("meshes", meshes), ("meshes", trough), ("meshes", field_meshes),
                   ("blueprints", blueprints)):
    if step in STEPS and READY:
        try:
            work()
        except Exception as error:
            import traceback
            check(False, "%s: %s" % (work.__name__, traceback.format_exc()))
say("DONE fails=%d %s" % (len(fails), fails))
