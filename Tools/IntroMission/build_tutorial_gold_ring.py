"""Builds M_TutorialGoldRing: the pulsing golden ground ring around a converter the tutorial asks the player to switch
on (ATutorialGoldMarker, mission node HighlightPlayerResourceConverters). Rebuild only into a fresh asset.

Run headless:
    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nullrhi"""
import unreal

FOLDER = "/Game/RTS_Survival/Materials/Tutorial"
NAME = "M_TutorialGoldRing"
EMISSIVE_STRENGTH = 2.0

CODE = """
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float Pixel = max(fwidth(R), 0.004);
float Pulse = 0.5 + 0.5 * sin(Time * 6.28318530718 / 1.1);

// Two solid rings: the outer one marks the spot, the inner one breathes with the pulse.
float Outer = 1.0 - smoothstep(0.035, 0.035 + Pixel, abs(R - 0.90));
float Inner = 1.0 - smoothstep(0.012, 0.012 + Pixel, abs(R - (0.76 + 0.03 * Pulse)));

// Turning dashes between the rings catch the eye.
float Turn = atan2(P.y, P.x) / 6.28318530718 + 0.5;
float Dash = step(frac(Turn * 14.0 - Time * 0.45), 0.55);
float Dashes = Dash * (1.0 - smoothstep(0.035, 0.035 + Pixel, abs(R - 0.83)));

// A wave that runs inwards, towards the building to click.
float Wave = frac(Time * 0.75);
float WaveRadius = lerp(0.98, 0.45, Wave);
float Ripple = (1.0 - smoothstep(0.0, 0.05, abs(R - WaveRadius))) * (1.0 - Wave);

float Glow = exp(-pow((R - 0.86) / 0.11, 2.0)) * (0.20 + 0.25 * Pulse);
float Alpha = saturate(Outer + Inner * 0.8 + Dashes * 0.9 + Ripple * 0.7 + Glow);

// Walls, cliffs and unit sides get stretched projections; fade where the receiving surface is steep.
float3 SurfaceNormal = normalize(cross(ddx(WorldPos), ddy(WorldPos)));
Alpha *= smoothstep(0.30, 0.60, abs(SurfaceNormal.z)) * (1.0 - smoothstep(0.98, 1.0, R));

float3 Gold = lerp(float3(1.0, 0.50, 0.03), float3(1.0, 0.70, 0.12), saturate(Outer + Ripple));
return float4(Gold * (0.65 + 0.55 * Pulse), Alpha);
"""


def main():
    path = FOLDER + "/" + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.log("GOLDRING exists, left as is: " + path)
        return
    lib = unreal.MaterialEditingLibrary
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    custom = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -500, 0)
    custom.set_editor_property("code", CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for input_name in ("UV", "Time", "WorldPos"):
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", input_name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    for row, (input_name, node_class) in enumerate((
            ("UV", unreal.MaterialExpressionTextureCoordinate),
            ("Time", unreal.MaterialExpressionTime),
            ("WorldPos", unreal.MaterialExpressionWorldPosition))):
        node = lib.create_material_expression(material, node_class, -800, row * 150)
        lib.connect_material_expressions(node, "", custom, input_name)

    color = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -250, 0)
    for channel, used in (("r", True), ("g", True), ("b", True), ("a", False)):
        color.set_editor_property(channel, used)
    lib.connect_material_expressions(custom, "", color, "")
    alpha = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -250, 200)
    for channel, used in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(channel, used)
    lib.connect_material_expressions(custom, "", alpha, "")
    strength = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -120, 0)
    strength.set_editor_property("const_b", EMISSIVE_STRENGTH)
    lib.connect_material_expressions(color, "", strength, "A")

    lib.connect_material_property(strength, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(material)
    unreal.log("GOLDRING saved: %s" % unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False))


main()
