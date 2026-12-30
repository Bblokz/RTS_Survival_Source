"""Builds the ground of Ger_Velbert: textures, eight layer infos, M_VEL_Landscape, M_VEL_Skirt and their instances.

    bash run_cmdlet.sh <this file> ground_material render         a commandlet, never with a map open

Eight layers, two textures each: D = colour (sRGB), M = normal x, normal y, height, roughness (linear). All in one Custom node: a layer that is
not painted at a pixel costs nothing ([branch], own gradients), so a pixel reads 2 to 3 of them. Height decides who shows at a border.
On top: large tone and hue drift by noise, the brook's wet stones, damp hollows. Then the RVT output (banks and props take the ground's colour from it) and the project's tank trails.
VELBERT_MATERIAL=textures imports new pictures only, =instances sets the numbers only.
"""
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
import ls_graph as G  # noqa: E402
from ls_graph import C, N, S, V  # noqa: E402

FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain"
TEX, DATA = FOLDER + "/Textures", FOLDER + "/Data"
SOURCE = "V:/RR_Velbert/terrain/texsrc/"
NOISE = "/Game/RTS_Survival/Textures/Noise/T_RTSNoise_MacroVariation"
TRAILS = G.FUNCTION_DIR + "/MF_RTS_LS_TankTrails"
# layer, metres per tile, tint, normal strength, how soft for ruts, debug colour
LAYERS = [("VelBurnt", 6.0, (1.0, 1.0, 1.0), 1.0, 0.8, (0.30, 0.20, 0.15)), ("VelGrass", 5.0, (1.0, 1.0, 1.0), 1.0, 1.0, (0.60, 0.55, 0.20)),
          ("VelHeath", 6.0, (1.0, 1.0, 1.0), 1.0, 0.9, (0.50, 0.25, 0.40)), ("VelField", 8.8, (1.0, 1.0, 1.0), 1.0, 1.0, (0.45, 0.30, 0.10)),
          ("VelSlag", 6.0, (1.0, 1.0, 1.0), 1.0, 0.7, (0.10, 0.10, 0.12)), ("VelGravel", 5.0, (1.0, 1.0, 1.0), 1.0, 0.4, (0.60, 0.60, 0.55)),
          ("VelRoad", 8.0, (1.0, 1.0, 1.0), 1.0, 0.15, (0.40, 0.40, 0.45)), ("VelSlate", 6.0, (1.0, 1.0, 1.0), 1.0, 0.0, (0.30, 0.35, 0.40))]

CODE = """
#define WATER_DARK float3(0.0165, 0.0180, 0.0125)
#define WATER_GLINT float3(0.34, 0.36, 0.35)
#define SMP GetMaterialSharedSampler(NZSampler, View.MaterialTextureBilinearWrapedSampler)
float2 P = WP.xy * 0.01;
float2 px = PX.xy * 0.01, py = PY.xy * 0.01;
float w[8] = {W0, W1, W2, W3, W4, W5, W6, W7};
float t[8] = {TILE_A.x, TILE_A.y, TILE_A.z, TILE_A.w, TILE_B.x, TILE_B.y, TILE_B.z, TILE_B.w};
float4 k[8] = {TINT0, TINT1, TINT2, TINT3, TINT4, TINT5, TINT6, TINT7};
float4 d[8], m[8];
float2 tv = float2(P.y + 504.5, 504.5 - P.x) / 1009.0, tdx = float2(px.y, -px.x) / 1009.0, tdy = float2(py.y, -py.x) / 1009.0;
float4 tn = TN.SampleGrad(SMP, clamp(tv, 0.001, 0.999), tdx, tdy);           // vel_tone.py: brightness / 2, grey, share of the fine detail, warm
tn = lerp(tn, float4(0.5, 0.0, 0.5, 0.5), smoothstep(0.46, 0.50, max(abs(tv.x - 0.5), abs(tv.y - 0.5))));
float loud = lerp(0.4, 1.0, smoothstep(0.22, 0.46, tn.b));                                  // 0 in the calm places (start, graveyard), 1 elsewhere: how hard spots of 1 to 6 m stand out
float2 qx = px + float2(1.33 * (1.0 - loud), 0.0), qy = py + float2(0.0, 1.33 * (1.0 - loud));      // calm places read the noise blurred: only its forms of a metre and more stay
float4 n1 = NZ.SampleGrad(SMP, P / 83.0, qx / 83.0, qy / 83.0);
float4 n2 = NZ.SampleGrad(SMP, float2(P.y, -P.x) / 27.0 + 0.31, float2(qx.y, -qx.x) / 27.0, float2(qy.y, -qy.x) / 27.0);
float4 n3 = NZ.SampleGrad(SMP, P / 6.3 + 0.7, qx / 6.3, qy / 6.3);
float keep = tn.b * DETAIL;
const float3 mean[8] = {%MEANS%};
float jit = (n3.r - 0.5) * 0.30 * loud + (n2.g - 0.5) * 0.35;
float top = 0.0;
float other = smoothstep(0.42, 0.58, n2.a * 0.55 + n3.b * 0.45);      // where the second, turned copy of each texture lies: no grid of tiles
float p[8];
#define LAYER(i, D, M) d[i] = 0.0; m[i] = float4(0.5, 0.5, 0.0, 0.9); p[i] = 0.0; \\
[branch] if (w[i] > 0.012) { float s = 1.0 / t[i]; float2 u = P * s; \\
  d[i] = D.SampleGrad(SMP, u, px * s, py * s); m[i] = M.SampleGrad(SMP, u, px * s, py * s); \\
  [branch] if (other > 0.02) { float C = i == 3 ? 1.0 : 0.6, S = i == 3 ? 0.0 : 0.8, Z = i == 3 ? 1.0 : 0.87; float2 v = float2(C * u.x + S * u.y, -S * u.x + C * u.y) * Z + 0.37; \\
    float2 vx = float2(C * px.x + S * px.y, -S * px.x + C * px.y) * s * Z, vy = float2(C * py.x + S * py.y, -S * py.x + C * py.y) * s * Z; \\
    float4 d2 = D.SampleGrad(SMP, v, vx, vy), m2 = M.SampleGrad(SMP, v, vx, vy); float2 q = m2.rg * 2.0 - 1.0; \\
    m2.rg = float2(C * q.x - S * q.y, S * q.x + C * q.y) * 0.5 + 0.5; \\
    float k2 = saturate((other - 0.5) * 3.0 + 0.5 + (m2.b - m[i].b) * 0.9); d[i] = lerp(d[i], d2, k2); m[i] = lerp(m[i], m2, k2); } \\
  p[i] = w[i] * (0.30 + m[i].b) + jit * w[i] * (1.0 - w[i]) * 4.5; top = max(top, p[i]); }
LAYER(0, D0, M0)
LAYER(1, D1, M1)
LAYER(2, D2, M2)
LAYER(3, D3, M3)
LAYER(4, D4, M4)
LAYER(5, D5, M5)
LAYER(6, D6, M6)
LAYER(7, D7, M7)
float3 col = 0.0; float2 nxy = 0.0; float rough = 0.0, sum = 0.0, hgt = 0.0;
for (int i = 0; i < 8; i++) {
  float b = max(p[i] - top + lerp(0.45, BLEND, loud), 0.0) * step(0.012, w[i]);
  col += b * lerp(mean[i], d[i].rgb, keep) * k[i].rgb; nxy += b * (m[i].rg * 2.0 - 1.0) * k[i].a; rough += b * m[i].a; hgt += b * m[i].b; sum += b;
}
sum = max(sum, 1e-4);
col /= sum; nxy *= lerp(0.30, 1.0, tn.b) / sum; rough /= sum; hgt /= sum;
// large shapes: light and dark by places of 80, 27 and 6 m, warm and cold ground
float tone = (n1.r - 0.5) * 1.1 + (n2.r - 0.5) * 0.8 + (n3.g - 0.5) * lerp(0.12, 0.45, loud);
col *= clamp(1.0 + DRIFT * tone, 0.45, 1.7);
float warm = saturate(tn.a + (n1.g - 0.5) * 0.9 + (n2.b - 0.5) * 0.5);       // tn.a: how warm the place is, painted with its form
col *= lerp(float3(0.91, 0.99, 1.13), float3(1.18, 1.01, 0.85), warm);
col.b *= lerp(1.0, 0.90, saturate((0.39 * col.r + 0.72 * col.b) / max(col.g, 1e-4) * 8.0 - 7.6));      // no violet under the blue moon, that colour belongs to the Purple Death:
col.g = max(col.g, 0.39 * col.r + 0.72 * col.b);                                                         // heather and burnt soil go to brown and grey
col = lerp(col, dot(col, float3(0.3, 0.59, 0.11)) * float3(1.16, 1.0, 0.79), tn.g) * max(tn.r * 2.0, 0.34);
// damp hollows: only where the ground lies low in its own relief; the brook in the ravines
float damp = smoothstep(0.56, 0.68, n2.a * 0.6 + n1.b * 0.4) * lerp(0.5, smoothstep(0.55, 0.30, hgt), loud) * DAMP * (1.0 - 0.7 * saturate(w[3] + w[2]));
float brook = smoothstep(-822.0, -846.0, WP.z + (n3.b - 0.5) * 16.0);
// standing water (vel_tone.py): 0.05 deep, 0.16 at the shore, 0.30 and lighter is the wet mud outside. The noise frays the line, which is sharp
float water = smoothstep(0.245, 0.215, tn.r * 2.0 + (n3.g - 0.5) * 0.07) * step(-300.0, WP.z), bank = smoothstep(0.38, 0.32, tn.r * 2.0) * step(-300.0, WP.z) * (1.0 - water);
float3 sheet = WATER_DARK; float2 ripple = 0.0;
[branch] if (water > 0.01) {                                                                             // ripples run on two ways; where both crests meet and the moon stands right (tn.g), it glints
  float2 a1 = float2(-0.94, 0.34) / 30.0, a2 = float2(0.34, 0.94) / 13.0, b1 = float2(-0.26, 0.97) / 26.0, b2 = float2(0.97, 0.26) / 12.0; float tt = View.GameTime;      // long crests across the moonlight
  float ra = NZ.SampleGrad(SMP, float2(dot(P, a1), dot(P, a2) + tt * 0.015), float2(dot(px, a1), dot(px, a2)), float2(dot(py, a1), dot(py, a2))).r;
  float rb = NZ.SampleGrad(SMP, float2(dot(P, b1), dot(P, b2) - tt * 0.013), float2(dot(px, b1), dot(px, b2)), float2(dot(py, b1), dot(py, b2))).g;
  float crest = lerp(0.66, 0.42, saturate(tn.g * 1.15)) + 0.16 * smoothstep(0.56, 0.44, n3.r * 0.6 + n3.b * 0.4);      // glints in uneven groups, most on the moon side
  ripple = (float2(ra, rb) - 0.48) * 0.30;
  sheet = lerp(WATER_DARK * (0.85 + 0.5 * tn.g + 0.35 * (ra - 0.48)), col * 0.55, 0.55 * smoothstep(0.08, 0.16, tn.r * 2.0));      // shallow at the shore: the mud shows through
  sheet = lerp(sheet, WATER_GLINT, smoothstep(crest, crest + 0.09, ra * rb)); }
float wet = brook * lerp(1.0, 0.55, smoothstep(0.35, 0.65, hgt));                                        // the stones of the brook
col *= lerp(1.0, 0.52, max(wet, damp)) ;
rough = lerp(rough, max(rough, 0.60), damp);                                                             // damp ground is dark, it does not shine
rough = lerp(lerp(lerp(rough, 0.24, wet), max(rough, 0.66), bank), 0.34, water);             // wet mud is dark and dull: a shiny band drew a pale line round every pool
nxy = nxy * lerp(1.0, 0.45, wet * smoothstep(0.6, 0.2, hgt)) * (1.0 - water) + ripple * water;
col = lerp(col, sheet, water);
hgt = lerp(hgt, 0.5, water);
wet = max(wet, water);
col *= lerp(0.97, lerp(0.80, 1.07, smoothstep(0.05, 0.65, hgt)), lerp(0.25, 1.0, tn.b));          // hollows are darker: the relief also reads without the moon
ORoughness = saturate(rough * ROUGH);
OSpecular = lerp(lerp(0.32, 0.5, wet), 0.09, water);                                     // a real mirror shows the blue sky light all over the pool
OAO = lerp(0.55, 1.0, smoothstep(0.0, 0.5, hgt));
ONormal = normalize(float3(nxy, 1.0));
return col * BRIGHT;
"""


def say(text):
    unreal.log_warning("VELBERT_ " + str(text))


def disk(path):
    return "D:/UE5Projects/RTS_Survival/Content/" + path[len("/Game/"):] + ".uasset"


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        G.failures.append("not saved " + asset.get_name())


def import_textures():
    tasks, names = [], []
    for name, *_ in LAYERS:
        for suffix in "DM":
            png, asset = "%sT_VEL_%s_%s.png" % (SOURCE, name[3:], suffix), "T_VEL_%s_%s" % (name[3:], suffix)
            if os.path.exists(disk(TEX + "/" + asset)) and os.path.getmtime(disk(TEX + "/" + asset)) > os.path.getmtime(png):
                continue
            task = unreal.AssetImportTask()
            for key, value in dict(filename=png, destination_path=TEX, destination_name=asset, automated=True, replace_existing=True, save=False).items():
                task.set_editor_property(key, value)
            tasks.append(task)
            names.append(asset)
    png = "V:/RR_Velbert/terrain/gen/T_VEL_GroundTone.png"
    if not os.path.exists(disk(TEX + "/T_VEL_GroundTone")) or os.path.getmtime(disk(TEX + "/T_VEL_GroundTone")) < os.path.getmtime(png):
        task = unreal.AssetImportTask()
        for key, value in dict(filename=png, destination_path=TEX, destination_name="T_VEL_GroundTone", automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(key, value)
        tasks.append(task)
        names.append("T_VEL_GroundTone")
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for asset in names:
        tex = unreal.load_asset(TEX + "/" + asset)
        colour = asset.endswith("_D")
        tex.set_editor_property("srgb", colour)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT if colour else unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("virtual_texture_streaming", False)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(tex)
    say("textures imported %d" % len(names))


def layer_infos():
    for name, _, _, _, _, colour in LAYERS:
        path = "%s/%s_LayerInfo" % (DATA, name)
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            continue
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(name + "_LayerInfo", DATA, unreal.LandscapeLayerInfoObject, None)
        info = unreal.load_asset(path)
        unreal.SystemLibrary.execute_console_command(None, "set %s LayerName %s" % (info.get_path_name(), name))          # read-only for Python
        info.set_editor_property("no_weight_blend", False)
        info.set_editor_property("layer_usage_debug_color", unreal.LinearColor(*colour, 1.0))
        if str(info.get_editor_property("layer_name")) != name:
            raise RuntimeError("layer info has the name %s, wanted %s" % (info.get_editor_property("layer_name"), name))
        save(info)


def material(name):
    path = FOLDER + "/" + name
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat = unreal.load_asset(path)
    for _ in range(4):
        for e in G.live_expressions(mat):
            G.mel.delete_material_expression(mat, e)
    if G.live_expressions(mat):
        raise RuntimeError("old nodes survived in " + name)
    mat.set_editor_property("tangent_space_normal", True)
    return mat


def four(param, x, y):
    """All four numbers of a vector parameter: its first pin is only RGB."""
    both = N("AppendVector", x, y)
    C(param, "", both, "A")
    C(param, "A", both, "B")
    return both


def ground_node(weights, x, y):
    """The Custom node with everything it reads. weights: eight (node, pin)."""
    names = ["WP", "PX", "PY", "NZ"] + ["W%d" % i for i in range(8)] + ["TILE_A", "TILE_B"] + ["TINT%d" % i for i in range(8)] + [t + str(i) for i in range(8) for t in "DM"] + ["BLEND", "DRIFT", "DAMP", "ROUGH", "BRIGHT", "DETAIL", "TN"]
    node = G.custom(CODE.replace("%MEANS%", mean_text()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, "Velbert ground", names, x, y)
    outs = []
    for name, kind in (("ORoughness", "FLOAT1"), ("OSpecular", "FLOAT1"), ("OAO", "FLOAT1"), ("ONormal", "FLOAT3")):
        out = unreal.CustomOutput()
        out.set_editor_property("output_name", name)
        out.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, "CMOT_" + kind))
        outs.append(out)
    node.set_editor_property("additional_outputs", outs)
    wp = N("WorldPosition", x - 700, y - 200)
    C(wp, "", node, "WP")
    for pin, kind in (("PX", "DDX"), ("PY", "DDY")):                                     # as nodes: also right where Unreal shades in compute
        d = N(kind, x - 500, y - (300 if pin == "PX" else 380))
        C(wp, "", d, "")
        C(d, "", node, pin)
    C(N("TextureObject", x - 500, y - 100, texture=unreal.load_asset(NOISE), sampler_type=B_sampler(unreal.load_asset(NOISE))), "", node, "NZ")
    for i, (e, pin) in enumerate(weights):
        C(e, pin, node, "W%d" % i)
    tile = [q[1] for q in LAYERS]
    for name, values, dy in (("TILE_A", tile[:4], 0), ("TILE_B", tile[4:], 120)):
        C(four(V("Ground_" + name, unreal.LinearColor(*values), x - 900, y + dy), x - 700, y + dy), "", node, name)
    for i, (name, _, tint, strength, _, _) in enumerate(LAYERS):
        C(four(V(name + "_Tint", unreal.LinearColor(*tint, strength), x - 900, y + 260 + 120 * i), x - 700, y + 260 + 120 * i), "", node, "TINT%d" % i)
        for j, suffix in enumerate("DM"):
            tex = unreal.load_asset("%s/T_VEL_%s_%s" % (TEX, name[3:], suffix))
            C(N("TextureObject", x - 500 + 160 * j, y + 260 + 160 * i, texture=tex, sampler_type=B_sampler(tex)), "", node, suffix + str(i))
    for i, (name, value) in enumerate((("BLEND", 0.16), ("DRIFT", 0.85), ("DAMP", 0.6), ("ROUGH", 1.0), ("BRIGHT", 1.0), ("DETAIL", 0.74))):
        C(S("Ground_" + name.title(), value, x - 200, y + 1700 + 90 * i), "", node, name)
    tone = unreal.load_asset(TEX + "/T_VEL_GroundTone")
    C(N("TextureObject", x - 500, y - 480, texture=tone, sampler_type=B_sampler(tone)), "", node, "TN")
    return node


def mean_text():
    """Mean colour of each layer's texture (ground_tune.py)."""
    import json
    with open(TUNING_FILE) as handle:
        means = json.load(handle)["means"]
    return ", ".join("float3(%.5f, %.5f, %.5f)" % tuple(means[q[0]]) for q in LAYERS)


def B_sampler(tex):
    ST = unreal.MaterialSamplerType
    if tex.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_MASKS:
        return ST.SAMPLERTYPE_MASKS
    return ST.SAMPLERTYPE_COLOR if tex.get_editor_property("srgb") else ST.SAMPLERTYPE_LINEAR_COLOR


def landscape_material():
    mat = material("M_VEL_Landscape")
    G.begin(mat, "VelGround", "Velbert Ground")
    G.comment("Eight painted layers in one node (vel_ground_material.py). A layer without paint at a pixel is not read.", -1700, -400, 2400, 2700, G.LAYER_COLOR)
    weights = [(N("LandscapeLayerSample", -1500, 260 + 110 * i, parameter_name=q[0], preview_weight=1.0 if i == 0 else 0.0), "") for i, q in enumerate(LAYERS)]
    node = ground_node(weights, 0, 0)
    make = N("MakeMaterialAttributes", 500, 0)
    for pin, out in (("BaseColor", "return"), ("Roughness", "ORoughness"), ("Specular", "OSpecular"), ("AmbientOcclusion", "OAO"), ("Normal", "ONormal")):
        C(node, out, make, pin)
    to_world = N("Transform", 500, 400, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    C(node, "ONormal", to_world, "")
    rvt = N("RuntimeVirtualTextureOutput", 800, 400)
    C(node, "return", rvt, "BaseColor")
    C(node, "OSpecular", rvt, "Specular")
    C(node, "ORoughness", rvt, "Roughness")
    C(to_world, "", rvt, "Normal")
    C(G.mask(N("WorldPosition", 500, 600), "", "B", 650, 600), "", rvt, "WorldHeight")
    soft = None
    for i, q in enumerate(LAYERS):
        if q[4] > 0:
            e = G.mulc(weights[i][0], "", q[4], 500, 800 + 80 * i)
            soft = e if soft is None else G.op("Add", soft, "", e, "", 700 + 40 * i, 800 + 80 * i)
    call = G.function_call(unreal.load_asset(TRAILS), 900, 0)
    C(make, "", call, "Attributes")
    C(G.sat(soft, "", 1100, 1000), "", call, "SoftGround")
    switch = N("StaticSwitchParameter", 1200, 0, parameter_name="LS_TankTrails", default_value=False, group="Tank Trails")
    C(call, "Attributes", switch, "True")
    C(make, "", switch, "False")
    last = N("BreakMaterialAttributes", 1400, 0)
    C(switch, "", last, "Attr")
    P = unreal.MaterialProperty
    for pin, prop in (("BaseColor", P.MP_BASE_COLOR), ("Specular", P.MP_SPECULAR), ("Roughness", P.MP_ROUGHNESS), ("Normal", P.MP_NORMAL), ("AmbientOcclusion", P.MP_AMBIENT_OCCLUSION)):
        if not G.mel.connect_material_property(last, pin, prop):
            G.failures.append("root " + pin)
    G.mel.recompile_material(mat)
    save(mat)
    return mat


def skirt_material():
    """The planes past the rim of the landscape: burnt ground, grass and heath by noise, darker with distance."""
    mat = material("M_VEL_Skirt")
    G.begin(mat, "VelGround", "Velbert Ground")
    wp = N("WorldPosition", -1900, 0)
    split = [G.custom("float a = sin(WP.x * 0.00031 + 2.0 * sin(WP.y * 0.00023)) * sin(WP.y * 0.00037 + 1.7 * sin(WP.x * 0.00019)); return %s;" % c, unreal.CustomMaterialOutputType.CMOT_FLOAT1, "share", ["WP"], -1500, 150 * i)
             for i, c in enumerate(("0.45", "0.30 + 0.25 * a", "0.25 - 0.25 * a"))]
    for e in split:
        C(wp, "", e, "WP")
    node = ground_node([(split[i], "") if i < 3 else (G.const(0.0, -1300, 500 + 60 * i), "") for i in range(8)], 0, 0)
    dark = G.custom("return C * lerp(1.0, FAR, smoothstep(55000.0, 150000.0, max(abs(WP.x), abs(WP.y))));", unreal.CustomMaterialOutputType.CMOT_FLOAT3, "darker far away", ["C", "WP", "FAR"], 500, 0)
    C(node, "return", dark, "C")
    C(wp, "", dark, "WP")
    C(S("Skirt_Far", 0.45, 300, 200), "", dark, "FAR")
    P = unreal.MaterialProperty
    G.mel.connect_material_property(dark, "", P.MP_BASE_COLOR)
    for out, prop in (("ORoughness", P.MP_ROUGHNESS), ("OSpecular", P.MP_SPECULAR), ("ONormal", P.MP_NORMAL)):
        G.mel.connect_material_property(node, out, prop)
    G.mel.recompile_material(mat)
    save(mat)
    return mat


def instance(name, parent, scalars=None, vectors=None, switches=None):
    path = FOLDER + "/" + name
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    G.mel.set_material_instance_parent(mi, unreal.load_asset(parent))
    for key, value in (switches or {}).items():
        G.mel.set_material_instance_static_switch_parameter_value(mi, key, value)
    for key, value in (scalars or {}).items():
        G.mel.set_material_instance_scalar_parameter_value(mi, key, float(value))
    for key, value in (vectors or {}).items():
        G.mel.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value))
    G.mel.update_material_instance(mi)
    save(mi)
    return mi


TUNING_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ground_tuning.json")


def instances():
    import json
    with open(TUNING_FILE) as handle:
        t = json.load(handle)
    trails = {"TankTrailStrength": 1.0, "TankTrail_RutLow": 0.12, "TankTrail_RutHigh": 0.6, "TankTrail_Roughness": 0.8, "TankTrail_NormalStrength": 0.7}
    mi = instance("MI_VEL_Landscape", FOLDER + "/M_VEL_Landscape", dict(trails, **t["scalars"]), dict({"TankTrail_Tint": (0.62, 0.56, 0.50, 1.0)}, **t["vectors"]), {"LS_TankTrails": True})
    instance("MI_VEL_Skirt", FOLDER + "/M_VEL_Skirt", dict(t["scalars"], Skirt_Far=0.45), t["vectors"])
    instance("MI_VEL_StandIn", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.10, 0.060, 0.045, 1.0)})
    instance("MI_VEL_StandInPlank", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.085, 0.075, 0.062, 1.0)})
    instance("MI_VEL_StandInRock", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.075, 0.080, 0.085, 1.0)})
    return mi


def main():
    G.failures.clear()
    what = os.environ.get("VELBERT_MATERIAL", "all")
    if what in ("all", "textures"):
        import_textures()
    if what == "all":
        layer_infos()
        mats = [landscape_material(), skirt_material()]
    if what in ("all", "instances"):
        instances()
    if what == "all":
        for mat in mats:
            st = G.mel.get_statistics(mat)
            say("%s: ps %d, samplers %d, texture samples %s" % (mat.get_name(), st.num_pixel_shader_instructions, st.num_samplers, st.num_pixel_texture_samples))
    say("ground material done, failures %s" % G.failures)


if __name__ == "__main__" and not os.environ.get("VELBERT_NO_MAIN"):
    main()
