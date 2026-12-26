"""M_ParisTower_Iron: the one master of the Paris Tower (built in a commandlet by tower_import.py).

Large uneven rust, soot and ash patches in the actor's own space (the tower is never rotated, so that is world space), streaks
that start under the joints (vertex alpha) and vertex colour from Blender. Only two small textures that the game already
has: the 1K rusty sheet (colour + normal) as fine detail and the 512 px three-channel noise.
"""
import unreal

MEL = unreal.MaterialEditingLibrary
TOP = "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/Skeleton/TopMount/Materials/T_Rusty_Painted_Metal_Sheet_vckieff_1K_"
NOISE = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/FlakBunker/Material/T_BF_ConcreteNoise"

CODE = """
// P = position in the actor (cm), N = vertex normal, C = vertex colour (r rust, g soot, b tone, a = under a joint)
float3 p = P * 0.01;
// two skewed planes instead of three projections: no face of the lattice lies along their blind direction
float2 q = float2(p.x + 0.53 * p.z + 0.21 * p.y, p.y + 0.61 * p.z - 0.17 * p.x);
float3 a = Texture2DSample(Noise, NoiseSampler, q / 118.0 + 0.13).rgb;                                          // patches of ~10 m
float3 b = Texture2DSample(Noise, NoiseSampler, float2(q.x * 0.78 - q.y * 0.62, q.x * 0.62 + q.y * 0.78) / 34.0).rgb;  // ~3 m
float3 lumW = float3(0.3, 0.59, 0.11);
float d1 = dot(Texture2DSample(Detail, DetailSampler, UV).rgb, lumW);
float d2 = dot(Texture2DSample(Detail, DetailSampler, float2(UV.x * 0.29 - UV.y * 0.17, UV.x * 0.17 + UV.y * 0.29) + 0.37).rgb, lumW);
float det = clamp(pow(max(0.5 * (d1 + d2) / 0.052, 0.02), 0.7), 0.45, 1.8);        // grain, 1 = middle; two scales hide the tile

float rust = smoothstep(0.34, 0.70, a.r * 0.62 + b.g * 0.38 + (C.r - 0.4) * 0.45 + (det - 1.0) * 0.16 + Bias.x);
float3 paint = Paint.rgb * lerp(0.72, 1.22, b.b) * lerp(0.88, 1.12, C.b);
float3 rusty = lerp(RustDark.rgb, RustLight.rgb, saturate(b.r * 0.9 - 0.2 + (det - 1.0) * 0.5));
float3 c = lerp(paint, rusty, rust);
float rough = lerp(0.62, 0.9, rust);

float up = saturate(N.z);
float ash = up * smoothstep(0.42, 0.72, b.b * 0.5 + a.b * 0.5 + (det - 1.0) * 0.1) * AshAmount;                    // ash on flat faces
c = lerp(c, Ash.rgb, ash);

float steep = 1.0 - abs(N.z);
float s = Texture2DSample(Noise, NoiseSampler, float2((p.x * 0.8 + p.y * 0.62) / 3.4, p.z / 31.0)).r;          // tall thin runs
float joint = C.a * C.a;
float streak = steep * saturate(smoothstep(0.42, 0.68, s) * (0.25 + 0.75 * joint) + 0.45 * joint) * Bias.z;
float soot = smoothstep(0.44, 0.80, a.g * 0.6 + b.r * 0.2 + C.g * 0.55 + Bias.y);
float dark = 1.0 - (1.0 - soot * 0.9) * (1.0 - streak * 0.75);
c = lerp(c, Soot.rgb, dark) * det;
rough = lerp(rough, 0.93, max(dark, ash));
return float4(c, rough);
"""
VECTORS = (("Paint", (0.080, 0.055, 0.038, 1)), ("RustDark", (0.066, 0.034, 0.021, 1)), ("RustLight", (0.125, 0.060, 0.033, 1)),
           ("Soot", (0.007, 0.0065, 0.006, 1)), ("Ash", (0.150, 0.138, 0.126, 1)),
           ("Bias", (0.0, 0.0, 0.9, 0)))                   # x rust, y soot, z streaks


def build(path):
    folder, name = path.rsplit("/", 1)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        m = unreal.load_asset(path)
        MEL.delete_all_material_expressions(m)
    else:
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())

    def ex(cls, x, y, **props):
        e = MEL.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    links = []
    links.append(("P", ex(unreal.MaterialExpressionLocalPosition, -900, -300), ""))
    links.append(("N", ex(unreal.MaterialExpressionVertexNormalWS, -900, -200), ""))
    vc = ex(unreal.MaterialExpressionVertexColor, -1150, -100)
    app = ex(unreal.MaterialExpressionAppendVector, -900, -100)
    MEL.connect_material_expressions(vc, "", app, "A")
    MEL.connect_material_expressions(vc, "A", app, "B")
    links.append(("C", app, ""))
    tc = ex(unreal.MaterialExpressionTextureCoordinate, -1150, 50)
    links.append(("UV", tc, ""))
    kinds = unreal.MaterialSamplerType
    for i, (k, tex, kind) in enumerate((("Noise", NOISE, kinds.SAMPLERTYPE_LINEAR_COLOR), ("Detail", TOP + "D", kinds.SAMPLERTYPE_COLOR))):
        t = unreal.load_asset(tex)
        assert t, tex
        links.append((k, ex(unreal.MaterialExpressionTextureObject, -900, 150 + 150 * i, texture=t, sampler_type=kind), ""))
        print("TOWER tex", k, t.blueprint_get_size_x(), "srgb", t.get_editor_property("srgb"), t.get_editor_property("compression_settings"))
    for i, (k, v) in enumerate(VECTORS):
        links.append((k, ex(unreal.MaterialExpressionVectorParameter, -900, 450 + 220 * i, parameter_name=k,
                            default_value=unreal.LinearColor(*v), group="Tower"), ""))
    links.append(("AshAmount", ex(unreal.MaterialExpressionScalarParameter, -900, 450 + 220 * len(VECTORS),
                                  parameter_name="AshAmount", default_value=0.45, group="Tower"), ""))
    cu = ex(unreal.MaterialExpressionCustom, -400, 0, code=CODE, description="Tower iron",
            output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for k, _, _ in links:
        c = unreal.CustomInput()
        c.set_editor_property("input_name", k)
        ins.append(c)
    cu.set_editor_property("inputs", ins)
    for k, e, pin in links:
        if not MEL.connect_material_expressions(e, pin, cu, k) and not MEL.connect_material_expressions(e, "", cu, k):
            raise RuntimeError("link " + k)
    rgb = ex(unreal.MaterialExpressionComponentMask, -100, 0, r=True, g=True, b=True, a=False)
    al = ex(unreal.MaterialExpressionComponentMask, -100, 120, r=False, g=False, b=False, a=True)
    MEL.connect_material_expressions(cu, "", rgb, "")
    MEL.connect_material_expressions(cu, "", al, "")
    nt = unreal.load_asset(TOP + "N")
    ns = ex(unreal.MaterialExpressionTextureSample, -400, 400, texture=nt, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    MEL.connect_material_expressions(tc, "", ns, "UVs")
    sp = ex(unreal.MaterialExpressionConstant, -100, 220, r=0.35)
    P = unreal.MaterialProperty
    for e, prop in ((rgb, P.MP_BASE_COLOR), (al, P.MP_ROUGHNESS), (ns, P.MP_NORMAL), (sp, P.MP_SPECULAR)):
        assert MEL.connect_material_property(e, "RGB" if e is ns else "", prop), prop
    MEL.layout_material_expressions(m)
    MEL.recompile_material(m)
    st = MEL.get_statistics(m)
    print("TOWER master", path, "ps", st.num_pixel_shader_instructions, "samplers", st.num_samplers,
          "used textures", [t.get_name() for t in MEL.get_used_textures(m)])
    return m
