"""Builds M_RailWheel_Reach: the deferred decal that marks where a bucket wheel cart can dig (Docs/Units/ShieldRailHarvestCart.md).
AShieldRailWheelReachDecal sets PlaceCount, Place0..31 = (pivot X, pivot Y, yaw in radians), OreCount and Ore0..15 = (X, Y).
The shape is ShieldRailWheelReach::GetDistance; change both. Run headless, with no editor that has the asset loaded."""
import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/HarvestCart"
NAME = "M_RailWheel_Reach"
OUT = unreal.Paths.project_saved_dir() + "ShieldRailWheelReach_material.txt"
PLACES, ORES = 32, 16
SCALARS = {
    # Set by the game; these are the values of FShieldRailWheelArm.
    "PlaceCount": 0.0, "OreCount": 0.0,
    "NearestCm": 440.0, "FarthestCm": 903.0, "HalfAngleDegrees": 39.0, "RightFanDegrees": 84.2, "LeftFanDegrees": -75.8,
    # The look.
    "LineHalfWidthCm": 16.0, "HaloWidthCm": 34.0, "StripePeriodCm": 190.0, "StripeFill": 0.38, "StripeAlpha": 0.42,
    "GroundAlpha": 0.10, "OreRadiusCm": 300.0, "OreLineHalfWidthCm": 24.0, "OreTintAlpha": 0.22, "SteepFade": 0.45,
}
EMISSIVE = 0.45
VECTORS = {"LineColor": (1.0, 0.30, 0.02), "OreColor": (1.0, 0.86, 0.20), "HaloColor": (0.03, 0.02, 0.012)}

CODE = """
struct FReach
{
    float Stroke(float Distance, float HalfWidth, float Softness) { return 1.0 - smoothstep(HalfWidth - Softness, HalfWidth + Softness, abs(Distance)); }
    float4 Over(float4 Below, float3 Color, float Alpha) { return float4(Below.rgb * (1.0 - Alpha) + Color * Alpha, Below.a + Alpha * (1.0 - Below.a)); }
};
FReach Reach;
float3 Places[__PLACES__] = { __PLACE_LIST__ };
float3 Ores[__ORES__] = { __ORE_LIST__ };
int PlaceNumber = (int)clamp(PlaceCount, 0.0, __PLACES__.0);
int OreNumber = (int)clamp(OreCount, 0.0, __ORES__.0);
float2 P = WorldPos.xy;
float SinHalf, CosHalf;
sincos(radians(HalfAngleDegrees), SinHalf, CosHalf);

// Two fans beside each place where a cart stops; negative inside any of them.
float Dig = 1.0e6;
for (int PlaceIndex = 0; PlaceIndex < __PLACES__; ++PlaceIndex)
{
    if (PlaceIndex >= PlaceNumber)
    {
        break;
    }
    float2 FromPivot = P - Places[PlaceIndex].xy;
    float Size = length(FromPivot);
    float Ring = max(Size - FarthestCm, NearestCm - Size);
    float2 Right, Left;
    sincos(Places[PlaceIndex].z + radians(RightFanDegrees), Right.y, Right.x);
    sincos(Places[PlaceIndex].z + radians(LeftFanDegrees), Left.y, Left.x);
    float RightFan = abs(FromPivot.y * Right.x - FromPivot.x * Right.y) * CosHalf - dot(FromPivot, Right) * SinHalf;
    float LeftFan = abs(FromPivot.y * Left.x - FromPivot.x * Left.y) * CosHalf - dot(FromPivot, Left) * SinHalf;
    Dig = min(Dig, max(Ring, min(RightFan, LeftFan)));
}
float Ore = 1.0e6;
for (int OreIndex = 0; OreIndex < __ORES__; ++OreIndex)
{
    if (OreIndex >= OreNumber)
    {
        break;
    }
    Ore = min(Ore, length(P - Ores[OreIndex].xy) - OreRadiusCm);
}

// One screen pixel in cm keeps every line crisp from any zoom. Taken from the ground, which has no jumps in it.
float Pixel = clamp(max(length(ddx(P)), length(ddy(P))), 0.5, 120.0);
// Walls and the sides of vehicles would get long smears.
float3 SurfaceNormal = normalize(cross(ddx(WorldPos), ddy(WorldPos)));
float Flatness = smoothstep(SteepFade - 0.15, SteepFade + 0.15, abs(SurfaceNormal.z));

float4 Result = float4(0.0, 0.0, 0.0, 0.0);
float Inside = 1.0 - smoothstep(-Pixel, Pixel, Dig);
Result = Reach.Over(Result, LineColor, Inside * GroundAlpha);
// Stripes at 45 degrees; from far away they run together into an even tint.
float Along = (P.x + P.y) * 0.70710678 / max(StripePeriodCm, 1.0);
float Wave = abs(frac(Along) - 0.5) * 2.0;
float StripeSoft = max(Pixel * 2.0 / max(StripePeriodCm, 1.0), 0.02);
float Stripe = 1.0 - smoothstep(StripeFill - StripeSoft, StripeFill + StripeSoft, Wave);
Stripe = lerp(Stripe, StripeFill, saturate(StripeSoft * 2.0 - 0.5));
Result = Reach.Over(Result, LineColor, Inside * Stripe * StripeAlpha);
float LineWidth = max(LineHalfWidthCm, Pixel * 1.2);
Result = Reach.Over(Result, HaloColor, Reach.Stroke(Dig, LineWidth + HaloWidthCm, max(HaloWidthCm * 0.5, Pixel)) * 0.45);
Result = Reach.Over(Result, LineColor, Reach.Stroke(Dig, LineWidth, Pixel));

float OreInside = 1.0 - smoothstep(-Pixel, Pixel, Ore);
float OreWidth = max(OreLineHalfWidthCm, Pixel * 1.6);
Result = Reach.Over(Result, OreColor, OreInside * OreTintAlpha);
Result = Reach.Over(Result, HaloColor, Reach.Stroke(Ore, OreWidth + HaloWidthCm, max(HaloWidthCm * 0.5, Pixel)) * 0.55);
Result = Reach.Over(Result, OreColor, Reach.Stroke(Ore, OreWidth, Pixel));

Result.a *= Flatness;
// Over() leaves the colour multiplied by its alpha; the decal wants it straight.
Result.rgb /= max(Result.a, 0.0001);
return Result;
"""

LIB, ASSETS = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary


def build():
    path = FOLDER + "/" + NAME
    if ASSETS.does_asset_exist(path):
        material = unreal.load_asset(path)
        LIB.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def node(kind, x, y, **values):
        made = LIB.create_material_expression(material, getattr(unreal, "MaterialExpression" + kind), x, y)
        for name, value in values.items():
            made.set_editor_property(name, value)
        return made

    def link(source, target, name):
        assert LIB.connect_material_expressions(source, "", target, name), name

    vectors = dict(VECTORS)
    vectors.update({"Place%d" % i: (0.0, 0.0, 0.0) for i in range(PLACES)})
    vectors.update({"Ore%d" % i: (0.0, 0.0, 0.0) for i in range(ORES)})
    names = ["WorldPos"] + list(SCALARS) + list(vectors)
    inputs = []
    for name in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    code = CODE.replace("__PLACE_LIST__", ", ".join("Place%d" % i for i in range(PLACES)))
    code = code.replace("__ORE_LIST__", ", ".join("Ore%d" % i for i in range(ORES)))
    code = code.replace("__PLACES__", str(PLACES)).replace("__ORES__", str(ORES))
    custom = node("Custom", -400, 0, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                  description="Reach of the bucket wheel cart", inputs=inputs)
    link(node("WorldPosition", -900, -1700), custom, "WorldPos")
    for row, (name, value) in enumerate(SCALARS.items()):
        link(node("ScalarParameter", -900, -1600 + row * 80, parameter_name=name, default_value=value), custom, name)
    for row, (name, rgb) in enumerate(vectors.items()):
        colour = unreal.LinearColor(rgb[0], rgb[1], rgb[2], 0.0)
        link(node("VectorParameter", -1250 - 300 * (row // 26), -1600 + (row % 26) * 160, parameter_name=name,
                  default_value=colour), custom, name)

    colour = node("ComponentMask", -120, -100, r=True, g=True, b=True, a=False)
    link(custom, colour, "")
    opacity = node("ComponentMask", -120, 120, r=False, g=False, b=False, a=True)
    link(custom, opacity, "")
    # Only the lines glow a little, so that they read at night; the stripes take the light of the ground.
    above = node("Subtract", 60, 60, const_b=0.55)
    link(opacity, above, "A")
    gain = node("Multiply", 200, 60, const_b=2.2 * EMISSIVE)
    link(above, gain, "A")
    mask = node("Saturate", 340, 60)
    link(gain, mask, "")
    glow = node("Multiply", 480, -100)
    link(colour, glow, "A")
    link(mask, glow, "B")
    for source, target in ((colour, "MP_BASE_COLOR"), (glow, "MP_EMISSIVE_COLOR"), (opacity, "MP_OPACITY")):
        assert LIB.connect_material_property(source, "", getattr(unreal.MaterialProperty, target)), target
    LIB.recompile_material(material)
    return "saved %s, inputs %d" % (ASSETS.save_loaded_asset(material, False), len(names))


try:
    report = build()
except Exception as error:
    report = "FAILED %r" % error
open(OUT, "w").write(report)
