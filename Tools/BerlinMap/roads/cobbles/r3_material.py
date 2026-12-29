"""Unsaved master and tier instances for the three lean shader permutations."""

import json

import unreal as ue

from cobble_material import (EDIT, F32, Graph, LIVE_MASTER, PROPS, ROAD_DIR, ROAD_SCALARS,
                             ROAD_VECTORS, SAMPLER, TEXTURE_PARAMETERS, TMP_DIR, TOOLS,
                             live_nodes, connect, need)
from cobble_settings import ATLAS_MIP, GUTTERS, TIERS, TIER_SET, TILE_M
from r3_settings import (DEPTH_M, DETAIL_GRADIENT, FADE_END, FADE_START, GUTTER_NORMAL,
                         HEIGHT_REFERENCE, SPECULAR)
from pack_paths import PACKED, REFERENCE

DETAILS = {"CA": ("CobbleColorAO", SAMPLER.SAMPLERTYPE_COLOR),
           "NRH": ("CobbleNormalRoughHeight", SAMPLER.SAMPLERTYPE_LINEAR_COLOR),
           "H": ("CobbleSearchHeight", SAMPLER.SAMPLERTYPE_LINEAR_GRAYSCALE)}

SHORT_SEARCH = """
        int count = Eye.z >= 0.72 ? 4 : 6;
        float2 start = uv + ray * (1.0 - HEIGHT_REFERENCE);
        float stepSize = rcp((float)count);
        float t = 0.0;
        float lo = -0.5;
        float hi = lo;
        // The extra mip prefilters the thin joints for the coarser bracket.
        [loop]
        for (int i = 0; i < count; ++i)
        {
            t += stepSize;
            hi = t - 1.0 + HeightTex.SampleGrad(
                GetMaterialSharedSampler(HeightTexSampler, Material.Wrap_WorldGroupSettings),
                start - ray * t, dx * 2.0, dy * 2.0).r;
            if (hi >= 0.0) break;
            lo = hi;
        }
        float root = t - stepSize * saturate(hi / max(hi - lo, 1e-4));
        uv = start - ray * root;
"""

OFFSET_ONLY = """
        half h0 = Packed.SampleGrad(
            GetMaterialSharedSampler(PackedSampler, Material.Wrap_WorldGroupSettings), uv, dx, dy).a;
        half h1 = Packed.SampleGrad(
            GetMaterialSharedSampler(PackedSampler, Material.Wrap_WorldGroupSettings),
            uv + ray * (h0 - HEIGHT_REFERENCE), dx, dy).a;
        uv += ray * (h1 - HEIGHT_REFERENCE);
"""


def layer_code(variant):
    offset = ""
    if variant in ("A", "B"):
        offset = f"""
    float3 relativeM = Relative * 0.01;
    float distance2 = dot(relativeM, relativeM);
    [branch]
    if (distance2 < {FADE_END ** 2})
    {{
        half fade = saturate(({FADE_END} - sqrt(distance2)) * {1 / (FADE_END - FADE_START)});
        half3 Eye = TransformWorldVectorToTangent(Parameters.TangentToWorld, Parameters.CameraVector);
        float2 ray = Eye.xy * ({DEPTH_M / TILE_M} * fade / max(Eye.z, 0.55));
{SHORT_SEARCH if variant == "A" else OFFSET_ONLY}
    }}
"""
        offset = offset.replace("HEIGHT_REFERENCE", str(HEIGHT_REFERENCE))
    return f"""
float d = abs(UV.x - 0.5) * Layout.x;
half gutterDist = max(Layout.y - d, d - Layout.z);
half clearance = gutterDist;
// Static tier inputs remove protection for features absent on this piece.
if (HasRails > 0.0)
{{
    half rail = min(abs(d - 0.8325), abs(d - 2.2675));
    clearance = min(clearance, min((rail - 0.105) * (0.075 / 0.065), 3.2 - d));
}}
if (HasCover > 0.0)
{{
    float2 cover = float2(d, (frac(UV.y) - 0.9) * 40.0);
    // Squared radius avoids a sqrt and gives the same protected core.
    clearance = min(clearance, (dot(cover, cover) - 0.1156) * (0.075 / 0.0608));
}}
half alpha = saturate((Mask.b - 0.5) * 4.0) * saturate(clearance * (1.0 / 0.075));
half gutter = saturate(-gutterDist * 25.0) * (HasRails + HasCover);
OutNormal = half3(AtlasNormal.xy * (1.0 + {GUTTER_NORMAL} * gutter), AtlasNormal.z);
OutRoughAO = Mask.rg;
OutSpec = AtlasSpec;
half3 color = AtlasColor;
[branch]
if (alpha > 0.0)
{{
    float2 uv = DetailUV;
    float2 dx = GradX * {DETAIL_GRADIENT};
    float2 dy = GradY * {DETAIL_GRADIENT};
{offset}
    half4 detail = ColorAO.SampleGrad(
        GetMaterialSharedSampler(ColorAOSampler, Material.Wrap_WorldGroupSettings), uv, dx, dy);
    half4 surface = Packed.SampleGrad(
        GetMaterialSharedSampler(PackedSampler, Material.Wrap_WorldGroupSettings), uv, dx, dy);
    half2 xy = surface.rg * 2.0 - 1.0;
    half3 n = half3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
    // Mip 3 of the road atlas gives stains without the old painted stones.
    color = lerp(color, AtlasLow * detail.rgb * Gain, alpha);
    OutNormal = lerp(OutNormal, n, alpha);
    OutRoughAO = lerp(Mask.rg, half2(surface.b, detail.a), alpha);
    OutSpec = lerp(AtlasSpec, {SPECULAR}, alpha);
}}
return color;
"""


def import_packed(directory):
    codecs = ue.TextureCompressionSettings
    result = {}
    tasks = []
    for family in TIER_SET:
        for key in DETAILS:
            stem = f"T_Cobble_{family}_{key}"
            path = REFERENCE / "out" / (stem + ".png") if key == "H" else PACKED / (stem + ".dds")
            if not path.is_file():
                raise FileNotFoundError(path)
            # H is the preserved single-channel search map, used only by A.
            codec = {"CA": codecs.TC_DEFAULT, "NRH": codecs.TC_BC7, "H": codecs.TC_GRAYSCALE}[key]
            factory = ue.TextureFactory()
            factory.set_editor_property("compression_settings", codec)
            task = ue.AssetImportTask()
            task.filename = str(path)
            task.destination_path = directory
            task.destination_name = stem
            task.automated = True
            task.save = False
            task.replace_existing = False
            task.factory = factory
            tasks.append((family, key, codec, task))
    TOOLS.import_asset_tasks([task for *_, task in tasks])
    for family, key, codec, task in tasks:
        tex = need(task.get_objects()[0] if task.get_objects() else None, task.filename)
        tex.set_editor_property("virtual_texture_streaming", False)
        tex.set_editor_property("compression_settings", codec)
        tex.set_editor_property("srgb", key == "CA")
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE
                                if key == "H" else ue.TextureMipGenSettings.TMGS_LEAVE_EXISTING_MIPS)
        result.setdefault(family, {})[key] = tex
    return result


def build(variant, tiles, directory=None, name=None):
    if variant not in ("A", "B", "C"):
        raise ValueError(f"Unknown lean cobble variant {variant}")
    directory = directory or f"{TMP_DIR}/{variant}"
    name = name or f"M_BerlinRoadCobbleTest_{variant}"
    if ue.EditorAssetLibrary.does_asset_exist(directory + "/" + name):
        raise RuntimeError(f"Test master already exists in this session: {name}")
    master = need(TOOLS.duplicate_asset(name, directory, need(ue.load_asset(LIVE_MASTER), LIVE_MASTER)), name)
    roots, atlas, grade = live_nodes(master)
    graph = Graph(master)
    props = {**PROPS, "specular": ue.MaterialProperty.MP_SPECULAR}
    spec = EDIT.get_material_property_input_node(master, props["specular"])
    roots["specular"] = ((spec, EDIT.get_material_property_input_node_output_name(master, props["specular"]))
                         if spec else (graph.node("Constant", -2250, 1700, r=0.5), ""))

    uv = graph.node("TextureCoordinate", -3050, 900, coordinate_index=0)
    layout = graph.vector("CobbleLayout", (16.8, 2.9, 3.5), -3050, 1070)
    detail_uv = graph.custom("Metre UV", -2760, 900, F32.CMOT_FLOAT2,
                             f"return UV * float2(Layout.x, 40.0) * {1 / TILE_M};",
                             (("UV", uv), ("Layout", layout)))
    dx, dy = graph.node("DDX", -2450, 900), graph.node("DDY", -2450, 1030)
    connect(detail_uv, dx, "")
    connect(detail_uv, dy, "")
    objects = {}
    for i, key in enumerate(("CA", "NRH", "H") if variant == "A" else ("CA", "NRH")):
        parameter, sampler = DETAILS[key]
        objects[key] = graph.node("TextureObjectParameter", -2470, 1320 + i * 170,
                                  parameter_name=parameter, sampler_type=sampler, texture=tiles["Setts"][key])
    base = atlas["BaseColorMap"]
    low = graph.node("TextureSampleParameter2D", -2440, 700, parameter_name="BaseColorMap",
                     texture=base.get_editor_property("texture"), sampler_type=base.get_editor_property("sampler_type"),
                     sampler_source=base.get_editor_property("sampler_source"),
                     mip_value_mode=ue.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=ATLAS_MIP,
                     automatic_view_mip_bias=False)
    connect(uv, low, "UVs")
    gain = graph.vector("CobbleGain", (1.0, 1.0, 1.0), -2440, 1150)
    inputs = [("UV", uv), ("Layout", layout), ("DetailUV", detail_uv), ("GradX", dx), ("GradY", dy),
              ("Mask", atlas["MaskMap"], "RGB"), ("AtlasColor", atlas["BaseColorMap"], "RGB"),
              ("AtlasNormal", atlas["NormalMap"], "RGB"), ("AtlasLow", low, "RGB"), ("AtlasSpec", *roots["specular"]),
              ("ColorAO", objects["CA"]), ("Packed", objects["NRH"]), ("Gain", gain)]
    zero = graph.node("Constant", -3050, 1300, r=0.0)
    one = graph.node("Constant", -3050, 1400, r=1.0)
    for i, feature in enumerate(("HasRails", "HasCover")):
        switch = graph.node("StaticSwitchParameter", -2750, 1360 + i * 165, parameter_name="Cobble" + feature,
                            group="Cobble", default_value=False)
        connect(one, switch, "True")
        connect(zero, switch, "False")
        inputs.append((feature, switch))
    if variant != "C":
        relative = graph.node("WorldPosition", -3030, 2100,
                              world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
        inputs.append(("Relative", relative))
    if variant == "A":
        inputs.append(("HeightTex", objects["H"]))
    detail = graph.custom(f"Cobble {variant}", -1760, 960, F32.CMOT_FLOAT3, layer_code(variant), inputs,
                          (("OutNormal", F32.CMOT_FLOAT3), ("OutRoughAO", F32.CMOT_FLOAT2),
                           ("OutSpec", F32.CMOT_FLOAT1)))
    channel_nodes = {}
    for i, key in enumerate(("roughness", "ao")):
        channel = graph.node("ComponentMask", -1410, 1380 + 145 * i, r=i == 0, g=i == 1, b=False, a=False)
        connect(detail, channel, "", "OutRoughAO")
        channel_nodes[key] = (channel, "")
    color = graph.toggle((detail, ""), (atlas["BaseColorMap"], "RGB"), -430, 970)
    connect(color, grade, "C")
    enhanced = {"normal": (detail, "OutNormal"), "specular": (detail, "OutSpec"), **channel_nodes}
    for i, (key, output) in enumerate(enhanced.items()):
        switch = graph.toggle(output, roots[key], -410, 1230 + 180 * i)
        if not EDIT.connect_material_property(switch, "", props[key]):
            raise RuntimeError("Cannot connect " + key)
    master.set_editor_property("used_with_nanite", True)
    EDIT.recompile_material(master)
    return master


def instances(variant, master, tiles):
    gains = json.loads((PACKED / "calibration.json").read_text(encoding="utf-8"))
    directory = f"{TMP_DIR}/{variant}"
    result = {}
    for tier, (width, _, family) in TIERS.items():
        old = need(ue.load_asset(f"{ROAD_DIR}/MI_BerlinRoad_{tier}"), tier)
        name = f"MI_BerlinRoadCobble_{variant}_{tier}"
        material = need(TOOLS.create_asset(name, directory, ue.MaterialInstanceConstant,
                                           ue.MaterialInstanceConstantFactoryNew()), name)
        EDIT.set_material_instance_parent(material, master)
        for params, getter, setter in (
                (TEXTURE_PARAMETERS, EDIT.get_material_instance_texture_parameter_value,
                 EDIT.set_material_instance_texture_parameter_value),
                (ROAD_SCALARS, EDIT.get_material_instance_scalar_parameter_value,
                 EDIT.set_material_instance_scalar_parameter_value),
                (ROAD_VECTORS, EDIT.get_material_instance_vector_parameter_value,
                 EDIT.set_material_instance_vector_parameter_value)):
            for key in params:
                setter(material, key, getter(old, key))
        for key in ("CA", "NRH", "H") if variant == "A" else ("CA", "NRH"):
            EDIT.set_material_instance_texture_parameter_value(material, DETAILS[key][0], tiles[family][key])
        layout = (width, *GUTTERS[tier], 1.0)
        EDIT.set_material_instance_vector_parameter_value(material, "CobbleLayout", ue.LinearColor(*layout))
        EDIT.set_material_instance_vector_parameter_value(
            material, "CobbleGain", ue.LinearColor(*gains[tier]["gain_linear_rgb"], 1.0))
        if tier == "M_A":
            EDIT.set_material_instance_static_switch_parameter_value(material, "CobbleHasRails", True)
        if tier == "D_A":
            EDIT.set_material_instance_static_switch_parameter_value(material, "CobbleHasCover", True)
        EDIT.set_material_instance_static_switch_parameter_value(material, "CobbleOn", True)
        EDIT.update_material_instance(material)
        if not EDIT.get_material_instance_static_switch_parameter_value(material, "CobbleOn"):
            raise RuntimeError(name + " could not enable CobbleOn")
        result[tier] = material
    return result
