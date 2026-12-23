"""Team colour band for the Soviet base buildings: the material function, band copies of the masters and one instance
per building part. Headless (no graphics card): -run=pythonscript "-script=<this> --manifest=<json> --report=<json> [--only=a,b]"
Nothing existing is edited: every asset made here is new and lies in RusBuildings/TeamBand (the function in TeamColor).
Hole and rubble materials get band copies too, so the band stays on a wall that has been shot. Safe to re-run."""
import json, os, sys, traceback
import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
BASE = unreal.MaterialProperty.MP_BASE_COLOR
GROUP = "TeamColor"
FUNCTION_FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor"
FUNCTION_NAME = "MF_TeamColor_BuildingBand"
FUNCTION = FUNCTION_FOLDER + "/" + FUNCTION_NAME
SCALARS = [("TB_Bottom", 195.0), ("TB_Top", 215.0), ("TB_PinWidth", 3.5), ("TB_MinBlur", 0.5), ("TB_MaxSlope", 0.93),
           ("TB_Strength", 0.93), ("TB_GapHalfX", 0.0), ("TB_GapNearY", 0.0), ("TB_GapFarY", 0.0)]
HLSL = """// Without a team colour (alpha 0: "Camo", the campaign, other owners) the texture passes through untouched.
// TeamWeight is uniform per draw, so the branch is coherent.
[branch] if (TeamWeight <= 0.0)
{
    return Base.rgb;
}
// Paint keeps the texture's grime: its brightness scales the colour (gamma space, same as the wall stripe).
float3 S = pow(max(Base.rgb, 0.0), 1.0 / 2.2);
float Lum = dot(S, float3(0.30, 0.59, 0.11));
float Grime = clamp(0.55 + 1.3 * (Lum - 0.22), 0.45, 1.1);
float Upright = 1.0 - smoothstep(MaxSlope - 0.03, MaxSlope + 0.03, abs(N.z));
float Z = Pos.z;
float Aa = max(fwidth(Z), MinBlur);
float InBand = saturate((Z - Bottom) / Aa + 0.5) * saturate((Top - Z) / Aa + 0.5);
float InPins = saturate((Z - (Bottom - PinWidth)) / Aa + 0.5) * saturate((Bottom - Z) / Aa + 0.5)
             + saturate((Z - Top) / Aa + 0.5) * saturate((Top + PinWidth - Z) / Aa + 0.5);
// The box kept free for a slogan plaque: |x| < GapHalfX and GapNearY < |y| < GapFarY (0 = none).
float InGap = GapHalfX > 0.0 && abs(Pos.x) < GapHalfX && abs(Pos.y) > GapNearY && abs(Pos.y) < GapFarY ? 1.0 : 0.0;
float Gate = Upright * (1.0 - InGap) * saturate(TeamWeight);
float3 Tc = pow(saturate(Team.rgb), 1.0 / 2.2);
float3 Out = lerp(S, PinColor.rgb * Grime, saturate(InPins) * 0.92 * Gate);
Out = lerp(Out, Tc * Grime, InBand * Strength * Gate);
return pow(max(Out, 0.0), 2.2);
"""
R = {"log": [], "saved": {}, "stats": {}, "errors": []}


def log(text):
    unreal.log("TEAMBAND " + text); R["log"].append(text)


def disk(asset):
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()
                                                      + asset.get_path_name().split(".")[0][len("/Game/"):] + ".uasset")


def save(asset):
    path = disk(asset); before = os.stat(path).st_mtime_ns if os.path.exists(path) else 0
    ok = EAL.save_loaded_asset(asset, only_if_is_dirty=False)
    after = os.stat(path).st_mtime_ns if os.path.exists(path) else 0
    R["saved"][asset.get_path_name().split(".")[0]] = bool(ok and after > before)
    if not ok or after <= before: R["errors"].append("not saved: " + path)


def create(name, folder, cls, factory):
    path = folder + "/" + name
    return unreal.load_asset(path) if EAL.does_asset_exist(path) else \
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)


def build_function():
    if EAL.does_asset_exist(FUNCTION):
        existing = unreal.load_asset(FUNCTION)
        customs = [e for e in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if e.get_outer() == existing]
        if len(customs) == 1 and customs[0].get_editor_property("code") == HLSL:
            log("function up to date"); return existing
        raise RuntimeError(FUNCTION + " exists with other code: delete the TeamBand folder and it, then re-run")
    f = create(FUNCTION_NAME, FUNCTION_FOLDER, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    f.set_editor_property("description", "Team colour band on the Soviet base buildings: a line of object-space height on "
                          "upright faces in the owner's colour (custom primitive data 4-7) with a dark line above and "
                          "below. Alpha 0 = the unchanged texture. See Docs/Rendering/TeamColorShaders.md.")
    new = lambda cls, x, y: MEL.create_material_expression_in_function(f, cls, x, y)
    base = new(unreal.MaterialExpressionFunctionInput, -1100, 0)
    base.set_editor_property("input_name", "BaseColor")
    base.set_editor_property("input_type", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3)
    team = new(unreal.MaterialExpressionVectorParameter, -1100, 200)
    pin = new(unreal.MaterialExpressionVectorParameter, -1100, 420)
    for node, name, value in ((team, "TeamColor", (0, 0, 0, 0)), (pin, "TB_PinColor", (0.06, 0.06, 0.06, 1))):
        node.set_editor_property("parameter_name", name); node.set_editor_property("group", GROUP)
        node.set_editor_property("default_value", unreal.LinearColor(*value))
    team.set_editor_property("use_custom_primitive_data", True); team.set_editor_property("primitive_data_index", 4)
    # Position before material offsets: deploy animations move vertices and the band has to stay on them.
    world = new(unreal.MaterialExpressionWorldPosition, -1300, 640)
    world.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    local = new(unreal.MaterialExpressionTransformPosition, -1100, 640)
    local.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    local.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    normal = new(unreal.MaterialExpressionVertexNormalWS, -1100, 760)
    custom = new(unreal.MaterialExpressionCustom, -500, 400)
    out = new(unreal.MaterialExpressionFunctionOutput, 0, 400); out.set_editor_property("output_name", "Result")
    custom.set_editor_property("description", "TeamColor_BuildingBand"); custom.set_editor_property("code", HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    pins = ["Base", "Team", "TeamWeight", "PinColor", "Pos", "N"] + [n[3:] for n, _ in SCALARS]; inputs = []
    for name in pins:
        ci = unreal.CustomInput(); ci.set_editor_property("input_name", name); inputs.append(ci)
    custom.set_editor_property("inputs", inputs)
    link = MEL.connect_material_expressions
    links = [link(world, "", local, ""), link(base, "", custom, "Base"), link(team, "", custom, "Team"),
             link(team, "A", custom, "TeamWeight"), link(pin, "", custom, "PinColor"), link(local, "", custom, "Pos"),
             link(normal, "", custom, "N"), link(custom, "", out, "")]
    for i, (name, value) in enumerate(SCALARS):
        node = new(unreal.MaterialExpressionScalarParameter, -1100, 900 + i * 110)
        node.set_editor_property("parameter_name", name); node.set_editor_property("group", GROUP)
        node.set_editor_property("default_value", value); links.append(link(node, "", custom, name[3:]))
    if not all(links): raise RuntimeError("function links %s" % links)
    MEL.update_material_function(f); save(f); log("function built")
    return f


def is_hole_lerp(material, node):
    """The lerp of make_wall_holes_material.py: B = base x 0.3 (scorch)."""
    if not isinstance(node, unreal.MaterialExpressionLinearInterpolate): return False
    return any(isinstance(i, unreal.MaterialExpressionMultiply) and abs(i.get_editor_property("const_b") - 0.3) < 1e-4
               for i in MEL.get_inputs_for_material_expression(material, node))


def band_master(master, function):
    """Copy of a master material with the band as the last step of its colour; on hole masters before the scorched rim."""
    name = "M_TB_" + master.get_name(); path = OUT + "/" + name
    if EAL.does_asset_exist(path): return unreal.load_asset(path)
    m = unreal.AssetToolsHelpers.get_asset_tools().duplicate_asset(name, OUT, master)
    node = MEL.get_material_property_input_node(m, BASE); output = MEL.get_material_property_input_node_output_name(m, BASE)
    if node is None: raise RuntimeError(name + ": Base Color not connected")
    target = None
    if name.endswith("_WallHoles"):
        for _ in range(3):
            if is_hole_lerp(m, node): target = node; break
            node = MEL.get_inputs_for_material_expression(m, node)[0]
        if target is None: raise RuntimeError(name + ": hole lerp not found")
        node = MEL.get_inputs_for_material_expression(m, target)[0]
        output = MEL.get_input_node_output_name_for_material_expression(target, node)
    call = MEL.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, 300, -900)
    call.set_material_function(function)
    links = [MEL.connect_material_expressions(node, output, call, "BaseColor"),
             MEL.connect_material_expressions(call, "Result", target, "A") if target else
             MEL.connect_material_property(call, "Result", BASE)]
    if not all(links): raise RuntimeError("%s links %s (%s '%s')" % (name, links, node.get_class().get_name(), output))
    MEL.recompile_material(m); save(m)
    a, b = MEL.get_statistics(master).num_pixel_shader_instructions, MEL.get_statistics(m).num_pixel_shader_instructions
    R["stats"][name] = [a, b, str(m.get_editor_property("blend_mode")), node.get_class().get_name(), output, bool(target)]
    return m


def band_parent(source, function):
    """Band version of a parent. Instances of instances keep the whole chain, so inherited values stay."""
    if isinstance(source, unreal.Material): return band_master(source, function)
    path = OUT + "/MI_TB_%s_Parent" % source.get_name().replace("MI_", "", 1)
    if EAL.does_asset_exist(path): return unreal.load_asset(path)
    mi = EAL.duplicate_asset(source.get_path_name().split(".")[0], path)
    MEL.set_material_instance_parent(mi, band_parent(source.get_editor_property("parent"), function))
    MEL.update_material_instance(mi); save(mi); return mi


def band_instance(name, entry, function):
    source = unreal.load_asset(entry["source"]); path = OUT + "/" + name
    if source is None: raise RuntimeError("missing " + entry["source"])
    if EAL.does_asset_exist(path): mi = unreal.load_asset(path)
    elif isinstance(source, unreal.Material):
        mi = create(name, OUT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, band_master(source, function))
    else:
        mi = EAL.duplicate_asset(entry["source"], path)
        MEL.set_material_instance_parent(mi, band_parent(source.get_editor_property("parent"), function))
    gap = entry["gap"]
    values = {"TB_Bottom": entry["bottom"], "TB_Top": entry["top"], "TB_PinWidth": entry["pin"], "TB_MinBlur": entry["blur"],
              "TB_GapHalfX": gap[0], "TB_GapNearY": gap[1], "TB_GapFarY": gap[2], **entry.get("set", {})}
    for parameter, value in values.items():
        MEL.set_material_instance_scalar_parameter_value(mi, parameter, float(value))
    MEL.update_material_instance(mi)
    for parameter, value in values.items():
        got = MEL.get_material_instance_scalar_parameter_value(mi, parameter)
        if abs(got - value) > 1e-3: R["errors"].append("%s %s is %s, not %s" % (name, parameter, got, value))
    # Everything the source sets must be the same on the band copy.
    lib = MEL
    for kind, names, get in (("tex", lib.get_texture_parameter_names, lib.get_material_instance_texture_parameter_value),
                             ("scalar", lib.get_scalar_parameter_names, lib.get_material_instance_scalar_parameter_value),
                             ("vector", lib.get_vector_parameter_names, lib.get_material_instance_vector_parameter_value),
                             ("switch", lib.get_static_switch_parameter_names, lib.get_material_instance_static_switch_parameter_value)):
        if isinstance(source, unreal.Material): break
        for p in names(source):
            a, b = get(source, p), get(mi, p)
            if str(a) != str(b) if kind != "vector" else [a.r, a.g, a.b, a.a] != [b.r, b.g, b.b, b.a]:
                R["errors"].append("%s %s %s: %s became %s" % (name, kind, p, a, b))
    if source.get_blend_mode() != mi.get_blend_mode() or source.is_two_sided() != mi.is_two_sided() \
            if hasattr(source, "is_two_sided") else source.get_blend_mode() != mi.get_blend_mode():
        R["errors"].append(name + ": blend mode or two-sided differs")
    save(mi)


def deploy_copy(d):
    """The HQ's own deploy animation: copies of the Forge's data asset and mesh; the changed slots get a child instance."""
    def copy(source, name):
        path = OUT + "/" + name
        return unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(source, path)
    mesh = copy(*d["mesh"])
    for slot, (source, name, values) in d["materials"].items():
        mi = create(name, OUT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, unreal.load_asset(source))
        for parameter, value in values.items(): MEL.set_material_instance_scalar_parameter_value(mi, parameter, value)
        MEL.update_material_instance(mi)
        for parameter, value in values.items():
            if MEL.get_material_instance_scalar_parameter_value(mi, parameter) != value: R["errors"].append(name + " " + parameter)
        save(mi)
        if mesh.get_material(int(slot)).get_path_name().split(".")[0] not in (source, OUT + "/" + name):
            raise RuntimeError("deploy mesh slot %s holds %s" % (slot, mesh.get_material(int(slot)).get_path_name()))
        mesh.set_material(int(slot), mi)
    save(mesh); data = copy(*d["data"]); data.set_editor_property("deploy_mesh", mesh); save(data)
    log("deploy copy: %s" % [m.get_editor_property("material_interface").get_name() for m in mesh.get_editor_property("static_materials")])


try:
    M = json.load(open(ARGS["manifest"])); OUT = M["folder"]
    only = ARGS["only"].split(",") if ARGS.get("only") else None
    function = build_function()
    for name, entry in M["materials"].items():
        if only and not any(o in name for o in only): continue
        try: band_instance(name, entry, function)
        except Exception: R["errors"].append(name + "\n" + traceback.format_exc())
    if M["hq"].get("deploy") and (not only or any("RusHQ" in o for o in only)): deploy_copy(M["hq"]["deploy"])
    log("done")
except Exception:
    R["errors"].append(traceback.format_exc())
finally:
    json.dump(R, open(ARGS["report"], "w"), indent=1)
