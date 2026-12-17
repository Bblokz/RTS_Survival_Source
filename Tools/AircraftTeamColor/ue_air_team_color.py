"""Gives the Soviet aircraft their team colour (owner's pick 2026-12-17: draft A, the red paint takes the team colour,
stars stay red). Headless:
  UnrealEditor-Cmd RTS_Survival.uproject -run=pythonscript "-script=<this file> --masks=<dir> --report=<json>"
    -unattended -nullrhi
- MF_TeamColor_MaskGlaze (next to the vehicle functions): overlays the team colour from custom primitive data 4-7 on
  the paint's brightness where a baked mask says so; alpha 0 returns the texture bit for bit.
- Imports the masks (make_masks.py) as T_<Aircraft>_TeamMask next to each aircraft's textures (linear, Masks).
- Splices the function before Base Color in M_RusStrike_Airframe (Su-2, Yak-3, MiG-21 instances set the mask),
  M_PO2, M_PE2 and M_PE8, with a TeamMask texture parameter sampled with the diffuse's UVs.
Re-running is safe: function, textures, calls and parameters are reused and rewired. M_SturmovicAtlas (Il-2) is left
alone: its only red is the stars. See Docs/Rendering/TeamColorShaders.md "Aircraft".
"""
import json
import os
import sys
import traceback

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MASKS = ARGS["masks"]
REPORT_PATH = ARGS["report"]
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
GROUP = "TeamColor"
FUNCTION_FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor"
FUNCTION_NAME = "MF_TeamColor_MaskGlaze"
FUNCTION_PATH = FUNCTION_FOLDER + "/" + FUNCTION_NAME
AIR = "/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/"
# the red bands are repainted like a vehicle camo band (CamoSwap 0.95)
STRENGTH = 0.95
LIFT = 0.25

# aircraft -> (texture folder, material that gets the mask: instance of the shared master, or a standalone material)
AIRCRAFT = {
    "Su2": (AIR + "Ivanov/Material", AIR + "Ivanov/Material/MI_Su2"),
    "Yak3": (AIR + "Yastreb/Material", AIR + "Yastreb/Material/MI_Yak3"),
    "MiG21": (AIR + "Molniya/Material", AIR + "Molniya/Material/MI_MiG21"),
    "Po2": (AIR + "PO2/Material", AIR + "PO2/Material/M_PO2"),
    "Pe2": (AIR + "PE2/Material", AIR + "PE2/Material/M_PE2"),
    "Pe8": (AIR + "PE8Bomber/Material", AIR + "PE8Bomber/Material/M_PE8"),
}
SHARED_MASTER = AIR + "RusStrikeShared/M_RusStrike_Airframe"
DIFFUSE_PARAM = "Diffuse"

HLSL = """// Default look: without a team colour (alpha 0 on every enemy, neutral and unset primitive) the paint passes through
// untouched. Custom primitive data is uniform per draw, so this branch is coherent and the default costs nothing.
[branch] if (TeamWeight <= 0.0)
{
    return Base.rgb;
}
// Where the baked mask says (the aircraft's red paint; stars, lettering and bare metal are left out of the mask),
// overlay the team colour on the paint's brightness in gamma space, so wear, panel lines and grime survive.
float3 S = pow(max(Base.rgb, 0.0), 1.0 / 2.2);
float Lum = dot(S, float3(0.299, 0.587, 0.114));
float3 Tc = pow(saturate(Team.rgb), 1.0 / 2.2);
float L2 = lerp(Lum, 0.5, Lift);
float3 Low = 2.0 * L2 * Tc;
float3 High = 1.0 - 2.0 * (1.0 - L2) * (1.0 - Tc);
float3 Painted = lerp(Low, High, step(0.5, L2));
float W = saturate(Strength * Mask * TeamWeight);
return pow(lerp(S, Painted, W), 2.2);
"""
CUSTOM_INPUTS = ["Base", "Team", "TeamWeight", "Mask", "Strength", "Lift"]
REPORT = {"log": [], "saved": {}, "errors": []}


def log(message):
    unreal.log("AIRTC " + message)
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
    return ok


def make_input(function, name, input_type, priority, preview, y):
    found = [e for e in expressions_of(function, unreal.MaterialExpressionFunctionInput)
             if str(e.get_editor_property("input_name")) == name]
    node = found[0] if found else MEL.create_material_expression_in_function(
        function, unreal.MaterialExpressionFunctionInput, -900, y)
    node.set_editor_property("input_name", name)
    node.set_editor_property("input_type", input_type)
    node.set_editor_property("sort_priority", priority)
    value = unreal.Vector4f()
    value.import_text("(X={},Y={},Z={},W={})".format(*preview))
    node.set_editor_property("preview_value", value)
    node.set_editor_property("use_preview_value_as_default", True)
    return node


def make_param(function, cls, name, value, y):
    found = [e for e in expressions_of(function, cls) if str(e.get_editor_property("parameter_name")) == name]
    node = found[0] if found else MEL.create_material_expression_in_function(function, cls, -900, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("group", GROUP)
    node.set_editor_property("default_value", value)
    return node


def build_function():
    if not EAL.does_asset_exist(FUNCTION_PATH):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            FUNCTION_NAME, FUNCTION_FOLDER, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    function = unreal.load_asset(FUNCTION_PATH)
    function.set_editor_property("description", "Team colour through a baked mask (Soviet aircraft: the red paint, "
                                 "stars kept): overlays the owner's team colour from custom primitive data 4-7 where "
                                 "Mask is 1 (alpha 0 = the unchanged paint). See Docs/Rendering/TeamColorShaders.md.")
    v3 = unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3
    sc = unreal.FunctionInputType.FUNCTION_INPUT_SCALAR
    base = make_input(function, "BaseColor", v3, 0, (0.5, 0.1, 0.08, 1.0), 0)
    mask = make_input(function, "Mask", sc, 1, (1, 0, 0, 0), 150)
    strength = make_input(function, "Strength", sc, 2, (STRENGTH, 0, 0, 0), 300)
    team = make_param(function, unreal.MaterialExpressionVectorParameter, "TeamColor", unreal.LinearColor(0, 0, 0, 0),
                      450)
    team.set_editor_property("use_custom_primitive_data", True)
    team.set_editor_property("primitive_data_index", 4)
    lift = make_param(function, unreal.MaterialExpressionScalarParameter, "TC_MaskLift", LIFT, 650)
    customs = expressions_of(function, unreal.MaterialExpressionCustom)
    custom = customs[0] if customs else MEL.create_material_expression_in_function(
        function, unreal.MaterialExpressionCustom, -400, 300)
    custom.set_editor_property("description", "TeamColor_MaskGlaze")
    custom.set_editor_property("code", HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in CUSTOM_INPUTS:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)
    outputs = expressions_of(function, unreal.MaterialExpressionFunctionOutput)
    output = outputs[0] if outputs else MEL.create_material_expression_in_function(
        function, unreal.MaterialExpressionFunctionOutput, 0, 300)
    output.set_editor_property("output_name", "Result")
    links = [MEL.connect_material_expressions(base, "", custom, "Base"),
             MEL.connect_material_expressions(team, "", custom, "Team"),
             MEL.connect_material_expressions(team, "A", custom, "TeamWeight"),
             MEL.connect_material_expressions(mask, "", custom, "Mask"),
             MEL.connect_material_expressions(strength, "", custom, "Strength"),
             MEL.connect_material_expressions(lift, "", custom, "Lift"),
             MEL.connect_material_expressions(custom, "", output, "")]
    MEL.update_material_function(function)
    save(function)
    log("function links=%s" % all(links))
    return function


def import_mask(name, folder, file_name=None):
    file_name = file_name or "T_%s_TeamMask" % name
    task = unreal.AssetImportTask()
    task.filename = os.path.join(MASKS, file_name + ".png")
    task.destination_path = folder
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(folder + "/" + file_name)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    save(texture)
    log("mask %s %dx%d" % (texture.get_name(), texture.blueprint_get_size_x(), texture.blueprint_get_size_y()))
    return texture


def find_call(material):
    for call in expressions_of(material, unreal.MaterialExpressionMaterialFunctionCall):
        f = call.get_editor_property("material_function")
        if f is not None and f.get_path_name().split(".")[0] == FUNCTION_PATH:
            return call
    return None


def diffuse_uv_source(material, base_source):
    """The UV input of the texture node that feeds Base Color, so the mask samples the same coordinates."""
    textures = []

    def walk(node, seen):
        if node is None or node.get_path_name() in seen:
            return
        seen.add(node.get_path_name())
        if isinstance(node, unreal.MaterialExpressionTextureSample):
            textures.append(node)
            return
        for child in MEL.get_inputs_for_material_expression(material, node) or []:
            walk(child, seen)
    walk(base_source, set())
    if not textures:
        return None, None
    tex = textures[0]
    inputs = MEL.get_inputs_for_material_expression(material, tex) or []
    return tex, (inputs[0] if inputs else None)


def splice(material, default_mask):
    function = unreal.load_asset(FUNCTION_PATH)
    call = find_call(material)
    node = MEL.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR)
    if node is None:
        raise RuntimeError("no Base Color input on " + material.get_name())
    if call is not None and node == call:
        source = MEL.get_inputs_for_material_expression(material, call)[0]
        source_output = "RGB" if isinstance(source, unreal.MaterialExpressionTextureBase) else ""
    else:
        source = node
        source_output = MEL.get_material_property_input_node_output_name(
            material, unreal.MaterialProperty.MP_BASE_COLOR)
    x = source.get_editor_property("material_expression_editor_x") + 320
    y = source.get_editor_property("material_expression_editor_y")
    if call is None:
        call = MEL.create_material_expression(material, unreal.MaterialExpressionMaterialFunctionCall, x, y)
        call.set_material_function(function)
    diffuse, uv = diffuse_uv_source(material, source)
    masks = [e for e in expressions_of(material, unreal.MaterialExpressionTextureSampleParameter2D)
             if str(e.get_editor_property("parameter_name")) == "TeamMask"]
    mask = masks[0] if masks else MEL.create_material_expression(
        material, unreal.MaterialExpressionTextureSampleParameter2D, x - 300, y + 260)
    mask.set_editor_property("parameter_name", "TeamMask")
    mask.set_editor_property("group", GROUP)
    mask.set_editor_property("texture", default_mask)
    mask.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    strengths = [e for e in expressions_of(material, unreal.MaterialExpressionScalarParameter)
                 if str(e.get_editor_property("parameter_name")) == "TC_Strength"]
    strength = strengths[0] if strengths else MEL.create_material_expression(
        material, unreal.MaterialExpressionScalarParameter, x - 300, y + 480)
    strength.set_editor_property("parameter_name", "TC_Strength")
    strength.set_editor_property("group", GROUP)
    strength.set_editor_property("default_value", STRENGTH)
    links = [MEL.connect_material_expressions(source, source_output, call, "BaseColor"),
             MEL.connect_material_expressions(mask, "R", call, "Mask"),
             MEL.connect_material_expressions(strength, "", call, "Strength"),
             MEL.connect_material_property(call, "Result", unreal.MaterialProperty.MP_BASE_COLOR)]
    if uv is not None:
        links.append(MEL.connect_material_expressions(uv, "", mask, "UVs"))
    MEL.recompile_material(material)
    save(material)
    log("spliced %s from %s.%s uv=%s diffuse=%s links=%s" % (
        material.get_name(), source.get_class().get_name(), source_output or "<default>",
        uv.get_class().get_name() if uv else "UV0", diffuse.get_name() if diffuse else None, all(links)))


try:
    build_function()
    # the shared master's default: a linear black mask (the engine's Black is an sRGB colour texture, and a Masks
    # sampler on it fails the material compile)
    black = import_mask("None", FUNCTION_FOLDER, "T_TeamMask_None")
    textures = {name: import_mask(name, folder) for name, (folder, _) in AIRCRAFT.items()}
    splice(unreal.load_asset(SHARED_MASTER), black)
    for name, (folder, path) in AIRCRAFT.items():
        material = unreal.load_asset(path)
        if isinstance(material, unreal.MaterialInstanceConstant):
            MEL.set_material_instance_texture_parameter_value(material, "TeamMask", textures[name])
            MEL.update_material_instance(material)
            save(material)
            got = MEL.get_material_instance_texture_parameter_value(material, "TeamMask")
            log("instance %s TeamMask=%s" % (material.get_name(), got.get_name() if got else None))
        else:
            splice(material, textures[name])
    for path, info in REPORT["saved"].items():
        log("saved %s %s" % (path.rsplit("/", 1)[1], info))
except Exception:
    REPORT["errors"].append(traceback.format_exc())
    unreal.log_error("AIRTC failed " + traceback.format_exc())
finally:
    with open(REPORT_PATH, "w") as handle:
        json.dump(REPORT, handle, indent=1)
    unreal.SystemLibrary.quit_editor()
