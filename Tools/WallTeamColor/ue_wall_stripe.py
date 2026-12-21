"""Soviet wall team colour stripe (owner's pick 2026-12-21: D, 1.8-2.3 m with dark pinstripes). Headless:
  UnrealEditor-Cmd RTS_Survival.uproject -run=pythonscript "-script=<this file> --report=<json>" -unattended -nullrhi
- MF_TeamColor_WallStripe (next to the vehicle functions): on upright and sloped faces (|normal z| <= 0.9), a band of object-space
  height painted in the team colour from custom primitive data 4-7 with the texture's grime kept, dark pinstripes
  above and below. Alpha 0 or Enabled 0 returns the texture bit for bit.
- M_Nuclear_Tower_Soviet_WallStripe: a copy of M_Nuclear_Tower_Soviet with the stripe before Base Color. The shared
  master stays untouched: the Forge Station, gun platforms, cold mortar and tower use it, and a multiplayer match
  paints every mesh with its owner's colour. MI_WallStripe_NuclearTowerSoviet2 = the copy with M_Nuclear_Tower_Soviet2's
  parameters (the _Variation walls).
- Spliced into M_Nuclear_Tower_Soviet_WallHoles (walls only) on the outer-face input of its hole lerp.
- TC_WallStripe (1) on both masters switches the stripe. The Blueprints point at the copy (ue_wall_bps.py).
  Re-running is safe. See Docs/Rendering/TeamColorShaders.md "Soviet walls".
"""
import json
import os
import sys
import traceback

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
REPORT_PATH = ARGS["report"]
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
GROUP = "TeamColor"
FUNCTION_FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor"
FUNCTION_NAME = "MF_TeamColor_WallStripe"
FUNCTION_PATH = FUNCTION_FOLDER + "/" + FUNCTION_NAME
TEX = "/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/"
MASTER = TEX + "M_Nuclear_Tower_Soviet"
MASTER2 = TEX + "M_Nuclear_Tower_Soviet2"
HOLES_MASTER = TEX + "M_Nuclear_Tower_Soviet_WallHoles"
MI_FOLDER = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/TeamStripe"
STRIPE_MASTER = MI_FOLDER + "/M_Nuclear_Tower_Soviet_WallStripe"
STRIPE_MI2 = MI_FOLDER + "/MI_WallStripe_NuclearTowerSoviet2"
# made by the first try, which spliced the shared master (save refused: file held by an open editor)
OBSOLETE = [MI_FOLDER + "/MI_WallStripe_NuclearTowerSoviet"]
ENABLE_PARAM = "TC_WallStripe"
# stripe D as picked (cm, object space; the wall pieces stand on z 0). MaxSlope 0.9 keeps the band on the sloped step
# (1.66-2.09 m) on the walkway side, which the RTS camera sees as a continuous line. The alternative tried on
# 2026-12-21, 218-268 cm with MaxSlope 0.5 (flat upright faces only), showed only dashes from the RTS camera.
SCALARS = [("TC_StripeBottom", 180.0), ("TC_StripeTop", 230.0), ("TC_StripePinWidth", 7.0),
           ("TC_StripeMaxSlope", 0.9), ("TC_StripeStrength", 0.93)]
PIN_COLOUR = (0.06, 0.06, 0.06)

HLSL = """// Default look: without a team colour (alpha 0) or on a material that does not enable the stripe, the texture
// passes through untouched. Both are uniform per draw, so the branch is coherent.
[branch] if (TeamWeight <= 0.0 || Enabled <= 0.0)
{
    return Base.rgb;
}
// Paint keeps the texture's grime: its brightness scales the colour (gamma space, as the stripe mock-ups).
float3 S = pow(max(Base.rgb, 0.0), 1.0 / 2.2);
float Lum = dot(S, float3(0.30, 0.59, 0.11));
float Grime = clamp(0.55 + 1.3 * (Lum - 0.22), 0.45, 1.1);
// Upright faces and the sloped step on the walkway side; never the walkway or the tops.
float Upright = 1.0 - smoothstep(MaxSlope - 0.05, MaxSlope + 0.05, abs(N.z));
float Z = Pos.z;
float Aa = max(fwidth(Z), 0.5);
float InBand = saturate((Z - Bottom) / Aa + 0.5) * saturate((Top - Z) / Aa + 0.5);
float InPins = saturate((Z - (Bottom - PinWidth)) / Aa + 0.5) * saturate((Bottom - Z) / Aa + 0.5)
             + saturate((Z - Top) / Aa + 0.5) * saturate((Top + PinWidth - Z) / Aa + 0.5);
float Gate = Upright * saturate(Enabled) * saturate(TeamWeight);
float3 Tc = pow(saturate(Team.rgb), 1.0 / 2.2);
float3 Out = lerp(S, PinColor.rgb * Grime, saturate(InPins) * 0.92 * Gate);
Out = lerp(Out, Tc * Grime, InBand * Strength * Gate);
return pow(max(Out, 0.0), 2.2);
"""
REPORT = {"log": [], "saved": {}, "errors": []}


def log(message):
    unreal.log("WALLTC " + message)
    REPORT["log"].append(message)


def expressions_of(outer, expression_class=unreal.MaterialExpression):
    return [e for e in unreal.ObjectIterator(expression_class) if e.get_outer() == outer]


def disk_file(asset):
    package = asset.get_path_name().split(".")[0]
    return unreal.Paths.convert_relative_path_to_full(
        unreal.Paths.project_content_dir() + package[len("/Game/"):] + ".uasset")


def save(asset):
    path = disk_file(asset)
    before = os.path.getmtime(path) if os.path.exists(path) else 0
    ok = EAL.save_loaded_asset(asset, only_if_is_dirty=False)
    after = os.path.getmtime(path) if os.path.exists(path) else 0
    REPORT["saved"][asset.get_path_name()] = {"saved": bool(ok), "file_rewritten": after > before}
    if not ok or after <= before:
        REPORT["errors"].append("save failed or file not rewritten: " + asset.get_path_name())


def find_or_make(outer, cls, key_prop, key, x, y, in_function):
    found = [e for e in expressions_of(outer, cls) if str(e.get_editor_property(key_prop)) == key]
    if found:
        return found[0]
    if in_function:
        node = MEL.create_material_expression_in_function(outer, cls, x, y)
    else:
        node = MEL.create_material_expression(outer, cls, x, y)
    node.set_editor_property(key_prop, key)
    return node


def make_input(function, name, input_type, priority, preview, y):
    node = find_or_make(function, unreal.MaterialExpressionFunctionInput, "input_name", name, -1100, y, True)
    node.set_editor_property("input_type", input_type)
    node.set_editor_property("sort_priority", priority)
    value = unreal.Vector4f()
    value.import_text("(X={},Y={},Z={},W={})".format(*preview))
    node.set_editor_property("preview_value", value)
    node.set_editor_property("use_preview_value_as_default", True)
    return node


def make_param(outer, cls, name, value, x, y, in_function=True):
    node = find_or_make(outer, cls, "parameter_name", name, x, y, in_function)
    node.set_editor_property("group", GROUP)
    node.set_editor_property("default_value", value)
    return node


def single(function, cls, x, y):
    found = expressions_of(function, cls)
    return found[0] if found else MEL.create_material_expression_in_function(function, cls, x, y)


def local_position_without_offsets(function):
    """Object-space position before material offsets (the walls' VAT deploy moves vertices; the stripe must stay on
    them). LocalPosition when its offsets switch is reachable, else world position without offsets to local."""
    node = single(function, unreal.MaterialExpressionLocalPosition, -1100, 1400)
    for prop in ("included_offsets", "include_offsets", "position_included_offsets"):
        try:
            node.set_editor_property(prop, unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
            log("LocalPosition.%s = %s" % (prop, node.get_editor_property(prop)))
            return node
        except Exception:
            continue
    MEL.delete_material_expression_in_function(function, node)
    world = single(function, unreal.MaterialExpressionWorldPosition, -1300, 1400)
    world.set_editor_property("world_position_shader_offset",
                              unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    transform = single(function, unreal.MaterialExpressionTransformPosition, -1100, 1400)
    transform.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    transform.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    MEL.connect_material_expressions(world, "", transform, "")
    log("position = TransformPosition(world without offsets -> local)")
    return transform


def build_function():
    if not EAL.does_asset_exist(FUNCTION_PATH):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            FUNCTION_NAME, FUNCTION_FOLDER, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    function = unreal.load_asset(FUNCTION_PATH)
    function.set_editor_property("description", "Team colour stripe low on the Soviet walls: a band of object-space "
                                 "height on upright faces in the owner's team colour (custom primitive data 4-7), dark "
                                 "pinstripes above and below. Alpha 0 or Enabled 0 = the unchanged texture. See "
                                 "Docs/Rendering/TeamColorShaders.md.")
    v3 = unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3
    sc = unreal.FunctionInputType.FUNCTION_INPUT_SCALAR
    base = make_input(function, "BaseColor", v3, 0, (0.3, 0.1, 0.08, 1.0), 0)
    enabled = make_input(function, "Enabled", sc, 1, (1, 0, 0, 0), 150)
    team = make_param(function, unreal.MaterialExpressionVectorParameter, "TeamColor", unreal.LinearColor(0, 0, 0, 0),
                      -1100, 300)
    team.set_editor_property("use_custom_primitive_data", True)
    team.set_editor_property("primitive_data_index", 4)
    pin = make_param(function, unreal.MaterialExpressionVectorParameter, "TC_StripePinColor",
                     unreal.LinearColor(PIN_COLOUR[0], PIN_COLOUR[1], PIN_COLOUR[2], 1), -1100, 500)
    scalars = [make_param(function, unreal.MaterialExpressionScalarParameter, n, v, -1100, 700 + i * 120)
               for i, (n, v) in enumerate(SCALARS)]
    position = local_position_without_offsets(function)
    normal = single(function, unreal.MaterialExpressionVertexNormalWS, -1100, 1550)
    custom = single(function, unreal.MaterialExpressionCustom, -500, 500)
    custom.set_editor_property("description", "TeamColor_WallStripe")
    custom.set_editor_property("code", HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    names = ["Base", "Enabled", "Team", "TeamWeight", "PinColor", "Bottom", "Top", "PinWidth", "MaxSlope", "Strength",
             "Pos", "N"]
    inputs = []
    for name in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)
    output = single(function, unreal.MaterialExpressionFunctionOutput, 0, 500)
    output.set_editor_property("output_name", "Result")
    links = [MEL.connect_material_expressions(base, "", custom, "Base"),
             MEL.connect_material_expressions(enabled, "", custom, "Enabled"),
             MEL.connect_material_expressions(team, "", custom, "Team"),
             MEL.connect_material_expressions(team, "A", custom, "TeamWeight"),
             MEL.connect_material_expressions(pin, "", custom, "PinColor"),
             MEL.connect_material_expressions(position, "", custom, "Pos"),
             MEL.connect_material_expressions(normal, "", custom, "N"),
             MEL.connect_material_expressions(custom, "", output, "")]
    for (name, _), node in zip(SCALARS, scalars):
        pin_name = {"TC_StripeBottom": "Bottom", "TC_StripeTop": "Top", "TC_StripePinWidth": "PinWidth",
                    "TC_StripeMaxSlope": "MaxSlope", "TC_StripeStrength": "Strength"}[name]
        links.append(MEL.connect_material_expressions(node, "", custom, pin_name))
    MEL.update_material_function(function)
    save(function)
    log("function links=%s position=%s" % (all(links), position.get_class().get_name()))


def find_call(material):
    for call in expressions_of(material, unreal.MaterialExpressionMaterialFunctionCall):
        f = call.get_editor_property("material_function")
        if f is not None and f.get_path_name().split(".")[0] == FUNCTION_PATH:
            return call
    return None


def diffuse_of(material):
    found = [e for e in expressions_of(material, unreal.MaterialExpressionTextureSampleParameter2D)
             if str(e.get_editor_property("parameter_name")) == "NuclearDiffuse"]
    if len(found) != 1:
        raise RuntimeError("%s: %d NuclearDiffuse samplers" % (material.get_name(), len(found)))
    return found[0]


def splice(material, enabled_default, into_lerp_a):
    """Base Color (or the outer-face input A of the hole lerp) <- WallStripe(diffuse RGB)."""
    function = unreal.load_asset(FUNCTION_PATH)
    diffuse = diffuse_of(material)
    x = diffuse.get_editor_property("material_expression_editor_x") + 340
    y = diffuse.get_editor_property("material_expression_editor_y") - 260
    call = find_call(material)
    if call is None:
        call = MEL.create_material_expression(material, unreal.MaterialExpressionMaterialFunctionCall, x, y)
        call.set_material_function(function)
    enable = make_param(material, unreal.MaterialExpressionScalarParameter, ENABLE_PARAM, enabled_default,
                        x - 300, y - 120, in_function=False)
    links = [MEL.connect_material_expressions(diffuse, "RGB", call, "BaseColor"),
             MEL.connect_material_expressions(enable, "", call, "Enabled")]
    if into_lerp_a:
        lerp = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
        if not isinstance(lerp, unreal.MaterialExpressionLinearInterpolate):
            raise RuntimeError("%s: Base Color is %s, not the hole lerp" % (material.get_name(), lerp))
        links.append(MEL.connect_material_expressions(call, "Result", lerp, "A"))
    else:
        links.append(MEL.connect_material_property(call, "Result", unreal.MaterialProperty.MP_BASE_COLOR))
    MEL.recompile_material(material)
    save(material)
    log("spliced %s enabled_default=%s lerp_a=%s links=%s" % (material.get_name(), enabled_default, into_lerp_a,
                                                              all(links)))


def make_stripe_master():
    if not EAL.does_asset_exist(STRIPE_MASTER):
        EAL.duplicate_asset(MASTER, STRIPE_MASTER)
    material = unreal.load_asset(STRIPE_MASTER)
    splice(material, 1.0, False)
    return material


def make_variation_instance(stripe_master):
    """The _Variation walls: M_Nuclear_Tower_Soviet2's parameters on the stripe master."""
    name = STRIPE_MI2.rsplit("/", 1)[1]
    if not EAL.does_asset_exist(STRIPE_MI2):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, MI_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi = unreal.load_asset(STRIPE_MI2)
    source = unreal.load_asset(MASTER2)
    mi.set_editor_property("parent", stripe_master)
    copied = []
    for p in source.get_editor_property("texture_parameter_values"):
        name_ = str(p.get_editor_property("parameter_info").get_editor_property("name"))
        MEL.set_material_instance_texture_parameter_value(mi, name_, p.get_editor_property("parameter_value"))
        copied.append(name_)
    for p in source.get_editor_property("scalar_parameter_values"):
        name_ = str(p.get_editor_property("parameter_info").get_editor_property("name"))
        MEL.set_material_instance_scalar_parameter_value(mi, name_, p.get_editor_property("parameter_value"))
        copied.append(name_)
    for p in source.get_editor_property("vector_parameter_values"):
        name_ = str(p.get_editor_property("parameter_info").get_editor_property("name"))
        MEL.set_material_instance_vector_parameter_value(mi, name_, p.get_editor_property("parameter_value"))
        copied.append(name_)
    MEL.update_material_instance(mi)
    save(mi)
    got = MEL.get_material_instance_texture_parameter_value(mi, "NuclearDiffuse")
    log("instance %s copied=%s NuclearDiffuse=%s" % (name, copied, got.get_name() if got else None))


try:
    build_function()
    for path in OBSOLETE:
        if EAL.does_asset_exist(path):
            log("deleted %s %s" % (path, EAL.delete_asset(path)))
    stripe_master = make_stripe_master()
    splice(unreal.load_asset(HOLES_MASTER), 1.0, True)
    make_variation_instance(stripe_master)
    for path, info in REPORT["saved"].items():
        log("saved %s %s" % (path.rsplit("/", 1)[1], info))
except Exception:
    REPORT["errors"].append(traceback.format_exc())
    unreal.log_error("WALLTC failed " + traceback.format_exc())
finally:
    with open(REPORT_PATH, "w") as handle:
        json.dump(REPORT, handle, indent=1)
    unreal.SystemLibrary.quit_editor()
