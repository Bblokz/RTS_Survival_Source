"""Guards chevron team colour on the Soviet tanks, trucks and turrets (owner's pick 2026-12-23, "E2"). Headless, through
run_ue.py; safe to run again.
  --do=function   MF_TeamColor_GuardsChevron (TeamColor folder): paints the chevron from the mesh position, in the owner's
                  colour (custom primitive data 4-7), at the place in custom primitive data 24-35. Alpha 0 or no place
                  (guns, tracks, wrecks) = the texture bit for bit. The camo itself is never changed.
  --do=materials  puts the function before Base Color of the parent materials in BASES and of the parents of the veteran
                  camos (DA_VeterancyCamo). First copies each file to Saved/SovietVehicleTeamColor/backup.
  --do=trial      the same on copies in memory, nothing is saved: shows link errors and shader costs.
  --do=data       writes placements.json to DA_TeamChevron, which the C++ (FTeamChevronPlacements) reads.
Mesh slots, instances, Blueprints and DA_VeterancyCamo stay as they are, because no material changes its path.
See Docs/Rendering/TeamColorShaders.md, "Soviet vehicles"."""
import json, os, re, shutil, sys, traceback
import unreal
ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"
FF = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/TeamColor/"
FN, DATA = "MF_TeamColor_GuardsChevron", "DA_TeamChevron"
VET = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
# parents that are no vehicle paint: glow, glass, crystals, exhausts, tracks, wheels, emblems, crew, shared props, German Opel
NO_PAINT = (r"Radixite|Opel|MM_|Track_Master|DirectorEmblem|Exhaust|Scavenger|M_IS2$|CupolaDShK|SovietFieldKit|Fasteners")
FIRST = 24
HLSL = """// No team colour or no place for a chevron on this mesh: the texture passes through untouched. Uniform per draw.
// Box.w (float 35) is above 0 on every placed mesh; the other floats can hold shell holes on walls and wrecks.
[branch] if (TeamWeight <= 0.0 || Box.w <= 0.0 || (Hull.w <= 0.0 && Turret.z <= 0.0))
{
    return Base.rgb;
}
struct FChevron
{
    float Hash(float3 P)
    {
        P = frac(P * 0.1031);
        P += dot(P, P.zyx + 31.32);
        return frac((P.x + P.y) * P.z);
    }
    // smooth value noise, -1 to 1
    float Noise(float3 P)
    {
        float3 I = floor(P);
        float3 F = frac(P);
        F = F * F * (3.0 - 2.0 * F);
        float A = lerp(lerp(Hash(I), Hash(I + float3(1, 0, 0)), F.x), lerp(Hash(I + float3(0, 1, 0)), Hash(I + float3(1, 1, 0)), F.x), F.y);
        float B = lerp(lerp(Hash(I + float3(0, 0, 1)), Hash(I + float3(1, 0, 1)), F.x), lerp(Hash(I + float3(0, 1, 1)), Hash(I + float3(1, 1, 1)), F.x), F.y);
        return lerp(A, B, F.z) * 2.0 - 1.0;
    }
    // F = cm behind the leading edge. x = arm plus the thin line that follows it, y = dark outline
    float2 Arm(float F, float Width, float Gap, float Thin, float Aa)
    {
        float D = min(F, Width - F);
        float G = F - Width - Gap;
        float Paint = max(saturate(D / Aa + 0.5), saturate(min(G, Thin - G) / Aa + 0.5) * saturate(Thin / Aa));
        return float2(Paint, saturate((D + 4.0) / Aa + 0.5));
    }
};
FChevron C;
float3 Up = normalize(Normal);
float Across = abs(Pos.y - Hull.z);
float Edge = 1.3 * C.Noise(Pos * 0.06) + 0.8 * C.Noise(Pos * 0.31);
float Aa = clamp(fwidth(Pos.x) + fwidth(Across), 1.2, 12.0);
// Hull and turret or cab in one mesh: the box decides which rule a place follows.
bool HasBox = Box.y > Box.x;
bool InBox = HasBox && Pos.x > Box.x && Pos.x < Box.y && Pos.z > Box.z && abs(Pos.y) < Box.w;
float2 Chevron = 0.0;
if (Hull.w > 0.0 && !InBox)
{
    float Lead = Edge - 0.85 * Across - Pos.x;
    Chevron = max(C.Arm(Hull.x + Lead, Hull.w, 4.0, 2.0, Aa), C.Arm(Hull.y + Lead, Hull.w, 4.0, 2.0, Aa))
        * smoothstep(0.35, 0.50, Up.z) * smoothstep(Turret.x - 2.0, Turret.x + 2.0, Pos.z);
}
if (Turret.z > 0.0 && (InBox || !HasBox))
{
    // on the walls the arms run on down, raked back; the rear wall stays clean
    float Rake = 0.55 * max(Turret.w - Pos.z, 0.0) * (1.0 - smoothstep(0.70, 0.80, Up.z));
    float2 OnTurret = C.Arm(Turret.y + Edge - Across - Pos.x - Rake, Turret.z, 4.5, 2.5, Aa) * step(-0.8, Up.x);
    Chevron = max(Chevron, OnTurret);
}
[branch] if (Chevron.y <= 0.0 && Chevron.x <= 0.0)
{
    return Base.rgb;
}
// Worn paint: the light and dirt of the texture stay, dust, and chips that show the camo below.
float Fine = C.Noise(Pos * 0.9);
float Zone = C.Noise(Pos * 0.03);
float Chips = 0.55 * C.Noise(Pos * 0.13) + 0.45 * Fine + 0.35 * Zone;
float Kept = 1.0 - smoothstep(0.52, 0.60, Chips);
float Light = clamp(pow(max(dot(Base.rgb, float3(0.2126, 0.7152, 0.0722)), 0.0), 0.4545) / 0.62, 0.45, 1.12);
float Grime = lerp(1.0, Light, Shade) * (1.0 - 0.22 * smoothstep(-0.2, 0.6, Zone + 0.3 * Fine));
float3 Dye = lerp(pow(max(Team.rgb, 0.0), 0.4545), float3(0.40, 0.37, 0.31), 0.20) * Tint * Grime;
Dye = lerp(Dye, float3(0.43, 0.37, 0.27), 0.12 * smoothstep(0.0, 0.7, C.Noise(Pos * 0.035 + 7.0)));
Dye = pow(Dye, 2.2);
float W = saturate(TeamWeight);
float3 Col = lerp(Base.rgb, float3(0.011, 0.010, 0.009), Chevron.y * 0.90 * lerp(0.6, 1.0, Kept) * W);
return lerp(Col, Dye, Chevron.x * 0.94 * Kept * W);
"""
R = {"log": [], "saved": {}, "errors": []}
log = lambda m: (R["log"].append(m), unreal.log("CHEVRON " + m))


def must(ok, what):
    if not ok:
        raise RuntimeError("failed: " + what)


def file_of(a):
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + a.get_path_name().split(".")[0][6:] + ".uasset"


def save(a):
    f = file_of(a); t = os.path.getmtime(f) if os.path.exists(f) else 0
    ok = EAL.save_loaded_asset(a, only_if_is_dirty=False) and os.path.getmtime(f) > t
    R["saved"][a.get_name()] = ok
    if not ok:
        R["errors"].append("not saved: " + a.get_path_name())


def exprs(outer, cls):
    return [e for e in unreal.ObjectIterator(cls) if e.get_outer() == outer]


def build_function():
    if not EAL.does_asset_exist(FF + FN):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(FN, FF[:-1], unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    f = unreal.load_asset(FF + FN)
    f.set_editor_property("description", "Guards chevron on the Soviet vehicles in the owner's team colour (custom primitive data 4-7), "
                          "at the place in 24-35 (DA_TeamChevron). No colour or no place = the unchanged texture. See Docs/Rendering/TeamColorShaders.md.")
    mk = lambda c, x, y: MEL.create_material_expression_in_function(f, c, x, y)
    ln = lambda a, p, b, t: must(MEL.connect_material_expressions(a, p, b, t), "link %s -> %s" % (a.get_name(), t))
    one = lambda c, x, y: next(iter(exprs(f, c)), None) or mk(c, x, y)
    base = one(unreal.MaterialExpressionFunctionInput, -900, 0)
    v = unreal.Vector4f(); v.import_text("(X=0.3,Y=0.3,Z=0.2,W=1)")
    for k, x in (("input_name", "BaseColor"), ("input_type", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3), ("preview_value", v), ("use_preview_value_as_default", True)):
        base.set_editor_property(k, x)
    c = one(unreal.MaterialExpressionCustom, -300, 200)
    names = ["Base", "Pos", "Normal", "Team", "TeamWeight", "Hull", "Turret", "Box", "Tint", "Shade"]
    arr = []
    for n in names:
        ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); arr.append(ci)
    for k, x in (("description", "TeamColor_GuardsChevron"), ("code", HLSL), ("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("inputs", arr)):
        c.set_editor_property(k, x)
    ln(base, "", c, "Base")
    # position and normal before skinning, so the chevron turns with a skeletal turret
    carry = exprs(f, unreal.MaterialExpressionVertexInterpolator)
    while len(carry) < 2:
        carry.append(mk(unreal.MaterialExpressionVertexInterpolator, -900, 150 + 130 * len(carry)))
    for i, (cls, pin) in enumerate(((unreal.MaterialExpressionPreSkinnedPosition, "Pos"), (unreal.MaterialExpressionPreSkinnedNormal, "Normal"))):
        ln(one(cls, -1200, 150 + 130 * i), "", carry[i], ""); ln(carry[i], "", c, pin)
    have = {str(e.get_editor_property("parameter_name")): e for e in exprs(f, unreal.MaterialExpressionVectorParameter) + exprs(f, unreal.MaterialExpressionScalarParameter)}
    for i, (n, index, pin) in enumerate((("TeamColor", 4, "Team"), ("TC_ChevronHull", FIRST, "Hull"), ("TC_ChevronTurret", FIRST + 4, "Turret"), ("TC_ChevronBox", FIRST + 8, "Box"))):
        e = have.get(n) or mk(unreal.MaterialExpressionVectorParameter, -900, 450 + 200 * i)
        for k, x in (("parameter_name", n), ("group", "TeamColor"), ("default_value", unreal.LinearColor(0, 0, 0, 0)), ("use_custom_primitive_data", True), ("primitive_data_index", index)):
            e.set_editor_property(k, x)
        if n == "TeamColor":
            ln(e, "", c, pin); ln(e, "A", c, "TeamWeight"); continue
        # the colour pin gives three numbers, the place needs four
        four = next((a for a in exprs(f, unreal.MaterialExpressionAppendVector) if str(a.get_editor_property("desc")) == n), None) or mk(unreal.MaterialExpressionAppendVector, -600, 450 + 200 * i)
        four.set_editor_property("desc", n); ln(e, "", four, "A"); ln(e, "A", four, "B"); ln(four, "", c, pin)
    for i, (n, x, pin) in enumerate((("TC_ChevronTint", .63, "Tint"), ("TC_ChevronShade", .45, "Shade"))):
        e = have.get(n) or mk(unreal.MaterialExpressionScalarParameter, -900, 1300 + 120 * i)
        for k, y in (("parameter_name", n), ("group", "TeamColor"), ("default_value", x)):
            e.set_editor_property(k, y)
        ln(e, "", c, pin)
    o = one(unreal.MaterialExpressionFunctionOutput, 100, 200); o.set_editor_property("output_name", "Result"); ln(c, "", o, "")
    MEL.update_material_function(f); save(f); log("function built")


def base_of(m):
    while isinstance(m, unreal.MaterialInstance):
        m = m.get_editor_property("parent")
    return m


def parents():
    mats = {k for s in ("mesh", "mesh2") for k in json.load(open(W + s + "/survey.json"))["materials"]}
    found = {}
    for p in sorted(mats):
        b = base_of(unreal.load_asset(p))
        if not re.search(NO_PAINT, b.get_name()):
            found[b.get_path_name()] = b
    n = len(found); vets = 0
    da = unreal.load_asset(VET)
    for s in da.get_editor_property("M_Swaps"):
        camo = s.get_editor_property("camo_material")
        if not camo or camo.get_path_name() not in mats or base_of(camo).get_path_name() not in found:
            continue
        for m in [s.get_editor_property("plain_veterancy_material")] + list(s.get_editor_property("marked_material_per_mesh").values()):
            if m:
                vets += 1; b = base_of(m); found[b.get_path_name()] = b
    log("%d parents, plus %d more only used by the %d veteran camos" % (n, len(found) - n, vets))
    return found


def splice(m, trial=False):
    f = unreal.load_asset(FF + FN); P = unreal.MaterialProperty.MP_BASE_COLOR
    if any(e.get_editor_property("material_function") == f for e in exprs(m, unreal.MaterialExpressionMaterialFunctionCall)):
        log("already there: " + m.get_name()); return
    # Where the material stamps stars and flags on the paint, the chevron goes under them; else right before Base Color.
    stamp = next((e for e in exprs(m, unreal.MaterialExpressionMaterialFunctionCall)
                  if e.get_editor_property("material_function") and e.get_editor_property("material_function").get_name() == "MF_Apply4xSquareStamp"), None)
    pin = None
    if stamp:
        feeds = [(str(n), e) for n, e in zip(MEL.get_material_expression_input_names(stamp), MEL.get_inputs_for_material_expression(m, stamp))
                 if isinstance(e, unreal.MaterialExpressionTextureSampleParameter2D)]
        must(len(feeds) == 1, "one texture into the stamps of %s: %s" % (m.get_name(), feeds)); pin, src = feeds[0]; out = "RGB"
    else:
        src = MEL.get_material_property_input_node(m, P); out = MEL.get_material_property_input_node_output_name(m, P)
    must(src is not None, "Base Color input of " + m.get_path_name())
    b = W + "backup/" + m.get_name() + ".uasset"; os.makedirs(W + "backup", exist_ok=True)
    if not trial and not os.path.exists(b):
        shutil.copy2(file_of(m), b)
    call = MEL.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, src.get_editor_property("material_expression_editor_x") + 300,
                                          src.get_editor_property("material_expression_editor_y") - 160)
    call.set_material_function(f)
    must(MEL.connect_material_expressions(src, out, call, "BaseColor") and (MEL.connect_material_expressions(call, "Result", stamp, pin) if stamp else MEL.connect_material_property(call, "Result", P)), "links in " + m.get_path_name())
    MEL.recompile_material(m)
    if not trial:
        save(m)
    log("%s: after %s.%s%s" % (m.get_name(), src.get_class().get_name()[18:], out, ", under the stamps (%s)" % pin if stamp else ""))


def write_data():
    p = json.load(open(W + "placements.json"))
    if not EAL.does_asset_exist(FF + DATA):
        fac = unreal.DataAssetFactory(); fac.set_editor_property("data_asset_class", unreal.TeamChevronData)
        must(unreal.AssetToolsHelpers.get_asset_tools().create_asset(DATA, FF[:-1], None, fac) is not None, "data asset")
    da = unreal.load_asset(FF + DATA); rows = {}
    snake = lambda s: re.sub(r"(?<!^)(?=[A-Z])", "_", s).lower()
    for mesh, v in p.items():
        a = unreal.load_asset(mesh); must(a is not None, mesh); r = unreal.TeamChevronPlacement()
        for k, x in v.items():
            r.set_editor_property(snake(k), x)
        rows[a] = r
    da.set_editor_property("M_PlacementPerMesh", rows)
    must(len(da.get_editor_property("M_PlacementPerMesh")) == len(p), "row count"); save(da); log("%d meshes in %s" % (len(p), DATA))


try:
    todo = ARGS.get("do", "").split(",")
    if "function" in todo: build_function()
    if "trial" in todo:
        for p, b in parents().items():
            c = EAL.duplicate_asset(p.split(".")[0], "/Game/__ChevronTrial/" + b.get_name())
            before = MEL.get_statistics(c); splice(c, True); after = MEL.get_statistics(c)
            log("   %s pixel %d -> %d, vertex %d -> %d, interpolators %s -> %s" % (b.get_name(), before.num_pixel_shader_instructions, after.num_pixel_shader_instructions,
                before.num_vertex_shader_instructions, after.num_vertex_shader_instructions, before.num_uv_scalars, after.num_uv_scalars))
    if "materials" in todo:
        for b in parents().values(): splice(b)
    if "list" in todo: R["log"] += sorted(parents())
    if "data" in todo: write_data()
except Exception:
    R["errors"].append(traceback.format_exc())
json.dump(R, open(ARGS["report"], "w"), indent=1)
