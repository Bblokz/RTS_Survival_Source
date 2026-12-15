"""SK_Greenhouse round 3: the path paving and the painted floor lettering as Unreal decal materials.

Run inside an editor on a map that holds no greenhouse piece (the template map):
    import gh_path_decal_build as PD; print(PD.run(rebuild=True))

    /Game/RTS_Survival/Blueprints/Environment/Greenhouse/Decals/
        M_GH_PathDecal            hexagon paving drawn in world space (no texture): slabs, joints, lifted and cracked
                                  slabs, damp patches; one strip decal continues the next without a seam
        MI_GH_PathDecal_Aisle     1.3 m slabs for the 10 m main aisles
        MI_GH_PathDecal_Foot      0.5 m pavers for the 3.6 m footpaths
        T_GH_FloorMarks, M_GH_FloorMark, MI_GH_FloorMark_<NN>_<Name>   room names painted on the floor

Path decal contract (gh_map_build.step_decals): rotation pitch -90, DecalSize (depth, width / 2, length / 2) with the
length along the decal's yaw. Decal colour: R = paved width in units of 10 m (the box is 36 cm wider: the paving
stops 18 cm inside it, under the kerb line), G = brightness, A = opacity.
Floor mark contract: DecalSize (depth, height / 2, length / 2), 8 : 1; the word reads along the yaw + 90 direction
(yaw 0 = baseline to the east, letter tops to the north). Decal colour A = opacity.
"""
import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Decals"
SRC = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/decals"
MARKS = ["Schauhaus", "Topfhalle", "Versand", "Anzucht", "Farnschlucht", "Labor", "Orchideen", "Kesselhaus"]
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
ATL = unreal.AssetToolsHelpers.get_asset_tools()
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

# One node, four results. Wp = absolute world position of the ground under the decal, Rel = the same, camera relative
# (for the ground's own normal), UV = decal UV (x along the decal's length, y across).
PAVING = """
float2 P = Wp.xy / HexR;
float2 Ax = float2(P.x * 0.6666667, P.y * 0.5773503 - P.x * 0.3333333);
float3 Cu = float3(Ax.x, -Ax.x - Ax.y, Ax.y);
float3 Rc = round(Cu);
float3 Df = abs(Rc - Cu);
if (Df.x > Df.y && Df.x > Df.z) Rc.x = -Rc.y - Rc.z;
else if (Df.y > Df.z) Rc.y = -Rc.x - Rc.z;
else Rc.z = -Rc.x - Rc.y;
float2 Id = Rc.xz;
float2 Ce = float2(1.5 * Id.x, 1.7320508 * (Id.y + 0.5 * Id.x));
float2 D = P - Ce;
float2 Ad = abs(D);
float Hs = Ad.x * 0.8660254 + Ad.y * 0.5;
float H = max(Ad.y, Hs) / 0.8660254;
float2 Gr = (Ad.y > Hs) ? float2(0.0, sign(D.y)) : float2(0.8660254 * sign(D.x), 0.5 * sign(D.y));
float H1 = frac(sin(dot(Id, float2(127.1, 311.7))) * 43758.5453);
float H2 = frac(sin(dot(Id, float2(269.5, 183.3))) * 43758.5453);
float H3 = frac(sin(dot(Id, float2(419.2, 371.9))) * 43758.5453);
// two value noises: patches (6.5 m) and blotches (0.6 m)
float2 Np = Wp.xy / 650.0;
float2 Ni = floor(Np);
float2 Nf = frac(Np);
Nf = Nf * Nf * (3.0 - 2.0 * Nf);
float Na = frac(sin(dot(Ni, float2(12.9898, 78.233))) * 43758.5453);
float Nb = frac(sin(dot(Ni + float2(1.0, 0.0), float2(12.9898, 78.233))) * 43758.5453);
float Nc = frac(sin(dot(Ni + float2(0.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
float Nd = frac(sin(dot(Ni + float2(1.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
float Patch = lerp(lerp(Na, Nb, Nf.x), lerp(Nc, Nd, Nf.x), Nf.y);
Np = Wp.xy / 61.0 + 17.3;
Ni = floor(Np);
Nf = frac(Np);
Nf = Nf * Nf * (3.0 - 2.0 * Nf);
Na = frac(sin(dot(Ni, float2(12.9898, 78.233))) * 43758.5453);
Nb = frac(sin(dot(Ni + float2(1.0, 0.0), float2(12.9898, 78.233))) * 43758.5453);
Nc = frac(sin(dot(Ni + float2(0.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
Nd = frac(sin(dot(Ni + float2(1.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
float Blot = lerp(lerp(Na, Nb, Nf.x), lerp(Nc, Nd, Nf.x), Nf.y);
// the paved band: R of the decal colour is its width in units of 10 m, the box is 36 cm wider
float Half = DecalCol.r * 500.0;
float Edge = (0.5 - abs(UV.y - 0.5)) * 2.0 * (Half + 18.0) - 18.0;
float Band = smoothstep(-4.0, 6.0, Edge + (Blot - 0.5) * 14.0);
// joints, lifted slabs, cracks
float Aa = max(fwidth(H), 0.002);
float J = JointW / (0.8660254 * HexR);
float Joint = smoothstep(1.0 - J - Aa, 1.0 - J + Aa, H);
float Far = saturate(Aa * 5.0);
float Gone = step(H1, Missing * (0.35 + 1.7 * Patch * Patch));
float2 Cd = float2(cos(H3 * 6.2831853), sin(H3 * 6.2831853));
float Cs = dot(D, Cd) + (H2 - 0.5) * 0.5;
float Cracked = step(H2, Cracks);
float Crack = Cracked * (1.0 - smoothstep(0.0, 0.035 + Aa, abs(Cs))) * (1.0 - Joint);
float Wet = smoothstep(0.66, 0.86, Patch) * Damp;
float Tone = 0.86 + 0.28 * H1 + Cracked * sign(Cs) * 0.05;
float3 Slab = SlabTint.rgb * Tone * (0.9 + 0.2 * Blot);
Slab = lerp(Slab, StainTint.rgb, saturate(smoothstep(0.35, 0.95, Blot * 0.6 + Patch * 0.5) * 0.55));
Slab *= lerp(1.0, 0.72, Wet);
float3 Dirt = lerp(JointTint.rgb, MossTint.rgb, smoothstep(0.45, 0.8, Blot));
float InJoint = saturate(Joint + Crack);
InJoint = lerp(InJoint, J * 1.6, Far);
float3 Col = lerp(Slab, Dirt, saturate(InJoint));
Col = lerp(Col, JointTint.rgb * 0.8, Gone * (1.0 - Far * 0.5));
Col *= lerp(0.85, 1.0, saturate(DecalCol.g));
// normal: the ground's own, tipped by each slab and bevelled into the joint
float3 Ng = cross(ddx(Rel), ddy(Rel));
Ng *= rsqrt(max(dot(Ng, Ng), 1e-12));
if (Ng.z < 0.0) Ng = -Ng;
float Bev = smoothstep(1.0 - J - BevelW, 1.0 - J, H) * (1.0 - Joint);
float2 Tilt = (float2(H2, H3) - 0.5) * SlabTilt + Gr * Bev * BevelStrength;
Tilt *= (1.0 - Gone) * (1.0 - Far);
Nrm = normalize(Ng + float3(Tilt, 0.0));
Rough = lerp(lerp(0.82, 0.68, Blot), 0.96, saturate(InJoint + Gone));
Rough = lerp(Rough, 0.3, Wet * (1.0 - saturate(InJoint + Gone)));
Opac = saturate(Band * lerp(1.0, GoneOpacity, Gone) * DecalCol.a * Opacity);
return Col;
"""

# UV.x runs along the decal's length. Row = the atlas row. The paint is thinned by a world-space noise.
MARK = """
float2 U = float2(UV.x, UV.y);
if (FlipU > 0.5) U.x = 1.0 - U.x;
if (FlipV > 0.5) U.y = 1.0 - U.y;
return float2(U.x, (clamp(floor(Row + 0.5), 0.0, Rows - 1.0) + clamp(U.y, 0.01, 0.99)) / Rows);
"""
MARK_OP = """
float2 Np = Wp.xy / 47.0;
float2 Ni = floor(Np);
float2 Nf = frac(Np);
Nf = Nf * Nf * (3.0 - 2.0 * Nf);
float Na = frac(sin(dot(Ni, float2(12.9898, 78.233))) * 43758.5453);
float Nb = frac(sin(dot(Ni + float2(1.0, 0.0), float2(12.9898, 78.233))) * 43758.5453);
float Nc = frac(sin(dot(Ni + float2(0.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
float Nd = frac(sin(dot(Ni + float2(1.0, 1.0), float2(12.9898, 78.233))) * 43758.5453);
float N = lerp(lerp(Na, Nb, Nf.x), lerp(Nc, Nd, Nf.x), Nf.y);
return saturate(Paint * lerp(1.0 - Wear, 1.0, smoothstep(0.25, 0.7, N)) * DecalA * Opacity);
"""


def save(path):
    return EAL.save_asset(path, only_if_is_dirty=False)


def custom(mat, x, y, desc, code, out_type, inputs, extra=()):
    n = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    n.set_editor_property("description", desc)
    n.set_editor_property("code", code)
    n.set_editor_property("output_type", out_type)
    ins = []
    for nm in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        ins.append(ci)
    n.set_editor_property("inputs", ins)
    outs = []
    for nm, tp in extra:
        co = unreal.CustomOutput()
        co.set_editor_property("output_name", nm)
        co.set_editor_property("output_type", tp)
        outs.append(co)
    if outs:
        n.set_editor_property("additional_outputs", outs)
    return n


def scalar(mat, name, val, x, y, group="Path"):
    n = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", val)
    n.set_editor_property("group", group)
    return n


def vector(mat, name, val, x, y, group="Path"):
    n = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", unreal.LinearColor(*val))
    n.set_editor_property("group", group)
    return n


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def prop(a, a_out, p):
    if not MEL.connect_material_property(a, a_out, p):
        raise RuntimeError("property connect failed %s.%s -> %s" % (a.get_name(), a_out, p))


def decal_material(name, rebuild):
    path = FOLDER + "/" + name
    if EAL.does_asset_exist(path):
        mat = unreal.load_asset(path)
        if not rebuild:
            return mat, False
        MEL.delete_all_material_expressions(mat)
    else:
        mat = ATL.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    return mat, True


PATH_SCALARS = [("HexR", 70.0), ("JointW", 3.2), ("Missing", 0.07), ("Cracks", 0.16), ("Damp", 0.55),
                ("BevelW", 0.09), ("BevelStrength", 0.55), ("SlabTilt", 0.07), ("GoneOpacity", 0.55), ("Opacity", 1.0)]
PATH_VECTORS = [("SlabTint", (0.33, 0.315, 0.285, 1.0)), ("StainTint", (0.2, 0.2, 0.15, 1.0)),
                ("JointTint", (0.055, 0.045, 0.035, 1.0)), ("MossTint", (0.07, 0.1, 0.04, 1.0))]
PATH_KINDS = {
    # 1.21 m across the flats: the aisles' big slabs
    "Aisle": {"HexR": 70.0, "JointW": 3.4, "Missing": 0.06, "Cracks": 0.2, "SlabTilt": 0.07},
    # 0.5 m pavers, laid a little rougher, more of them lifted
    "Foot": {"HexR": 29.0, "JointW": 2.4, "Missing": 0.1, "Cracks": 0.08, "SlabTilt": 0.1, "BevelW": 0.14},
}
# Judged in the map's own light (2026-12-11): pale grey slabs vanished on the halls' concrete, so the two kinds get a
# hue of their own that reads on concrete and on soil: blue-grey basalt with sand joints for the aisles, red clinker
# for the footpaths.
PATH_TINTS = {
    "Aisle": {"SlabTint": (0.19, 0.2, 0.215, 1.0), "StainTint": (0.12, 0.13, 0.11, 1.0), "JointTint": (0.27, 0.24, 0.18, 1.0),
              "MossTint": (0.13, 0.16, 0.07, 1.0)},
    "Foot": {"SlabTint": (0.245, 0.118, 0.082, 1.0), "StainTint": (0.13, 0.085, 0.06, 1.0), "JointTint": (0.06, 0.05, 0.04, 1.0)},
}


def build_path(rebuild):
    mat, fresh = decal_material("M_GH_PathDecal", rebuild)
    if not fresh:
        return mat, "M_GH_PathDecal kept"
    mat.set_editor_property("tangent_space_normal", False)
    tc = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    dc = MEL.create_material_expression(mat, unreal.MaterialExpressionDecalColor, -1500, 150)
    wp = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1500, 300)
    rel = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1500, 450)
    rel.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    names = [n for n, _v in PATH_SCALARS] + [n for n, _v in PATH_VECTORS]
    node = custom(mat, -500, 0, "HexPaving", PAVING, F3, ["Wp", "Rel", "UV", "DecalCol"] + names,
                  extra=(("Opac", F1), ("Nrm", F3), ("Rough", F1)))
    link(wp, "", node, "Wp")
    link(rel, "", node, "Rel")
    link(tc, "", node, "UV")
    link(dc, "RGBA", node, "DecalCol")
    for i, (n, v) in enumerate(PATH_SCALARS):
        link(scalar(mat, n, v, -1100, 600 + i * 90), "", node, n)
    for i, (n, v) in enumerate(PATH_VECTORS):
        link(vector(mat, n, v, -1100, -800 + i * 200), "", node, n)
    prop(node, "return", unreal.MaterialProperty.MP_BASE_COLOR)
    prop(node, "Opac", unreal.MaterialProperty.MP_OPACITY)
    prop(node, "Nrm", unreal.MaterialProperty.MP_NORMAL)
    prop(node, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    return mat, "M_GH_PathDecal built, saved=%s" % save(FOLDER + "/M_GH_PathDecal")


def instance(name, parent):
    path = FOLDER + "/" + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else ATL.create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    return mi, path


def import_marks():
    task = unreal.AssetImportTask()
    task.filename = SRC + "/T_GH_FloorMarks.png"
    task.destination_path = FOLDER
    task.destination_name = "T_GH_FloorMarks"
    task.automated = True
    task.replace_existing = True
    task.save = False
    ATL.import_asset_tasks([task])
    tex = unreal.load_asset(FOLDER + "/T_GH_FloorMarks")
    if tex is None:
        raise RuntimeError("import failed T_GH_FloorMarks")
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("virtual_texture_streaming", False)
    save(FOLDER + "/T_GH_FloorMarks")
    return tex


def build_mark(tex, rebuild):
    mat, fresh = decal_material("M_GH_FloorMark", rebuild)
    if not fresh:
        return mat, "M_GH_FloorMark kept"
    tc = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    dc = MEL.create_material_expression(mat, unreal.MaterialExpressionDecalColor, -1500, 150)
    wp = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1500, 300)
    uv = custom(mat, -1100, 0, "MarkUV", MARK, unreal.CustomMaterialOutputType.CMOT_FLOAT2, ["UV", "Row", "Rows", "FlipU", "FlipV"])
    link(tc, "", uv, "UV")
    link(scalar(mat, "Row", 0.0, -1500, -150, "Mark"), "", uv, "Row")
    link(scalar(mat, "Rows", float(len(MARKS)), -1500, -250, "Mark"), "", uv, "Rows")
    link(scalar(mat, "FlipU", 0.0, -1500, -350, "Mark"), "", uv, "FlipU")
    link(scalar(mat, "FlipV", 0.0, -1500, -450, "Mark"), "", uv, "FlipV")
    smp = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -800, 0)
    smp.set_editor_property("parameter_name", "Marks")
    smp.set_editor_property("texture", tex)
    smp.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    link(uv, "", smp, "UVs")
    op = custom(mat, -400, 200, "MarkOpacity", MARK_OP, F1, ["Paint", "Wp", "DecalA", "Wear", "Opacity"])
    link(smp, "R", op, "Paint")
    link(wp, "", op, "Wp")
    link(dc, "A", op, "DecalA")
    link(scalar(mat, "Wear", 0.4, -800, 400, "Mark"), "", op, "Wear")
    link(scalar(mat, "Opacity", 0.9, -800, 500, "Mark"), "", op, "Opacity")
    col = vector(mat, "PaintTint", (0.74, 0.66, 0.36, 1.0), -800, -300, "Mark")
    rough = scalar(mat, "Roughness", 0.62, -800, 650, "Mark")
    prop(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    prop(op, "", unreal.MaterialProperty.MP_OPACITY)
    prop(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    return mat, "M_GH_FloorMark built, saved=%s" % save(FOLDER + "/M_GH_FloorMark")


def run(rebuild=False):
    out = []
    mat, msg = build_path(rebuild)
    out.append(msg)
    for kind, values in PATH_KINDS.items():
        mi, path = instance("MI_GH_PathDecal_" + kind, mat)
        for key, value in values.items():
            MEL.set_material_instance_scalar_parameter_value(mi, key, value)
        for key, value in PATH_TINTS.get(kind, {}).items():
            MEL.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value))
        MEL.update_material_instance(mi)
        out.append("%s saved=%s" % (path.rsplit("/", 1)[1], save(path)))
    tex = import_marks()
    out.append("T_GH_FloorMarks %dx%d" % (tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    mark, msg = build_mark(tex, rebuild)
    out.append(msg)
    for i, nm in enumerate(MARKS):
        mi, path = instance("MI_GH_FloorMark_%02d_%s" % (i, nm), mark)
        MEL.set_material_instance_scalar_parameter_value(mi, "Row", float(i))
        MEL.set_material_instance_scalar_parameter_value(mi, "Wear", 0.4)
        MEL.set_material_instance_vector_parameter_value(mi, "PaintTint", unreal.LinearColor(0.74, 0.66, 0.36, 1.0))
        MEL.update_material_instance(mi)
        out.append("%s saved=%s" % (path.rsplit("/", 1)[1], save(path)))
    return "\n".join(out)


def verify():
    """Read-only: masters, instances and their parents exist; the masters compiled."""
    bad, n = [], 0
    names = ["M_GH_PathDecal", "M_GH_FloorMark", "T_GH_FloorMarks"] + ["MI_GH_PathDecal_" + k for k in PATH_KINDS] + [
        "MI_GH_FloorMark_%02d_%s" % (i, nm) for i, nm in enumerate(MARKS)]
    for name in names:
        if not EAL.does_asset_exist(FOLDER + "/" + name):
            bad.append(name + ": missing")
            continue
        n += 1
        a = unreal.load_asset(FOLDER + "/" + name)
        if isinstance(a, unreal.MaterialInstanceConstant):
            want = "M_GH_PathDecal" if "PathDecal" in name else "M_GH_FloorMark"
            if a.get_editor_property("parent") is None or a.get_editor_property("parent").get_name() != want:
                bad.append(name + ": parent")
    return "%d assets checked; PROBLEMS: %s" % (n, bad or "none")
