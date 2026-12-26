"""Builds the content of the Purple Death that is not modelled: cover textures, the ground tile and three materials.
Headless (run_assets.sh). Can be run again; it only writes in HOME below and never touches Materials/Organisms."""
import json, os, traceback
import unreal

HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
SRC = "D:/UE5Projects/RTS_Survival/Saved/Paris/death/tex/"
REPORT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death/assets_report.json"
ONLY = [s for s in os.environ.get("PD_ONLY", "textures,tile,materials").split(",") if s]
A, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
E = unreal
out = {"errors": [], "saved": []}


def save(path):
    ok = A.save_asset(path, only_if_is_dirty=False)
    out["saved" if ok else "errors"].append(path)


def texture(name, srgb, compression):
    task = E.AssetImportTask()
    for k, v in dict(filename=SRC + name + ".png", destination_path=HOME + "/Textures", destination_name=name,
                     automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task])
    t = E.load_asset(HOME + "/Textures/" + name)
    t.set_editor_property("srgb", srgb)
    t.set_editor_property("compression_settings", compression)
    save(HOME + "/Textures/" + name)


def tile():
    """16 m square, 0.5 m quads, corner at the origin; the material lifts it onto the ground."""
    name, side, quads = "SM_PD_GroundTile", 1600.0, 32
    path = HOME + "/Meshes/" + name
    mesh = E.load_asset(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Meshes", E.StaticMesh, None)
    d = mesh.create_static_mesh_description()
    group = d.create_polygon_group()
    d.set_polygon_group_material_slot_name(group, "Cover")
    verts = {}
    for y in range(quads + 1):
        for x in range(quads + 1):
            v = d.create_vertex()
            d.set_vertex_position(v, E.Vector(x * side / quads, y * side / quads, 0))
            verts[x, y] = v

    def corner(x, y):
        i = d.create_vertex_instance(verts[x, y])
        d.set_vertex_instance_uv(i, E.Vector2D(x / quads, y / quads), 0)
        return i
    for y in range(quads):
        for x in range(quads):
            # Alternating diagonals, or ridges show a comb.
            q = [(x, y), (x, y + 1), (x + 1, y + 1), (x + 1, y)]
            t = [(0, 1, 2), (0, 2, 3)] if (x + y) % 2 else [(0, 1, 3), (1, 2, 3)]
            for tri in t:
                d.create_triangle(group, [corner(*q[k]) for k in tri])
    mesh.set_editor_property("static_materials", [E.StaticMaterial(material_interface=None, material_slot_name="Cover")])
    mesh.build_from_static_mesh_descriptions([d], False)
    mesh.set_editor_property("positive_bounds_extension", E.Vector(20, 20, 350))
    mesh.set_editor_property("negative_bounds_extension", E.Vector(20, 20, 350))
    out["tile"] = [mesh.get_num_triangles(0), str(mesh.get_bounding_box().max), str(mesh.get_bounding_box().min)]
    save(path)


FIELD = """
struct FPurpleDeathField
{
	Texture2D Tex; float4 Grid; float T;
	float4 Cell(int2 C) { return Tex.Load(int3(clamp(C, int2(0, 0), int2(Grid.zw) - 1), 0)) * 65535.0; }
	// Grows in 2.5 s; a hole snaps shut to nothing in 0.35 s; dry cover sinks in 1.8 s.
	float Cover(float4 P)
	{
		float A = P.x * 0.1, L = P.y * 0.1;
		bool bLeaves = P.y < 65534.5;
		if (P.x < 65534.5 && A <= T)
		{
			float G = saturate((T - A) / 2.5);
			return (bLeaves && L > A) ? G * (1 - saturate((T - L) / 1.8)) : G;
		}
		return (bLeaves && L <= T) ? 1 - saturate((T - L) / 0.35) : 0;
	}
	float Dry(float4 P)
	{
		bool bDries = P.x < 65534.5 && P.y < 65534.5 && P.y > P.x;
		return bDries ? saturate((T - P.y * 0.1 + 3.5) / 3.5) : 0;
	}
};
FPurpleDeathField F; F.Tex = Field; F.Grid = Grid; F.T = Time;
"""
SURFACE = FIELD + """
float3 Z = 0; float Edge0 = 0; float2 Extra = 0;
for (int S = 0; S < 3; ++S)
{
	float2 XY = Pos.xy + (S == 1 ? float2(45, 0) : S == 2 ? float2(0, 45) : float2(0, 0));
	float2 G = XY / 200.0 - Grid.xy - 0.5;
	int2 I = int2(floor(G)); float2 R = G - I; R = R * R * (3 - 2 * R);
	float C = 0, H = 0, K = 0, D = 0, Ph = 0, W2 = 0;
	for (int N = 0; N < 4; ++N)
	{
		int2 O = int2(N & 1, N >> 1);
		float4 P = F.Cell(I + O);
		float W = (O.x ? R.x : 1 - R.x) * (O.y ? R.y : 1 - R.y) + 0.0001;
		float Cv = F.Cover(P);
		bool bKnown = fmod(P.w, 2.0) > 0.5;
		C += W * Cv; H += bKnown ? W * (P.z - 32768.0) : 0; K += bKnown ? W : 0;
		if (P.x < 65534.5) { D += W * F.Dry(P); Ph += W * P.x * 0.1; W2 += W; }
	}
	H = K > 0.001 ? H / K : Pos.z;
	float4 Pk = Pack.SampleLevel(PackSampler, XY / 640.0, 3);
	float4 Big = Pack.SampleLevel(PackSampler, XY.yx / 2300.0 + 0.37, 4);
	float Edge = C + (Big.x + Pk.x - 0.85) * 0.75 * saturate(C * 4);
	float M = smoothstep(0.22, 0.62, Edge);
	float Lip = 4 * M * (1 - M);
	Z[S] = H - 32 + M * (38 + Pk.x * 30 + Big.x * 26) * (1 - 0.55 * D) + Lip * 6;
	if (S == 0) { Edge0 = Edge; Extra = W2 > 0.001 ? float2(D, Ph) / W2 : 0; }
}
Extra0 = Extra;
return float4(Z.x, (Z.x - Z.y) / 45.0, (Z.x - Z.z) / 45.0, Edge0);
"""


class Graph:
    def __init__(self, name, props):
        path = HOME + "/Materials/" + name
        self.m = E.load_asset(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Materials", E.Material, E.MaterialFactoryNew())
        self.path, self.y = path, 0
        # One call skips nodes, and a leftover parameter of the same name keeps its old value.
        before = MEL.get_num_material_expressions(self.m)
        for _ in range(50):
            MEL.delete_all_material_expressions(self.m)
            if MEL.get_num_material_expressions(self.m) == 0:
                break
        else:
            out["errors"].append("%s: %d old nodes stay" % (path, MEL.get_num_material_expressions(self.m)))
        self.old = before
        for k, v in props.items():
            self.m.set_editor_property(k, v)

    def node(self, cls, x=0, **props):
        n = MEL.create_material_expression(self.m, cls, x, self.y)
        self.y += 90
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def wire(self, a, pin_a, b, pin_b):
        if not MEL.connect_material_expressions(a, pin_a, b, pin_b):
            out["errors"].append("%s: %s.%s -> %s.%s" % (self.path, a.get_name(), pin_a, b.get_name(), pin_b))

    def custom(self, code, kind, inputs, x=0, outputs=(), text=""):
        n = self.node(E.MaterialExpressionCustom, x, code=code, output_type=kind, description=text)
        pins = []
        for name, _, _ in inputs:
            p = E.CustomInput(); p.set_editor_property("input_name", name); pins.append(p)
        n.set_editor_property("inputs", pins)
        extra = []
        for name, k in outputs:
            o = E.CustomOutput(); o.set_editor_property("output_name", name); o.set_editor_property("output_type", k); extra.append(o)
        if extra:
            n.set_editor_property("additional_outputs", extra)
        for name, src, pin in inputs:
            self.wire(src, pin, n, name)
        return n

    def prop(self, n, pin, p):
        if not MEL.connect_material_property(n, pin, p):
            out["errors"].append("%s: property %s" % (self.path, p))

    def finish(self):
        MEL.layout_material_expressions(self.m)
        MEL.recompile_material(self.m)
        stats = MEL.get_statistics(self.m)
        out[self.m.get_name()] = [stats.num_vertex_shader_instructions, stats.num_pixel_shader_instructions, stats.num_samplers]
        out[self.m.get_name() + "_nodes"] = [self.old, MEL.get_num_material_expressions(self.m)]
        save(self.path)


F1, F2, F3, F4 = (E.CustomMaterialOutputType.CMOT_FLOAT1, E.CustomMaterialOutputType.CMOT_FLOAT2,
                  E.CustomMaterialOutputType.CMOT_FLOAT3, E.CustomMaterialOutputType.CMOT_FLOAT4)
MP = E.MaterialProperty
LINEAR = E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
MASKS = E.MaterialSamplerType.SAMPLERTYPE_MASKS


def common(g):
    """The field, its grid and the growth's own time."""
    pack = E.load_asset(HOME + "/Textures/T_PD_Cover_Pack")
    default = E.load_asset(HOME + "/Textures/T_PD_Field_Default")
    field = g.node(E.MaterialExpressionTextureObjectParameter, -1400, parameter_name="Field", texture=default, sampler_type=LINEAR)
    bounds = g.node(E.MaterialExpressionVectorParameter, -1400, parameter_name="FieldMin", default_value=E.LinearColor(0, 0, 4, 4))
    # The first output of a vector parameter is only its RGB.
    grid = g.node(E.MaterialExpressionAppendVector, -1200)
    g.wire(bounds, "", grid, "A")
    g.wire(bounds, "A", grid, "B")
    offset = g.node(E.MaterialExpressionScalarParameter, -1400, parameter_name="TimeOffset", default_value=0.0)
    clock = g.node(E.MaterialExpressionTime, -1400)
    add = g.node(E.MaterialExpressionAdd, -1200)
    g.wire(clock, "", add, "A"); g.wire(offset, "", add, "B")
    packed = g.node(E.MaterialExpressionTextureObject, -1400, texture=pack, sampler_type=MASKS)
    return field, grid, add, packed


def world(g, before_offset):
    w = g.node(E.MaterialExpressionWorldPosition, -1400)
    w.set_editor_property("world_position_shader_offset",
                          E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS if before_offset else E.WorldPositionIncludedOffsets.WPT_DEFAULT)
    small = g.node(E.MaterialExpressionTruncateLWC, -1200)
    g.wire(w, "", small, "")
    return small


def connect_offset(g, node, pin):
    # The Python API has no entry for this property; the project's own editor library does.
    if not E.NomadicDeployEditorLibrary.connect_world_position_offset(node, pin):
        out["errors"].append(g.path + ": world position offset")


SKIN = """
// Plum-black skin, darker in the folds; thick vessels are a little redder. Dry cover turns to grey-brown ash.
float Vessel = Pk.y, Fold = Pk.w;
float3 Alive = lerp(float3(0.017, 0.0075, 0.021), float3(0.040, 0.010, 0.036), Vessel * 0.8) * lerp(0.45, 1.35, Fold);
// Large patches: calm smooth skin here, a knot of vessels there.
float Knot = smoothstep(0.30, 0.70, Big.x);
Alive *= lerp(0.65, 1.35, Knot) * Lift;
float3 Ash = lerp(float3(0.036, 0.030, 0.031), float3(0.060, 0.050, 0.048), Pk.x) * lerp(0.5, 1.2, Fold);
Rough = lerp(lerp(RoughDull, RoughWet, Pk.z), 0.93, Dry);
Spec = lerp(SpecAlive, 0.08, Dry);
// A slow beat that runs outward with the growth, seen in the thick vessels only.
float Beat = pow(0.5 + 0.5 * sin(6.2831853 * (Time / 2.4 - Phase / 13.0)), 5);
Glow = float3(0.17, 0.016, 0.21) * pow(saturate(Vessel * 1.15 - 0.2), 3) * (0.05 + Beat) * GlowStrength * lerp(0.15, 1.3, Knot) * (1 - Dry);
// In the shade of ruins the skin would be a black hole; a trace of its own light keeps the relief and the plum there.
Glow += Alive * ShadeLift * (1 - Dry);
return lerp(Alive, Ash, Dry);
"""


def skin(g, pk, big, dry, dry_pin, phase, phase_pin, time, rough=(0.75, 0.55), lift=1.8):
    glow = g.node(E.MaterialExpressionScalarParameter, -500, parameter_name="GlowStrength", default_value=0.22)
    dull = g.node(E.MaterialExpressionScalarParameter, -500, parameter_name="RoughDull", default_value=rough[0])
    wet = g.node(E.MaterialExpressionScalarParameter, -500, parameter_name="RoughWet", default_value=rough[1])
    bright = g.node(E.MaterialExpressionScalarParameter, -500, parameter_name="Lift", default_value=lift)
    spec = g.node(E.MaterialExpressionScalarParameter, -500, parameter_name="SpecAlive", default_value=0.12)
    shade = g.node(E.MaterialExpressionScalarParameter, -500, parameter_name="ShadeLift", default_value=0.30)
    s = g.custom(SKIN, F3, [("Pk", pk, "RGBA"), ("Big", big, "RGBA"), ("Dry", dry, dry_pin), ("Phase", phase, phase_pin),
                            ("Time", time, ""), ("GlowStrength", glow, ""), ("RoughDull", dull, ""), ("RoughWet", wet, ""), ("Lift", bright, ""), ("SpecAlive", spec, ""), ("ShadeLift", shade, "")], -200,
                 [("Rough", F1), ("Spec", F1), ("Glow", F3)], "Skin")
    g.prop(s, "return", MP.MP_BASE_COLOR)
    g.prop(s, "Rough", MP.MP_ROUGHNESS); g.prop(s, "Spec", MP.MP_SPECULAR); g.prop(s, "Glow", MP.MP_EMISSIVE_COLOR)


def samples(g, pos, size=640.0):
    pack, normal = (E.load_asset(HOME + "/Textures/" + n) for n in ("T_PD_Cover_Pack", "T_PD_Cover_N"))
    uv = g.custom("return (Pos.xy + Pos.z * float2(0.7, 0.4)) / %.1f;" % size if size < 640 else "return Pos.xy / 640.0;", F2, [("Pos", pos, "")], -900, text="Detail UV")
    uv2 = g.custom("return Pos.yx / 2300.0 + 0.37;", F2, [("Pos", pos, "")], -900, text="Large UV")
    nodes = []
    for tex, at, kind in ((pack, uv, MASKS), (pack, uv2, MASKS), (normal, uv, E.MaterialSamplerType.SAMPLERTYPE_NORMAL)):
        n = g.node(E.MaterialExpressionTextureSample, -700, texture=tex, sampler_type=kind,
                   sampler_source=E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        g.wire(at, "return", n, "UVs") if False else g.wire(at, "", n, "UVs")
        nodes.append(n)
    return nodes


def ground():
    g = Graph("M_PD_Ground", dict(blend_mode=E.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.33, two_sided=False,
                                  used_with_instanced_static_meshes=True, tangent_space_normal=False))
    field, grid, time, packed = common(g)
    pos = world(g, True)
    s = g.custom(SURFACE, F4, [("Field", field, ""), ("Grid", grid, ""), ("Time", time, ""), ("Pack", packed, ""), ("Pos", pos, "")],
                 -900, [("Extra0", F2)], "Surface")
    off = g.custom("return float3(0, 0, S.x - Pos.z);", F3, [("S", s, "return"), ("Pos", pos, "")], -600, text="Offset")
    connect_offset(g, off, "")
    a, b = g.node(E.MaterialExpressionVertexInterpolator, -600), g.node(E.MaterialExpressionVertexInterpolator, -600)
    g.wire(s, "return", a, ""); g.wire(s, "Extra0", b, "")
    drawn = world(g, False)
    pk, big, normal = samples(g, drawn)
    dry = g.node(E.MaterialExpressionComponentMask, -450, r=True, g=False, b=False, a=False)
    phase = g.node(E.MaterialExpressionComponentMask, -450, r=False, g=True, b=False, a=False)
    g.wire(b, "", dry, ""); g.wire(b, "", phase, "")
    skin(g, pk, big, dry, "", phase, "", time)
    n = g.custom("return normalize(float3(S.yz + Nt.xy * lerp(0.35, 0.80, smoothstep(0.30, 0.70, Big.x)), 1.0));", F3, [("S", a, ""), ("Nt", normal, "RGB"), ("Big", big, "RGBA")], -200, text="Normal")
    g.prop(n, "", MP.MP_NORMAL)
    # The vessels reach further out than the skin between them, so the edge is ragged at every scale.
    mask = g.custom("return S.w + (Pk.x - 0.5) * 0.45 + Pk.y * 0.10;", F1, [("S", a, ""), ("Pk", pk, "RGBA")], -200, text="Edge")
    g.prop(mask, "", MP.MP_OPACITY_MASK)
    ao = g.custom("return lerp(0.45, 1.0, Pk.w);", F1, [("Pk", pk, "RGBA")], -200, text="Folds")
    g.prop(ao, "", MP.MP_AMBIENT_OCCLUSION)
    g.finish()


def detail():
    """Organisms that stand in the cover: each scales with the cover of its own cell."""
    g = Graph("M_PD_Detail", dict(blend_mode=E.BlendMode.BLEND_OPAQUE, used_with_instanced_static_meshes=True, two_sided=False))
    field, grid, time, _ = common(g)
    cx = g.node(E.MaterialExpressionPerInstanceCustomData, -1200, data_index=0)
    cy = g.node(E.MaterialExpressionPerInstanceCustomData, -1200, data_index=1)
    zero = g.node(E.MaterialExpressionConstant3Vector, -1400)
    pivot = g.node(E.MaterialExpressionTransformPosition, -1200,
                   transform_source_type=E.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
                   transform_type=E.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    g.wire(zero, "", pivot, "")
    flat = g.node(E.MaterialExpressionTruncateLWC, -1000); g.wire(pivot, "", flat, "")
    pos = world(g, True)
    c = g.custom(FIELD + """
float4 P = F.Cell(int2(round(float2(X, Y) - Grid.xy)));
Info = float2(F.Dry(P), P.x < 65534.5 ? P.x * 0.1 : 0);
float C = smoothstep(0.35, 1.0, F.Cover(P));
return (Pivot - Pos) * (1 - C) - float3(0, 0, 25 * (1 - C));
""", F3, [("Field", field, ""), ("Grid", grid, ""), ("Time", time, ""), ("X", cx, ""), ("Y", cy, ""), ("Pivot", flat, ""), ("Pos", pos, "")],
                 -800, [("Info", F2)], "Grows with its cell")
    connect_offset(g, c, "return")
    b = g.node(E.MaterialExpressionVertexInterpolator, -600); g.wire(c, "Info", b, "")
    drawn = world(g, False)
    # Small pieces: the pattern of the cover is too large to show on them, and they catch less light than the ground.
    pk, big, normal = samples(g, drawn, 170.0)
    g.prop(normal, "RGB", MP.MP_NORMAL)
    dry = g.node(E.MaterialExpressionComponentMask, -450, r=True, g=False, b=False, a=False)
    phase = g.node(E.MaterialExpressionComponentMask, -450, r=False, g=True, b=False, a=False)
    g.wire(b, "", dry, ""); g.wire(b, "", phase, "")
    skin(g, pk, big, dry, "", phase, "", time, (0.5, 0.32), 1.8)
    g.finish()


def placeholder():
    g = Graph("M_PD_Placeholder", dict(blend_mode=E.BlendMode.BLEND_OPAQUE, used_with_spline_meshes=True))
    dry = g.node(E.MaterialExpressionScalarParameter, -900, parameter_name="Wither", default_value=0.0)
    zero = g.node(E.MaterialExpressionConstant, -900, r=0.0)
    clock = g.node(E.MaterialExpressionTime, -900)
    pk, big, _n = samples(g, world(g, False))
    skin(g, pk, big, dry, "", zero, "", clock)
    g.finish()


try:
    if "textures" in ONLY:
        CT = E.TextureCompressionSettings
        texture("T_PD_Cover_Pack", False, CT.TC_MASKS)
        texture("T_PD_Cover_N", False, CT.TC_NORMALMAP)
        texture("T_PD_Field_Default", False, CT.TC_VECTOR_DISPLACEMENTMAP)
    if "tile" in ONLY:
        tile()
    if "materials" in ONLY:
        placeholder(); ground(); detail()
except Exception:
    out["errors"].append(traceback.format_exc())
json.dump(out, open(REPORT, "w"), indent=1)
unreal.log("PDASSETS " + json.dumps(out))
