"""Armbands and left/right helmet stripes in the team colour for every soldier (owner's pick 2026-12-23). Headless:
  bash run_ue.sh ue_soldier_bands.py build [--only=function]
- MF_TeamColor_SoldierBands (next to the vehicle functions): cuts the bands by reference-pose position, paints them in
  custom primitive data 4-7. Alpha 0, or a mesh that is not skinned (settled corpses, weapons), = the unchanged texture.
- Splices it before Base Color of the soldier materials listed in bands.py and writes their numbers.
- M_General (shared with buildings) stays untouched: the backroom hazmat instances move to a copy with the function.
Safe to run again. See Docs/Rendering/TeamColorShaders.md, "Soldiers"."""
import json
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import bands  # noqa: E402

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor"
NAME = "MF_TeamColor_SoldierBands"
COPY = bands.UNITS + "SkeletonsRus/Hazmat/Material/M_General_SoldierBands"
OUT = "D:/UE5Projects/RTS_Survival/Saved/InfantryTeamBands/build.json"
R = {"log": [], "saved": {}, "errors": []}

VERTEX = """// Reference-pose position. A mesh without skinning has none (its bands would land anywhere): far below the feet = no band.
#if defined(GPU_SKINNED_MESH_FACTORY)
return PreSkinned;
#else
return float3(0.0, 0.0, -100000.0);
#endif
"""
PIXEL = """// Default look: without a team colour (alpha 0, uniform per draw) the texture passes through untouched.
[branch] if (TeamWeight <= 0.0)
{
    return Base.rgb;
}
struct FBandNoise
{
    float Hash(float3 P)
    {
        P = frac(P * 0.1031);
        P += dot(P, P.zyx + 31.32);
        return frac((P.x + P.y) * P.z);
    }
    // smooth value noise, -1 to 1
    float At(float3 P)
    {
        float3 I = floor(P);
        float3 F = frac(P);
        F = F * F * (3.0 - 2.0 * F);
        float A = lerp(lerp(Hash(I), Hash(I + float3(1, 0, 0)), F.x), lerp(Hash(I + float3(0, 1, 0)), Hash(I + float3(1, 1, 0)), F.x), F.y);
        float B = lerp(lerp(Hash(I + float3(0, 0, 1)), Hash(I + float3(1, 0, 1)), F.x), lerp(Hash(I + float3(0, 1, 1)), Hash(I + float3(1, 1, 1)), F.x), F.y);
        return lerp(A, B, F.z) * 2.0 - 1.0;
    }
    float Band(float X, float From, float To, float Aa)
    {
        return saturate((X - From) / Aa + 0.5) * saturate((To - X) / Aa + 0.5);
    }
};
FBandNoise N;
// Armband: both arms mirror onto the left one (+X). T runs along the upper arm from the shoulder joint.
float3 Axis = normalize(Elbow.xyz - Shoulder.xyz);
float3 M = float3(abs(Pos.x), Pos.y, Pos.z) - Shoulder.xyz;
float T = dot(M, Axis);
float3 Off = M - T * Axis;
float D = length(Off);
float3 Inward = normalize(Axis.x * Axis - float3(1, 0, 0));
float Reach = ArmRadius + 2.0 - 2.0 * dot(Off, Inward) / max(D, 0.001);
float AaT = clamp(fwidth(T), 0.05, 3.0);
float Arm = N.Band(T, ArmSpan.x, ArmSpan.y, AaT) * step(D, Reach);
float Hem = Arm * (1.0 - N.Band(T, ArmSpan.x + 0.7, ArmSpan.y - 0.7, AaT));
// Helmet: a stripe on the left and on the right, nothing at the front or back.
float Z = Pos.z - Rim;
float AaZ = clamp(fwidth(Z), 0.05, 3.0);
float Across = abs(Pos.x);
float Along = abs(Pos.y - HeadY);
float Side = Across * HelmetSpan.z - Along;
float Helmet = N.Band(Z, HelmetSpan.x, HelmetSpan.y, AaZ) * saturate(Side / clamp(fwidth(Side), 0.05, 3.0) + 0.5)
    * step(Across * Across + Along * Along, HelmetSpan.w * HelmetSpan.w);
float Mask = max(Arm, Helmet);
[branch] if (Mask <= 0.0)
{
    return Base.rgb;
}
// Worn cloth and paint: folds and grime of the texture stay, plus scuffs.
float N1 = N.At(Pos * 0.38);
float N2 = N.At(Pos * 1.40);
float N3 = N.At(Pos * 0.09);
float Lum = dot(Base.rgb, float3(0.2126, 0.7152, 0.0722));
float Shade = clamp(pow(max(Lum, 0.0005) / max(LumRef, 0.001), 0.75), 0.22, 1.7);
float Fold = clamp(0.72 + 0.28 * Shade, 0.6, 1.15);
float Grime = 1.0 - 0.38 * smoothstep(-0.1, 0.45, N3 + 0.35 * N1);
float Wear = 1.0 - 0.45 * smoothstep(0.30, 0.50, 0.5 * N1 + 0.3 * N2 + 0.2 * N3);
float3 Dye = lerp(Team.rgb, dot(Team.rgb, 0.33).xxx, 0.16) * Tint * Fold * Grime;
Dye = lerp(Dye, Dye * 0.28, saturate(Hem));
return lerp(Base.rgb, Dye, saturate(Mask * Wear) * saturate(TeamWeight));
"""
# per soldier: a function input, fed by a parameter in the material; common: a parameter inside the function
SOLDIER = {"Shoulder": "TC_BandShoulder", "Elbow": "TC_BandElbow", "ArmRadius": "TC_BandArmRadius", "Rim": "TC_BandHelmetRim",
           "HeadY": "TC_BandHeadY", "LumRef": "TC_BandLumRef"}
COMMON_PINS = {"ArmSpan": "TC_BandArmSpan", "HelmetSpan": "TC_BandHelmetSpan", "Tint": "TC_BandTint"}
COMMON = {"TC_BandArmSpan": (bands.ARM_FROM, bands.ARM_TO, 0, 0),
          "TC_BandHelmetSpan": (bands.HELMET_FROM, bands.HELMET_TO, bands.SIDE, bands.HELMET_RADIUS), "TC_BandTint": 0.40}


def numbers(q):
    return {"TC_BandShoulder": tuple(q["shoulder"]) + (0,), "TC_BandElbow": tuple(q["elbow"]) + (0,), "TC_BandArmRadius": q["arm"],
            "TC_BandHelmetRim": q["rim"], "TC_BandHeadY": q["head_y"], "TC_BandLumRef": q["lum"]}


def must(ok, what):
    if not ok:
        raise RuntimeError(what)


def save(asset):
    package = asset.get_path_name().split(".")[0]
    path = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + package[len("/Game/"):] + ".uasset"
    before = os.path.getmtime(path) if os.path.exists(path) else 0
    ok = EAL.save_loaded_asset(asset, only_if_is_dirty=False) and os.path.getmtime(path) > before
    R["saved"][asset.get_name()] = bool(ok)
    if not ok:
        R["errors"].append("not saved: " + package)


def expressions(outer, cls):
    return [e for e in unreal.ObjectIterator(cls) if e.get_outer() == outer]


def make(function, cls, x, y):
    return MEL.create_material_expression_in_function(function, cls, x, y)


def custom(function, description, code, names, x, y):
    node = make(function, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("description", description)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    node.set_editor_property("inputs", inputs)
    return node


def link(a, pin, b, to):
    must(MEL.connect_material_expressions(a, pin, b, to), "link %s -> %s" % (a.get_name(), to))


def build_function():
    path = FOLDER + "/" + NAME
    if not EAL.does_asset_exist(path):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    f = unreal.load_asset(path)
    # The input and output stay (materials are linked to them); everything else is made anew.
    keep = expressions(f, unreal.MaterialExpressionFunctionInput) + expressions(f, unreal.MaterialExpressionFunctionOutput)
    for e in expressions(f, unreal.MaterialExpression):
        if e not in keep:
            MEL.delete_material_expression_in_function(f, e)
    f.set_editor_property("description", "Soldiers: armbands and a stripe on the left and right of the helmet in the owner's team colour "
                          "(custom primitive data 4-7), placed by reference-pose position. Alpha 0 = the unchanged texture.")
    ins = {str(e.get_editor_property("input_name")): e for e in expressions(f, unreal.MaterialExpressionFunctionInput)}
    for i, pin in enumerate(["BaseColor"] + list(SOLDIER)):
        if pin not in ins:
            ins[pin] = make(f, unreal.MaterialExpressionFunctionInput, -1200, 700 + i * 110 if i else 0)
        wide = pin in ("BaseColor", "Shoulder", "Elbow")
        ins[pin].set_editor_property("input_name", pin)
        ins[pin].set_editor_property("sort_priority", i)
        ins[pin].set_editor_property("input_type", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3 if wide
                                     else unreal.FunctionInputType.FUNCTION_INPUT_SCALAR)
        ins[pin].set_editor_property("use_preview_value_as_default", True)
    base = ins["BaseColor"]
    outs = expressions(f, unreal.MaterialExpressionFunctionOutput)
    out = outs[0] if outs else make(f, unreal.MaterialExpressionFunctionOutput, 200, 300)
    out.set_editor_property("output_name", "Result")
    pre = make(f, unreal.MaterialExpressionPreSkinnedPosition, -1700, 150)
    vertex = custom(f, "SkinnedOnly", VERTEX, ["PreSkinned"], -1450, 150)
    link(pre, "", vertex, "PreSkinned")
    carry = make(f, unreal.MaterialExpressionVertexInterpolator, -1200, 150)
    link(vertex, "", carry, "")
    team = make(f, unreal.MaterialExpressionVectorParameter, -1200, 300)
    team.set_editor_property("parameter_name", "TeamColor")
    team.set_editor_property("group", "TeamColor")
    team.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
    team.set_editor_property("use_custom_primitive_data", True)
    team.set_editor_property("primitive_data_index", 4)
    pixel = custom(f, "TeamColor_SoldierBands", PIXEL, ["Base", "Pos", "Team", "TeamWeight"] + list(SOLDIER) + list(COMMON_PINS), -500, 300)
    link(base, "", pixel, "Base")
    link(carry, "", pixel, "Pos")
    link(team, "", pixel, "Team")
    link(team, "A", pixel, "TeamWeight")
    for pin in SOLDIER:
        link(ins[pin], "", pixel, pin)
    y = 1500
    for pin, name in COMMON_PINS.items():
        vector = isinstance(COMMON[name], tuple)
        node = make(f, unreal.MaterialExpressionVectorParameter if vector else unreal.MaterialExpressionScalarParameter, -1200, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("group", "TeamColor")
        node.set_editor_property("default_value", unreal.LinearColor(*COMMON[name]) if vector else COMMON[name])
        if vector:
            # the colour pin gives three numbers, the helmet span has four
            four = make(f, unreal.MaterialExpressionAppendVector, -850, y)
            link(node, "", four, "A")
            link(node, "A", four, "B")
            node = four
        link(node, "", pixel, pin)
        y += 230
    link(pixel, "", out, "")
    MEL.update_material_function(f)
    save(f)
    return f


def call_in(material, function):
    for c in expressions(material, unreal.MaterialExpressionMaterialFunctionCall):
        if c.get_editor_property("material_function") == function:
            return c
    return None


def splice(material, function, values):
    """Base Color <- SoldierBands(what fed Base Color); the soldier's numbers as parameters next to the call."""
    prop = unreal.MaterialProperty.MP_BASE_COLOR
    must(not material.get_editor_property("use_material_attributes"), material.get_name() + " uses material attributes")
    call = call_in(material, function)
    source = MEL.get_material_property_input_node(material, prop)
    pin = MEL.get_material_property_input_node_output_name(material, prop)
    must(source is not None, material.get_name() + ": nothing feeds Base Color")
    fresh = call is None
    if fresh:
        x = source.get_editor_property("material_expression_editor_x") + 420
        y = source.get_editor_property("material_expression_editor_y") - 200
        call = MEL.create_material_expression(material, unreal.MaterialExpressionMaterialFunctionCall, x, y)
        call.set_material_function(function)
    else:
        must(source == call, material.get_name() + ": the function is there but does not feed Base Color")
    x = call.get_editor_property("material_expression_editor_x") - 300
    y = call.get_editor_property("material_expression_editor_y") - 700
    for i, (to, name) in enumerate(SOLDIER.items()):
        value = values[name]
        cls = unreal.MaterialExpressionVectorParameter if isinstance(value, tuple) else unreal.MaterialExpressionScalarParameter
        node = next((e for e in expressions(material, cls) if str(e.get_editor_property("parameter_name")) == name), None)
        if node is None:
            node = MEL.create_material_expression(material, cls, x, y + i * 110)
            node.set_editor_property("parameter_name", name)
            node.set_editor_property("group", "TeamColor")
        node.set_editor_property("default_value", unreal.LinearColor(*value) if isinstance(value, tuple) else value)
        link(node, "", call, to)
    if fresh:
        link(source, pin, call, "BaseColor")
        must(MEL.connect_material_property(call, "Result", prop), material.get_name() + ": Base Color")
    must(material.get_editor_property("used_with_skeletal_mesh"), material.get_name() + " is not marked for skeletal meshes")
    MEL.recompile_material(material)
    save(material)
    R["log"].append("%s %s, fed by %s.%s" % ("spliced" if fresh else "updated", material.get_name(), source.get_class().get_name(), pin))


def write_numbers(instance, values):
    for name, value in values.items():
        if isinstance(value, tuple):
            MEL.set_material_instance_vector_parameter_value(instance, name, unreal.LinearColor(*value))
        else:
            MEL.set_material_instance_scalar_parameter_value(instance, name, value)
            must(abs(MEL.get_material_instance_scalar_parameter_value(instance, name) - value) < 1e-3, instance.get_name() + " " + name)
    MEL.update_material_instance(instance)
    save(instance)


def report_values(mi):
    out = {}
    for names, get in ((MEL.get_scalar_parameter_names, MEL.get_material_instance_scalar_parameter_value),
                       (MEL.get_vector_parameter_names, MEL.get_material_instance_vector_parameter_value),
                       (MEL.get_texture_parameter_names, MEL.get_material_instance_texture_parameter_value),
                       (MEL.get_static_switch_parameter_names, MEL.get_material_instance_static_switch_parameter_value)):
        for n in names(mi):
            if not str(n).startswith("TC_") and str(n) != "TeamColor":
                v = get(mi, n)
                out[str(n)] = v.get_path_name() if isinstance(v, unreal.Object) else v.export_text() if hasattr(v, 'export_text') else str(v)
    return out


def set_blueprint_material(path, instance):
    """The walker's Blueprint overrides its mesh material; point that override at the instance with its own numbers."""
    blueprint = unreal.load_asset(path)
    data = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in data.k2_gather_subobject_data_for_blueprint(blueprint):
        part = library.get_object_for_blueprint(data.k2_find_subobject_data_from_handle(handle), blueprint)
        if isinstance(part, unreal.SkeletalMeshComponent) and part.get_name().startswith("CharacterMesh0"):
            before = [m.get_name() if m else None for m in part.get_editor_property("override_materials")]
            # Not set_editor_property: headless the mesh reports no slots and the engine then clears the list.
            blueprint.modify()
            part.modify()
            part.set_material(0, instance)
            now = [m.get_name() if m else None for m in part.get_editor_property("override_materials")]
            must(now == [instance.get_name()], "%s kept %s" % (blueprint.get_name(), now))
            save(blueprint)
            R["log"].append("%s: %s -> %s" % (blueprint.get_name(), before, now))
            return
    raise RuntimeError("no character mesh in " + path)


try:
    function = build_function() if ARGS.get("only") in (None, "function") else unreal.load_asset(FOLDER + "/" + NAME)
    if ARGS.get("only") != "function":
        chosen = {n: q for n, q in bands.MATERIALS.items() if ARGS.get("only", n) == n}
        must(chosen, "unknown material " + str(ARGS.get("only")))
        for name, q in chosen.items():
            if q["kind"] == "splice":
                splice(unreal.load_asset(q["path"]), function, numbers(q))
        family = {n: unreal.load_asset(q["path"]) for n, q in chosen.items() if q["kind"] == "general"}
        if family:
            family["MI_SovietHazmat_Soviet"] = unreal.load_asset(bands.UNITS + "SkeletonsRus/Hazmat/Material/MI_SovietHazmat_Soviet")
            before = {n: report_values(m) for n, m in family.items()}
            if not EAL.does_asset_exist(COPY):
                parent = next(m for n, m in family.items() if n != "MI_SovietHazmat_Soviet").get_editor_property("parent")
                must(parent.get_name() == "M_General", "unexpected parent " + parent.get_name())
                must(EAL.duplicate_asset(parent.get_path_name().split(".")[0], COPY) is not None, "copy of M_General")
            master = unreal.load_asset(COPY)
            splice(master, function, numbers(bands.MATERIALS["MI_SovietHazmat"]))
            for name, instance in family.items():
                if name in chosen:
                    if instance.get_editor_property("parent") != master:
                        MEL.set_material_instance_parent(instance, master)
                    write_numbers(instance, numbers(chosen[name]))
            for name, instance in family.items():
                after = report_values(instance)
                must(after == before[name], name + ": other parameters changed: %s" % [k for k in after if after[k] != before[name].get(k)])
            R["log"].append("hazmat instances moved to the copy, other parameters unchanged: %s" % {n: len(v) for n, v in before.items()})
        for name, q in chosen.items():
            if q["kind"] == "instance":
                write_numbers(unreal.load_asset(q["path"]), numbers(q))
            if q["kind"] == "new_instance":
                if not EAL.does_asset_exist(q["path"]):
                    folder, leaf = q["path"].rsplit("/", 1)
                    unreal.AssetToolsHelpers.get_asset_tools().create_asset(leaf, folder, unreal.MaterialInstanceConstant,
                                                                            unreal.MaterialInstanceConstantFactoryNew())
                instance = unreal.load_asset(q["path"])
                MEL.set_material_instance_parent(instance, unreal.load_asset(bands.MATERIALS["M_Esa0"]["path"]))
                write_numbers(instance, numbers(q))
                set_blueprint_material(q["blueprint"], instance)
except Exception:
    R["errors"].append(traceback.format_exc())
json.dump(R, open(OUT, "w"), indent=1)
for line in R["log"]:
    unreal.log("ITB " + line)
for line in R["errors"]:
    unreal.log_error("ITB ERROR " + line)
unreal.log("ITB finished saved=%d/%d errors=%d" % (sum(R["saved"].values()), len(R["saved"]), len(R["errors"])))
