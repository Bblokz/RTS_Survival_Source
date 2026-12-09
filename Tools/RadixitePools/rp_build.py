"""Radixite crater pools (owner pick 2026-12-09: concepts 3 Siedetopf, 4 Spaltquelle, 5 Trichterkette from
Docs/Concepts/RadixiteCraterPools/v01). Headless asset build:

    sh Source/Tools/RadixitePools/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/RadixitePools/rp_build.py build

Inputs from the Blender kit (CustomMapItems/Environment/RadixiteCraterPools: rcp_kit.py, rcp_textures.py):
    Kit/<3|4|5>/SM_RadixitePool_<Name>(.fbx|_Liquid.fbx), T_RadixitePool_<Name>_Mask.png, kit.json
    Kit/Textures/T_RadixiteMolten_Mask.png, T_RadixiteMolten_N.png
Builds under /Game/RTS_Survival/Blueprints/Environment/RadixitePools:
    Textures/  the pool masks (R glaze, G glowing veins, B scorch, A pool shore; clamp) + molten mask/normal (wrap)
    Materials/ M_RadixiteMolten (lit PBR liquid: two panning melt layers, drifting crust plates with hot seams,
               bubbles that swell and pop via WPO), M_RadixitePool_Ground (crater rock + glaze + glowing veins),
               M_RadixitePool_Decal (the same, projected on the landscape around the piece), sprite materials
    FX/        NS_RadixitePool_Boil / _Seep / _Pool (stateless Niagara, built by RTS.ImpactVfx.BuildFromRecipe)
    Meshes/    SM_RadixitePool_<Name>, SM_RadixitePool_<Name>_Liquid
    BP_RadixitePool_<Name>: crater mesh, liquid, glaze decal, Niagara, glow lights, nav blocks and a
               URadixitePoolCrystalsComponent that spawns harvestable Resource_Radixite_Crystal_NoDecal crystals on
               every rim spot (kit "deco") and field spot (kit "field", thinned) at BeginPlay and regrows them.
               The rim spots also get editor-only preview meshes so the pool reads right in the level editor.
Mode "bp" rebuilds only the Blueprints from the existing meshes and material instances.
Mode "look" rebuilds materials, instances, Niagara and Blueprints from the imported textures and meshes (no imports).
"""
import json
import os
import sys

import unreal

KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/RadixiteCraterPools/Kit/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/RadixitePools"
TEX = HOME + "/Textures"
MAT = HOME + "/Materials"
MESH = HOME + "/Meshes"
FX = HOME + "/FX"
CRYSTALS = "/Game/RTS_Survival/Blueprints/Resources/Crystals/"
CRYSTAL_BP = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal"
# Field spots closer than this to a kept spot are dropped (rp_place used 4 m); rim spots count as kept.
FIELD_SPACING_CM = 400.0
# Rim spots closer than this to a kept rim spot are dropped: each crystal needs room for its harvest ring.
RIM_SPACING_CM = 250.0
# A rim spot farther than this from where a medium tank's hull centre can stand (outside the nav blocks grown by
# TANK_NAV_RADIUS_CM) is moved outward to this distance: deeper crystals were cut from over 9 m away (2026-12-09 test).
TANK_NAV_RADIUS_CM = 160.0
MAX_RIM_DEPTH_CM = 350.0
RECIPE_FILE = "D:/UE5Projects/RTS_Survival/Saved/RadixitePools/rp_recipe.json"
EFFECT_TYPE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NET_BerlinAtmosphere"
FOUNTAIN = "/Niagara/DefaultAssets/Templates/Systems/FountainLightweight"
PUFFS = "/Game/RTS_Survival/Blueprints/Environment/AmbientFx/T_AmbientDust_Puffs"
POOLS = {"3": "Siedetopf", "4": "Spaltquelle", "5": "Trichterkette"}

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary


def log(text):
    print("RP_BUILD " + str(text))


def save(asset):
    ok = EAL.save_loaded_asset(asset, False)
    if not ok:
        log("SAVE FAILED " + asset.get_path_name())
    return ok


def kit(k):
    with open(KIT + k + "/kit.json") as handle:
        return json.load(handle)


# ---- textures ------------------------------------------------------------------------------------------------------
def import_texture(path, folder, name, kind):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    TOOLS.import_asset_tasks([task])
    tex = unreal.load_asset(folder + "/" + name)
    assert tex is not None, "texture import failed " + path
    tex.set_editor_property("srgb", False)
    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", True)      # written OpenGL style
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    if kind == "clamp":
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    save(tex)
    return tex


def import_textures():
    out = {"mol": import_texture(KIT + "Textures/T_RadixiteMolten_Mask.png", TEX, "T_RadixiteMolten_Mask", "wrap"),
           "moln": import_texture(KIT + "Textures/T_RadixiteMolten_N.png", TEX, "T_RadixiteMolten_N", "normal")}
    for k, name in POOLS.items():
        out[k] = import_texture(KIT + "%s/T_RadixitePool_%s_Mask.png" % (k, name), TEX,
                                "T_RadixitePool_%s_Mask" % name, "clamp")
    log("textures %s" % sorted(out))
    return out


# ---- material helpers ------------------------------------------------------------------------------------------------
def fresh_material(folder, name):
    path = folder + "/" + name
    if EAL.does_asset_exist(path):
        material = unreal.load_asset(path)
        for _ in range(20):
            if MEL.get_num_material_expressions(material) == 0:
                break
            MEL.delete_all_material_expressions(material)
        return material
    return TOOLS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def node(material, cls, x, y, **props):
    e = MEL.create_material_expression(material, getattr(unreal, "MaterialExpression" + cls), x, y)
    for key, value in props.items():
        e.set_editor_property(key, value)
    return e


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def out(a, a_out, prop):
    if not MEL.connect_material_property(a, a_out, prop):
        raise RuntimeError("output link failed %s -> %s" % (a.get_name(), prop))


class Graph:
    """Shared inputs (parameters, UV, time) wired into several Custom nodes that each return one output."""

    def __init__(self, m):
        self.m = m
        self.inputs = {}
        self.y = 0

    def param(self, name, kind, value, group="Pool"):
        x, y = -1600, self.y
        self.y += 140
        if kind == "scalar":
            e = node(self.m, "ScalarParameter", x, y, parameter_name=name, default_value=float(value), group=group)
        elif kind == "vector":
            e = node(self.m, "VectorParameter", x, y, parameter_name=name, default_value=unreal.LinearColor(*value),
                     group=group)
        elif kind == "texture":
            tex, sampler = value
            e = node(self.m, "TextureObjectParameter", x, y, parameter_name=name, texture=tex, sampler_type=sampler,
                     group=group)
        else:
            raise ValueError(kind)
        self.inputs[name] = e
        return e

    def add(self, name, expr):
        self.inputs[name] = expr

    def custom(self, desc, code, otype, x, y, used):
        c = node(self.m, "Custom", x, y)
        entries = []
        for n in used:
            entry = unreal.CustomInput()
            entry.set_editor_property("input_name", n)
            entries.append(entry)
        c.set_editor_property("inputs", entries)
        c.set_editor_property("output_type", otype)
        c.set_editor_property("code", code)
        c.set_editor_property("description", desc)
        for n in used:
            link(self.inputs[n], "", c, n)
        return c


F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
MP = unreal.MaterialProperty

# ---- HLSL ----------------------------------------------------------------------------------------------------------
# Bubbles: one candidate per BubbleCell (m) square; a cell is live when its hash < BubbleDensity. A live bubble swells
# over its period and pops (vanishes) at 90 %. B0 = dome at the pixel, B1/B2 = 4 cm along U / V (normal).
BUBBLES = """
float2 cell = floor(pm / BubbleCell);
float B0 = 0, B1 = 0, B2 = 0;
for (int j = -1; j <= 1; j++)
{
  for (int i = -1; i <= 1; i++)
  {
    float2 cc = cell + float2(i, j);
    float3 h = frac(sin(float3(dot(cc, float2(127.1, 311.7)), dot(cc, float2(269.5, 183.3)), dot(cc, float2(419.2, 371.9)))) * 43758.5453);
    if (h.z > BubbleDensity) continue;
    float2 ctr = (cc + 0.2 + 0.6 * h.xy) * BubbleCell;
    float period = 1.6 + 2.6 * frac(h.x * 3.7 + h.y);
    float ph = frac(T / period + h.y * 7.13);
    float grow = smoothstep(0.0, 0.85, ph) * (1.0 - step(0.9, ph));
    float rr = BubbleR * (0.55 + 0.7 * frac(h.z * 5.1 + h.x)) * (0.35 + 0.65 * grow);
    float d0 = length(pm - ctr) / rr;
    float d1 = length(pm + float2(0.04, 0) - ctr) / rr;
    float d2 = length(pm + float2(0, 0.04) - ctr) / rr;
    B0 = max(B0, sqrt(saturate(1.0 - d0 * d0)) * grow);
    B1 = max(B1, sqrt(saturate(1.0 - d1 * d1)) * grow);
    B2 = max(B2, sqrt(saturate(1.0 - d2 * d2)) * grow);
  }
}
"""

MOLTEN = """
float2 pm = UV * MaskM;
float2 fd = FlowDir.xy / max(length(FlowDir.xy), 1e-4);
float2 p = pm / TileM;
float sp = T * FlowSpeed / TileM;
float4 a = Texture2DSample(Mol, MolSampler, p + fd * sp);
float4 b = Texture2DSample(Mol, MolSampler, p * 1.63 + float2(-fd.y, fd.x) * sp * 0.55 + 0.37);
float2 w = (float2(a.g, b.b) - 0.5) * 0.3;
float4 c = Texture2DSample(Mol, MolSampler, p * 0.8 + w + fd * sp * 0.7);
float heat = saturate(c.g * 0.7 + b.g * 0.3);
float2 kuv = p * 0.55 + fd * sp * 0.3 + w * 0.25;
float4 k = Texture2DSample(Mol, MolSampler, kuv);
float shore = Texture2DSample(Mask, MaskSampler, UV).a;
float cover = saturate((k.b - (1.0 - CrustAmount)) * 5.0 + shore * ShoreCrust);
""" + BUBBLES + """
B0 *= 1.0 - shore; B1 *= 1.0 - shore; B2 *= 1.0 - shore;
float crust = cover * smoothstep(0.12, 0.42, k.r) * (1.0 - saturate(B0 * 3.0));
float seam = cover * (1.0 - smoothstep(0.03, 0.35, k.r));
float hf = saturate(pow(heat, 1.7) * 1.25 + B0 * 0.5);
"""

MOLTEN_OUT = {
    "BaseColor": (F3, "float3 melt = lerp(MeltCol.rgb, HotCol.rgb, hf) * MeltAlbedo;\n"
                      "return lerp(melt, CrustCol.rgb * (0.7 + 0.6 * k.b), crust);"),
    "Emissive": (F3, "float3 e = lerp(MeltCol.rgb, HotCol.rgb, hf * hf) * (0.12 + 0.88 * hf) * (1.0 - crust) * Glow;\n"
                     "e += HotCol.rgb * seam * Glow * 0.6 * (0.6 + 0.4 * heat);\n"
                     "return e * (0.88 + 0.12 * sin(T * 1.7 + heat * 6.0));"),
    "Roughness": (F1, "return lerp(0.16 + 0.18 * (1.0 - hf), 0.88, crust);"),
    "Normal": (F3, "float2 tn = Texture2DSample(MolN, MolNSampler, kuv).rg * 2.0 - 1.0;\n"
                   "float2 g = float2(B1 - B0, B2 - B0) / 0.04 * (BubbleH * 0.01);\n"
                   "return normalize(float3(tn * lerp(0.3, 1.0, crust) - g, 1.0));"),
}

MOLTEN_WPO = """
float2 pm = UV * MaskM;
float shore = Texture2DSampleLevel(Mask, MaskSampler, UV, 0).a;
""" + BUBBLES + """
float swell = sin(T * 0.7 + pm.x * 0.8 + pm.y * 0.55) * 0.5 + 0.5;
return float3(0, 0, (B0 * BubbleH + swell * SwellH) * (1.0 - shore));
"""

GROUND = """
float4 m = Texture2DSample(Mask, MaskSampler, UV);
float2 p = UV * MaskM / DetailM;
float4 d = Texture2DSample(Mol, MolSampler, p * 0.9 + 0.21);
float4 d2 = Texture2DSample(Mol, MolSampler, p * 2.7 + 0.53);
float var = 0.7 + 0.6 * (d.b * 0.6 + d2.b * 0.4);
float crack = 1.0 - smoothstep(0.02, 0.25, d.r);
float3 rock = RockCol.rgb * var * (1.0 - crack * 0.5);
float3 col = lerp(rock, GlazeCol.rgb * (0.8 + 0.4 * d2.g), m.r);
col *= lerp(1.0, 0.5, m.b);
float vein = saturate(m.g * 1.2);
float pulse = 0.7 + 0.3 * sin(T * 0.9 + d.g * 9.0);
"""

GROUND_OUT = {
    "BaseColor": (F3, "return col * (1.0 - vein * 0.7);"),
    "Emissive": (F3, "float3 e = VeinCol.rgb * VeinGlow * pow(vein, 2.5) * pulse;\n"
                     "e += VeinCol.rgb * VeinGlow * 0.12 * pow(saturate(m.b / 0.85), 14.0) * pulse;\n"
                     "e += VeinCol.rgb * VeinGlow * 0.05 * crack * m.r * d2.g;\n"
                     "return e;"),
    "Roughness": (F1, "return lerp(lerp(0.92, 0.42, m.r), 0.55, vein);"),
    "Normal": (F3, "float2 tn = Texture2DSample(MolN, MolNSampler, p * 0.9 + 0.21).rg * 2.0 - 1.0;\n"
                   "return normalize(float3(tn * lerp(0.9, 0.35, m.r), 1.0));"),
    "Opacity": (F1, "float e = saturate(min(min(UV.x, 1.0 - UV.x), min(UV.y, 1.0 - UV.y)) * 30.0);\n"
                    "return saturate(max(max(m.r, vein), max(m.b * 0.8, m.a))) * e;"),
}

DECAL_UV = """
float2 uv = Swap > 0.5 ? DUV.yx : DUV;
if (FlipU > 0.5) uv.x = 1.0 - uv.x;
if (FlipV > 0.5) uv.y = 1.0 - uv.y;
return uv;
"""


def used_names(code, names):
    return [n for n in names if n in code]


def build_molten(tex):
    m = fresh_material(MAT, "M_RadixiteMolten")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    g = Graph(m)
    g.add("UV", node(m, "TextureCoordinate", -1600, -300))
    g.add("T", node(m, "Time", -1600, -200))
    g.param("Mask", "texture", (tex["3"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS))
    g.param("Mol", "texture", (tex["mol"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS), "Molten")
    g.param("MolN", "texture", (tex["moln"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL), "Molten")
    g.param("MaskM", "scalar", 48.0)
    g.param("TileM", "scalar", 3.5, "Molten")
    g.param("FlowDir", "vector", (1.0, 0.35, 0.0, 0.0), "Flow")
    g.param("FlowSpeed", "scalar", 0.12, "Flow")
    g.param("CrustAmount", "scalar", 0.35, "Molten")
    g.param("ShoreCrust", "scalar", 1.2, "Molten")
    g.param("MeltCol", "vector", (0.02, 0.30, 0.035, 1.0), "Colour")
    g.param("HotCol", "vector", (0.42, 1.0, 0.16, 1.0), "Colour")
    g.param("CrustCol", "vector", (0.022, 0.03, 0.024, 1.0), "Colour")
    g.param("Glow", "scalar", 1.8, "Colour")
    g.param("MeltAlbedo", "scalar", 0.15, "Colour")
    g.param("BubbleCell", "scalar", 1.1, "Boil")
    g.param("BubbleR", "scalar", 0.45, "Boil")
    g.param("BubbleDensity", "scalar", 0.25, "Boil")
    g.param("BubbleH", "scalar", 12.0, "Boil")
    g.param("SwellH", "scalar", 3.0, "Boil")
    names = list(g.inputs)
    props = {"BaseColor": MP.MP_BASE_COLOR, "Emissive": MP.MP_EMISSIVE_COLOR, "Roughness": MP.MP_ROUGHNESS,
             "Normal": MP.MP_NORMAL}
    for i, (key, (otype, tail)) in enumerate(MOLTEN_OUT.items()):
        code = MOLTEN + tail
        c = g.custom("Molten" + key, code, otype, -700, -300 + i * 220, used_names(code, names))
        out(c, "", props[key])
    c = g.custom("MoltenWPO", MOLTEN_WPO, F3, -700, 700, used_names(MOLTEN_WPO, names))
    lib = unreal.NomadicDeployEditorLibrary      # Python's MaterialProperty has no World Position Offset
    if not lib.connect_world_position_offset(c, ""):
        raise RuntimeError("World Position Offset not wired")
    lib.refresh_material(m)
    MEL.recompile_material(m)
    save(m)
    log("material M_RadixiteMolten")
    return m


def build_ground(tex, decal):
    name = "M_RadixitePool_Decal" if decal else "M_RadixitePool_Ground"
    m = fresh_material(MAT, name)
    if decal:
        m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    else:
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    g = Graph(m)
    uv = node(m, "TextureCoordinate", -1900, -300)
    if decal:
        g.add("DUV", uv)
        g.param("Swap", "scalar", 0.0, "Decal")
        g.param("FlipU", "scalar", 0.0, "Decal")
        g.param("FlipV", "scalar", 0.0, "Decal")
        fix = g.custom("DecalUV", DECAL_UV, unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1300, -300,
                       ["DUV", "Swap", "FlipU", "FlipV"])
        g.add("UV", fix)
    else:
        g.add("UV", uv)
    g.add("T", node(m, "Time", -1600, -200))
    g.param("Mask", "texture", (tex["3"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS))
    g.param("Mol", "texture", (tex["mol"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS), "Detail")
    g.param("MolN", "texture", (tex["moln"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL), "Detail")
    g.param("MaskM", "scalar", 48.0)
    g.param("DetailM", "scalar", 3.0, "Detail")
    g.param("RockCol", "vector", (0.06, 0.055, 0.048, 1.0), "Colour")
    g.param("GlazeCol", "vector", (0.022, 0.036, 0.03, 1.0), "Colour")
    g.param("VeinCol", "vector", (0.28, 1.0, 0.12, 1.0), "Colour")
    g.param("VeinGlow", "scalar", 0.9, "Colour")
    names = list(g.inputs)
    props = {"BaseColor": MP.MP_BASE_COLOR, "Emissive": MP.MP_EMISSIVE_COLOR, "Roughness": MP.MP_ROUGHNESS,
             "Normal": MP.MP_NORMAL, "Opacity": MP.MP_OPACITY}
    for i, (key, (otype, tail)) in enumerate(GROUND_OUT.items()):
        if key == "Opacity" and not decal:
            continue
        code = GROUND + tail
        c = g.custom("Ground" + key, code, otype, -700, -300 + i * 220, used_names(code, names))
        out(c, "", props[key])
    MEL.recompile_material(m)
    save(m)
    log("material " + name)
    return m


def instance(parent, name, scalars=None, vectors=None, textures=None):
    path = MAT + "/" + name
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = TOOLS.create_asset(name, MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    MEL.clear_all_material_instance_parameters(mi)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    save(mi)
    return mi


# Per pool: the boiling cone churns hard, the crack flows along its length, the shell-hole chain lies still and crusted.
MOLTEN_MI = {
    "3": dict(FlowSpeed=0.10, CrustAmount=0.22, ShoreCrust=1.0, BubbleCell=0.9, BubbleR=0.42, BubbleDensity=0.75,
              BubbleH=22.0, SwellH=4.0, Glow=1.0),
    "4": dict(FlowSpeed=0.32, CrustAmount=0.30, ShoreCrust=1.3, BubbleCell=1.3, BubbleR=0.3, BubbleDensity=0.12,
              BubbleH=6.0, SwellH=1.5, Glow=0.85),
    "5": dict(FlowSpeed=0.07, CrustAmount=0.48, ShoreCrust=1.3, BubbleCell=1.4, BubbleR=0.4, BubbleDensity=0.18,
              BubbleH=8.0, SwellH=2.0, Glow=0.75),
}
FLOW_DIR = {"3": (1.0, 0.4, 0, 0), "4": (1.0, -0.1, 0, 0), "5": (1.0, 0.15, 0, 0)}
# Toxic green (owner 2026-12-09, was lava orange). Written into every instance too, so a pool turns green even when
# the parent material cannot be saved (held by an open editor) and so each pool can be tinted on its own.
MOLTEN_COLOURS = {"MeltCol": (0.02, 0.30, 0.035, 1.0), "HotCol": (0.42, 1.0, 0.16, 1.0),
                  "CrustCol": (0.022, 0.03, 0.024, 1.0)}
GROUND_COLOURS = {"VeinCol": (0.28, 1.0, 0.12, 1.0)}


def build_materials(tex):
    molten = build_molten(tex)
    ground = build_ground(tex, False)
    decal = build_ground(tex, True)
    out_ = {}
    for k, name in POOLS.items():
        out_[k] = {
            "liquid": instance(molten, "MI_RadixiteMolten_" + name, MOLTEN_MI[k], dict(MOLTEN_COLOURS, FlowDir=FLOW_DIR[k]),
                               {"Mask": tex[k]}),
            "ground": instance(ground, "MI_RadixitePool_Ground_" + name, None, GROUND_COLOURS, {"Mask": tex[k]}),
            "decal": instance(decal, "MI_RadixitePool_Decal_" + name, None, GROUND_COLOURS, {"Mask": tex[k]}),
        }
    log("instances done")
    return out_


# ---- sprite materials for Niagara --------------------------------------------------------------------------------------
def sprite_material(name, blend):
    m = fresh_material(FX, name)
    m.set_editor_property("blend_mode", blend)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_niagara_sprites", True)
    # before DOF: the fog of war post-process (Scene Color After DOF) must cover the sprites, or they show in the fog
    m.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    return m


def radial_dot(m, x, y, density):
    coords = node(m, "TextureCoordinate", x - 400, y)
    dot = node(m, "Custom", x, y)
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", "UV")
    dot.set_editor_property("inputs", [entry])
    dot.set_editor_property("output_type", F1)
    dot.set_editor_property("code", "return pow(saturate(1.0 - length(UV - 0.5) * 2.0), %s);" % density)
    dot.set_editor_property("description", "RoundDot")
    link(coords, "", dot, "UV")
    return dot


def build_sprite_materials():
    glow = sprite_material("M_RadixitePool_Glow", unreal.BlendMode.BLEND_ADDITIVE)
    dot = radial_dot(glow, -700, 200, 2.5)
    particle = node(glow, "ParticleColor", -700, -100)
    rgb_a = node(glow, "Multiply", -450, -50)
    link(particle, "RGB", rgb_a, "A")
    link(particle, "A", rgb_a, "B")
    colour = node(glow, "Multiply", -250, 50)
    link(rgb_a, "", colour, "A")
    link(dot, "", colour, "B")
    out(colour, "", MP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(glow)
    save(glow)

    fume = sprite_material("M_RadixitePool_Fume", unreal.BlendMode.BLEND_TRANSLUCENT)
    sample = node(fume, "ParticleSubUV", -900, 100, texture=unreal.load_asset(PUFFS), blend=False,
                  sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    particle = node(fume, "ParticleColor", -900, -150)
    alpha = node(fume, "Multiply", -600, 150)
    link(sample, "R", alpha, "A")
    link(particle, "A", alpha, "B")
    sat = node(fume, "Saturate", -450, 150)
    link(alpha, "", sat, "")
    fade = node(fume, "DepthFade", -250, 150, fade_distance_default=150.0)
    if not MEL.connect_material_expressions(sat, "", fade, "Opacity"):
        link(sat, "", fade, "InOpacity")
    out(particle, "RGB", MP.MP_EMISSIVE_COLOR)
    out(fade, "", MP.MP_OPACITY)
    MEL.recompile_material(fume)
    save(fume)
    log("sprite materials")


# ---- Niagara recipe (import text, see ImpactVfxNiagaraAuthoring.cpp) ---------------------------------------------------
def num(value):
    return "%.6g" % float(value)


def frange(low, high=None):
    high = low if high is None else high
    if low == high:
        return "(Mode=UniformConstant,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (num(low), num(low), num(high))
    return "(Mode=UniformRange,ChannelConstantsAndRanges=(%s,%s),Min=%s,Max=%s)" % (num(low), num(high), num(low),
                                                                                     num(high))


def v3(xyz):
    return "(X=%s,Y=%s,Z=%s)" % tuple(num(v) for v in xyz)


def v3range(low, high):
    channels = ",".join(num(v) for v in list(low) + list(high))
    return "(Mode=NonUniformRange,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (channels, v3(low), v3(high))


def v2range(low, high):
    return "(Mode=UniformRange,ChannelConstantsAndRanges=(%s,%s),Min=(X=%s,Y=%s),Max=(X=%s,Y=%s))" % (
        num(low), num(high), num(low), num(low), num(high), num(high))


def rgba(c):
    return "(R=%s,G=%s,B=%s,A=%s)" % tuple(num(v) for v in c)


def colour(c):
    """One constant colour (per-channel ranges tint sprites pink / green; vary brightness through alpha curves)."""
    return "(Mode=NonUniformConstant,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (
        ",".join(num(v) for v in c), rgba(c), rgba(c))


def curve(keys):
    return "(Keys=(%s))" % ",".join("(Time=%s,Value=%s)" % (num(t), num(v)) for t, v in keys)


def alpha_curves(alpha):
    unit = curve([(0, 1), (1, 1)])
    return "(Mode=NonUniformCurve,ChannelCurves=(%s,%s,%s,%s))" % (unit, unit, unit, curve(alpha))


def spawn_rate(rate):
    return "((Type=Rate,Rate=%s,bEnabled=True))" % frange(rate)


def spawn_bursts(entries):
    return "(%s)" % ",".join("(Type=Burst,SpawnTime=%s,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True)" % (
        num(t), lo, hi) for t, lo, hi in entries)


GRAVITY = ((0.0, 0.0, -980.0), (0.0, 0.0, -980.0))


def layer(name, material, spawn, lifetime, size, col, velocity, box, centre, alpha, size_curve, bounds, loop=10.0,
          drag=0.0, acceleration=None, rotation_rate=(-5, 5), aligned=False, subuv=False):
    modules = {
        "InitializeParticle": {
            "LifetimeDistribution": frange(*lifetime),
            "SpriteSizeDistribution": v2range(*size),
            "SpriteRotationDistribution": frange(0, 0) if aligned else frange(0, 360),
            "ColorDistribution": colour(col),
            "InitialPositionDistribution": "(Mode=NonUniformConstant,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (
                ",".join(num(v) for v in centre), v3(centre), v3(centre)),
        },
        "ShapeLocation": {"ShapePrimitive": "Box", "BoxSize": v3(box)},
        "AddVelocity": {"VelocityType": "Linear", "CoordinateSpace": "Local", "LinearVelocityDistribution": velocity},
        "Drag": {"DragDistribution": frange(drag)},
        "GravityForce": {"bModuleEnabled": "False"},
        "CurlNoiseForce": {"bModuleEnabled": "False"},
        "SpriteRotationRate": {"bModuleEnabled": "False" if aligned else "True",
                               "RotationRateDistribution": frange(*rotation_rate)},
        "ScaleColor": {"bModuleEnabled": "True", "ScaleDistribution": alpha_curves(alpha)},
        "ScaleSpriteSize": {"bModuleEnabled": "True",
                            "ScaleDistribution": "(Mode=UniformCurve,ChannelCurves=(%s))" % curve(size_curve)},
        "SubUVAnimation": {"bModuleEnabled": "True" if subuv else "False", "NumFrames": "4", "AnimationMode": "Random",
                           "RandomChangeInterval": "1000"},
    }
    if acceleration is not None:
        modules["AccelerationForce"] = {"bModuleEnabled": "True", "CoordinateSpace": "Local",
                                        "AccelerationDistribution": v3range(acceleration[0], acceleration[1])}
    return {
        "name": name, "from": FOUNTAIN + ".FountainLightweight", "emitter": "Fountain",
        "emitter_properties": {
            "EmitterState": "(LoopBehavior=Infinite,LoopDurationMode=Fixed,LoopDuration=%s,bRecalculateDurationEachLoop="
                            "False,bEnableDistanceCulling=True,bMaxDistanceEnabled=True,MaxDistance=15000,"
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


# Colours (owner 2026-12-09: toxic green, not lava orange): HDR green for anything glowing (additive), a murky
# green-grey for fumes (translucent).
SPARK = (2.4, 7.0, 0.9, 1.0)
EMBER = (1.1, 3.4, 0.45, 1.0)
HEAT = (0.12, 0.5, 0.06, 1.0)
FUME = (0.13, 0.2, 0.12, 1.0)
VAPOUR = (0.3, 0.62, 0.18, 1.0)


def pool_layers(scale, boil, spatter_times, loop, glow_size, fume_rate, ember_rate, box_xy, bounds_xy, top):
    """One pool's layers. Units cm, z = 0 at the liquid surface (the component sits on it)."""
    bx, by = box_xy
    bnd = ((-bounds_xy[0], -bounds_xy[1], -100), (bounds_xy[0], bounds_xy[1], top))
    layers = [
        # molten droplets thrown up by bursting bubbles; fall back in arcs
        layer("Spatter", FX + "/M_RadixitePool_Glow", spawn_bursts(spatter_times), lifetime=(0.7, 1.2),
              size=(14 * scale, 26 * scale), col=SPARK,
              velocity=v3range((-140 * boil, -140 * boil, 260 * boil), (140 * boil, 140 * boil, 560 * boil)),
              box=(bx * 0.8, by * 0.8, 4), centre=(0, 0, 8), alpha=[(0, 1), (0.6, 0.9), (1, 0)],
              size_curve=[(0, 1), (1, 0.5)], bounds=bnd, loop=loop, drag=0.4, acceleration=GRAVITY, aligned=True),
        # embers that rise slowly on the heat and drift with the wind
        layer("Embers", FX + "/M_RadixitePool_Glow", spawn_rate(ember_rate), lifetime=(2.5, 4.5),
              size=(8.0, 15.0), col=EMBER, velocity=v3range((-25, -25, 45), (25, 25, 120)), box=(bx, by, 6),
              centre=(0, 0, 15), alpha=[(0, 0), (0.1, 1), (0.6, 0.7), (1, 0)], size_curve=[(0, 1), (1, 0.4)],
              bounds=bnd, acceleration=((-20, -20, -10), (35, 20, 10)), rotation_rate=(-40, 40)),
        # heat shimmer: a slow soft green glow hanging over the liquid (gives the pool a halo at game distance)
        layer("Heat", FX + "/M_RadixitePool_Glow", spawn_rate(2.2), lifetime=(1.2, 2.0),
              size=(glow_size * 0.8, glow_size * 1.1), col=HEAT, velocity=v3range((0, 0, 5), (0, 0, 25)),
              box=(bx * 0.5, by * 0.5, 10), centre=(0, 0, 40), alpha=[(0, 0), (0.4, 0.45), (1, 0)],
              size_curve=[(0, 0.8), (1, 1.15)], bounds=bnd),
        # fumes: dark murky green smoke curling up and leaning off downwind
        layer("Fume", FX + "/M_RadixitePool_Fume", spawn_rate(fume_rate), lifetime=(6.0, 9.0),
              size=(180 * scale, 320 * scale), col=FUME, velocity=v3range((10, -15, 70), (45, 15, 140)),
              box=(bx * 0.7, by * 0.7, 20), centre=(0, 0, 60), alpha=[(0, 0), (0.15, 0.6), (0.7, 0.35), (1, 0)],
              size_curve=[(0, 0.5), (1, 2.6)], bounds=bnd, drag=0.25, acceleration=((8, -4, 0), (22, 4, 6)),
              rotation_rate=(-12, 12), subuv=True),
        # light vapour veil low over the surface
        layer("Vapour", FX + "/M_RadixitePool_Fume", spawn_rate(fume_rate * 1.4), lifetime=(2.5, 4.0),
              size=(120 * scale, 200 * scale), col=VAPOUR, velocity=v3range((-15, -15, 20), (25, 15, 55)),
              box=(bx * 0.9, by * 0.9, 6), centre=(0, 0, 20), alpha=[(0, 0), (0.3, 0.4), (1, 0)],
              size_curve=[(0, 0.6), (1, 1.6)], bounds=bnd, drag=0.4, rotation_rate=(-20, 20), subuv=True),
    ]
    return layers


def write_recipe():
    systems = [
        # Siedetopf: boiling, frequent bursts, big halo, a column of fumes out of the cone
        {"target": FX + "/NS_RadixitePool_Boil", "base": FOUNTAIN, "disable": ["Fountain"], "stateless": pool_layers(
            1.2, 1.0, [(0.1, 10, 16), (0.9, 5, 8), (1.6, 14, 22), (2.2, 3, 6), (3.1, 9, 14), (3.7, 6, 10), (4.6, 12, 18)],
            5.3, 520, 1.6, 16.0, (420, 420), (1400, 1400), 2200)},
        # Spaltquelle: one per stretch of crack (component yawed along it), lazy spatter, vapour along the length
        {"target": FX + "/NS_RadixitePool_Seep", "base": FOUNTAIN, "disable": ["Fountain"], "stateless": pool_layers(
            0.9, 0.55, [(0.4, 2, 4), (2.9, 3, 5), (5.1, 1, 3)], 7.3, 300, 0.9, 7.0, (620, 120), (1200, 900), 1500)},
        # Trichterkette: one per shell hole, still and crusted: rare spatter, embers, low vapour
        {"target": FX + "/NS_RadixitePool_Pool", "base": FOUNTAIN, "disable": ["Fountain"], "stateless": pool_layers(
            1.0, 0.6, [(1.3, 2, 5), (5.8, 3, 6)], 8.9, 420, 0.7, 6.0, (420, 420), (1100, 1100), 1500)},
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


# ---- meshes ----------------------------------------------------------------------------------------------------------
def import_mesh(fbx, name, material, collision):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        ui = unreal.FbxImportUI()
        ui.set_editor_property("import_mesh", True)
        ui.set_editor_property("import_as_skeletal", False)
        ui.set_editor_property("import_materials", False)
        ui.set_editor_property("import_textures", False)
        ui.set_editor_property("import_animations", False)
        ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        data = ui.get_editor_property("static_mesh_import_data")
        data.set_editor_property("combine_meshes", True)
        data.set_editor_property("auto_generate_collision", False)
        data.set_editor_property("generate_lightmap_u_vs", False)
        data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        task = unreal.AssetImportTask()
        task.filename = fbx
        task.destination_path = MESH
        task.destination_name = name
        task.automated = True
        task.save = False
        task.replace_existing = True
        task.options = ui
        TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(MESH + "/" + name)
    assert mesh is not None, "import made nothing for " + name
    mesh.set_material(0, material)
    mesh.set_editor_property("light_map_coordinate_index", 1)
    body = mesh.get_editor_property("body_setup")
    if body is not None:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
                                 if collision else unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    mesh.modify()
    save(mesh)
    return mesh


def import_meshes(k, mats):
    kt = kit(k)
    body = import_mesh(KIT + k + "/" + kt["mesh"] + ".fbx", kt["mesh"], mats["ground"], True)
    liquid = import_mesh(KIT + k + "/" + kt["liquid"] + ".fbx", kt["liquid"], mats["liquid"], False)
    box = body.get_bounding_box()
    lo, hi = kt["bounds_cm_unreal"]
    err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y - lo[1]), abs(box.max.y - hi[1]),
              abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
    lb = liquid.get_bounding_box()
    log("%s bounds (%.0f %.0f %.0f)-(%.0f %.0f %.0f) err %.1f cm; liquid z %.1f (kit %.1f)" % (
        kt["mesh"], box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z, err, lb.max.z, kt["level_cm"]))
    assert err < 5.0, "bounds differ from the kit (mirror?)"
    return body, liquid


# ---- Blueprint ---------------------------------------------------------------------------------------------------------
def _named(bp):
    out_ = {}
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDL.get_data(handle)
        template = SDL.get_object(data)
        if template is None or isinstance(template, unreal.Actor):
            out_.setdefault("__actor__", (handle, data))
            continue
        out_[str(SDL.get_variable_name(data))] = (handle, data)
        if SDL.is_root_component(data):
            out_["__root__"] = (handle, data)
    return out_


def _add(bp, parent, cls, name):
    params = unreal.AddNewSubobjectParams(parent_handle=parent, new_class=cls, blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError("adding %s failed: %s" % (name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    return SDL.get_object(SDL.get_data(handle))


FX_KIND = {"boil": "NS_RadixitePool_Boil", "seep": "NS_RadixitePool_Seep", "pool": "NS_RadixitePool_Pool"}
LIGHT_CD = {"3": 10.0, "4": 4.0, "5": 5.0}


def build_bp(k, mats, body, liquid):
    kt = kit(k)
    name = "BP_RadixitePool_" + POOLS[k]
    path = HOME + "/" + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.Actor)
        bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, factory)
    # Scene components are rebuilt. The crystals component (not a scene component) is kept and refilled: deleting a
    # non-scene SCS node trips an engine ensure and can leave the rest of the delete undone.
    for _ in range(6):
        named = _named(bp)
        old = [h for n, (h, d) in named.items() if not n.startswith("__") and n != "DefaultSceneRoot"
               and not SDL.is_root_component(d) and isinstance(SDL.get_object(d), unreal.SceneComponent)]
        if not old:
            break
        SDS.delete_subobjects(named["__actor__"][0], old, bp)
    assert not old, "old components left on " + name
    root = _named(bp)["__root__"][0]
    ch = unreal.CollisionChannel
    ResT = unreal.CollisionResponseType

    crater = _add(bp, root, unreal.StaticMeshComponent, "Crater")
    crater.set_editor_property("static_mesh", body)
    crater.set_editor_property("can_ever_affect_navigation", False)
    crater.set_editor_property("receives_decals", False)
    crater.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    crater.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    crater.set_collision_object_type(ch.ECC_WORLD_STATIC)
    crater.set_collision_response_to_all_channels(ResT.ECR_IGNORE)
    crater.set_collision_response_to_channel(ch.ECC_BUILDING_PLACEMENT, ResT.ECR_OVERLAP)
    for blocked in (ch.ECC_VISIBILITY, ch.ECC_PROJECTILE, ch.ECC_ENEMY, ch.ECC_PLAYER):
        crater.set_collision_response_to_channel(blocked, ResT.ECR_BLOCK)

    pool = _add(bp, root, unreal.StaticMeshComponent, "Liquid")
    pool.set_editor_property("static_mesh", liquid)
    pool.set_editor_property("can_ever_affect_navigation", False)
    pool.set_editor_property("receives_decals", False)
    pool.set_editor_property("cast_shadow", False)
    pool.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    pool.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)

    decal = _add(bp, root, unreal.DecalComponent, "Glaze")
    decal.set_editor_property("decal_material", mats["decal"])
    half = kt["mask_square_m"] * 50.0
    # +-60 cm: harvester hulls, tracks and resource crystals receive decals; a deeper box paints their lower parts
    decal.set_editor_property("decal_size", unreal.Vector(60.0, half, half))
    decal.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=-90, yaw=0))
    decal.set_editor_property("sort_order", -1)

    slots = crystal_slots(kt)
    for i, d in enumerate(x[5] for x in slots if x[4]):
        # Editor-only preview: in game the crystals component spawns a harvestable crystal on this spot.
        c = _add(bp, root, unreal.StaticMeshComponent, "CrystalPreview_%02d" % i)
        c.set_editor_property("static_mesh", unreal.load_asset(CRYSTALS + "SM_" + d["mesh"]))
        rot = unreal.MathLibrary.make_rot_from_xz(unreal.Vector(*d["fwd"]), unreal.Vector(*d["up"]))
        c.set_editor_property("relative_location", unreal.Vector(*d["loc"]))
        c.set_editor_property("relative_rotation", rot)
        c.set_editor_property("relative_scale3d", unreal.Vector(d["scale"], d["scale"], d["scale"]))
        c.set_editor_property("can_ever_affect_navigation", False)
        c.set_editor_property("receives_decals", False)
        c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property("is_editor_only", True)
        c.set_editor_property("hidden_in_game", True)

    kept_comps = []
    for h, d in _named(bp).values():
        o = SDL.get_object(d)
        if isinstance(o, unreal.RadixitePoolCrystalsComponent) and all(o != k for k in kept_comps):
            kept_comps.append(o)
    assert len(kept_comps) <= 1, "%d crystals components on %s: remove the extra ones by hand" % (len(kept_comps), name)
    comp = kept_comps[0] if kept_comps else _add(bp, _named(bp)["__actor__"][0], unreal.RadixitePoolCrystalsComponent,
                                                 "PoolCrystals")
    comp.set_editor_property("m_crystal_class", unreal.EditorAssetLibrary.load_blueprint_class(CRYSTAL_BP))
    comp.set_editor_property("m_crystal_slots", [
        unreal.Transform(location=unreal.Vector(x, y, z), rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw),
                         scale=unreal.Vector(1, 1, 1)) for x, y, z, yaw, _rim, _entry in slots])

    for i, e in enumerate(kt["emitters"]):
        n = _add(bp, root, unreal.NiagaraComponent, "Fx_%02d" % i)
        n.set_editor_property("asset", unreal.load_asset(FX + "/" + FX_KIND[e["kind"]]))
        n.set_editor_property("relative_location", unreal.Vector(e["x"], e["y"], e["z"]))
        n.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=e.get("yaw", 0.0)))
        if e["kind"] == "pool":
            s = max(e["sx"] / 500.0, 0.6)
            n.set_editor_property("relative_scale3d", unreal.Vector(s, s, 1.0))
        n.set_editor_property("auto_activate", True)
        n.set_editor_property("can_ever_affect_navigation", False)

    for i, li in enumerate(kt["lights"]):
        p = _add(bp, root, unreal.PointLightComponent, "Glow_%02d" % i)
        p.set_editor_property("relative_location", unreal.Vector(li["x"], li["y"], li["z"]))
        p.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        p.set_editor_property("intensity", LIGHT_CD[k])
        p.set_editor_property("light_color", unreal.Color(r=110, g=255, b=70, a=255))
        p.set_editor_property("attenuation_radius", 1100.0 if k == "3" else 750.0)
        p.set_editor_property("source_radius", 120.0)
        p.set_editor_property("cast_shadows", False)
        p.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)

    for i, box in enumerate(kt["nav_boxes"]):
        b = _add(bp, root, unreal.BoxComponent, "NavBlock_%02d" % i)
        b.set_editor_property("relative_location", unreal.Vector(box["cx"], box["cy"], (box["z0"] + box["z1"]) * 0.5))
        b.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=box.get("yaw", 0.0)))
        b.set_editor_property("box_extent", unreal.Vector(box["hu"], box["hv"], (box["z1"] - box["z0"]) * 0.5))
        b.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        b.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        b.set_editor_property("generate_overlap_events", False)
        b.set_editor_property("can_ever_affect_navigation", True)
        b.set_editor_property("dynamic_obstacle", True)
        b.set_editor_property("area_class_override", unreal.NavArea_Null)
        b.set_editor_property("use_system_default_obstacle_area_class", False)
        b.set_editor_property("visible", False)
        b.set_editor_property("hidden_in_game", True)

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    ok = save(bp)
    log("BP %s crystal spots %d (rim %d of %d, field %d of %d) fx %d lights %d nav %d saved %s" % (
        path, len(slots), sum(1 for x in slots if x[4]), len(kt["deco"]), sum(1 for x in slots if not x[4]),
        len(kt["field"]), len(kt["emitters"]), len(kt["lights"]), len(kt["nav_boxes"]), ok))


def _in_nav_box(box, x, y, margin=0.0):
    import math
    a = math.radians(-box.get("yaw", 0.0))
    dx, dy = x - box["cx"], y - box["cy"]
    return (abs(dx * math.cos(a) - dy * math.sin(a)) <= box["hu"] + margin
            and abs(dx * math.sin(a) + dy * math.cos(a)) <= box["hv"] + margin)


def _nearest_exit(kt, x, y):
    """(depth, unit direction) to the nearest point a medium tank's hull centre can reach (outside every nav box grown
    by TANK_NAV_RADIUS_CM), sampled every 25 cm in 32 directions."""
    import math
    for r in range(0, 3000, 25):
        for k in range(32):
            a = k * math.pi / 16
            if not any(_in_nav_box(b, x + r * math.cos(a), y + r * math.sin(a), TANK_NAV_RADIUS_CM)
                       for b in kt["nav_boxes"]):
                return float(r), (math.cos(a), math.sin(a))
    return 0.0, (1.0, 0.0)


def crystal_slots(kt):
    """Rim spots first (the crystals seen on the pool), then the field around it:
    (x, y, z, yaw, is_rim, deco entry with the final location for the editor preview)."""
    import math
    kept = []
    for d in kt["deco"]:
        x, y, z = d["loc"]
        depth, (ux, uy) = _nearest_exit(kt, x, y)
        if depth > MAX_RIM_DEPTH_CM:
            x, y = x + ux * (depth - MAX_RIM_DEPTH_CM), y + uy * (depth - MAX_RIM_DEPTH_CM)
        if any(math.hypot(x - a[0], y - a[1]) < RIM_SPACING_CM for a in kept):
            continue
        moved = dict(d, loc=[x, y, z])
        kept.append((x, y, z, math.degrees(math.atan2(d["fwd"][1], d["fwd"][0])), True, moved))
    for f in kt["field"]:
        x, y, z = f["loc"]
        if any(math.hypot(x - a[0], y - a[1]) < FIELD_SPACING_CM for a in kept):
            continue
        kept.append((x, y, z, math.degrees(math.atan2(f["fwd"][1], f["fwd"][0])), False, f))
    return kept


def run_bp_only():
    for k, name in POOLS.items():
        kt = kit(k)
        mats = {"decal": unreal.load_asset(MAT + "/MI_RadixitePool_Decal_" + name)}
        body = unreal.load_asset(MESH + "/" + kt["mesh"])
        liquid = unreal.load_asset(MESH + "/" + kt["liquid"])
        build_bp(k, mats, body, liquid)
    log("DONE")


def load_textures():
    out_ = {"mol": unreal.load_asset(TEX + "/T_RadixiteMolten_Mask"), "moln": unreal.load_asset(TEX + "/T_RadixiteMolten_N")}
    for k, name in POOLS.items():
        out_[k] = unreal.load_asset(TEX + "/T_RadixitePool_%s_Mask" % name)
    assert all(out_.values()), "missing pool textures: run a full build first"
    return out_


def run(parts):
    if "bp" in parts:
        run_bp_only()
        return
    if "look" in parts:
        # colours only: materials, instances, sprite materials, Niagara and the Blueprints (glow lights), no imports
        build_materials(load_textures())
        build_sprite_materials()
        build_systems()
        run_bp_only()
        return
    tex = import_textures()
    mats = build_materials(tex)
    if "fx" in parts:
        build_sprite_materials()
        build_systems()
    for k in POOLS:
        body, liquid = import_meshes(k, mats[k])
        build_bp(k, mats[k], body, liquid)
    log("DONE")


if __name__ == "__main__":
    run(sys.argv[1:] or ["fx"])
