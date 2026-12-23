"""Berlin band team colour on the Soviet field guns (owner's pick 2026-12-23, design B). Headless, through run_ue.py.
- MF_TeamColor_GunBand (TeamColor folder): paints Mask.R in the owner's colour (custom primitive data 4-7) with Mask.G as
  dark line and Mask.B as sand. RedStepsBack turns the Forge camo's red into the camo's charcoal while a colour is on;
  KeepRed keeps red stars and ribbons free of paint (veteran guns). Alpha 0 or TC_GunBand 0 = the texture bit for bit.
- T_GunBand_<Set>: masks from bake_masks.py; <Set>_Vet has the veteran star, badge and ribbon cut out. No band on a texture: T_TeamMask_None.
- M_MasterPainter1_GunBand: copy of M_MasterPainter1 (shared by 245 instances, left alone); the 53-K, BS-3, ML-20 and B-4
  instances move to it. The other guns have their own materials and get the function directly.
Mesh slots, Blueprints and DA_VeterancyCamo stay as they are, because no material changes its path. Safe to re-run.
See Docs/Rendering/TeamColorShaders.md "Soviet field guns"."""
import json, os, sys, traceback
import unreal
ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
MASKS = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/masks/"
BP = "/Game/RTS_Survival/Blueprints/"
S = BP + "Squads/TeamWeapons/Soviet/"
V = S + "VeterancyCamo/"
FF = BP + "GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor/"
FN = "MF_TeamColor_GunBand"
OUT = S + "TeamColor"
MASTER = "/Game/RTS_Survival/Meshes/Military/M_MasterPainter1"
COPY = OUT + "/M_MasterPainter1_GunBand"
B4 = S + "B4_203MM/Materials/MI_B4_"
ZIS = BP + "Turrets/Russian/HullWeapons/Zis-3_Bunker/Material/M_ZIS_3"
BOFORS = BP + "Turrets/EmbeddedTurrets/Bofors/Materials/M_Bofors"
# (material, mask, red steps back, keep red)
MATERIALS = [
    (ZIS, "Zis3", 1, 0), (S + "Zis_76MM/Materials/M_ZIS_3_Soviet", "Zis3", 1, 0), (V + "Zis3/M_SovTWVet_Zis3_D5", "Zis3_Vet", 0, 1),
    (BOFORS, "Bofors", 0, 0), (V + "Bofors/M_SovTWVet_Bofors_D5", "Bofors_Vet", 0, 1),
    (S + "120Mortar/Material/M_Rus120MM_Mortar", "Mortar120", 0, 0),
    (S + "120Mortar/Material/M_Rus120MM_Mortar_Soviet", "Mortar120", 1, 0),
    (V + "Mortar120/M_SovTWVet_Mortar120_D5", "Mortar120_Vet", 0, 1),
    (S + "MaximMG/Mesh/M_Maxim", "Maxim", 0, 0), (S + "MaximMG/Mesh/M_Maxim_Soviet", "Maxim", 1, 0),
    (V + "Maxim/M_SovTWVet_Maxim_D5", "Maxim_Vet", 0, 1),
    (S + "SovietHowitzer/Materials/M_SovietHowitzer", "M1938_Body", 0, 0),
    (S + "SovietHowitzer/Materials/M_SovietHowitzer_Soviet", "M1938_Body", 1, 0),
    (S + "SovietHowitzer/Materials/M_SovietHowitzer_Wheel_Soviet", None, 1, 0),
    (V + "M1938_Body/M_SovTWVet_M1938_Body_D5", "M1938_Body_Vet", 0, 1)]
# instances that move from M_MasterPainter1 to the copy: (instance, mask, keep red)
B4_PARTS = {"Gun": "B4_Gun", "Body": None, "Wheels": "B4_Wheels", "Trails": "B4_Trails", "Trailer": None}
REPARENT = [(S + "53K_45MM/Materials/MI_53K", "K53", 0), (S + "BS3_100MM/Materials/MI_BS3", "BS3", 0),
            (S + "ML20_152MM/Materials/MI_ML20_Gun", "ML20", 0), (S + "ML20_152MM/Materials/MI_ML20_Atlas", "ML20Pit", 0),
            (V + "K53/MI_SovTWVet_K53_D5", "K53_Vet", 1), (V + "BS3/MI_SovTWVet_BS3_D5", "BS3_Vet", 1),
            (V + "ML20/MI_SovTWVet_ML20_D5", "ML20_Vet", 1)] + \
           [(B4 + p, m, 0) for p, m in B4_PARTS.items()] + \
           [(V + "B4_%s/MI_SovTWVet_B4_%s_D5" % (p, p), m + "_Vet" if p in ("Gun", "Trails") else m, 1) for p, m in B4_PARTS.items()]
# children of those: Forge versions (red steps back) and burnt wrecks (no team paint)
FORGE = [S + "53K_45MM/Materials/MI_53K_Soviet"] + [B4 + p + "_Soviet" for p in B4_PARTS]
BURNT = [S + "53K_45MM/Materials/MI_53K_Burnt", S + "BS3_100MM/Materials/MI_BS3_Burnt",
         S + "ML20_152MM/Materials/MI_ML20_Gun_Burnt", S + "ML20_152MM/Materials/MI_ML20_Atlas_Burnt"] + \
        [B4 + p + "_Burnt" for p in B4_PARTS]
HLSL = """// No team colour (alpha 0) or a switched-off material: the texture passes through untouched. Uniform per draw.
[branch] if (TeamWeight <= 0.0 || Enabled <= 0.0)
{
    return Base.rgb;
}
float W = saturate(TeamWeight) * saturate(Enabled);
float Hi = max(max(Base.r, Base.g), max(Base.b, 0.01));
float Red = (Base.r - max(Base.g, Base.b)) / Hi;
// The Forge camo's red becomes the camo's own charcoal, so only the team colour stands out.
float Back = smoothstep(0.40, 0.58, Red) * smoothstep(0.010, 0.025, Base.r) * RedStepsBack * W;
float3 Col = lerp(Base.rgb, float3(0.96, 0.98, 1.03) * Hi * 0.42, Back);
// Red stars and badges of the veteran paint stay on top of the band.
float Keep = 1.0 - smoothstep(0.66, 0.76, Red) * smoothstep(0.10, 0.20, Base.r) * KeepRed;
// Worn paint: the texture's own light and dirt, a trace of grey, grime and sand (more of those turns blue into violet
// in the maps' warm sun).
float Light = clamp(pow(max(dot(Base.rgb, float3(0.2126, 0.7152, 0.0722)), 0.0), 0.4545) / 0.62, 0.45, 1.12);
float3 Paint = lerp(Team.rgb, dot(Team.rgb, float3(0.2126, 0.7152, 0.0722)).xxx, 0.08) * 0.62 * lerp(1.0, Light, 0.70);
Paint = lerp(Paint, float3(0.060, 0.046, 0.032), 0.10);
Paint = lerp(Paint, float3(0.300, 0.210, 0.125), Mask.b * 0.6);
Col = lerp(Col, float3(0.022, 0.021, 0.020), Mask.g * 0.92 * Keep * W);
return lerp(Col, Paint, saturate(Mask.r * Strength) * Keep * W);
"""
R = {"log": [], "saved": {}, "errors": []}
log = lambda m: (R["log"].append(m), unreal.log("GUNBAND " + m))


def exprs(outer, cls):
    return [e for e in unreal.ObjectIterator(cls) if e.get_outer() == outer]


def save(a):
    f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + a.get_path_name().split(".")[0][6:] + ".uasset"
    t = os.path.getmtime(f) if os.path.exists(f) else 0
    ok = EAL.save_loaded_asset(a, only_if_is_dirty=False) and os.path.getmtime(f) > t
    R["saved"][a.get_name()] = ok
    if not ok:
        R["errors"].append("not saved: " + a.get_path_name())


def must(ok, what):
    if not ok:
        raise RuntimeError("failed: " + what)


def param(outer, cls, name, value, x, y, fn):
    e = next((e for e in exprs(outer, cls) if str(e.get_editor_property("parameter_name")) == name), None)
    e = e or (MEL.create_material_expression_in_function if fn else MEL.create_material_expression)(outer, cls, x, y)
    for k, v in (("parameter_name", name), ("group", "TeamColor")):
        e.set_editor_property(k, v)
    if value is not None:
        e.set_editor_property("default_value", value)
    return e


def build_function():
    if not EAL.does_asset_exist(FF + FN):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(FN, FF[:-1], unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    f = unreal.load_asset(FF + FN)
    f.set_editor_property("description", "Berlin band on the Soviet field guns: a baked mask painted in the owner's team "
                          "colour (custom primitive data 4-7). Alpha 0 = the unchanged texture. See Docs/Rendering/TeamColorShaders.md.")
    mk = lambda c, x, y: MEL.create_material_expression_in_function(f, c, x, y)
    ins = {}
    for i, (n, t, d) in enumerate((("BaseColor", "VECTOR3", (.3, .3, .2, 1)), ("Mask", "VECTOR3", (0, 0, 0, 0)), ("Enabled", "SCALAR", (1, 0, 0, 0)),
                                   ("RedStepsBack", "SCALAR", (0, 0, 0, 0)), ("KeepRed", "SCALAR", (0, 0, 0, 0)))):
        e = next((e for e in exprs(f, unreal.MaterialExpressionFunctionInput) if str(e.get_editor_property("input_name")) == n), None) \
            or mk(unreal.MaterialExpressionFunctionInput, -900, i * 130)
        v = unreal.Vector4f(); v.import_text("(X=%s,Y=%s,Z=%s,W=%s)" % d)
        for k, x in (("input_name", n), ("input_type", getattr(unreal.FunctionInputType, "FUNCTION_INPUT_" + t)), ("sort_priority", i),
                     ("preview_value", v), ("use_preview_value_as_default", True)):
            e.set_editor_property(k, x)
        ins["Base" if n == "BaseColor" else n] = e
    team = param(f, unreal.MaterialExpressionVectorParameter, "TeamColor", unreal.LinearColor(0, 0, 0, 0), -900, 700, True)
    team.set_editor_property("use_custom_primitive_data", True); team.set_editor_property("primitive_data_index", 4)
    ins["Strength"] = param(f, unreal.MaterialExpressionScalarParameter, "TC_BandStrength", 1.0, -900, 900, True)
    c = next(iter(exprs(f, unreal.MaterialExpressionCustom)), None) or mk(unreal.MaterialExpressionCustom, -400, 300)
    names = ["Base", "Mask", "Enabled", "RedStepsBack", "KeepRed", "Strength", "Team", "TeamWeight"]
    arr = []
    for n in names:
        ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); arr.append(ci)
    for k, v in (("description", "TeamColor_GunBand"), ("code", HLSL), ("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("inputs", arr)):
        c.set_editor_property(k, v)
    o = next(iter(exprs(f, unreal.MaterialExpressionFunctionOutput)), None) or mk(unreal.MaterialExpressionFunctionOutput, 0, 300)
    o.set_editor_property("output_name", "Result")
    for n, e in ins.items():
        must(MEL.connect_material_expressions(e, "", c, n), "function input " + n)
    must(MEL.connect_material_expressions(team, "", c, "Team") and MEL.connect_material_expressions(team, "A", c, "TeamWeight")
         and MEL.connect_material_expressions(c, "", o, ""), "function team/output")
    MEL.update_material_function(f); save(f)
    return f


def import_mask(name):
    if name is None:
        return unreal.load_asset(FF + "T_TeamMask_None")
    t = unreal.AssetImportTask(); t.filename = MASKS + "T_GunBand_%s.png" % name; t.destination_path = OUT
    t.automated = True; t.replace_existing = True; t.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    a = unreal.load_asset(OUT + "/T_GunBand_" + name)
    for k, v in (("srgb", False), ("compression_settings", unreal.TextureCompressionSettings.TC_MASKS), ("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)):
        a.set_editor_property(k, v)
    save(a)
    return a


def splice(path, mask, back, keep):
    m = unreal.load_asset(path); f = unreal.load_asset(FF + FN); P = unreal.MaterialProperty.MP_BASE_COLOR
    call = next((e for e in exprs(m, unreal.MaterialExpressionMaterialFunctionCall) if e.get_editor_property("material_function") == f), None)
    src = MEL.get_material_property_input_node(m, P); out = MEL.get_material_property_input_node_output_name(m, P)
    must(src is not None, "Base Color input of " + path)
    x = src.get_editor_property("material_expression_editor_x") + 360; y = src.get_editor_property("material_expression_editor_y")
    fresh = call is None
    if fresh:
        call = MEL.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, x, y); call.set_material_function(f)
    tex = param(m, unreal.MaterialExpressionTextureSampleParameter2D, "GunBandMask", None, x - 340, y + 300, False)
    tex.set_editor_property("texture", mask); tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    must(MEL.connect_material_expressions(tex, "RGB", call, "Mask"), path + " mask")
    for i, (n, pin, v) in enumerate((("TC_GunBand", "Enabled", 1.0), ("TC_RedStepsBack", "RedStepsBack", float(back)), ("TC_KeepRed", "KeepRed", float(keep)))):
        e = param(m, unreal.MaterialExpressionScalarParameter, n, v, x - 340, y + 560 + i * 90, False)
        must(MEL.connect_material_expressions(e, "", call, pin), path + " " + pin)
    if fresh:
        must(MEL.connect_material_expressions(src, out, call, "BaseColor") and MEL.connect_material_property(call, "Result", P), path + " base")
    MEL.recompile_material(m); save(m)
    log("%s: %s mask=%s back=%s keep=%s" % ("spliced after %s.%s" % (src.get_class().get_name(), out) if fresh else "updated", m.get_name(), mask.get_name(), back, keep))
    return m


def values(mi):
    g = lambda names, get: {str(n): str(get(mi, n)) for n in names(mi)}
    d = {}
    for names, get in ((MEL.get_scalar_parameter_names, MEL.get_material_instance_scalar_parameter_value),
                       (MEL.get_vector_parameter_names, MEL.get_material_instance_vector_parameter_value),
                       (MEL.get_static_switch_parameter_names, MEL.get_material_instance_static_switch_parameter_value)):
        d.update({str(n): (v.export_text() if hasattr(v, "export_text") else v) for n in names(mi) for v in [get(mi, n)]})
    for n in MEL.get_texture_parameter_names(mi):
        t = MEL.get_material_instance_texture_parameter_value(mi, n); d[str(n)] = t.get_path_name() if t else None
    return {k: v for k, v in d.items() if k not in ("TeamColor", "GunBandMask", "TC_GunBand", "TC_RedStepsBack", "TC_KeepRed", "TC_BandStrength")}


def set_scalar(path, name, value):
    mi = unreal.load_asset(path); MEL.set_material_instance_scalar_parameter_value(mi, name, value); MEL.update_material_instance(mi)
    must(abs(MEL.get_material_instance_scalar_parameter_value(mi, name) - value) < 1e-4, path + " " + name); save(mi)


try:
    if ARGS.get("only") != "vets":
        build_function()
    if ARGS.get("only") != "function":
        if ARGS.get("only") == "vets":
            MATERIALS, REPARENT, FORGE, BURNT = [m for m in MATERIALS if m[3]], [r for r in REPARENT if r[2]], [], []
        T = {n: import_mask(n) for n in {None} | {m for _, m, *_ in MATERIALS} | {m for _, m, _ in REPARENT}}
        for path, mask, back, keep in MATERIALS:
            splice(path, T[mask], back, keep)
        family = {p: unreal.load_asset(p) for p in [r[0] for r in REPARENT] + FORGE + BURNT}
        before = {p: values(m) for p, m in family.items()}
        if not EAL.does_asset_exist(COPY):
            must(EAL.duplicate_asset(MASTER, COPY) is not None, "copy of the master")
        master = unreal.load_asset(COPY) if ARGS.get("only") == "vets" else splice(COPY, T[None], 0, 0)
        for path, mask, keep in REPARENT:
            mi = family[path]; MEL.set_material_instance_parent(mi, master)
            MEL.set_material_instance_texture_parameter_value(mi, "GunBandMask", T[mask])
            MEL.set_material_instance_scalar_parameter_value(mi, "TC_KeepRed", float(keep)); MEL.update_material_instance(mi)
            must(MEL.get_material_instance_texture_parameter_value(mi, "GunBandMask") == T[mask], path + " mask"); save(mi)
        for p in FORGE:
            set_scalar(p, "TC_RedStepsBack", 1.0)
        for p in BURNT:
            set_scalar(p, "TC_GunBand", 0.0)
        bad = [p for p, m in family.items() if values(m) != before[p]]
        log("%d instances moved or updated, other parameters unchanged on %d" % (len(family), len(family) - len(bad)))
        for p in bad:
            now = values(family[p]); R["errors"].append(p + " changed: %s" % {k: (before[p].get(k), now.get(k)) for k in set(now) | set(before[p]) if now.get(k) != before[p].get(k)})
except Exception:
    R["errors"].append(traceback.format_exc())
json.dump(R, open(ARGS["report"], "w"), indent=1)
