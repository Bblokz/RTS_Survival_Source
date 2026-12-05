"""Builds the three frost materials of the Soviet freeze strike ("Cold Mortar", Docs/Campaign/FreezeStrikeMission.md).
NOT RUN YET: written for the agent that owns the editor. It makes, next to the V2 rocket's shaders in
/Game/RTS_Survival/Materials/AimMaterials/TargetAreas:
  M_TargetArea_FreezeStrike   the warning ring: the V2 rocket's target area in frost blue, with a snowflake instead
                              of the impact cross.
  M_FreezeStrikeShockwave     the ground ring running out from the impact, in frost blue.
  M_FreezeStrikeIcedGround    deferred decal of the iced ground: pale cracked ice that melts away as the scalar
                              Glow goes from 1 to 0 (ARadixiteNuke drives Glow over the iced-ground lifetime).
Nothing else is touched: UFreezeStrikeSettings already points at these three paths and uses the V2 rocket's
materials and M_GH_FrostDecal until they exist. Idempotent: every material is emptied and rebuilt.
    UnrealEditor-Cmd RTS_Survival.uproject -run=pythonscript -script=<this file>
Packaged builds: the folder is not in DirectoriesToAlwaysCook and nothing but the C++ default soft references points
at the three, so a cook most likely leaves them out and the strike falls back to the orange V2 ring. After running
this, add a cook line for the folder to Config/DefaultGame.ini (owner's call; this script does not edit config)."""
import unreal

# Loaded as a namespace rather than imported: the editor's execute_python bridge does not allow sys.path edits.
MATERIAL_BUILDER = {"__name__": "build_target_area_materials"}
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/GlobalAbilityTargetAreas/build_target_area_materials.py",
          encoding="utf-8").read(), MATERIAL_BUILDER)

LOG_PREFIX = "[FreezeStrike] "
WARNING_NAME = "M_TargetArea_FreezeStrike"
SHOCKWAVE_NAME = "M_FreezeStrikeShockwave"
ICED_GROUND_NAME = "M_FreezeStrikeIcedGround"

# The nuke's ring up to its radiation sign, then a six-armed snowflake where the shell comes down.
SNOWFLAKE = """
// Snowflake where the frost shell comes down.
float SignRadius = min(InnerRadius * 0.9, 1500.0);
float ArmAngle = abs(frac(Angle * 6.0 / 6.2831853 + 0.5) - 0.5) * 6.2831853 / 6.0;
float AcrossArm = Radial * sin(ArmAngle);
float Arms = Area.Stroke(AcrossArm, 26.0, 8.0) * step(Radial, SignRadius) * step(SignRadius * 0.12, Radial);
Result = Area.Over(Result, Dark, Area.Inside(Radial - SignRadius * 1.1, 14.0) * 0.5);
Result = Area.Over(Result, Core, Arms);
Result = Area.Over(Result, Core, Area.Inside(Radial - SignRadius * 0.1, 10.0));
Result = Area.Over(Result, Radixite, Area.Stroke(Radial - SignRadius * 1.1, 22.0, 8.0));
return Result;
"""

NUKE = MATERIAL_BUILDER["NUKE"]
WARNING = NUKE[:NUKE.index("// Radiation sign")] + SNOWFLAKE
WARNING = (WARNING.replace("float3(0.22, 1.0, 0.34)", "float3(0.3, 0.72, 1.0)")
           .replace("float3(0.86, 1.0, 0.24)", "float3(0.75, 0.93, 1.0)")
           .replace("float3(0.92, 1.0, 0.9)", "float3(0.92, 0.98, 1.0)")
           .replace("float3(0.0, 0.05, 0.015)", "float3(0.0, 0.02, 0.06)"))
SHOCKWAVE = MATERIAL_BUILDER["SHOCKWAVE"].replace("float3(0.3, 1.0, 0.42), float3(0.95, 1.0, 0.9)",
                                                  "float3(0.35, 0.75, 1.0), float3(0.92, 0.98, 1.0)")
assert WARNING.count("0.3, 0.72, 1.0") and SHOCKWAVE != MATERIAL_BUILDER["SHOCKWAVE"]

# Returns (ice brightness, crack mask, 0, opacity). Glow is 1 right after the impact and 0 when the ice is gone.
ICED_GROUND = """
// Ragged disc of ice with frozen cracks; it melts in from the rim as Glow runs out.
float2 p = UV * 2.0 - 1.0;
float Radial = length(p);
float Best = 10.0;
float Second = 10.0;
float2 Grid = p * 11.0 + 0.6 * float2(sin(p.y * 9.0), cos(p.x * 7.0));
float2 Cell = floor(Grid);
for (int y = -1; y <= 1; y++)
{
    for (int x = -1; x <= 1; x++)
    {
        float2 Neighbour = Cell + float2(x, y);
        float2 Jitter = frac(sin(float2(dot(Neighbour, float2(127.1, 311.7)), dot(Neighbour, float2(269.5, 183.3)))) * 43758.5453);
        float Distance = length(Neighbour + Jitter - Grid);
        if (Distance < Best) { Second = Best; Best = Distance; }
        else if (Distance < Second) { Second = Distance; }
    }
}
float Crack = 1.0 - smoothstep(0.0, 0.05, Second - Best);
float Rough = 0.07 * sin(atan2(p.y, p.x) * 9.0) + 0.04 * sin(atan2(p.y, p.x) * 21.0 + 1.3);
float Melt = saturate(Glow * 4.0);
float Edge = lerp(0.25, 0.78, saturate(Glow * 1.5)) + Rough;
float Mask = (1.0 - smoothstep(Edge, Edge + 0.14, Radial)) * Melt;
float Ice = lerp(0.55, 0.85, Best) * (1.0 - 0.25 * Radial);
return float4(Ice, Crack, 0.0, Mask * 0.85);
"""


def build_iced_ground():
    """A deferred decal like build_scar: pale blue ice, white frozen cracks, smooth so it glints."""
    lib = unreal.MaterialEditingLibrary
    material = MATERIAL_BUILDER["get_material"](ICED_GROUND_NAME)
    MATERIAL_BUILDER["empty"](material)
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    custom = MATERIAL_BUILDER["add_custom"](material, ICED_GROUND, ["Glow"])
    mask = MATERIAL_BUILDER["mask"]

    ice = mask(material, custom, True, False, False, False, -220)
    crack = mask(material, custom, False, True, False, False, -60)
    opacity = mask(material, custom, False, False, False, True, 100)

    tint = lib.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -80, 240)
    tint.set_editor_property("constant", unreal.LinearColor(0.62, 0.82, 1.0, 1.0))
    tinted = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, 120, -220)
    lib.connect_material_expressions(ice, "", tinted, "A")
    lib.connect_material_expressions(tint, "", tinted, "B")
    # Cracks read as white frost lines on the blue ice.
    base_color = lib.create_material_expression(material, unreal.MaterialExpressionAdd, 280, -220)
    lib.connect_material_expressions(tinted, "", base_color, "A")
    lib.connect_material_expressions(crack, "", base_color, "B")
    roughness = lib.create_material_expression(material, unreal.MaterialExpressionConstant, 120, 320)
    roughness.set_editor_property("r", 0.18)

    lib.connect_material_property(base_color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(material)
    return unreal.EditorAssetLibrary.save_loaded_asset(material, False)


def run():
    folder = MATERIAL_BUILDER["FOLDER"]
    unreal.EditorAssetLibrary.make_directory(folder)
    build_overlay = MATERIAL_BUILDER["build_overlay"]
    build_overlay(WARNING_NAME, WARNING, MATERIAL_BUILDER["SCALARS"])
    build_overlay(SHOCKWAVE_NAME, SHOCKWAVE, ["PlaneLength", "AreaRadius", "Progress"])
    report = ["iced ground saved=%s" % build_iced_ground()]
    for name in (WARNING_NAME, SHOCKWAVE_NAME, ICED_GROUND_NAME):
        report.append("%s exists=%s" % (name, unreal.EditorAssetLibrary.does_asset_exist(folder + "/" + name)))
    return report


for line in run():
    unreal.log(LOG_PREFIX + line)
