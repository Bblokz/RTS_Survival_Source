"""Round 7: M_VEL_DTH_Cover, the skin of the Purple Death on Ger_Velbert: full over all ground that hurts, harmless fingers and islands past it, paler ridges.
A copy of M_PD_Ground (only read) with other shader text. The edge formula comes out of VelbertDeathCoverShape.h, the same one the tests use. Worn by UVelbertDeathCover.
Headless: sh run_assets.sh <this file> cover. DTH_LIVE=1 only in the installation window: writes to Materials and switches the live tuning on."""
import os
import re
import sys
import traceback

import unreal as u

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death"]
import live_guard  # noqa: E402

FROM = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/M_PD_Ground"
LIVE = os.environ.get("DTH_LIVE") == "1"
DEATH = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death"
HOME = DEATH + ("/Materials" if LIVE else "/Trial7")
NAME = "M_VEL_DTH_Cover"
SHAPE = "D:/UE5Projects/RTS_Survival/Source/RTS_Survival/Environment/Velbert/Death/VelbertDeathCoverShape.h"
if os.environ.get("DTH_SHAPE"):                                          # a formula on trial, before it goes into Source
    if LIVE:
        raise SystemExit("DTH_SHAPE only for a trial")
    SHAPE = os.environ["DTH_SHAPE"]
lib, eal, reg = u.MaterialEditingLibrary, u.EditorAssetLibrary, u.AssetRegistryHelpers.get_asset_registry()
say, fails = lambda t: u.log("VELDTH " + str(t)), []

SURFACE = """
@SHAPE@
struct FVelbertCover
{
	Texture2D Tex; float4 Grid; Texture2D Heights; float4 Min; Texture2D Noise; SamplerState NoiseSampler;
	float4 Cell(int2 C) { return Tex.Load(int3(clamp(C, int2(0, 0), int2(Grid.zw) - 1), 0)) * 65535.0; }
	bool Inside(int2 C) { return all(C >= 0) && all(C < int2(Grid.zw)); }
	// Height, and how far the edge likes to run there (plus 1, so 0 means nobody measured it).
	float2 Point(int2 P) { return Heights.Load(int3(clamp(P, int2(0, 0), int2(Min.ww) - 1), 0)).rg; }
	float2 Ground(float2 XY)
	{
		float2 G = (XY - Min.xy) / Min.z; int2 I = int2(floor(G)); float2 R = G - I;
		return lerp(lerp(Point(I), Point(I + int2(1, 0)), R.x), lerp(Point(I + int2(0, 1)), Point(I + int2(1, 1)), R.x), R.y);
	}
};
FVelbertCover V; V.Tex = Field; V.Grid = Grid; V.Heights = GroundHeights; V.Min = GroundMin; V.Noise = FringeNoise; V.NoiseSampler = FringeNoiseSampler;
float3 Z = 0; float3 Edges = 0; float2 Extra = 0; float2 Ground[3]; int S;
// This point and two beside it for the slope. The cells are read once for all three, the noise is only read.
float2 At[3] = { Pos.xy, Pos.xy + float2(45, 0), Pos.xy + float2(0, 45) };
FVelbertCoverShape Shape[3]; float Most[3];
for (S = 0; S < 3; ++S)
{
	Ground[S] = V.Ground(At[S]);
	// The noise is laid round the site and drawn out outwards: long claws that hang together, no loose patches (they looked like stickers).
	float2 Way = At[S] - Nest.xy; float Turn = atan2(Way.y, Way.x) / 6.2831853; float Far = length(Way) * 0.2;
	float Wide = FringeNoise.SampleLevel(FringeNoiseSampler, float2(Turn * 7.0, Far / 1600.0) + Nest.z * 0.1, 1).r;
	float Close = FringeNoise.SampleLevel(FringeNoiseSampler, float2(Turn * 16.0, Far / 700.0) + 0.37, 2).r;
	Shape[S].LookAt(Wide * 0.65 + Close * 0.35, 0, Ground[S].y > 0.5 ? Ground[S].y - 1.0 : 0.5);
	Most[S] = Nest.w - 30.0 - 280.0 * (1.0 - Close);      // a torn limit, not a circle; the outermost ground belongs to the roots
}
int2 Own = int2(floor(Pos.xy / 200.0)) - int2(Grid.xy);
float D = 0, Ph = 0, Sum = 0; bool bHurts = false;
for (int N = 0; N < 25; ++N)
{
	int2 C = Own + int2(N % 5, N / 5) - 2;
	if (!V.Inside(C)) { continue; }
	float4 P = V.Cell(C);
	float Arrival = P.x * 0.1, Leave = P.y * 0.1;
	float Cv = Shape[0].CellCover(Arrival, Leave, Time);
	if (Cv <= 0) { continue; }
	float2 Middle = (float2(C) + Grid.xy + 0.5) * 200.0;
	float Near = 0;
	for (S = 0; S < 3; ++S)
	{
		float Away = length(max(abs(At[S] - Middle) - 200.0, 0));
		Edges[S] = max(Edges[S], Shape[S].Shown(Cv, Away, length(At[S] - Nest.xy), Most[S]));
		if (S == 0) { Near = Away; }
	}
	bHurts = bHurts || Near <= 0;
	if (Arrival < 6553.0)
	{
		float W = saturate(1.0 - Near / 400.0); W = W * W * W * W + 0.0001;
		bool bDries = Leave < 6553.0 && Leave > Arrival;
		D += W * (bDries ? saturate((Time - Leave + 3.5) / 3.5) : 0); Ph += W * Arrival; Sum += W;
	}
}
D = Sum > 0 ? D / Sum : 0; Ph = Sum > 0 ? Ph / Sum : 0; Extra = float2(D, Ph);
// 0 on all ground that hurts (its border lies on points of the mesh), so the ragged edge never cuts into it.
Harmless = bHurts ? 0 : 1;
// The burst: the skin sweeps out over the collar in a third of a second instead of being there at once.
float Burst = 100.0 + max(Time - OpenTime, 0) / 0.33 * 900.0;
for (S = 0; S < 3; ++S)
{
	Edges[S] *= saturate((Burst - length(At[S] - Nest.xy)) / 150.0);
	float4 Pk = Pack.SampleLevel(PackSampler, At[S] / 640.0, 3);
	float4 Big = Pack.SampleLevel(PackSampler, At[S].yx / 2300.0 + 0.37, 4);
	// Thin at the tips, full height over everything that hurts, and never under the ground there.
	float Body = smoothstep(0.25, 1.0, Edges[S]);
	Z[S] = Ground[S].x + 2.0 + Body * (10.0 + Pk.x * 30.0 + Big.x * 26.0) * (1.0 - 0.55 * D);
}
float Edge0 = Edges.x;
Extra0 = Extra;
return float4(Z.x, (Z.x - Z.y) / 45.0, (Z.x - Z.z) / 45.0, Edge0);
"""
# Frays the harmless edge only; the thick vessels reach out furthest.
EDGE = "return S.w - Harmless * saturate(1.0 - Pk.x - 0.25 * Pk.y) * 0.12;"
RIDGE = """// Paler plum on the crests of the thick vessels: by moonlight the relief reads from the player's height.
Alive += float3(0.075, 0.040, 0.082) * RidgeLight * smoothstep(0.45, 0.95, Vessel) * smoothstep(0.35, 0.85, Fold);
float3 Ash = """


def nodes(m):
    return [e for e in u.ObjectIterator(u.MaterialExpressionCustom) if e.get_outer() == m or (e.get_outer() and e.get_outer().get_outer() == m)]


def param(m, kind, name, value, y, **props):
    e = lib.create_material_expression(m, kind, -2000, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("group", "Velbert edge")
    if value is not None:
        e.set_editor_property("default_value", value)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def whole(m, name, y):
    """All four channels of a vector parameter: its first output is only RGB."""
    v, a = param(m, u.MaterialExpressionVectorParameter, name, u.LinearColor(0, 0, 0, 0), y), lib.create_material_expression(m, u.MaterialExpressionAppendVector, -1750, y)
    if not (lib.connect_material_expressions(v, "", a, "A") and lib.connect_material_expressions(v, "A", a, "B")):
        fails.append("append " + name)
    return a


def add_inputs(node, wires):
    """New pins behind the old ones; the old wires have to survive the change of the list."""
    pins = list(node.get_editor_property("inputs"))
    for name, _ in wires:
        p = u.CustomInput()
        p.set_editor_property("input_name", name)
        pins.append(p)
    node.set_editor_property("inputs", pins)
    for name, e in wires:
        if not lib.connect_material_expressions(e, "", node, name):
            fails.append("wire " + name)
    say("%s pins %s" % (node.get_editor_property("description"), [str(p.get_editor_property("input_name")) for p in node.get_editor_property("inputs")]))


def bake():
    """T_VEL_DTH_Fringe, made by dth_fringe.py."""
    folder, name = DEATH + "/Textures" if LIVE else HOME, "T_VEL_DTH_Fringe"
    live_guard.ask(folder + "/" + name)
    task = u.AssetImportTask()
    for k, v in dict(filename="V:/RR_Velbert/death/textures/%s.png" % name, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = u.load_asset(folder + "/" + name)
    for k, v in dict(srgb=False, compression_settings=u.TextureCompressionSettings.TC_MASKS, lod_group=u.TextureGroup.TEXTUREGROUP_WORLD, never_stream=True).items():
        t.set_editor_property(k, v)
    if not eal.save_asset(folder + "/" + name, False):
        fails.append("save " + name)
    return t


def build():
    path = HOME + "/" + NAME
    live_guard.ask(path)
    if LIVE:
        live_guard.ask(DEATH + "/DA_VEL_PurpleDeath")
    if eal.does_asset_exist(path):
        eal.delete_asset(path)                                          # mine, made by this script
    if not eal.duplicate_asset(FROM, path):
        raise RuntimeError("copy")
    m = u.load_asset(path)
    custom = {str(c.get_editor_property("description")): c for c in nodes(m)}
    say("nodes %s" % sorted(custom))
    text = open(SHAPE, encoding="utf-8").read()
    shape = re.sub(r"(?<=\d)f\b", "", text.split("// SHADER BEGIN")[1].split("// SHADER END")[0])
    surface, edge, skin = custom["Surface"], custom["Edge"], custom["Skin"]
    surface.set_editor_property("code", SURFACE.replace("@SHAPE@", shape))
    heights = param(m, u.MaterialExpressionTextureObjectParameter, "GroundHeights", None, 0, texture=u.load_asset(FROM.rsplit("/", 2)[0] + "/Textures/T_PD_Field_Default"),
                    sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    noise = param(m, u.MaterialExpressionTextureObjectParameter, "FringeNoise", None, -200, texture=bake(), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    add_inputs(surface, [("FringeNoise", noise), ("GroundHeights", heights), ("GroundMin", whole(m, "GroundMin", 200)), ("Nest", whole(m, "Nest", 400)),
                         ("OpenTime", param(m, u.MaterialExpressionScalarParameter, "OpenTime", 0.0, 600))])
    flag = u.CustomOutput()
    flag.set_editor_property("output_name", "Harmless")
    flag.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT1)
    surface.set_editor_property("additional_outputs", list(surface.get_editor_property("additional_outputs")) + [flag])
    across = lib.create_material_expression(m, u.MaterialExpressionVertexInterpolator, -600, 600)
    if not lib.connect_material_expressions(surface, "Harmless", across, ""):
        fails.append("Harmless")
    edge.set_editor_property("code", EDGE)
    add_inputs(edge, [("Harmless", across)])
    code = skin.get_editor_property("code")
    if code.count("float3 Ash = ") != 1:
        fails.append("skin text changed")
    skin.set_editor_property("code", code.replace("float3 Ash = ", RIDGE))
    add_inputs(skin, [("RidgeLight", param(m, u.MaterialExpressionScalarParameter, "RidgeLight", 0.3, 800))])
    lib.recompile_material(m)
    counts = {}
    for what, x in (("mine", m), ("before", u.load_asset(FROM))):
        s = lib.get_statistics(x)
        say("%s: instructions vertex %d pixel %d samplers %d" % (what, s.num_vertex_shader_instructions, s.num_pixel_shader_instructions, s.num_samplers))
        counts[what] = s.num_pixel_shader_instructions
    if counts["mine"] <= 0 < counts["before"]:                       # without a graphics card both are 0: then only the game's log tells
        fails.append("does not compile")
    say("scalars %s vectors %s textures %s" % tuple([str(n) for n in f(m)] for f in (lib.get_scalar_parameter_names, lib.get_vector_parameter_names, lib.get_texture_parameter_names)))
    if not eal.save_asset(path, False):
        fails.append("save")
    return path


def tune(path):
    source = DEATH + "/DA_VEL_PurpleDeath"                            # by its full path: a trial folder may hold another one of this name
    target = source
    if not LIVE:
        target = HOME + "/DA_VEL_PurpleDeath_R7"
        if eal.does_asset_exist(target):
            eal.delete_asset(target)
        eal.duplicate_asset(source, target)
    da = u.load_asset(target)
    da.set_editor_property("cover_material", u.load_asset(path))
    if not eal.save_asset(target, False):
        fails.append("save " + target)
    say("tuning %s wears %s" % (target, da.get_editor_property("cover_material").get_path_name()))


for part in ("VeinFan_A", "VeinFan_B", "Tendril", "RootCord", "RootCord_B"):
    mesh = u.load_asset("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_" + part)
    box = mesh.get_bounding_box()
    say("%s from %s to %s tris %s" % (part, [round(q) for q in (box.min.x, box.min.y, box.min.z)], [round(q) for q in (box.max.x, box.max.y, box.max.z)],
                                      [mesh.get_num_triangles(n) for n in range(mesh.get_num_lods())]))
try:
    made = build()
    if not fails:
        tune(made)
except Exception:
    fails.append(traceback.format_exc())
say("COVER DONE fails=%d %s" % (len(fails), fails))
