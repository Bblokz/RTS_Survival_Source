"""Builds M_BuildRadiusZone: the deferred decal that draws all player build radii as one zone (Docs/UI/BuildRadiusZone.md).
ABuildRadiusZoneDecal sets CircleCount and Circle0..Circle31 = (world X, world Y, radius cm) and fits the decal box
around the circles. Per pixel the shader takes the union distance (min over circles of distance - radius), so
overlapping radii merge into one border with no inner arcs.

Run headless (throwaway editor, see Docs/UI/BuildRadiusZone.md) or through the UECP bridge:
    exec(open(r"D:/UE5Projects/RTS_Survival/Source/Tools/BuildRadiusZone/build_build_radius_zone_material.py").read())
A new material is built from scratch; an existing one only gets its Custom node code replaced, because the zone decal
may hold it and emptying a live material can crash the editor. With RTS_BUILD_RADIUS_ZONE_REBUILD=1 (set by the
headless runner's -BuildMaterial, where nothing holds the asset) an existing material is deleted and built anew."""
import os

import unreal

FOLDER = "/Game/RTS_Survival/Materials/RadiusMaterials/BuildRadiusZone"
NAME = "M_BuildRadiusZone"
MAX_CIRCLES = 32

# Tunable look; the C++ never sets these, so an MI or this table is where the look changes.
SCALARS = {
    "LineHalfWidthCm": 30.0,
    "HaloWidthCm": 60.0,
    "SegmentLengthCm": 520.0,
    "GapFraction": 0.28,
    "MarchSpeed": 0.12,
    "TintBandCm": 700.0,
    "TintAlpha": 0.10,
    "InteriorAlpha": 0.025,
    "SteepFade": 0.45,
}
# Multiplies the emissive output only; the Custom node never reads it.
EMISSIVE_STRENGTH = 1.2
# Emissive glows only where the zone is near opaque (the border); the faint tint stays unlit so the interior does not
# wash out. Emissive mask = saturate((opacity - start) * gain).
EMISSIVE_OPACITY_START = 0.3
EMISSIVE_OPACITY_GAIN = 2.5
VECTORS = {
    "LineColor": (1.0, 0.82, 0.46),
    "TintColor": (1.0, 0.86, 0.56),
    "HaloColor": (0.035, 0.028, 0.02),
}

CODE = """
struct FZone
{
    float Stroke(float Distance, float HalfWidth, float Softness) { return 1.0 - smoothstep(HalfWidth - Softness, HalfWidth + Softness, abs(Distance)); }
    float4 Over(float4 Below, float3 Color, float Alpha) { return float4(Below.rgb * (1.0 - Alpha) + Color * Alpha, Below.a + Alpha * (1.0 - Below.a)); }
};
FZone Zone;
float3 Circles[__MAX__] = { __CIRCLE_LIST__ };
int Count = (int)clamp(CircleCount, 0.0, __MAX__.0);
float2 P = WorldPos.xy;

// Union distance: negative inside any build radius, zero on the merged border.
float Union = 1.0e9;
int Nearest = 0;
for (int Index = 0; Index < __MAX__; ++Index)
{
    if (Index >= Count)
    {
        break;
    }
    float Distance = length(P - Circles[Index].xy) - Circles[Index].z;
    if (Distance < Union)
    {
        Union = Distance;
        Nearest = Index;
    }
}
if (Count == 0)
{
    return float4(0.0, 0.0, 0.0, 0.0);
}

// One screen pixel in cm keeps every stroke crisp from any zoom.
float Pixel = max(fwidth(Union), 0.5);

// Walls, cliffs and unit sides get stretched projections; fade where the receiving surface is steep.
float3 SurfaceNormal = normalize(cross(ddx(WorldPos), ddy(WorldPos)));
float Flatness = smoothstep(SteepFade - 0.15, SteepFade + 0.15, abs(SurfaceNormal.z));

// Segments run along the circle that owns this stretch of border; a whole number per circle so there is no seam.
float3 Owner = Circles[Nearest];
float2 FromCenter = P - Owner.xy;
float Turn = atan2(FromCenter.y, FromCenter.x) / 6.28318530718 + 0.5;
float SegmentCount = max(1.0, round(6.28318530718 * Owner.z / max(SegmentLengthCm, 50.0)));
float SegmentCoord = Turn * SegmentCount - Time * MarchSpeed;
float Local = frac(SegmentCoord);
float Fill = 1.0 - saturate(GapFraction);
float SegmentSoftness = saturate(Pixel * 1.5 * SegmentCount / max(6.28318530718 * Owner.z, 1.0));
float Segment = smoothstep(0.0, SegmentSoftness + 0.001, Local) * (1.0 - smoothstep(Fill - SegmentSoftness - 0.001, Fill, Local));

float4 Result = float4(0.0, 0.0, 0.0, 0.0);
float Inside = 1.0 - smoothstep(-Pixel, Pixel, Union);
Result = Zone.Over(Result, TintColor, Inside * InteriorAlpha);
float BandDepth = saturate(-Union / max(TintBandCm, 1.0));
Result = Zone.Over(Result, TintColor, Inside * TintAlpha * (1.0 - BandDepth) * (1.0 - BandDepth));

// Dark halo behind the border so it reads on snow and sand alike.
Result = Zone.Over(Result, HaloColor, Zone.Stroke(Union, LineHalfWidthCm + HaloWidthCm, max(HaloWidthCm * 0.5, Pixel)) * 0.5);
// Thin continuous core keeps the border readable through the gaps between segments.
Result = Zone.Over(Result, LineColor, Zone.Stroke(Union, LineHalfWidthCm * 0.32, Pixel) * 0.45);
Result = Zone.Over(Result, LineColor, Zone.Stroke(Union, LineHalfWidthCm, Pixel) * Segment);

Result.a *= Flatness;
// Over() leaves colour premultiplied; the decal wants it straight.
Result.rgb /= max(Result.a, 0.0001);
return Result;
"""


def make_code():
    circle_list = ", ".join("Circle" + str(index) for index in range(MAX_CIRCLES))
    return CODE.replace("__CIRCLE_LIST__", circle_list).replace("__MAX__", str(MAX_CIRCLES))


def find_custom(material):
    for index in range(8):
        found = unreal.find_object(None, material.get_path_name() + ":MaterialExpressionCustom_" + str(index))
        if found:
            return found
    return None


def add_scalar(material, name, value, x, y):
    lib = unreal.MaterialEditingLibrary
    node = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def add_vector(material, name, rgb, x, y):
    lib = unreal.MaterialEditingLibrary
    node = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 0.0))
    return node


def build_new():
    lib = unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    custom = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", make_code())
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("description", "BuildRadiusZone")

    input_names = ["WorldPos", "Time", "CircleCount"] + list(SCALARS.keys()) + list(VECTORS.keys())
    input_names += ["Circle" + str(index) for index in range(MAX_CIRCLES)]
    inputs = []
    for input_name in input_names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", input_name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)

    row = -1600
    world = lib.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -900, row)
    lib.connect_material_expressions(world, "", custom, "WorldPos")
    time = lib.create_material_expression(material, unreal.MaterialExpressionTime, -900, row + 80)
    lib.connect_material_expressions(time, "", custom, "Time")
    count = add_scalar(material, "CircleCount", 0.0, -900, row + 160)
    lib.connect_material_expressions(count, "", custom, "CircleCount")
    row += 260
    for name, value in SCALARS.items():
        lib.connect_material_expressions(add_scalar(material, name, value, -900, row), "", custom, name)
        row += 80
    for name, rgb in VECTORS.items():
        lib.connect_material_expressions(add_vector(material, name, rgb, -900, row), "", custom, name)
        row += 160
    for index in range(MAX_CIRCLES):
        name = "Circle" + str(index)
        lib.connect_material_expressions(add_vector(material, name, (0.0, 0.0, 0.0), -1200, -1600 + index * 160), "",
                                         custom, name)

    colour = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -120, -100)
    for channel, keep in zip("rgba", (True, True, True, False)):
        colour.set_editor_property(channel, keep)
    lib.connect_material_expressions(custom, "", colour, "")
    opacity = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -120, 120)
    for channel, keep in zip("rgba", (False, False, False, True)):
        opacity.set_editor_property(channel, keep)
    lib.connect_material_expressions(custom, "", opacity, "")
    strength = add_scalar(material, "EmissiveStrength", EMISSIVE_STRENGTH, -120, -260)
    glow = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, 100, -220)
    lib.connect_material_expressions(colour, "", glow, "A")
    lib.connect_material_expressions(strength, "", glow, "B")
    mask_offset = lib.create_material_expression(material, unreal.MaterialExpressionSubtract, 100, 40)
    mask_offset.set_editor_property("const_b", EMISSIVE_OPACITY_START)
    lib.connect_material_expressions(opacity, "", mask_offset, "A")
    mask_gain = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, 260, 40)
    mask_gain.set_editor_property("const_b", EMISSIVE_OPACITY_GAIN)
    lib.connect_material_expressions(mask_offset, "", mask_gain, "A")
    mask = lib.create_material_expression(material, unreal.MaterialExpressionSaturate, 420, 40)
    lib.connect_material_expressions(mask_gain, "", mask, "")
    emissive = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, 420, -180)
    lib.connect_material_expressions(glow, "", emissive, "A")
    lib.connect_material_expressions(mask, "", emissive, "B")

    lib.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    return material


def build():
    path = FOLDER + "/" + NAME
    if os.environ.get("RTS_BUILD_RADIUS_ZONE_REBUILD") == "1" and unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        custom = find_custom(material)
        if custom is None:
            raise RuntimeError("No Custom node in " + path)
        custom.set_editor_property("code", make_code())
    else:
        material = build_new()
    unreal.MaterialEditingLibrary.recompile_material(material)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    print("RTS_BUILD_RADIUS_ZONE built", path, "saved=" + str(saved))
    return material


build()
