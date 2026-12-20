"""Builds M_CaptureArea: the deferred decal with the toothed line around a supply point (Docs/UI/SupplyPointCaptureArea.md).
USupplyCaptureAreaComponent sets AreaCenter, AreaRadius and Strength on its MID. The shader measures the 3D distance to
the centre, so the line is exactly where the capture sphere of ASupplyPoint meets the ground, also on slopes.

Run headless (-run=pythonscript) or exec() it in a live editor. An existing material only gets its Custom node code
replaced (instances may be in use); RTS_CAPTURE_AREA_REBUILD=1 deletes and rebuilds it, for a throwaway editor only."""
import os

import unreal

FOLDER = "/Game/RTS_Survival/Materials/RadiusMaterials/CaptureArea"
NAME = "M_CaptureArea"

# AreaRadius and Strength are set by the C++; the rest is the look.
SCALARS = {
    "AreaRadius": 1200.0,
    "Strength": 1.0,
    "LineHalfWidthCm": 11.0,
    "HaloWidthCm": 14.0,
    "ToothSpacingCm": 230.0,
    "ToothBaseCm": 80.0,
    "ToothDepthCm": 62.0,
    "SteepFade": 0.45,
}
# Only enough to stay readable at night; more drowns the fainter look of a held point.
EMISSIVE_STRENGTH = 0.08
VECTORS = {
    "AreaCenter": (0.0, 0.0, 0.0),
    "LineColor": (0.92, 0.92, 0.88),
    "HaloColor": (0.02, 0.02, 0.018),
}

CODE = """
float3 FromCenter = WorldPos - AreaCenter;
// Negative inside the capture sphere, zero on the line.
float Edge = length(FromCenter) - AreaRadius;
// One screen pixel in cm keeps the line crisp from any zoom.
float Pixel = max(fwidth(Edge), 0.5);

// Walls and vehicle sides get stretched projections; fade where the receiving surface is steep.
float3 SurfaceNormal = normalize(cross(ddx(WorldPos), ddy(WorldPos)));
float Flatness = smoothstep(SteepFade - 0.15, SteepFade + 0.15, abs(SurfaceNormal.z));

// Teeth: triangles standing on the line and pointing inward, to where units must stand. A whole number around.
const float TwoPi = 6.28318530718;
float ToothCount = max(3.0, round(TwoPi * AreaRadius / max(ToothSpacingCm, 10.0)));
float Turn = atan2(FromCenter.y, FromCenter.x) / TwoPi + 0.5;
float Along = abs(frac(Turn * ToothCount) - 0.5) * TwoPi * AreaRadius / ToothCount;
float Depth = -Edge;
float HalfBase = ToothBaseCm * 0.5;
// Distance to the slanted sides, negative inside the triangle.
float2 SideNormal = normalize(float2(ToothDepthCm, HalfBase));
float Tooth = max(dot(float2(Along - HalfBase, Depth), SideNormal), -Depth);

float Shape = min(abs(Edge) - LineHalfWidthCm, Tooth);
float White = 1.0 - smoothstep(-Pixel, Pixel, Shape);
float Halo = (1.0 - smoothstep(0.0, HaloWidthCm + Pixel, Shape)) * 0.55;

float Alpha = White + Halo * (1.0 - White);
float3 Color = lerp(HaloColor, LineColor, White / max(Alpha, 0.0001));
return float4(Color, Alpha * Flatness * Strength);
"""


def add_parameter(material, name, value, y):
    lib = unreal.MaterialEditingLibrary
    is_vector = isinstance(value, tuple)
    kind = unreal.MaterialExpressionVectorParameter if is_vector else unreal.MaterialExpressionScalarParameter
    node = lib.create_material_expression(material, kind, -900, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*value, 0.0) if is_vector else value)
    return node


def add_mask(material, channels, y):
    node = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionComponentMask, -120, y)
    for channel in "rgba":
        node.set_editor_property(channel, channel in channels)
    return node


def build_new():
    lib = unreal.MaterialEditingLibrary
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    custom = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("description", "CaptureArea")
    parameters = {**SCALARS, **VECTORS}
    inputs = []
    for input_name in ["WorldPos", *parameters]:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", input_name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)

    world = lib.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -900, -700)
    links = [lib.connect_material_expressions(world, "", custom, "WorldPos")]
    for index, (name, value) in enumerate(parameters.items()):
        node = add_parameter(material, name, value, -600 + index * 140)
        links.append(lib.connect_material_expressions(node, "", custom, name))

    colour = add_mask(material, "rgb", -100)
    links.append(lib.connect_material_expressions(custom, "", colour, ""))
    opacity = add_mask(material, "a", 120)
    links.append(lib.connect_material_expressions(custom, "", opacity, ""))
    strength = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -120, -260)
    strength.set_editor_property("parameter_name", "EmissiveStrength")
    strength.set_editor_property("default_value", EMISSIVE_STRENGTH)
    glow = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, 100, -220)
    links.append(lib.connect_material_expressions(colour, "", glow, "A"))
    links.append(lib.connect_material_expressions(strength, "", glow, "B"))

    links.append(lib.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR))
    links.append(lib.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
    links.append(lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY))
    if not all(links):
        raise RuntimeError("RTS_CAPTURE_AREA a material pin did not connect: " + str(links))
    return material


def build():
    path = FOLDER + "/" + NAME
    if os.environ.get("RTS_CAPTURE_AREA_REBUILD") == "1" and unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        custom = unreal.find_object(None, material.get_path_name() + ":MaterialExpressionCustom_0")
        if custom is None:
            raise RuntimeError("No Custom node in " + path)
        custom.set_editor_property("code", CODE)
    else:
        material = build_new()
    unreal.MaterialEditingLibrary.recompile_material(material)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    print("RTS_CAPTURE_AREA built", path, "saved=" + str(saved))


build()
