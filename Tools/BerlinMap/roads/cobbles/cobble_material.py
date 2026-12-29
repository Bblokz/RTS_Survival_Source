"""Build the unsaved Berlin road material test copy in Unreal 5.5."""

import json
from pathlib import Path

import unreal as ue

from cobble_settings import (ATLAS_MIP, FAR_MIP_FILTER, FAR_NORMAL_BOOST, GUTTERS, GUTTER_FEATHER_M,
                             HEIGHT_BOTTOM_M, HEIGHT_TOP_M, M_A_SETT_BED_M, NEAR_MIP_FILTER,
                             NORMAL_STRENGTH, RAIL_CLEAR_M, RAIL_FEATHER_M, TIER_SET, TILE_M, TIERS)

HERE = Path(__file__).resolve().parent
ROAD_DIR = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads"
LIVE_MASTER = ROAD_DIR + "/M_BerlinRoad"
TMP_DIR = "/Game/__CobbleTmp"
EDIT = ue.MaterialEditingLibrary
SAMPLER = ue.MaterialSamplerType
WRAP = ue.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS
MIP = ue.TextureMipValueMode
F32 = ue.CustomMaterialOutputType
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
PROPS = {
    "color": ue.MaterialProperty.MP_BASE_COLOR,
    "normal": ue.MaterialProperty.MP_NORMAL,
    "roughness": ue.MaterialProperty.MP_ROUGHNESS,
    "ao": ue.MaterialProperty.MP_AMBIENT_OCCLUSION,
}
TEXTURE_PARAMETERS = ("BaseColorMap", "NormalMap", "MaskMap")
ROAD_SCALARS = ("SettsGrade", "SettsBrightness", "SettsSaturation", "SettsContrast", "SettsLumaMid",
                "MacroScale", "MacroDark", "MacroBright")
ROAD_VECTORS = ("Tint", "SettsTint")
DETAILS = {"BC": "CobbleColor", "N": "CobbleNormal", "RAOH": "CobbleRAOH", "H": "CobbleHeight"}

POM = """
// Stable footprint across occlusion steps, with light prefiltering of the stone detail.
float footprint = lerp(NEAR_MIP_FILTER, FAR_MIP_FILTER, smoothstep(2000.0, 5500.0, DistCm));
GradX = D_UV_X * footprint;
GradY = D_UV_Y * footprint;
float viewZ = saturate(Eye.z);
float angleFade = smoothstep(0.08, 0.38, viewZ);
[branch]
if (Fade > 0.0 && RoadMask > 0.5 && Allow > 0.0 && DepthCm > 0.0 && angleFade > 0.0)
{
    int steps = (int)round(lerp(24.0, 9.0, smoothstep(0.35, 0.80, viewZ)));
    float layer = rcp((float)steps);
    // DepthCm sets the nominal joint relief. The texture stores a wider physical
    // slab for settling and stone-to-stone offset, referenced to road Z = 0.
    float2 ray = Eye.xy / max(viewZ, 0.10) * (HEIGHT_SPAN / max(TileM, 0.1))
                 * (DepthCm / 4.0) * Fade * angleFade * Allow;
    float2 start = UV + ray * (1.0 - HEIGHT_REFERENCE);
    float lo = 0.0, hi = 0.0;
    float above = HeightTex.SampleGrad(
        GetMaterialSharedSampler(HeightTexSampler, Material.Wrap_WorldGroupSettings),
        start, GradX, GradY).r - 1.0;
    float below = above;
    [loop]
    for (int i = 0; i < steps && below < 0.0; ++i)
    {
        lo = hi;
        above = below;
        hi = (i + 1) * layer;
        below = hi - 1.0 + HeightTex.SampleGrad(
            GetMaterialSharedSampler(HeightTexSampler, Material.Wrap_WorldGroupSettings),
            start - ray * hi, GradX, GradY).r;
    }
    // Keep a bracket around the first hit. Guard the secant against sampling
    // repeatedly near one end when a footprint straddles a joint.
    [unroll]
    for (int j = 0; j < 3; ++j)
    {
        float fraction = clamp(-above / max(below - above, 1e-6), 0.18, 0.82);
        float mid = lerp(lo, hi, fraction);
        float hit = mid - 1.0 + HeightTex.SampleGrad(
            GetMaterialSharedSampler(HeightTexSampler, Material.Wrap_WorldGroupSettings),
            start - ray * mid, GradX, GradY).r;
        if (hit < 0.0)
        {
            lo = mid;
            above = hit;
        }
        else
        {
            hi = mid;
            below = hit;
        }
    }
    return start - ray * lerp(lo, hi, saturate(-above / max(below - above, 1e-6)));
}
return UV;
""".replace("HEIGHT_SPAN", str(HEIGHT_TOP_M - HEIGHT_BOTTOM_M)).replace(
    "HEIGHT_REFERENCE", str(-HEIGHT_BOTTOM_M / (HEIGHT_TOP_M - HEIGHT_BOTTOM_M))).replace(
    "NEAR_MIP_FILTER", str(NEAR_MIP_FILTER)).replace("FAR_MIP_FILTER", str(FAR_MIP_FILTER))


def need(obj, description):
    if obj is None:
        raise RuntimeError("Missing " + description)
    return obj


def connect(source, target, input_name, output_name=""):
    if not EDIT.connect_material_expressions(source, output_name, target, input_name):
        raise RuntimeError(f"Cannot connect {source.get_name()}.{output_name} "
                           f"to {target.get_name()}.{input_name}")


class Graph:
    def __init__(self, material):
        self.material = material

    def node(self, kind, x, y, **properties):
        cls = getattr(ue, "MaterialExpression" + kind)
        node = need(EDIT.create_material_expression(self.material, cls, x, y), kind)
        for key, value in properties.items():
            node.set_editor_property(key, value)
        return node

    def custom(self, label, x, y, output_type, code, inputs, outputs=()):
        node = self.node("Custom", x, y, description=label, code=code, output_type=output_type)
        pins = []
        for name, *_ in inputs:
            pin = ue.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        node.set_editor_property("inputs", pins)
        if outputs:
            additional = []
            for name, kind in outputs:
                pin = ue.CustomOutput()
                pin.set_editor_property("output_name", name)
                pin.set_editor_property("output_type", kind)
                additional.append(pin)
            node.set_editor_property("additional_outputs", additional)
        for name, source, *out in inputs:
            connect(source, node, name, *out)
        return node

    def scalar(self, name, value, x, y):
        return self.node("ScalarParameter", x, y, parameter_name=name, default_value=value, group="Cobble")

    def vector(self, name, rgb, x, y):
        return self.node("VectorParameter", x, y, parameter_name=name, group="Cobble",
                         default_value=ue.LinearColor(*rgb, 1.0))

    def toggle(self, enhanced, original, x, y):
        node = self.node("StaticSwitchParameter", x, y, parameter_name="CobbleOn", group="Cobble",
                         default_value=False)
        connect(enhanced[0], node, "True", enhanced[1])
        connect(original[0], node, "False", original[1])
        return node


def import_tiles(directory, source=HERE / "out"):
    destination = {}
    compression = ue.TextureCompressionSettings
    kinds = {"BC": (compression.TC_DEFAULT, True), "N": (compression.TC_NORMALMAP, False),
             "RAOH": (compression.TC_BC7, False), "H": (compression.TC_GRAYSCALE, False)}
    tasks = []
    for family in TIER_SET:
        for suffix, (codec, _) in kinds.items():
            name = f"T_Cobble_{family}_{suffix}"
            path = source / (name + ".png")
            if not path.is_file():
                raise FileNotFoundError(path)
            factory = ue.TextureFactory()
            factory.set_editor_property("compression_settings", codec)
            task = ue.AssetImportTask()
            task.filename = str(path)
            task.destination_path = directory
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = False
            task.factory = factory
            tasks.append((family, suffix, name, task))
    TOOLS.import_asset_tasks([task for *_, task in tasks])
    for family, suffix, name, task in tasks:
        codec, srgb = kinds[suffix]
        asset_path = task.imported_object_paths[0] if task.imported_object_paths else directory + "/" + name
        tex = need(ue.load_asset(asset_path), asset_path)
        tex.set_editor_property("virtual_texture_streaming", False)
        tex.set_editor_property("compression_settings", codec)
        tex.set_editor_property("srgb", srgb)
        tex.set_editor_property("never_stream", True)
        if suffix == "N":
            tex.set_editor_property("flip_green_channel", False)
        if suffix in ("RAOH", "H"):
            tex.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        destination.setdefault(family, {})[suffix] = tex
    return destination


def live_nodes(material):
    roots = {key: (need(EDIT.get_material_property_input_node(material, prop), key),
                   EDIT.get_material_property_input_node_output_name(material, prop))
             for key, prop in PROPS.items()}
    todo = [src for src, _ in roots.values()]
    visited = set()
    atlas = {}
    grade = None
    while todo:
        node = todo.pop()
        if node is None or node.get_path_name() in visited:
            continue
        visited.add(node.get_path_name())
        todo.extend(EDIT.get_inputs_for_material_expression(material, node))
        if isinstance(node, ue.MaterialExpressionTextureSampleParameter2D):
            atlas[str(node.get_editor_property("parameter_name"))] = node
        if isinstance(node, ue.MaterialExpressionCustom) and node.get_editor_property("description") == "Setts grade":
            grade = node
    if grade is None or any(key not in atlas for key in TEXTURE_PARAMETERS):
        raise RuntimeError("The live master no longer has the expected atlas and Setts grade inputs")
    return roots, atlas, grade


def coordinates(graph):
    uv = graph.node("TextureCoordinate", -2960, 1150, coordinate_index=0)
    world = graph.node("WorldPosition", -2960, 1370)
    world_xy = graph.node("ComponentMask", -2760, 1370, r=True, g=True, b=False, a=False)
    connect(world, world_xy, "")
    width = graph.scalar("RoadWidthM", 16.8, -2970, 1500)
    length = graph.scalar("RoadLengthM", 40.0, -2970, 1600)
    tile = graph.scalar("CobbleTile", TILE_M, -2970, 1700)
    gutter = graph.vector("CobbleGutter", (0.0, 0.0, 0.0), -2970, 1800)
    layout = graph.custom("Metre UV, phase warp and atlas feature protection", -2500, 1100, F32.CMOT_FLOAT3, f"""
float2 xy = WorldXY * 0.01;
float2 drift;
drift.x = 0.32 * sin(dot(xy, float2(0.31, 0.23))) + 0.13 * sin(dot(xy, float2(-0.46, 0.39)));
drift.y = 0.16 * sin(dot(xy, float2(0.21, -0.34)) + 1.2) + 0.08 * sin(dot(xy, float2(0.48, 0.29)));
float d = abs(UV.x - 0.5) * Width;
float allow = smoothstep(0.0, {GUTTER_FEATHER_M}, max(Gutter.x - d, d - Gutter.y));
if (Gutter.z == 1.0)
{{
    // Keep the entire asphalt shoulder, including exposed patch stones.
    float railDistance = min(abs(d - 0.8325), abs(d - 2.2675));
    allow *= smoothstep(0.0, {GUTTER_FEATHER_M}, {M_A_SETT_BED_M} - d)
             * smoothstep({RAIL_CLEAR_M}, {RAIL_CLEAR_M + RAIL_FEATHER_M}, railDistance);
}}
if (Gutter.z == 2.0)
{{
    // The D_A cover is at s=36 m, d=0. Leave its filtered rim intact.
    float manhole = length(float2(d, (frac(UV.y) - 0.9) * LengthM));
    allow *= smoothstep(0.34, 0.42, manhole);
}}
return float3((UV * float2(Width, LengthM) + drift) / max(TileM, 0.1), allow);
""", (("UV", uv), ("WorldXY", world_xy), ("Width", width), ("LengthM", length),
      ("TileM", tile), ("Gutter", gutter)))
    primary = graph.node("ComponentMask", -2240, 1060, r=True, g=True, b=False, a=False)
    allow = graph.node("ComponentMask", -2240, 1200, r=False, g=False, b=True, a=False)
    connect(layout, primary, "")
    connect(layout, allow, "")
    return uv, world, world_xy, tile, primary, allow


def parallax(graph, world, tile, primary, allow, atlas_mask, height_tex):
    cam_pos = graph.node("CameraPositionWS", -2880, 2080)
    distance = graph.node("Distance", -2630, 2080)
    connect(cam_pos, distance, "A")
    connect(world, distance, "B")
    near = graph.scalar("CobbleFadeStartM", 25.0, -2880, 2200)
    far = graph.scalar("CobbleFadeEndM", 60.0, -2880, 2300)
    fade = graph.custom("Parallax distance fade", -2400, 2080, F32.CMOT_FLOAT1,
                        "return 1.0 - smoothstep(NearM, max(FarM, NearM + 0.01), DistCm * 0.01);",
                        (("DistCm", distance), ("NearM", near), ("FarM", far)))
    eye = graph.node("CameraVectorWS", -2880, 2440)
    tangent = graph.node("Transform", -2630, 2440,
                         transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                         transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    connect(eye, tangent, "")
    dx = graph.node("DDX", -2160, 1370)
    dy = graph.node("DDY", -2160, 1490)
    connect(primary, dx, "")
    connect(primary, dy, "")
    depth = graph.scalar("CobbleDepthCm", 4.0, -2160, 2300)
    pom = graph.custom("Cobble POM, 9-24 steps with 3 bracket refinements", -1870, 1140, F32.CMOT_FLOAT2,
                       POM, (("UV", primary), ("D_UV_X", dx), ("D_UV_Y", dy), ("Allow", allow),
                             ("Eye", tangent), ("TileM", tile), ("Fade", fade), ("RoadMask", atlas_mask, "B"),
                             ("DepthCm", depth), ("DistCm", distance), ("HeightTex", height_tex)),
                       (("GradX", F32.CMOT_FLOAT2), ("GradY", F32.CMOT_FLOAT2)))
    return pom, distance


def detail_samples(graph, textures, inputs, atlas_mask):
    _, world, world_xy, tile, primary, allow = inputs
    types = (SAMPLER.SAMPLERTYPE_COLOR, SAMPLER.SAMPLERTYPE_NORMAL,
             SAMPLER.SAMPLERTYPE_LINEAR_COLOR, SAMPLER.SAMPLERTYPE_LINEAR_GRAYSCALE)
    objects = []
    for i, ((suffix, name), kind) in enumerate(zip(DETAILS.items(), types)):
        objects.append(graph.node("TextureObjectParameter", -2250, 1750 + i * 120,
                                  parameter_name=name, group="Cobble", texture=textures[suffix],
                                  sampler_type=kind, sampler_source=WRAP))
    pom, distance = parallax(graph, world, tile, primary, allow, atlas_mask, objects[-1])
    samples = []
    for i, (texture, kind) in enumerate(zip(objects[:3], types[:3])):
        sample = graph.node("TextureSample", -1530, 1140 + i * 230, sampler_type=kind, sampler_source=WRAP,
                            mip_value_mode=MIP.TMVM_DERIVATIVE, automatic_view_mip_bias=False)
        connect(texture, sample, "Tex")
        connect(pom, sample, "UVs")
        connect(pom, sample, "DDX(UVs)", "GradX")
        connect(pom, sample, "DDY(UVs)", "GradY")
        samples.append(sample)
    macro_uv = graph.custom("Rotated 10.7 m height variation", -1840, 1830, F32.CMOT_FLOAT2, """
float2 xy = WorldXY * 0.01;
return float2(dot(xy, float2(0.85, -0.526)), dot(xy, float2(0.526, 0.85))) / 10.7 + float2(0.13, 0.37);
""", (("WorldXY", world_xy),))
    macro = graph.node("TextureSample", -1530, 1820, sampler_type=types[2], sampler_source=WRAP,
                       mip_value_mode=MIP.TMVM_MIP_LEVEL, const_mip_value=7, automatic_view_mip_bias=False)
    connect(objects[2], macro, "Tex")
    connect(macro_uv, macro, "UVs")
    return (*samples, macro, distance)


def enhanced_outputs(graph, atlas, inputs, samples, original_spec):
    uv, _, _, _, _, allow = inputs
    color, normal, packed, macro, distance = samples
    base = atlas["BaseColorMap"]
    mask = atlas["MaskMap"]
    low = graph.node("TextureSampleParameter2D", -1250, 910, parameter_name="BaseColorMap",
                     texture=base.get_editor_property("texture"), sampler_type=base.get_editor_property("sampler_type"),
                     sampler_source=base.get_editor_property("sampler_source"), mip_value_mode=MIP.TMVM_MIP_LEVEL,
                     const_mip_value=ATLAS_MIP, automatic_view_mip_bias=False)
    connect(uv, low, "UVs")
    scale = graph.vector("CobbleColorScale", (1.0, 1.0, 1.0), -1240, 1120)
    coverage = graph.custom("Height-cut atlas mask", -1210, 1370, F32.CMOT_FLOAT1, """
float edge = RoadMask + 0.25 * (Height - 0.57);
return RoadMask <= 0.5 ? 0.0 : Allow * smoothstep(0.51, 0.77, edge);
""", (("RoadMask", mask, "B"), ("Height", packed, "B"), ("Allow", allow)))
    color_mix = graph.custom("Atlas stains over cobble colour", -870, 900, F32.CMOT_FLOAT3, """
float breakup = clamp(1.0 + 1.6 * (BroadHeight - 0.57), 0.88, 1.12);
float3 cobble = saturate(Detail * AtlasLow * ColorScale * breakup);
return lerp(AtlasFull, cobble, Coverage);
""", (("Detail", color, "RGB"), ("AtlasLow", low, "RGB"), ("AtlasFull", base, "RGB"),
      ("ColorScale", scale), ("BroadHeight", macro, "B"), ("Coverage", coverage)))
    strength = graph.scalar("CobbleNormalStrength", NORMAL_STRENGTH, -1250, 1840)
    far_strength = graph.scalar("CobbleFarNormalBoost", FAR_NORMAL_BOOST, -1250, 1950)
    normal_mix = graph.custom("Cobble normals with far boost", -870, 1230, F32.CMOT_FLOAT3, """
float range = smoothstep(2500.0, 7500.0, DistCm);
float boost = Strength * lerp(1.0, FarBoost, range);
float3 cobble = normalize(float3(Detail.xy * boost, max(Detail.z, 1e-4)));
return lerp(Atlas, cobble, Coverage);
""", (("Detail", normal, "RGB"), ("Atlas", atlas["NormalMap"], "RGB"),
      ("Coverage", coverage), ("DistCm", distance), ("Strength", strength), ("FarBoost", far_strength)))
    rough_mix = graph.custom("Cobble roughness and distant relief variance", -870, 1510, F32.CMOT_FLOAT1, """
float variance = max(MeanSlopeEnergy - dot(DetailNormal.xy, DetailNormal.xy), 0.0);
float filtered = sqrt(saturate(Detail * Detail + 0.24 * variance));
return lerp(Atlas, filtered, Coverage);
""", (("Detail", packed, "R"), ("Atlas", mask, "R"), ("MeanSlopeEnergy", packed, "A"),
      ("DetailNormal", normal, "RGB"), ("Coverage", coverage)))
    spec_mix = graph.custom("Cobble crown specular", -870, 1640, F32.CMOT_FLOAT1, """
float crown = 1.0 - smoothstep(0.63, 0.84, Rough);
float distanceFade = lerp(1.0, 0.45, smoothstep(2500.0, 7500.0, DistCm));
return lerp(Atlas, 0.23 * crown * distanceFade, Coverage);
""", (("Rough", packed, "R"), ("Atlas", *original_spec), ("DistCm", distance),
      ("Coverage", coverage)))
    ao_mix = graph.node("LinearInterpolate", -870, 1760)
    connect(mask, ao_mix, "A", "G")
    connect(packed, ao_mix, "B", "G")
    connect(coverage, ao_mix, "Alpha")
    return {"color": color_mix, "normal": normal_mix, "roughness": rough_mix,
            "ao": ao_mix, "specular": spec_mix}


def build(DIR, name, source=HERE / "out"):
    """Create a fresh, unsaved master using the actual live master as its source."""
    if not (DIR == TMP_DIR or DIR.startswith(TMP_DIR + "/")) or "/" in name:
        raise ValueError(f"Use a new asset name inside {TMP_DIR}")
    if ue.EditorAssetLibrary.does_asset_exist(DIR + "/" + name):
        raise RuntimeError("Test master already exists in this session: " + name)
    live = need(ue.load_asset(LIVE_MASTER), LIVE_MASTER)
    master = need(TOOLS.duplicate_asset(name, DIR, live), name)
    roots, atlas, grade = live_nodes(master)
    graph = Graph(master)
    tiles = import_tiles(DIR, source)
    inputs = coordinates(graph)
    samples = detail_samples(graph, tiles["Setts"], inputs, atlas["MaskMap"])
    spec_prop = ue.MaterialProperty.MP_SPECULAR
    spec = EDIT.get_material_property_input_node(master, spec_prop)
    if spec is None:
        roots["specular"] = (graph.node("Constant", -1260, 2050, r=0.5), "")
    else:
        roots["specular"] = (spec, EDIT.get_material_property_input_node_output_name(master, spec_prop))
    enhanced = enhanced_outputs(graph, atlas, inputs, samples, roots["specular"])
    # Leave the actual grade, Tint and world noise chain in place.
    color = graph.toggle((enhanced["color"], ""), (atlas["BaseColorMap"], "RGB"), -430, 970)
    connect(color, grade, "C")
    for i, key in enumerate(("normal", "roughness", "ao", "specular")):
        switch = graph.toggle((enhanced[key], ""), roots[key], -420, 1200 + i * 200)
        if not EDIT.connect_material_property(switch, "", spec_prop if key == "specular" else PROPS[key]):
            raise RuntimeError("Cannot connect " + key)
    master.set_editor_property("used_with_nanite", True)
    EDIT.recompile_material(master)
    return master


def build_instances(master, calibration_path=HERE / "out" / "color_metrics.json"):
    """Carry over effective live values, then enable the detail permutation on each road tier."""
    directory = master.get_path_name().rsplit("/", 1)[0]
    calibration = json.loads(calibration_path.read_text(encoding="utf-8"))
    pairs = {}
    for tier, (width, length, family) in TIERS.items():
        name = f"MI_BerlinRoadCobble_{tier}"
        old = need(ue.load_asset(f"{ROAD_DIR}/MI_BerlinRoad_{tier}"), "live " + tier)
        new = need(TOOLS.create_asset(name, directory, ue.MaterialInstanceConstant,
                                      ue.MaterialInstanceConstantFactoryNew()), name)
        EDIT.set_material_instance_parent(new, master)
        for key in TEXTURE_PARAMETERS:
            value = need(EDIT.get_material_instance_texture_parameter_value(old, key), tier + " " + key)
            EDIT.set_material_instance_texture_parameter_value(new, key, value)
        for key in ROAD_SCALARS:
            EDIT.set_material_instance_scalar_parameter_value(
                new, key, EDIT.get_material_instance_scalar_parameter_value(old, key))
        for key in ROAD_VECTORS:
            EDIT.set_material_instance_vector_parameter_value(
                new, key, EDIT.get_material_instance_vector_parameter_value(old, key))
        for suffix, param in DETAILS.items():
            texture = need(ue.load_asset(f"{directory}/T_Cobble_{family}_{suffix}"), family + " " + suffix)
            EDIT.set_material_instance_texture_parameter_value(new, param, texture)
        for key, value in (("RoadWidthM", width), ("RoadLengthM", length)):
            EDIT.set_material_instance_scalar_parameter_value(new, key, value)
        gain = calibration[tier]["color_scale"]
        EDIT.set_material_instance_vector_parameter_value(new, "CobbleColorScale", ue.LinearColor(*gain, 1.0))
        gutter = (*GUTTERS[tier], {"D_A": 2.0, "M_A": 1.0, "S_A": 0.0}[tier])
        EDIT.set_material_instance_vector_parameter_value(new, "CobbleGutter", ue.LinearColor(*gutter, 1.0))
        EDIT.set_material_instance_static_switch_parameter_value(new, "CobbleOn", True)
        EDIT.update_material_instance(new)
        if not EDIT.get_material_instance_static_switch_parameter_value(new, "CobbleOn"):
            raise RuntimeError(name + " could not enable CobbleOn")
        pairs[tier] = (old, new)
    return pairs



