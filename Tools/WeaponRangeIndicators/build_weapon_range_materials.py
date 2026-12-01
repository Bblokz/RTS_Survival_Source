"""Builds the weapon range ground shaders (Docs/UI/WeaponRangeIndicators.md).
  M_WeaponArcRange    FullCircle_TeamWeaponArc  sector of fire: hatched wedge, marching signal-red limits, toothed far edge
  M_WeaponRangeRadius FUllCircle_Weaponrange    danger band: hatched band inside a signal-red rim with creeping teeth
Picked by the owner on 2026-11-29 (Arc 2 + Circle 2 of the six options in range_indicators.html).

Run through the UECP bridge:
    exec(open(r"<repo>/Source/Tools/WeaponRangeIndicators/build_weapon_range_materials.py").read())
or one-shot headless with -ExecutePythonScript.
A new material is built from scratch; an existing one only gets its Custom node code replaced, because pooled radius
actors may hold it and emptying a live material can crash the editor.

The radius pool scales the 100 cm engine plane to the diameter and sets RadiusCm (and WeaponArc, the half-angle in
degrees, for the arc). The shaders work from the pixel's position in the plane's local space, like the old
M_ArcRange did, so local +X is the actor's forward (the disc is attached yaw-only) whatever the plane's UV layout is.
p below is the pixel in cm from the centre. Everything is drawn inside the plane: the rim sits 36 cm in so its dark
backing is never clipped by the square plane edge."""
import unreal

FOLDER = "/Game/RTS_Survival/Materials/RadiusMaterials"
SCALARS = {"RadiusCm": 3000.0, "WeaponArc": 30.0, "Brightness": 1.6}

COMMON = """
struct FAura
{
    float Stroke(float Distance, float HalfWidth, float Softness) { return 1.0 - smoothstep(HalfWidth - Softness, HalfWidth + Softness, abs(Distance)); }
    float Inside(float Distance, float Softness) { return 1.0 - smoothstep(-Softness, Softness, Distance); }
    float4 Over(float4 Below, float3 Color, float Alpha) { return float4(Below.rgb * (1.0 - Alpha) + Color * Alpha, Below.a + Alpha * (1.0 - Below.a)); }
    float Hash(float2 P) { return frac(sin(dot(P, float2(127.1, 311.7))) * 43758.5453); }
    float Noise(float2 P)
    {
        float2 I = floor(P);
        float2 F = frac(P);
        F = F * F * (3.0 - 2.0 * F);
        return lerp(lerp(Hash(I), Hash(I + float2(1.0, 0.0)), F.x), lerp(Hash(I + float2(0.0, 1.0)), Hash(I + float2(1.0, 1.0)), F.x), F.y);
    }
};
FAura Aura;
// The engine plane spans -50..50 in local space; local +X is forward.
float2 UV = LocalPos.xy / 100.0 + 0.5;
float Plane = max(RadiusCm, 100.0);
float2 p = (UV - 0.5) * 2.0 * Plane;
float Radius = Plane - 36.0;
float Radial = length(p);
float Angle = atan2(p.y, p.x);
float Edge = Radial - Radius;
// One screen pixel in cm keeps every stroke crisp from any zoom.
float Pixel = max(fwidth(Radial), 1.0);
float4 Result = float4(0.0, 0.0, 0.0, 0.0);
float3 Signal = float3(1.0, 0.27, 0.07);
float3 Cream = float3(0.95, 0.88, 0.72);
float3 Dark = float3(0.035, 0.01, 0.0);
float Wear = 0.72 + 0.28 * Aura.Noise(p / 55.0);
float Line = max(10.0, Pixel);
float Thin = max(2.5, Pixel * 0.6);
// Map hatching at 45 degrees; fades out when zoomed so far that it would shimmer.
float HatchSpacing = 90.0;
float Hatch = (frac((p.x + p.y) * 0.70710678 / HatchSpacing) - 0.5) * HatchSpacing;
float HatchFade = smoothstep(HatchSpacing * 0.4, HatchSpacing * 0.15, Pixel);
"""

ARC = COMMON + """
// WeaponArc is the half-angle of the traverse in degrees.
float Half = radians(clamp(WeaponArc, 1.0, 180.0));
float Side = Radial * sin(clamp(abs(Angle) - Half, -1.5707963, 1.5707963));
float Wedge = max(Edge, Side);
float InSector = Aura.Inside(Wedge, Pixel);
float InRange = Aura.Inside(Edge, Pixel);
float InTraverse = Aura.Inside(Side, Pixel);
float SideMask = InRange * smoothstep(160.0, 280.0, Radial);

// Sector of fire: hatched, the hatching thickening towards the limits.
float Band = 1.0 - smoothstep(0.0, clamp(Radius * 0.12, 240.0, 600.0), -Wedge);
Result = Aura.Over(Result, Signal, InSector * 0.02);
Result = Aura.Over(Result, Signal, Aura.Stroke(Hatch, 6.5, Pixel) * InSector * HatchFade * (0.07 + 0.27 * Band) * Wear);

// Limits: stencil dashes marching outwards, solid near the gun.
float Period = 210.0;
float Along = frac((Radial - Time * 60.0) / Period) * Period;
float Dash = max(Aura.Inside(abs(Along - 70.0) - 70.0, Pixel), step(Radial, 560.0));
Result = Aura.Over(Result, Dark, Aura.Stroke(Side + 4.0, Line + 16.0, 10.0) * SideMask * 0.62);
Result = Aura.Over(Result, Signal, Aura.Stroke(Side, Line, Pixel) * SideMask * Dash * Wear);

// Limit of fire on the far edge: a line with teeth pointing in.
float ToothSpacing = 170.0;
float Cell = (frac(Angle * Radius / ToothSpacing) - 0.5) * ToothSpacing;
float Depth = -Edge;
float Tooth = max(abs(Cell) * 1.5 + Depth - 72.0, -Depth) / 1.8;
float Teeth = Aura.Inside(Tooth, Pixel) * InTraverse;
Result = Aura.Over(Result, Dark, saturate(Aura.Stroke(Edge + 4.0, Line + 14.0, 10.0) + Aura.Inside(Tooth - 7.0, Pixel)) * InTraverse * 0.62);
Result = Aura.Over(Result, Signal, saturate(Aura.Stroke(Edge, Line, Pixel) + Teeth) * InTraverse * Wear);
Result = Aura.Over(Result, Cream, Aura.Stroke(Edge - 20.0, Thin, Pixel) * InTraverse * 0.75);
return Result;
"""

CIRCLE = COMMON + """
// Danger band: hatching that builds up towards the rim; the middle stays clear.
float Covered = Aura.Inside(Edge, Pixel);
Result = Aura.Over(Result, Signal, Covered * 0.015);
float BandWidth = clamp(Radius * 0.1, 220.0, 520.0);
float Band = smoothstep(Radius - BandWidth, Radius, Radial);
Result = Aura.Over(Result, Signal, Aura.Stroke(Hatch, 6.5, Pixel) * HatchFade * Band * Band * 0.4 * Covered * Wear);

// Rim: signal line with teeth pointing in, creeping round slowly.
float ToothSpacing = 170.0;
float Count = max(16.0, round(6.2831853 * Radius / ToothSpacing));
float Slot = Angle / 6.2831853 * Count + Time * 0.12;
float Cell = (frac(Slot) - 0.5) * 6.2831853 * Radius / Count;
float Depth = -Edge;
float Tooth = max(abs(Cell) * 1.5 + Depth - 72.0, -Depth) / 1.8;
float Teeth = Aura.Inside(Tooth, Pixel);
Result = Aura.Over(Result, Dark, saturate(Aura.Stroke(Edge + 4.0, Line + 14.0, 10.0) + Aura.Inside(Tooth - 7.0, Pixel)) * 0.62);
Result = Aura.Over(Result, Signal, saturate(Aura.Stroke(Edge, Line, Pixel) + Teeth) * Wear);
Result = Aura.Over(Result, Cream, Aura.Stroke(Edge - 20.0, Thin, Pixel) * 0.75);
return Result;
"""


def find_custom(material):
    for index in range(8):
        found = unreal.find_object(None, material.get_path_name() + ":MaterialExpressionCustom_" + str(index))
        if found:
            return found
    return None


def add_scalar(material, name, x, y):
    scalar = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    scalar.set_editor_property("parameter_name", name)
    scalar.set_editor_property("default_value", SCALARS[name])
    return scalar


def build_new(name, code, uses_arc):
    lib = unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_AFTER_DOF)

    custom = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", code)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("description", "WeaponRange")
    input_names = ["LocalPos", "Time", "RadiusCm"] + (["WeaponArc"] if uses_arc else [])
    inputs = []
    for input_name in input_names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", input_name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)

    world = lib.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -1000, -260)
    to_local = lib.create_material_expression(material, unreal.MaterialExpressionTransformPosition, -760, -260)
    to_local.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    to_local.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    lib.connect_material_expressions(world, "", to_local, "")
    lib.connect_material_expressions(to_local, "", custom, "LocalPos")
    time = lib.create_material_expression(material, unreal.MaterialExpressionTime, -700, -120)
    lib.connect_material_expressions(time, "", custom, "Time")
    lib.connect_material_expressions(add_scalar(material, "RadiusCm", -700, -40), "", custom, "RadiusCm")
    if uses_arc:
        lib.connect_material_expressions(add_scalar(material, "WeaponArc", -700, 40), "", custom, "WeaponArc")

    colour = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -80, -100)
    for channel, keep in zip("rgba", (True, True, True, False)):
        colour.set_editor_property(channel, keep)
    lib.connect_material_expressions(custom, "", colour, "")
    opacity = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -80, 100)
    for channel, keep in zip("rgba", (False, False, False, True)):
        opacity.set_editor_property(channel, keep)
    lib.connect_material_expressions(custom, "", opacity, "")
    emissive = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, 120, -100)
    lib.connect_material_expressions(colour, "", emissive, "A")
    lib.connect_material_expressions(add_scalar(material, "Brightness", -80, -220), "", emissive, "B")

    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    return material


def build(name, code, uses_arc):
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        custom = find_custom(material)
        if custom is None:
            raise RuntimeError("No Custom node in " + path)
        custom.set_editor_property("code", code)
    else:
        material = build_new(name, code, uses_arc)
    unreal.MaterialEditingLibrary.recompile_material(material)
    print("built", name, unreal.EditorAssetLibrary.save_loaded_asset(material, False))
    return material


build("M_WeaponArcRange", ARC, True)
build("M_WeaponRangeRadius", CIRCLE, False)
