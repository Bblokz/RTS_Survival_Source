"""Builds the skirmish lobby's holo-glass look (design C, Frontstahl parts) — run with -run=pythonscript.

Creates in /Game/RTS_Survival/Skirmish/UI:
  M_UISkinSliceGlass    the Frontstahl 9-slice shader (UISkins/_generator/ui_skin_material.py) plus a glass mode:
                        the dark plate inside the rim turns into smoked glass (over a BackgroundBlur) with scan lines,
                        a slow sheen sweep and an optional coloured glow (team colour in the player rows); the steel
                        rim, screws and cyan ticks/brackets stay solid.
  MI_SkGlass_*          glass copies of the Frontstahl slice instances the lobby uses (all slice parameters copied).
  M_UI_HoloMap          the map preview as a cyan table projection: scan lines, a moving scan bar, an 8x8 grid,
                        corner brackets and a vignette (texture parameter Preview, SizeUnits set by the widget).
  M_UI_HoloPing         expanding ring behind a start marker (Color, Phase set per marker).
Idempotent: rebuilds the materials in place and overwrites the instances.
"""
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/UISkins/_generator")
import ui_skin_material as skin  # noqa: E402

FOLDER = "/Game/RTS_Survival/Skirmish/UI"
SLICES = "/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/Instances/"
LIB = unreal.MaterialEditingLibrary

GLASS_HLSL = r'''
// ---- glass mode (skirmish lobby): the dark plate inside the rim becomes smoked glass; bright art stays solid
float2 fromEdge = min(localUnits, innerUnits - localUnits);
float edgeDist = min(fromEdge.x, fromEdge.y);
float glassZone = saturate((edgeDist - GlassInset) / max(GlassFade, 0.01)) * inside;
float brightness = max(baseColor.r, max(baseColor.g, baseColor.b));
float keep = smoothstep(GlassKeep.x, GlassKeep.y, brightness);
float glass = glassZone * (1.0 - keep) * GlassOn;
float scan = 1.0 - ScanStrength * step(0.5, frac(localUnits.y / max(ScanPeriod, 0.5)));
float sheenPhase = frac(T / max(SheenPeriod, 0.1) + SheenOffset);
float diag = (localUnits.x + localUnits.y * 0.45) / max(innerUnits.x + innerUnits.y * 0.45, 1.0);
float sheen = saturate(1.0 - abs(diag - (sheenPhase * 2.4 - 0.7)) / 0.05) * SheenStrength;
float topLight = saturate(1.0 - localUnits.y / 70.0) * TopLight;
float2 glowDelta = (localUnits / innerUnits - GlowPos.xy) * float2(innerUnits.x / innerUnits.y, 1.0);
float glow = saturate(1.0 - length(glowDelta) / max(GlowPos.z, 0.001));
glow = glow * glow * GlowColor.a;
float3 glassColor = (grimed * GlassMetal + GlassTint.rgb) * scan + (sheen + topLight) * float3(0.70, 0.95, 1.0)
                  + glow * GlowColor.rgb;
float3 solidColor = color * lerp(1.0, AccentGlow, keep * glassZone * GlassOn);
float3 outColor = lerp(solidColor, glassColor, glass);
float outAlpha = baseColor.a * inside * lerp(1.0, saturate(GlassTint.a + sheen * 0.35 + glow * 0.3), glass);
return float4(outColor, outAlpha);
'''

GLASS_SCALARS = {"GlassOn": 1.0, "GlassInset": 6.0, "GlassFade": 4.0, "GlassMetal": 0.4, "ScanStrength": 0.16,
                 "ScanPeriod": 3.0, "SheenPeriod": 7.0, "SheenOffset": 0.0, "SheenStrength": 0.16, "TopLight": 0.05,
                 "AccentGlow": 1.35}
GLASS_VECTORS = {"GlassTint": (0.004, 0.018, 0.026, 0.74), "GlassKeep": (0.07, 0.16, 0.0, 0.0),
                 "GlowColor": (0.0, 0.0, 0.0, 0.0), "GlowPos": (0.0, 0.5, 1.0, 0.0)}

HOLO_MAP_HLSL = r'''
float2 px = NUV * SizeUnits.xy;
float3 src = Preview.SampleGrad(PreviewSampler, NUV, ddx(NUV), ddy(NUV)).rgb;
float lum = dot(src, float3(0.30, 0.59, 0.11));
float3 ramp = lerp(float3(0.0, 0.03, 0.045), float3(0.62, 0.98, 1.0), saturate(pow(saturate(lum * Gain), 0.85)));
float3 c = lerp(src, ramp, HoloMix);
c *= 1.0 - ScanStrength * step(0.5, frac(px.y / max(ScanPeriod, 0.5)));
float bar = frac(T * SweepSpeed) * 1.2 - 0.1;
float d = NUV.y - bar;
float sweep = saturate(1.0 - abs(d) / 0.006) * 0.6 + saturate(1.0 + d / 0.10) * step(d, 0.0) * 0.12;
c += sweep * float3(0.45, 0.95, 1.0) * SweepStrength;
float2 cell = abs(frac(NUV * 8.0 + 0.5) - 0.5) * SizeUnits.xy / 8.0;
float grid = saturate(1.0 - min(cell.x, cell.y) / 0.9);
c += grid * GridStrength * float3(0.40, 0.90, 1.0);
float2 e = min(px, SizeUnits.xy - px);
float corner = step(e.x, BracketLen) * step(e.y, BracketLen) * max(step(e.x, BracketWidth), step(e.y, BracketWidth));
float2 v = NUV - 0.5;
c *= 1.0 - dot(v, v) * Vignette;
c *= 0.97 + 0.03 * sin(T * 31.0) * sin(T * 7.7);
c = lerp(c, float3(0.75, 0.98, 1.0), corner);
return float4(c, 1.0);
'''

PING_HLSL = r'''
float r = length(NUV - 0.5) * 2.0;
float t = frac(T * 0.55 + Phase);
float radius = lerp(0.34, 1.0, t);
float ring = saturate(1.0 - abs(r - radius) / 0.07) * (1.0 - t);
float core = pow(saturate(1.0 - r / 0.62), 2.0) * 0.45;
return float4(Color.rgb, saturate(ring * 0.95 + core) * Color.a);
'''


def log(message):
    unreal.log_warning("SKGLASS " + str(message))


def build_glass_material():
    skin.MATERIAL_PATH = FOLDER
    skin.MATERIAL_NAME = "M_UISkinSliceGlass"
    marker = "return float4(color, baseColor.a * inside);"
    assert skin.HLSL.count(marker) == 1, "slice HLSL changed: glass hook not found"
    skin.HLSL = skin.HLSL.replace(marker, GLASS_HLSL)
    skin.SCALARS = dict(skin.SCALARS, **GLASS_SCALARS)
    skin.VECTORS = dict(skin.VECTORS, **GLASS_VECTORS)
    material = skin.build(force=True)
    log("built %s" % material.get_path_name())
    return material


def build_custom_material(name, hlsl, scalars, vectors, textures, uv_only=False):
    """A UI material with one Custom node fed by UI UVs, time and the given parameters."""
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        for _ in range(8):
            LIB.delete_all_material_expressions(material)
            if LIB.get_num_material_expressions(material) == 0:
                break
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material,
                                                                          unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    custom = LIB.create_material_expression(material, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", hlsl)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("description", name)
    inputs = []
    for input_name in ["NUV", "T"] + list(scalars) + list(vectors) + list(textures):
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", input_name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    uv_function = LIB.create_material_expression(material, unreal.MaterialExpressionMaterialFunctionCall, -900, -300)
    uv_function.set_editor_property("material_function",
                                    unreal.load_asset("/Engine/Functions/UserInterface/GetUserInterfaceUV"))
    LIB.connect_material_expressions(uv_function, "Normalized UV", custom, "NUV")
    time = LIB.create_material_expression(material, unreal.MaterialExpressionTime, -900, -150)
    time.set_editor_property("ignore_pause", True)
    LIB.connect_material_expressions(time, "", custom, "T")
    y = 0
    for param, value in scalars.items():
        node = LIB.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -900, y)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("default_value", value)
        LIB.connect_material_expressions(node, "", custom, param)
        y += 70
    for param, value in vectors.items():
        node = LIB.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -900, y)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("default_value", unreal.LinearColor(*value))
        rgba = LIB.create_material_expression(material, unreal.MaterialExpressionAppendVector, -700, y)
        LIB.connect_material_expressions(node, "", rgba, "A")
        LIB.connect_material_expressions(node, "A", rgba, "B")
        LIB.connect_material_expressions(rgba, "", custom, param)
        y += 110
    for param, texture in textures.items():
        node = LIB.create_material_expression(material, unreal.MaterialExpressionTextureObjectParameter, -900, y)
        node.set_editor_property("parameter_name", param)
        node.set_editor_property("texture", unreal.load_asset(texture))
        LIB.connect_material_expressions(node, "", custom, param)
        y += 160
    skin.connect_rgb_and_alpha(material, custom)
    LIB.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    log("built %s" % path)
    return material


# Glass copies: (new name, Frontstahl source instance, glass parameter overrides).
INSTANCES = [
    ("MI_SkGlass_Panel", "MI9_Custom_VariantPanel_480x848_u_n", {"GlassInset": 5.0}),
    ("MI_SkGlass_Header", "MI9_Custom_VariantHeader_560x80_u_n", {"GlassInset": 6.0, "SheenOffset": 0.4}),
    ("MI_SkGlass_MapFrame", "MI9_Custom_MapFrame_128x128_u_n", {"GlassInset": 7.0, "SheenOffset": 0.2}),
    ("MI_SkGlass_Row", "MI9_Custom_VariantUnitEntry_n_352x80_u_n", {"GlassInset": 4.0, "SheenStrength": 0.0}),
    ("MI_SkGlass_RowSelected", "MI9_Custom_VariantCard_s_440x216_u_h", {"GlassInset": 4.0, "SheenStrength": 0.06}),
    ("MI_SkGlass_Card", "MI9_Custom_VariantUnitEntry_n_352x80_u_n", {"GlassInset": 4.0, "SheenStrength": 0.0}),
    ("MI_SkGlass_CardSelected", "MI9_Custom_VariantUnitEntry_s_352x80_u_h", {"GlassInset": 4.0, "SheenStrength": 0.06}),
]


def copy_instance(name, source_name, overrides, parent):
    source = unreal.load_asset(SLICES + source_name)
    if source is None:
        raise RuntimeError("missing Frontstahl slice instance " + source_name)
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        instance = unreal.load_asset(path)
    else:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    LIB.set_material_instance_parent(instance, parent)
    LIB.clear_all_material_instance_parameters(instance)
    for param in LIB.get_scalar_parameter_names(source):
        LIB.set_material_instance_scalar_parameter_value(
            instance, param, LIB.get_material_instance_scalar_parameter_value(source, param))
    for param in LIB.get_vector_parameter_names(source):
        LIB.set_material_instance_vector_parameter_value(
            instance, param, LIB.get_material_instance_vector_parameter_value(source, param))
    for param in LIB.get_texture_parameter_names(source):
        LIB.set_material_instance_texture_parameter_value(
            instance, param, LIB.get_material_instance_texture_parameter_value(source, param))
    # Hover sweeps of the _h sources would run all the time here: the lobby drives hover itself.
    fx = LIB.get_material_instance_vector_parameter_value(source, "Fx")
    LIB.set_material_instance_vector_parameter_value(instance, "Fx", unreal.LinearColor(fx.r, 0.0, fx.b, fx.a))
    for param, value in overrides.items():
        LIB.set_material_instance_scalar_parameter_value(instance, param, value)
    LIB.update_material_instance(instance)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    size = LIB.get_material_instance_vector_parameter_value(instance, "BrushSize")
    log("instance %s from %s BrushSize=%.0fx%.0f" % (name, source_name, size.r, size.g))


def main():
    unreal.EditorAssetLibrary.make_directory(FOLDER)
    glass = build_glass_material()
    for name, source, overrides in INSTANCES:
        copy_instance(name, source, overrides, glass)
    build_custom_material(
        "M_UI_HoloMap", HOLO_MAP_HLSL,
        {"HoloMix": 0.62, "Gain": 1.2, "ScanStrength": 0.12, "ScanPeriod": 3.0, "SweepSpeed": 0.11,
         "SweepStrength": 0.55, "GridStrength": 0.07, "BracketLen": 22.0, "BracketWidth": 2.5, "Vignette": 0.9},
        {"SizeUnits": (520.0, 520.0, 0.0, 0.0)},
        {"Preview": "/Engine/EngineResources/WhiteSquareTexture"})
    build_custom_material("M_UI_HoloPing", PING_HLSL, {"Phase": 0.0}, {"Color": (0.25, 0.66, 1.0, 1.0)}, {})
    log("done")


main()
