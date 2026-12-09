"""Gives the German team weapons a team colour: MF_TeamColor_GreyGlaze spliced in before Base Color.

The guns are mostly one-tone Panzergrau (Pak 38/40, leFH, Flak 38) or winter grey (sFH 18): MF_TeamColor_CamoSwap keys
camo bands by chroma and leaves grey paint alone, so these get a light overlay of the team colour on the painted
mid-tones instead. Dark cavities and bright bare metal stay as they are. Without a team colour (alpha 0) the function
returns the texture unchanged. The Flak 88, the Flak 37 shield and the mortar shield use MI_Brumbar_Hull_DesertAPO,
which already has CamoSwap and only needed the colour written by ATeamWeapon.

Headless (the shared editor need not be free):
  UnrealEditor-Win64-DebugGame-Cmd RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
Assets the open editor has loaded fail to save headless (file held): run it in that editor through the bridge instead,
  exec(open(r"D:/UE5Projects/RTS_Survival/Source/Tools/TeamColor/rollout_team_weapon_team_color.py").read())
Optional: TEAM_WEAPON_STRENGTHS environment override is not used; tune TC_Strength on each material afterwards.
MM_RTS_Env (shared by every environment prop) is not touched: its gun instances move to a copy, MM_RTS_Env_TeamColor.
Re-running is safe: the function, the copy, the calls and the parameters are reused and rewired.
See Docs/Rendering/TeamColorShaders.md.
"""
import json

import unreal

# No os: the editor bridge blocks it, and the four assets the open editor holds are saved from inside it.
SAVED = unreal.Paths.project_saved_dir() + "TeamColorTest/"
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
PARAMETER_GROUP = "TeamColor"
TEAM_COLOR_PRIMITIVE_DATA_INDEX = 4
FUNCTION_FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor"
FUNCTION_NAME = "MF_TeamColor_GreyGlaze"
FUNCTION_PATH = FUNCTION_FOLDER + "/" + FUNCTION_NAME
ENV_MASTER = "/Game/RTS_Survival/Materials/MasterMaterials/MM_RTS_Env"
ENV_MASTER_COPY = "/Game/RTS_Survival/Materials/MasterMaterials/MM_RTS_Env_TeamColor"
# Overlay strength of the team colour on the paint. Vehicles repaint a camo band fully (0.95) or tint one-tone paint at
# 0.2; a gun has no band, so the glaze carries the whole identity. 0.4 (lift 0.45) read as a painted toy in captures;
# 0.2 (lift 0.25) kept grey steel but blue on the dark Pak 40 was faint; 0.25 reads in every colour.
DEFAULT_STRENGTH = 0.25

# Light grey paint takes the overlay's bright half and turned salmon-pink in red at 0.25 (Pak 38, leFH 18).
LIGHT_GREY_STRENGTH = 0.18

STANDALONE_ROOTS = {
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/pak38/Mesh/M_Pak38": LIGHT_GREY_STRENGTH,
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/M_Pak40": DEFAULT_STRENGTH,
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Morser210MM/material/M_Morser": DEFAULT_STRENGTH,
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/Mesh/Mat/M_LeFH_18_Base": LIGHT_GREY_STRENGTH,
}
# MM_RTS_Env instances on the guns: reparented to the copy, strength set per instance.
ENV_INSTANCES = {
    "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/37mmFlak/Skeleton/Materials/MI_Flak38": DEFAULT_STRENGTH,
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/Materials/MI_SFH18_Gun": DEFAULT_STRENGTH,
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/Materials/MI_SFH18_Trail": DEFAULT_STRENGTH,
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/WheeledMortar/Mesh/MI_gerMortar": DEFAULT_STRENGTH,
}

GREY_GLAZE_HLSL = """// Default look: without a team colour (alpha 0 on every enemy, neutral and unset primitive) the paint passes through
// untouched. Custom primitive data is uniform per draw, so this branch is coherent and the default costs nothing.
[branch] if (TeamWeight <= 0.0)
{
    return Base.rgb;
}
// Blend in a perceptual (gamma) space: the paint is mostly dark grey, linear maths would only darken it.
float3 S = pow(max(Base.rgb, 0.0), 1.0 / 2.2);
float Lum = dot(S, float3(0.299, 0.587, 0.114));
// The guns are one-tone grey, so paint is told apart by brightness, not chroma: cavities, rubber and soot (dark) and
// polished wear (bright) keep their look, the painted mid-tones take the glaze.
float PaintMask = smoothstep(DarkMin, DarkMax, Lum) * (1.0 - smoothstep(BrightMin, BrightMax, Lum));
float3 Tc = pow(saturate(Team.rgb), 1.0 / 2.2);
// Overlay the team colour on the paint's value so wear, grime and panel shading survive; Lift pulls the value to mid
// grey so dark Panzergrau still shows the hue.
float L2 = lerp(Lum, 0.5, Lift);
float3 Low = 2.0 * L2 * Tc;
float3 High = 1.0 - 2.0 * (1.0 - L2) * (1.0 - Tc);
float3 Painted = lerp(Low, High, step(0.5, L2));
float W = saturate(Strength * PaintMask * TeamWeight);
return pow(lerp(S, Painted, W), 2.2);
"""
CUSTOM_INPUTS = ["Base", "Team", "TeamWeight", "Strength", "Lift", "DarkMin", "DarkMax", "BrightMin", "BrightMax"]
FUNCTION_SCALARS = {"TC_GlazeLift": 0.25, "TC_GlazeDarkMin": 0.04, "TC_GlazeDarkMax": 0.12,
                    "TC_GlazeBrightMin": 0.82, "TC_GlazeBrightMax": 0.95}

REPORT = {}


def log(message):
    unreal.log(f"TeamWeaponTeamColor: {message}")
    REPORT.setdefault("log", []).append(message)


def expressions_of(outer, expression_class=unreal.MaterialExpression):
    return [expression for expression in unreal.ObjectIterator(expression_class) if expression.get_outer() == outer]


def save(asset):
    return unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)


# ---------------------------------------------------------------- function

def make_function_input(function, name, input_type, sort_priority, preview, y):
    existing = [e for e in expressions_of(function, unreal.MaterialExpressionFunctionInput)
                if str(e.get_editor_property("input_name")) == name]
    node = existing[0] if existing else MEL.create_material_expression_in_function(
        function, unreal.MaterialExpressionFunctionInput, -900, y)
    node.set_editor_property("input_name", name)
    node.set_editor_property("input_type", input_type)
    node.set_editor_property("sort_priority", sort_priority)
    preview_value = unreal.Vector4f()
    preview_value.import_text("(X={},Y={},Z={},W={})".format(*preview))
    node.set_editor_property("preview_value", preview_value)
    node.set_editor_property("use_preview_value_as_default", True)
    return node


def make_function_parameter(function, parameter_class, name, value, y):
    existing = [e for e in expressions_of(function, parameter_class)
                if str(e.get_editor_property("parameter_name")) == name]
    node = existing[0] if existing else MEL.create_material_expression_in_function(function, parameter_class, -900, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("group", PARAMETER_GROUP)
    node.set_editor_property("default_value", value)
    return node


def build_function():
    if not EAL.does_asset_exist(FUNCTION_PATH):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            FUNCTION_NAME, FUNCTION_FOLDER, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    function = unreal.load_asset(FUNCTION_PATH)
    function.set_editor_property("description", "Team colour glaze for one-tone (grey) German team weapons: overlays "
                                 "the owner's team colour from custom primitive data 4-7 on the painted mid-tones "
                                 "(alpha 0 = the unchanged paint). See Docs/Rendering/TeamColorShaders.md.")
    vector3 = unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3
    scalar = unreal.FunctionInputType.FUNCTION_INPUT_SCALAR
    base = make_function_input(function, "BaseColor", vector3, 0, (0.2, 0.2, 0.2, 1.0), 0)
    strength = make_function_input(function, "Strength", scalar, 1, (DEFAULT_STRENGTH, 0, 0, 0), 150)
    team = make_function_parameter(function, unreal.MaterialExpressionVectorParameter, "TeamColor",
                                   unreal.LinearColor(0, 0, 0, 0), 300)
    team.set_editor_property("use_custom_primitive_data", True)
    team.set_editor_property("primitive_data_index", TEAM_COLOR_PRIMITIVE_DATA_INDEX)
    scalars = {}
    for index, (name, value) in enumerate(FUNCTION_SCALARS.items()):
        scalars[name] = make_function_parameter(function, unreal.MaterialExpressionScalarParameter, name, value,
                                                500 + index * 100)
    customs = expressions_of(function, unreal.MaterialExpressionCustom)
    custom = customs[0] if customs else MEL.create_material_expression_in_function(
        function, unreal.MaterialExpressionCustom, -400, 300)
    custom.set_editor_property("description", "TeamColor_GreyGlaze")
    custom.set_editor_property("code", GREY_GLAZE_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in CUSTOM_INPUTS:
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    outputs = expressions_of(function, unreal.MaterialExpressionFunctionOutput)
    output = outputs[0] if outputs else MEL.create_material_expression_in_function(
        function, unreal.MaterialExpressionFunctionOutput, 0, 300)
    output.set_editor_property("output_name", "Result")
    links = [MEL.connect_material_expressions(base, "", custom, "Base"),
             MEL.connect_material_expressions(team, "", custom, "Team"),
             MEL.connect_material_expressions(team, "A", custom, "TeamWeight"),
             MEL.connect_material_expressions(strength, "", custom, "Strength"),
             MEL.connect_material_expressions(scalars["TC_GlazeLift"], "", custom, "Lift"),
             MEL.connect_material_expressions(scalars["TC_GlazeDarkMin"], "", custom, "DarkMin"),
             MEL.connect_material_expressions(scalars["TC_GlazeDarkMax"], "", custom, "DarkMax"),
             MEL.connect_material_expressions(scalars["TC_GlazeBrightMin"], "", custom, "BrightMin"),
             MEL.connect_material_expressions(scalars["TC_GlazeBrightMax"], "", custom, "BrightMax"),
             MEL.connect_material_expressions(custom, "", output, "")]
    MEL.update_material_function(function)
    log(f"function links={all(links)} saved={save(function)}")
    return all(links)


# ---------------------------------------------------------------- splice

def find_function_call(material):
    for call in expressions_of(material, unreal.MaterialExpressionMaterialFunctionCall):
        function = call.get_editor_property("material_function")
        if function is not None and function.get_path_name().split(".")[0] == FUNCTION_PATH:
            return call
    return None


def get_or_make_scalar(material, name, x, y):
    for node in expressions_of(material, unreal.MaterialExpressionScalarParameter):
        if str(node.get_editor_property("parameter_name")) == name:
            return node
    node = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("group", PARAMETER_GROUP)
    return node


def splice(material_path, strength):
    material = unreal.load_asset(material_path)
    if material.get_editor_property("use_material_attributes"):
        return "SKIPPED: uses material attributes"
    function = unreal.load_asset(FUNCTION_PATH)
    call = find_function_call(material)
    node = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
    if node is None:
        return "SKIPPED: no Base Color input"
    if call is not None and node == call:
        source = MEL.get_inputs_for_material_expression(material, call)[0]
        source_output = ""
        # The call's input remembers the output it was fed from; reconnecting by "" picks the first (RGB for samples).
        if isinstance(source, unreal.MaterialExpressionTextureBase):
            source_output = "RGB"
    else:
        source = node
        source_output = MEL.get_material_property_input_node_output_name(material, unreal.MaterialProperty.MP_BASE_COLOR)
    x = source.get_editor_property("material_expression_editor_x") + 320
    y = source.get_editor_property("material_expression_editor_y")
    if call is None:
        call = MEL.create_material_expression(material, unreal.MaterialExpressionMaterialFunctionCall, x, y)
        call.set_material_function(function)
    strength_node = get_or_make_scalar(material, "TC_Strength", x - 250, y + 200)
    strength_node.set_editor_property("default_value", strength)
    links = [MEL.connect_material_expressions(source, source_output, call, "BaseColor"),
             MEL.connect_material_expressions(strength_node, "", call, "Strength"),
             MEL.connect_material_property(call, "Result", unreal.MaterialProperty.MP_BASE_COLOR)]
    MEL.recompile_material(material)
    return (f"spliced from {source.get_class().get_name()}.{source_output or '<default>'} links={all(links)} "
            f"saved={save(material)}")


def make_env_copy():
    if not EAL.does_asset_exist(ENV_MASTER_COPY):
        EAL.duplicate_asset(ENV_MASTER, ENV_MASTER_COPY)
        log("duplicated MM_RTS_Env -> MM_RTS_Env_TeamColor")
    log(f"MM_RTS_Env_TeamColor: {splice(ENV_MASTER_COPY, DEFAULT_STRENGTH)}")


def snapshot_instance(instance):
    values = {}
    for parameter in MEL.get_texture_parameter_names(instance):
        value = MEL.get_material_instance_texture_parameter_value(instance, parameter)
        values["T:" + str(parameter)] = value.get_path_name() if value else "None"
    for parameter in MEL.get_scalar_parameter_names(instance):
        values["S:" + str(parameter)] = round(MEL.get_material_instance_scalar_parameter_value(instance, parameter), 5)
    for parameter in MEL.get_vector_parameter_names(instance):
        values["V:" + str(parameter)] = str(MEL.get_material_instance_vector_parameter_value(instance, parameter))
    for parameter in MEL.get_static_switch_parameter_names(instance):
        values["B:" + str(parameter)] = MEL.get_material_instance_static_switch_parameter_value(instance, parameter)
    return values


def reparent_env_instances():
    copy = unreal.load_asset(ENV_MASTER_COPY)
    for instance_path, strength in ENV_INSTANCES.items():
        instance = unreal.load_asset(instance_path)
        before = snapshot_instance(instance)
        if instance.get_editor_property("parent") != copy:
            MEL.set_material_instance_parent(instance, copy)
        MEL.set_material_instance_scalar_parameter_value(instance, "TC_Strength", strength)
        MEL.update_material_instance(instance)
        after = snapshot_instance(instance)
        changed = {k: (before.get(k), after.get(k)) for k in set(before) | set(after)
                   if before.get(k) != after.get(k) and k != "S:TC_Strength"}
        log(f"{instance_path.rsplit('/', 1)[-1]}: parent={instance.get_editor_property('parent').get_name()} "
            f"changed_overrides={changed} saved={save(instance)}")


def main():
    if not build_function():
        log("function links failed, stopping")
        return
    for root_path, strength in STANDALONE_ROOTS.items():
        log(f"{root_path.rsplit('/', 1)[-1]}: {splice(root_path, strength)}")
    make_env_copy()
    reparent_env_instances()
    with open(SAVED + "team_weapon_rollout.json", "w", encoding="utf-8") as handle:
        json.dump(REPORT, handle, indent=1)


main()
