"""The scrap metal of Ger_Velbert's metal fields: rusted sheet, girders and old painted plate in place of the shared M_RTS_MetalResource, which mirrors the moon like chrome.
Round 7: an own small material (M_VEL_ScrapIron) and one instance for each shared material; the shared ones are only read by name. Written by vel_scrap_material.py, nothing in the graph is made by hand.
Commandlet: bash run_cmdlet.sh <this file> scrap render      ->  Terrain/Scrap/. vel_dress_place.py puts them on the placed fields (dull()).
When a field breaks while it is mined, UResourceDepletionComponent puts the shared (shiny) broken materials on: that stays as in every other map."""
import unreal

BASE = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain"
OUT = BASE + "/Scrap/"
NOISE = "/Game/RTS_Survival/Textures/Noise/T_RTSNoise_MacroVariation"
MASTER = "M_VEL_ScrapIron"
# instance: rust share, share of old paint, light
KINDS = {"MI_VEL_IronPile": (0.62, 0.22, 1.0), "MI_VEL_IronRails": (0.80, 0.0, 0.95), "MI_VEL_IronBarrels": (0.50, 0.45, 1.0), "MI_VEL_IronGirders": (0.78, 0.10, 0.80)}
SWAP = {"M_RTS_MetalResource": "MI_VEL_IronPile", "MI_MetalScrap_FractureIntact": "MI_VEL_IronPile", "MI_MetalResource_Rails": "MI_VEL_IronRails", "MI_MetalResource_Barrels": "MI_VEL_IronBarrels",
        "M_ScorchAtlas": "MI_VEL_IronGirders",                                                    # the beams in the heap: burnt concrete in the shared mesh
        "M_VEL_Scrap": "MI_VEL_IronPile", "MI_VEL_ScrapPile": "MI_VEL_IronPile", "MI_VEL_ScrapRails": "MI_VEL_IronRails", "MI_VEL_ScrapBarrels": "MI_VEL_IronBarrels"}      # rounds 4 to 6
SWAP = {name: OUT + new for name, new in SWAP.items()}

CODE = """
// the heap is a coarse mesh with smooth normals and looks like petals: the true facets make plates of it
float3 f = normalize(cross(DDY, DDX)), n = normalize(VN);
f = dot(f, n) < 0.0 ? -f : f;
float3 a = abs(f);
float2 u = a.z > max(a.x, a.y) ? WP.xy : a.x > a.y ? WP.yz : WP.xz;
float2 ux = a.z > max(a.x, a.y) ? DDX.xy : a.x > a.y ? DDX.yz : DDX.xz, uy = a.z > max(a.x, a.y) ? DDY.xy : a.x > a.y ? DDY.yz : DDY.xz;
#define SMP GetMaterialSharedSampler(NZSampler, View.MaterialTextureBilinearWrapedSampler)
float4 big = NZ.SampleGrad(SMP, u / 5200.0, ux / 5200.0, uy / 5200.0), mid = NZ.SampleGrad(SMP, u / 1500.0 + 0.37, ux / 1500.0, uy / 1500.0), small = NZ.SampleGrad(SMP, u / 420.0 + 0.71, ux / 420.0, uy / 420.0);
float plate = 0.5 + 0.5 * sin(dot(f, float3(5.1, 7.3, 3.7)));                                       // every plate its own tone, without a hard step
float r = mid.r * 0.62 + small.g * 0.26 + plate * 0.12;
float rust = smoothstep(-0.20, 0.16, r - 0.49 + 0.42 * (RUST - 0.5));
float paint = smoothstep(-0.03, 0.03, mid.b * 0.70 + plate * 0.30 - 0.50 + 0.55 * (PAINT - 0.5)) * step(0.01, PAINT) * (1.0 - 0.75 * smoothstep(0.35, 0.65, small.r));      // flaked
float edge = smoothstep(0.34, 0.60, 1.0 - dot(f, n)) * smoothstep(0.42, 0.60, small.b);              // bare steel only where the sheet is bent hard
float3 iron = float3(0.074, 0.078, 0.083), brown = lerp(float3(0.040, 0.024, 0.017), float3(0.132, 0.070, 0.040), saturate(small.r * 0.45 + plate * 0.35 + mid.g * 0.55 - 0.18));       // old rust: from nearly black to brown, only the lightest scale is orange
float3 old = big.g > 0.5 ? float3(0.082, 0.104, 0.080) : float3(0.150, 0.048, 0.034);                // field green, red lead
float3 col = lerp(lerp(iron, brown, rust), old, paint * (1.0 - 0.45 * rust));
col = lerp(col, float3(0.27, 0.27, 0.275), edge) * lerp(0.72, 1.22, plate) * LIGHT;
ORough = clamp(lerp(lerp(lerp(0.58, 0.84, rust), 0.64, paint * (1.0 - rust)), 0.50, edge) + (small.g - 0.5) * 0.10, 0.50, 0.88);
OMetal = lerp(lerp(lerp(0.65, 0.12, rust), 0.0, paint), 0.85, edge);
float3 grain = float3(small.r - 0.5, small.g - 0.5, small.b - 0.5) * 0.22 + float3(mid.r - 0.5, mid.g - 0.5, mid.b - 0.5) * 0.25;
ONormal = normalize(f + grain);
return col;
"""


def build(out=OUT):
    lib, eal, P, tools = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.MaterialProperty, unreal.AssetToolsHelpers.get_asset_tools()
    mat = unreal.load_asset(out + MASTER) if eal.does_asset_exist(out + MASTER) else tools.create_asset(MASTER, out.rstrip("/"), unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(mat)
    mat.set_editor_property("tangent_space_normal", False)
    mat.set_editor_property("used_with_geometry_collections", True)

    def node(cls, x, y, **props):
        e = lib.create_material_expression(mat, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(a, o, b, pin):
        if not lib.connect_material_expressions(a, o, b, pin):
            raise RuntimeError("link failed %s -> %s.%s" % (a.get_name(), b.get_name(), pin))
    noise = unreal.load_asset(NOISE)
    main = node("Custom", 0, 0, code=CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="Velbert scrap iron")
    pins = []
    for name in ("WP", "DDX", "DDY", "VN", "NZ", "RUST", "PAINT", "LIGHT"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        pins.append(i)
    main.set_editor_property("inputs", pins)
    outs = []
    for name, kind in (("ORough", "CMOT_FLOAT1"), ("OMetal", "CMOT_FLOAT1"), ("ONormal", "CMOT_FLOAT3")):
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", name)
        o.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, kind))
        outs.append(o)
    main.set_editor_property("additional_outputs", outs)
    place, dx, dy = node("WorldPosition", -700, -200), node("DDX", -450, -120), node("DDY", -450, -40)
    link(place, "", dx, ""), link(place, "", dy, "")
    for e, pin in ((place, "WP"), (dx, "DDX"), (dy, "DDY"), (node("VertexNormalWS", -450, 40), "VN"),
                   (node("TextureObject", -450, 140, texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR), "NZ")):
        link(e, "", main, pin)
    for k, (name, value) in enumerate((("RUST", 0.62), ("PAINT", 0.22), ("LIGHT", 1.0))):
        link(node("ScalarParameter", -450, 340 + 90 * k, parameter_name=name.title(), default_value=value), "", main, name)
    for prop, pin in ((P.MP_BASE_COLOR, "return"), (P.MP_ROUGHNESS, "ORough"), (P.MP_METALLIC, "OMetal"), (P.MP_NORMAL, "ONormal")):
        if not lib.connect_material_property(main, pin, prop):
            raise RuntimeError("root %s" % prop)
    lib.recompile_material(mat)
    st = lib.get_statistics(mat)
    print("VELBERT_ scrap iron: ps %d, samplers %d, saved %s" % (st.num_pixel_shader_instructions, st.num_samplers, eal.save_loaded_asset(mat, False)))
    for name, (rust, paint, light) in KINDS.items():
        mi = unreal.load_asset(out + name) if eal.does_asset_exist(out + name) else tools.create_asset(name, out.rstrip("/"), unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        lib.set_material_instance_parent(mi, mat)
        for key, value in (("Rust", rust), ("Paint", paint), ("Light", light)):
            lib.set_material_instance_scalar_parameter_value(mi, key, value)
        lib.update_material_instance(mi)
        print("VELBERT_ saved", name, eal.save_loaded_asset(mi, False))


def dull(actor):
    """Puts the scrap iron on one placed field (this map's actor only)."""
    n = 0
    for c in actor.get_components_by_class(unreal.StaticMeshComponent):
        for k, m in enumerate(c.get_materials()):
            if m and m.get_name() in SWAP:
                c.set_material(k, unreal.load_asset(SWAP[m.get_name()]))
                n += 1
    return n


if __name__ == "__main__":
    build()
