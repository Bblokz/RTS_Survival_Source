"""Adds the landscape blend at the road edges to a copy of (or the live) M_BerlinRoadCobble."""
import unreal as ue
from cobble_material import EDIT, F32, PROPS, Graph, connect, need

RVT = "/Game/RTS_Survival/Meshes/RVTs/RVT_Environment"
NOISE = "/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise"
CODE = """
// Edge: vertex red, 0 on the outer road edge, 1 from 4 m inward (and on meshes without vertex colours).
float d = Edge * 4.0;
half n = saturate(dot(Noise.rgb, half3(0.5, 0.3, 0.2)) * 1.6 - 0.3);
half lum = dot(Road, half3(0.299, 0.587, 0.114));
// Soil lies thick on the edge, runs out in ragged tongues and stays longest in the dark joints.
half soil = saturate((1.0 - d / (Width * (0.35 + 1.3 * n))) * 1.8);
soil = saturate(soil * (1.35 - 1.2 * saturate(lum * 3.0) * saturate(d / Width)));
soil = max(soil, saturate(1.0 - d * 4.0));
// Thin dust of the same colour further in.
half dust = Dust * saturate(1.0 - Edge) * (0.4 + 1.2 * n);
half w = max(soil, dust) * saturate(dot(Ground, half3(1.0, 1.0, 1.0)) * 400.0) * Strength;
OutNormal = lerp(RoadNormal, GroundNormal, w);
OutRough = lerp(RoadRough, GroundRough, w);
OutAO = lerp(RoadAO, 1.0, soil * Strength);
return lerp(Road, Ground, w);
"""


def add_edge(master, full=False):
    graph = Graph(master)
    props = {**PROPS}
    roots = {k: (need(EDIT.get_material_property_input_node(master, p), k),
                 EDIT.get_material_property_input_node_output_name(master, p)) for k, p in props.items()}
    rvt = graph.node("RuntimeVirtualTextureSample", 200, 2400, virtual_texture=need(ue.load_asset(RVT), RVT),
                     material_type=ue.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_SPECULAR)
    if full:
        tangent = graph.node("Transform", 480, 2600,
                             transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                             transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
        connect(rvt, tangent, "", "Normal")
        ground = (("GroundNormal", tangent), ("GroundRough", rvt, "Roughness"))
    else:       # colour only: one layer of the virtual texture instead of three
        ground = (("GroundNormal", graph.node("Constant3Vector", 480, 2600, constant=ue.LinearColor(0, 0, 1, 1))),
                  ("GroundRough", graph.node("Constant", 480, 2700, r=0.92)))
    world = graph.node("WorldPosition", -300, 2800)
    uv = graph.custom("3.3 m noise", -60, 2800, F32.CMOT_FLOAT2, "return P.xy / 330.0;", (("P", world),))
    noise = graph.node("TextureSample", 200, 2800, texture=need(ue.load_asset(NOISE), NOISE),
                       sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    connect(uv, noise, "UVs")
    vertex = graph.node("VertexColor", 200, 3050)
    values = [graph.scalar(n, v, 200, 3200 + 90 * i) for i, (n, v) in enumerate(
        (("EdgeWidthM", 1.5), ("EdgeDust", 0.25), ("EdgeStrength", 1.0)))]
    node = graph.custom("Landscape on the road edge", 800, 2400, F32.CMOT_FLOAT3, CODE, (
        ("Edge", vertex, "R"), ("Noise", noise, "RGB"), ("Road", *roots["color"]), ("RoadNormal", *roots["normal"]),
        ("RoadRough", *roots["roughness"]), ("RoadAO", *roots["ao"]), ("Ground", rvt, "BaseColor"), *ground,
        ("Width", values[0]), ("Dust", values[1]), ("Strength", values[2])),
        (("OutNormal", F32.CMOT_FLOAT3), ("OutRough", F32.CMOT_FLOAT1), ("OutAO", F32.CMOT_FLOAT1)))
    for i, (key, out) in enumerate((("color", ""), ("normal", "OutNormal"), ("roughness", "OutRough"), ("ao", "OutAO"))):
        switch = graph.node("StaticSwitchParameter", 1150, 2400 + 170 * i, parameter_name="EdgeBlendOn", group="Edge",
                            default_value=True)
        connect(node, switch, "True", out)
        connect(roots[key][0], switch, "False", roots[key][1])
        if not EDIT.connect_material_property(switch, "", props[key]):
            raise RuntimeError("Cannot connect " + key)
    EDIT.recompile_material(master)
