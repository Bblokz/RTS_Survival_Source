"""MF_RTS_LS_BerlinFilm: the "Film mix" look of the Berlin ground (LandscapeBerlin.md, "Film mix").

Darker graded rubble with soot, brick dust, damp hollows, metre-scale relief and loose stones, and the painted cobbles
kept as visible stones with their own grade. One function, called by M_RTS_Landscape_Berlin (switch LS_FilmMix) and by
M_Berlin_HorizonSkirt, so the ground and the planes beyond its rim cannot drift apart. The noise is baked into three
tiling textures (Source/Tools/BerlinMap/berlin_film_textures_gen.py). Everything maps on world XY.

    import ls_berlin_film; ls_berlin_film.import_textures(); ls_berlin_film.build_function()
"""
import importlib
import os

import unreal

import ls_graph as G

importlib.reload(G)
from ls_graph import N, C, S, V

NAME = "MF_RTS_LS_BerlinFilm"
TEXTURE_DIR = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Textures"
SOURCE_DIR = "D:/UE5Projects/RTS_Survival/Saved/Berlin/textures"
TEXTURES = ["T_Berlin_FilmMask_M", "T_Berlin_FilmRelief_M", "T_Berlin_FilmDebris_D"]
GROUP = "Film Mix"

# name, default. The defaults are the owner's pick 11 "Film mix" (Saved/Berlin/landscape_looks_v01).
SCALARS = [
    ("Film_Brightness", 0.47), ("Film_Saturation", 0.65), ("Film_Contrast", 1.08),
    ("Film_LargeShapes", 0.5), ("Film_Relief", 1.0), ("Film_Cavity", 0.65),
    ("Film_SootCover", 0.26), ("Film_SootAmount", 0.72), ("Film_BrickCover", 0.22), ("Film_BrickAmount", 0.55),
    ("Film_DampCover", 0.09), ("Film_DampDarken", 0.55), ("Film_PuddleRoughness", 0.16), ("Film_Debris", 1.0),
    ("Film_CobbleKeep", 0.6), ("Film_CobbleBrightness", 0.5), ("Film_CobbleSaturation", 0.6),
    ("Film_CobbleContrast", 1.35),
]
VECTORS = [
    ("Film_Tint", (1.0, 0.985, 0.965)), ("Film_SootColor", (0.019, 0.018, 0.017)),
    ("Film_BrickColor", (0.070, 0.044, 0.034)), ("Film_CobbleTint", (1.0, 0.985, 0.955)),
]

# Inputs: BC/RO/NO ground after the colour variation, CW cobble weight, TB/TN rubble at 11.7 m turned 36 degrees,
# M1/M2 the mask at 72 m and 187 m, RL relief, DB debris, then the parameters without their "Film_" prefix.
CODE = """
const float3 lw = float3(0.299, 0.587, 0.114);
// Patch coverage: the baked fields have mean 0.5 and deviation 0.138.
#define COVER(n, c, soft) ((c) <= 0.001 ? 0.0 : smoothstep(-0.15 * (soft), 0.15 * (soft), (n) - 0.5 - (0.5 - (c)) * 0.775))
float grain = dot(TB.rgb, lw) / 0.156;
float4 wide = M2 - 0.5;

// Rubble grade: a turned, larger rubble sample replaces the visible 5 m tile; the layers keep their brightness and hue.
float bl = max(dot(BC, lw), 0.01);
float3 col = BC * lerp(1.0, grain, 0.45);
float l = dot(col, lw);
col = lerp(l.xxx, col, Saturation) * pow(max(l / 0.17, 0.05), Contrast - 1.0) * Brightness * Tint.rgb;
float3 n = float3(TN.xy * 0.75 + NO.xy * 0.25, 1.0);
float rough = RO;

// Soot and brick dust.
float ragged = (grain - 1.0) * 0.05 + (RL.b - 0.5) * 0.16;
float soot = COVER(M1.r + wide.b * 0.35 + ragged * 1.6, SootCover, 1.3) * SootAmount;
float brick = COVER(M1.g + wide.r * 0.35 + ragged * 1.8, BrickCover, 1.3) * BrickAmount;
float dust = lerp(1.0, grain, 0.45);
col = lerp(col, SootColor.rgb * dust, soot);
col = lerp(col, BrickColor.rgb * dust, brick);
rough = lerp(rough, 0.9, max(soot, brick));

// Painted cobbles: their own stones and joints, graded to sit in the dark ground. Dust buries them in ragged patches,
// the low joints first.
float cl = bl / 0.160;
float bury = smoothstep(-0.07, 0.07, M1.a * 0.65 + M2.g * 0.35 + (0.9 - cl) * 0.14 - 0.5 - (CobbleKeep - 0.5) * 0.5);
float cob = saturate(CW * 1.35) * (1.0 - bury);
float3 stone = lerp(bl.xxx, BC, CobbleSaturation) * pow(max(cl, 0.05), CobbleContrast - 1.0) * CobbleBrightness * CobbleTint.rgb;
stone = lerp(stone, SootColor.rgb * cl, soot * 0.55);
stone = lerp(stone, BrickColor.rgb * cl, brick * 0.35);
col = lerp(col, stone, cob);
n = lerp(n, float3(NO.xy, 1.0), cob);
rough = lerp(rough, RO * 0.92, cob);

// Large light and dark areas, relief and its hollows.
float big = M1.b * 0.6 + M2.a * 0.4;
col *= lerp(1.0, lerp(0.30, 1.75, smoothstep(0.32, 0.68, big)), LargeShapes);
col *= lerp(1.0, lerp(0.50, 1.14, smoothstep(0.20, 0.70, RL.b)), Cavity * lerp(1.0, 0.5, cob));
n.xy += (RL.rg * 2.0 - 1.0) * Relief * lerp(1.0, 0.45, cob);

// Loose stones, gathered in drifts and half buried at the edge of a drift; few on kept cobbles.
float drift = smoothstep(0.36, 0.56, M2.r * 0.55 + M1.a * 0.45) * Debris * lerp(1.0, 0.35, cob);
col *= 1.0 - 0.55 * RL.a * drift;
float loose = DB.a * drift;
col = lerp(col, DB.rgb, loose);
rough = lerp(rough, 0.85, loose);

// Damp and small puddles in the low ground: flat before glossy, or the rims sparkle.
float low = M1.a * 0.75 + (1.0 - RL.b) * 0.25 + (1.0 - grain) * 0.012 + wide.b * 0.45;
float damp = COVER(low, DampCover + 0.24, 1.3) * step(0.001, DampCover);
float puddle = COVER(low, DampCover, 0.45) * (1.0 - loose);
float gloss = smoothstep(0.55, 0.95, puddle);
col *= lerp(1.0, DampDarken, damp);
col = lerp(col, float3(0.013, 0.013, 0.014), smoothstep(0.1, 0.8, puddle) * 0.9);
n = lerp(n, float3(0, 0, 1), max(damp * 0.35, saturate(puddle * 2.0) * 0.985));
rough = lerp(rough * lerp(1.0, 0.85, damp), PuddleRoughness, gloss);

OSpecular = lerp(lerp(0.5, 0.15, damp), 0.25, gloss);
ORoughness = clamp(rough, 0.05, 1.0);
ONormal = normalize(n);
return clamp(col, 0.004, 0.8);
"""


def import_textures(dest=TEXTURE_DIR, source=SOURCE_DIR):
    """The three baked masks. Masks linear, all three BC7, debris sRGB with its coverage in alpha."""
    tasks = []
    for name in TEXTURES:
        task = unreal.AssetImportTask()
        for key, value in dict(filename="%s/%s.png" % (source, name), destination_path=dest, destination_name=name,
                               automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(key, value)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in TEXTURES:
        tex = unreal.load_asset(dest + "/" + name)
        if tex is None:
            G.failures.append("texture not imported: " + name)
            continue
        tex.set_editor_property("srgb", name.endswith("_D"))
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        if not unreal.EditorLoadingAndSavingUtils.save_packages([tex.get_outermost()], False):
            G.failures.append("texture not saved: " + name)


def sample(path, uv, kind, x, y):
    e = N("TextureSample", x, y, texture=unreal.load_asset(path), sampler_type=kind,
          sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    C(uv, "", e, "UVs")
    return e


def world_uv(metres, turn, offset, x, y):
    """World XY / metres, turned by a constant; four constants, no trigonometry in the shader."""
    import math
    c, s = math.cos(turn) * 0.01 / metres, math.sin(turn) * 0.01 / metres
    e = G.custom("return float2(dot(WP.xy, float2(%.9f, %.9f)), dot(WP.xy, float2(%.9f, %.9f))) + %.3f;" % (c, -s, s, c, offset),
                 unreal.CustomMaterialOutputType.CMOT_FLOAT2, "World UV %.1f m" % metres, ["WP"], x, y)
    C(N("WorldPosition", x - 220, y), "", e, "WP")
    return e


def film(ground, cobble_weight, texture_dir=TEXTURE_DIR, x=-1400, y=0):
    """The stage in the current target. ground = [(node, pin)] for BaseColor, Roughness, Normal; cobble_weight = (node, pin).
    Returns the Custom node: outputs return, ORoughness, ONormal, OSpecular."""
    ST, OT = unreal.MaterialSamplerType, unreal.CustomMaterialOutputType
    rubble = TEXTURE_DIR + "/T_Berlin_BerlinRubble_"
    turned = world_uv(11.7, 0.63, 0.31, x - 700, y + 100)
    detail = world_uv(26.4, 0.0, 0.0, x - 700, y + 700)
    mask_path = texture_dir + "/T_Berlin_FilmMask_M"
    sources = [("BC",) + ground[0], ("RO",) + ground[1], ("NO",) + ground[2], ("CW",) + cobble_weight,
               ("TB", sample(rubble + "D", turned, ST.SAMPLERTYPE_COLOR, x - 400, y + 60), "RGB"),
               ("TN", sample(rubble + "N", turned, ST.SAMPLERTYPE_NORMAL, x - 400, y + 220), "RGB"),
               ("M1", sample(mask_path, world_uv(72.0, 0.21, 0.13, x - 700, y + 380), ST.SAMPLERTYPE_LINEAR_COLOR,
                             x - 400, y + 380), "RGBA"),
               ("M2", sample(mask_path, world_uv(187.0, 1.13, 0.57, x - 700, y + 540), ST.SAMPLERTYPE_LINEAR_COLOR,
                             x - 400, y + 540), "RGBA"),
               ("RL", sample(texture_dir + "/T_Berlin_FilmRelief_M", detail, ST.SAMPLERTYPE_LINEAR_COLOR, x - 400, y + 700), "RGBA"),
               ("DB", sample(texture_dir + "/T_Berlin_FilmDebris_D", detail, ST.SAMPLERTYPE_COLOR, x - 400, y + 860), "RGBA")]
    for i, (name, value) in enumerate(SCALARS):
        sources.append((name[5:], S(name, value, x - 400, y + 1040 + i * 80), ""))
    for i, (name, value) in enumerate(VECTORS):
        sources.append((name[5:], V(name, unreal.LinearColor(*value, 1.0), x - 160, y + 1040 + i * 200), ""))
    node = G.custom(CODE, OT.CMOT_FLOAT3, "Berlin film mix", [name for name, _, _ in sources], x, y)
    outputs = []
    for name, kind in (("ORoughness", OT.CMOT_FLOAT1), ("ONormal", OT.CMOT_FLOAT3), ("OSpecular", OT.CMOT_FLOAT1)):
        output = unreal.CustomOutput()
        output.set_editor_property("output_name", name)
        output.set_editor_property("output_type", kind)
        outputs.append(output)
    node.set_editor_property("additional_outputs", outputs)
    for name, source, pin in sources:
        C(source, pin, node, name)
    return node


def build_function(name=NAME, folder=None, texture_dir=TEXTURE_DIR):
    """Creates or rebuilds the function in place (inputs and outputs keep their ids). folder: scratch builds only."""
    if folder:
        G.FUNCTION_DIR = folder
    function = G.function_asset(name, "Berlin ground, Film mix look: soot, brick dust, damp, relief, loose stones; "
                                      "painted cobbles stay visible with their own grade")
    G.begin(function, "", GROUP)
    base = G.function_input("BaseColor", G.VECTOR3, 0, -2600, 0)
    rough = G.function_input("Roughness", G.SCALAR, 1, -2600, 120)
    normal = G.function_input("Normal", G.VECTOR3, 2, -2600, 240)
    cobble = G.function_input("CobbleWeight", G.SCALAR, 3, -2600, 360, "Height-blended BerlinCobble weight",
                              G.const(0.0, -2800, 380))
    node = film([(base, ""), (rough, ""), (normal, "")], (cobble, ""), texture_dir)
    for i, (label, pin) in enumerate((("BaseColor", "return"), ("Roughness", "ORoughness"), ("Normal", "ONormal"),
                                      ("Specular", "OSpecular"))):
        G.function_output(label, node, pin, i, -900, i * 120)
    if folder:
        G.mel.update_material_function(function)
        return function
    return G.finish_function(function)


DECAL_SOURCE = "/Game/RTS_Survival/Materials/Decals/DirtTracks"
DECAL_DEST = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Decals"
DECAL_BRIGHTNESS = 0.45


def dark_decals(names):
    """Berlin children of the shared dirt-track decals, dark enough for the Film mix ground. Eight maps use the
    originals, so those stay as they are. {source path: child asset}."""
    made = {}
    for name in names:
        path = "%s/%s_BerlinFilm" % (DECAL_DEST, name)
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                name + "_BerlinFilm", DECAL_DEST, unreal.MaterialInstanceConstant,
                unreal.MaterialInstanceConstantFactoryNew())
        child = unreal.load_asset(path)
        child.set_editor_property("parent", unreal.load_asset("%s/%s" % (DECAL_SOURCE, name)))
        G.mel.set_material_instance_scalar_parameter_value(child, "BaseColour_Brightness", DECAL_BRIGHTNESS)
        G.mel.update_material_instance(child)
        if not unreal.EditorAssetLibrary.save_loaded_asset(child, False):
            G.failures.append("decal not saved: " + path)
        made["%s/%s" % (DECAL_SOURCE, name)] = child
    return made
