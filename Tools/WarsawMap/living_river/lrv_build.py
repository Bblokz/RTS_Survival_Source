"""Builds every asset of the Warsaw riverside objects (headless, can be run again).

    sh Source/Tools/WarsawMap/living_river/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/living_river/lrv_build.py build

Before it: lrv_textures.py, lrv_sounds.py, generate_warsaw_living_river.py in Blender, lrv_pose.py (bounds growth).
Env LRV_ONLY = comma list of textures,materials,meshes,sounds,base,blueprints (default all; fog is part of blueprints and can be made
alone; atlas = that one texture; dustlook = the materials of dust and fog). Env LRV_KEYS = comma list of objects: only these. Only touches HOME below.
BP_WAR_LRV_Base (parent C++ ADestructableEnvActor) holds the only graph; the objects are children with values only.
"""
import json
import os
import sys
import traceback

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
TOOL = ROOT + "Source/Tools/WarsawMap/living_river"
sys.path[:0] = [TOOL, ROOT + "Source/Tools/BerlinMap/ruinkit"]
import lrv_motion as motion        # noqa: E402
import cover_build as cb           # noqa: E402  (component templates of children, nav box, nav area classes)

SAVED = ROOT + "Saved/Warsaw/living_river/"
FBX = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawLivingRiver/FBX/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver"
MESHES, MATERIALS, SOUNDS = HOME + "/Meshes", HOME + "/Materials", HOME + "/Sounds"
CLOCK = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/Motion/MF_BF_MotionClock"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
CUES = "/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_"
COLLAPSE = "/Game/RTS_Survival/Sounds/Settings/Collapse/"
SMOKE = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke"
FOLIAGE = "/Game/RTS_Survival/Blueprints/Environment/WpoTreeFoliage/MasterMats/M_Foilage_00"
WHEAT = "/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/BP_CropField_Wheat"
BASE = HOME + "/BP_WAR_LRV_Base"
STEPS_WANTED = [s for s in os.environ.get("LRV_ONLY", "textures,materials,meshes,sounds,base,blueprints").split(",") if s]

ASSETS, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
REPORT = {"errors": []}

# attenuation: full level within the first distance, silent after both together (cm, from the ground ear)
ATT = {"Att_WAR_LRV_Faint": (800.0, 1600.0), "Att_WAR_LRV": (1200.0, 2300.0), "Att_WAR_LRV_Large": (1800.0, 2700.0)}
ANY, MEDIUM, HEAVY = "ANY_TANK", "MEDIUM_OR_HEAVY_TANK", "HEAVY_TANK"
# attenuation, volume, sound height, shadow, max draw distance, voices of its kind, crushed by, health, crush cue, tip speed, sink depth, sink time
# Tip speed: tall things fall over (0.5), wide ones only lean while they sink (0.1), very long ones go straight down (0.01).
OBJECTS = {
    "HatchCover": ("Att_WAR_LRV", 0.70, 60, True, 14000, 2, MEDIUM, 400, "ScrapMetal", 0.10, 170, 2.6),
    "Gangway": ("Att_WAR_LRV_Large", 0.75, -150, True, 16000, 1, ANY, 250, "ScrapMetal", 0.02, 420, 2.2),
    "FerryCable": ("Att_WAR_LRV_Large", 0.70, 330, True, 18000, 1, ANY, 250, "FenceWood", 0.01, 600, 2.4),
    "BellBuoy": ("Att_WAR_LRV_Large", 0.75, 120, True, 16000, 1, MEDIUM, 500, "ScrapMetal", 0.10, 330, 2.8),
    "RiverGauge": ("Att_WAR_LRV", 0.65, 330, True, 16000, 1, ANY, 300, "FenceWood", 0.45, 620, 2.6),
    "SludgeHeave": ("Att_WAR_LRV", 0.70, 40, False, 12000, 2, ANY, 200, "ScrapMetal", 0.01, 130, 1.6),
    "SignalArm": ("Att_WAR_LRV", 0.75, 600, True, 18000, 1, ANY, 350, "ScrapMetal", 0.50, 640, 2.8),
    "WagonTarp": ("Att_WAR_LRV", 0.65, 280, True, 18000, 2, HEAVY, 900, "ScrapMetal", 0.06, 400, 3.2),
    "ApeCage": ("Att_WAR_LRV_Large", 0.70, 180, True, 16000, 1, MEDIUM, 600, "ScrapMetal", 0.10, 390, 3.0),
    "PragaShrine": ("Att_WAR_LRV_Faint", 0.55, 230, True, 14000, 1, MEDIUM, 500, "Rock", 0.20, 390, 2.8),
    "BathingCabins": ("Att_WAR_LRV", 0.70, 120, True, 16000, 2, ANY, 250, "FenceWood", 0.10, 320, 2.4),
    "GrainConveyor": ("Att_WAR_LRV", 0.65, 200, True, 18000, 1, MEDIUM, 450, "ScrapMetal", 0.06, 520, 2.8),
    "ChaffCyclone": ("Att_WAR_LRV_Large", 0.65, 520, True, 18000, 1, MEDIUM, 500, "ScrapMetal", 0.40, 620, 3.0),
    "HarvestBanner": ("Att_WAR_LRV", 0.65, 650, True, 18000, 2, ANY, 250, "FenceWood", 0.50, 640, 2.6),
    "SteamerAwning": ("Att_WAR_LRV", 0.70, 0, True, 18000, 1, ANY, 250, "FenceWood", 0.01, 420, 2.2),
    "SandBoat": ("Att_WAR_LRV", 0.70, 300, True, 18000, 2, MEDIUM, 400, "FenceWood", 0.06, 720, 3.0),
    "FairwayWisps": ("Att_WAR_LRV_Faint", 0.60, 400, True, 18000, 2, ANY, 250, "FenceWood", 0.03, 620, 2.4),
}
# LRV_KEYS = comma list: only these objects are made (new files, while other editors hold the older ones)
KEYS = [k for k in os.environ.get("LRV_KEYS", "").split(",") if k]
CHOSEN = {k: o for k, o in OBJECTS.items() if not KEYS or k in KEYS}
DUST_SCALE = (1.5, 0.8, 1.0)              # 24 x 4 m
PREFIXES = ("M_WAR_LRV_", "MI_WAR_LRV_")


def log(*a):
    unreal.log("WARLRV " + " ".join(str(x) for x in a))


def error(*a):
    REPORT["errors"].append(" ".join(str(x) for x in a))
    log("ERROR", *a)


def disk(path):
    return path.replace("/Game/", ROOT + "Content/") + ".uasset"


def save(path):
    if not (ASSETS.save_asset(path, only_if_is_dirty=False) and os.path.exists(disk(path))):
        error("not saved", path)


def get_or_make(name, folder, cls, factory):
    path = folder + "/" + name
    return unreal.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(name, folder, cls, factory)


def import_file(filename, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = filename, folder, name
    task.automated, task.replace_existing, task.save = True, True, False
    if options:
        task.options = options
    TOOLS.import_asset_tasks([task])
    asset = unreal.load_asset(folder + "/" + name)
    if asset is None:
        raise RuntimeError("import made nothing: " + filename)
    return asset


# ---- materials --------------------------------------------------------------------------------------------------------
def build_textures(only=None):
    c = unreal.TextureCompressionSettings
    for name, srgb, comp in (("T_WAR_LRV_Atlas", True, c.TC_DEFAULT), ("T_WAR_LRV_Reed_BC", True, c.TC_DEFAULT), ("T_WAR_LRV_Reed_N", False, c.TC_NORMALMAP),
                             ("T_WAR_LRV_Dust", False, c.TC_MASKS)):
        if only and name != only:
            continue
        t = import_file(SAVED + "textures/" + name + ".png", MATERIALS, name)
        t.set_editor_property("srgb", srgb)
        t.set_editor_property("compression_settings", comp)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        if name.endswith("Reed_BC"):
            t.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.3333))
            t.set_editor_property("do_scale_mips_for_alpha_coverage", True)
        save(MATERIALS + "/" + name)


def node(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def out(e, name, prop):
    if not MEL.connect_material_property(e, name, getattr(unreal.MaterialProperty, prop)):
        raise RuntimeError("output not wired " + prop)


def custom(m, x, y, code, inputs, kind, text):
    c = node(m, "Custom", x, y, code=code, output_type=getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % kind), description=text)
    pins = []
    for name, _s, _o in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    c.set_editor_property("inputs", pins)
    for name, source, o in inputs:
        link(source, o, c, name)
    return c


def empty(name):
    m = get_or_make(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(20):
        if MEL.get_num_material_expressions(m) == 0:
            break
        MEL.delete_all_material_expressions(m)
    return m


NORMAL_HLSL = """// Normal of the moved surface, from the screen derivatives of its position: a vertex normal does not turn with the motion.
float3 d = cross(ddx(P), ddy(P));
float3 n = d / max(length(d), 1e-6);
n = dot(n, V) < 0 ? -n : n;
float3 v = dot(N, V) < 0 && Moved > 0 ? -N : N;
return normalize(lerp(v, n, Moved));"""


def build_materials():
    m = empty("M_WAR_LivingRiver")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("tangent_space_normal", False)
    tex = node(m, "TextureSampleParameter2D", -1000, 0, parameter_name="Atlas", texture=unreal.load_asset(MATERIALS + "/T_WAR_LRV_Atlas"))
    tint = node(m, "VectorParameter", -1000, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    colour = node(m, "Multiply", -650, -100)
    link(tex, "RGB", colour, "A")
    link(tint, "", colour, "B")
    out(colour, "", "MP_BASE_COLOR")
    out(tex, "A", "MP_OPACITY_MASK")
    for k, (name, value, prop) in enumerate((("Roughness", 0.85, "MP_ROUGHNESS"), ("Specular", 0.3, "MP_SPECULAR"), ("Metallic", 0.0, "MP_METALLIC"))):
        out(node(m, "ScalarParameter", -650, 100 + 90 * k, parameter_name=name, default_value=value), "", prop)
    normal = custom(m, -650, 420, NORMAL_HLSL, [
        ("P", node(m, "WorldPosition", -1000, 380, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ""),
        ("V", node(m, "CameraVectorWS", -1000, 450), ""), ("N", node(m, "VertexNormalWS", -1000, 510), ""),
        ("Moved", node(m, "ScalarParameter", -1000, 570, parameter_name="NormalFromMotion", default_value=0.0), "")], 3, "Normal of the moved surface")
    out(normal, "", "MP_NORMAL")

    clock = node(m, "MaterialFunctionCall", -1400, 1450)
    clock.set_material_function(unreal.load_asset(CLOCK))
    phase = node(m, "ScalarParameter", -1400, 1330, parameter_name="PhaseSeconds", default_value=0.0)
    phase.set_editor_property("use_custom_primitive_data", True)
    phase.set_editor_property("primitive_data_index", motion.PHASE_SLOT)
    inputs = [(n, node(m, "TextureCoordinate", -1400, 740 + 90 * k, coordinate_index=2 + k), "") for k, n in enumerate("ABCDE")]
    inputs += [("L", node(m, "LocalPosition", -1400, 1190), ""), ("T", node(m, "Time", -1400, 1260), ""), ("Phase", phase, ""), ("Gate", clock, "Gate"), ("Run", clock, "Running")]
    c = custom(m, -950, 980, motion.HLSL, inputs, 3, "Riverside motion (lrv_motion.py)")
    world = node(m, "Transform", -650, 980, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                 transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(c, "", world, "")
    lib = unreal.NomadicDeployEditorLibrary
    if not lib.connect_world_position_offset(world, ""):
        raise RuntimeError("World Position Offset not wired")
    lib.refresh_material(m)
    MEL.recompile_material(m)
    log("WPO", lib.describe_world_position_offset(m))
    save(MATERIALS + "/M_WAR_LivingRiver")
    for name, scalars, tint_value, opaque in (
            ("Solid", {"Roughness": 0.84}, (1, 1, 1, 1), True), ("Turn", {"Roughness": 0.84, "NormalFromMotion": 1.0}, (1, 1, 1, 1), True),
            ("Cloth", {"Roughness": 0.95, "Specular": 0.12, "NormalFromMotion": 0.75}, (1, 1, 1, 1), False),
            ("Sludge", {"Roughness": 0.26, "Specular": 0.5, "NormalFromMotion": 0.35}, (1.10, 0.85, 1.20, 1), True)):
        instance("MI_WAR_LRV_" + name, m, scalars, {"Tint": tint_value}, {}, opaque)

    # reeds: the project's own foliage master
    mi = instance("MI_WAR_LRV_Reed", unreal.load_asset(FOLIAGE),
                  {"Trunk_Sway_Height": 1.5, "Trunk_Sway_Intensity": 0.0, "Trunk_Sway_Speed": 2.0, "Trunk_Sway_Strength": 0.0, "Wind_intensity": 0.10, "Roughness": 0.9,
                   "Specular": 0.0, "SS_Intensity": 0.15, "Brightness": 1.0, "Variation": 0.0, "Desaturation": 0.0, "Opacity_Instensity": 1.6},
                  {"SubSurface_Colour": (0.30, 0.22, 0.09, 1)}, {"Albedo": MATERIALS + "/T_WAR_LRV_Reed_BC", "Normal": MATERIALS + "/T_WAR_LRV_Reed_N"}, None)
    REPORT["reed_material"] = mi.get_path_name()

    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(motion.__file__))))
    import pbr_material
    pbr_material.apply_river()          # ORM of the atlas (run lrv_pbr_bake.py first)

    build_dust_material()


def build_dust_material():
    """Sand-coloured veils that run along +X in gusts. On sand they must hardly show in a still picture: no white, no sharp streaks (film critique)."""
    d = empty("M_WAR_LRV_DustStreak")
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("two_sided", True), ("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL),
                 ("cast_dynamic_shadow_as_masked", False)):
        d.set_editor_property(k, v)
    uv, time, where = node(d, "TextureCoordinate", -1500, 0), node(d, "Time", -1500, 120), node(d, "ObjectPositionWS", -1500, 240)
    at = custom(d, -1250, 0, """float k = frac(dot(Where.xy, float2(0.00037, 0.00061)));
return float4(UV.x * 0.55 - T * 0.115 + k, UV.y * 0.30 + 0.04 * sin(UV.x * 4.0 - T * 0.5) + 3.0 * k, UV.x * 0.9 - T * 0.19 + 2.0 * k, UV.y * 0.42 + 0.5 + 0.04 * sin(UV.x * 7.0 - T * 0.8));""",
                [("UV", uv, ""), ("T", time, ""), ("Where", where, "")], 4, "Two layers of long veils, others at every place")
    samples = []
    for k in range(2):
        mask = node(d, "ComponentMask", -1000, 200 * k, r=k == 0, g=k == 0, b=k == 1, a=k == 1)
        link(at, "", mask, "")
        s = node(d, "TextureSampleParameter2D", -800, 200 * k, parameter_name="Streaks", texture=unreal.load_asset(MATERIALS + "/T_WAR_LRV_Dust"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
                 mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=3)
        link(mask, "", s, "UVs")
        samples.append(s)
    density = node(d, "ScalarParameter", -800, 520, parameter_name="Density", default_value=0.34)
    alpha = custom(d, -500, 200, """float edge = smoothstep(0.0, 0.35, UV.x) * smoothstep(0.0, 0.45, 1.0 - UV.x) * smoothstep(0.0, 0.48, UV.y) * smoothstep(0.0, 0.48, 1.0 - UV.y);
float k = frac(dot(Where.xy, float2(0.00037, 0.00061))) * 6.283;
float gust = 0.45 + 0.55 * saturate(0.5 + 0.5 * sin(T * 0.52 + k) + 0.35 * sin(T * 1.13 + 2.0 * k));
float front = 0.6 + 0.4 * sin(UV.x * 4.0 - T * 1.1 + k);
return smoothstep(0.10, 0.62, A * 0.55 + B * 0.45 + 0.25 * edge - 0.12) * edge * gust * front * Density;""",
                   [("UV", uv, ""), ("T", time, ""), ("A", samples[0], "R"), ("B", samples[1], "R"), ("Density", density, ""), ("Where", where, "")], 1, "Soft edges, gusts and moving fronts")
    fade = node(d, "DepthFade", -250, 200, fade_distance_default=30.0)
    link(alpha, "", fade, "Opacity")
    out(fade, "", "MP_OPACITY")
    out(node(d, "VectorParameter", -500, -100, parameter_name="Colour", default_value=unreal.LinearColor(0.44, 0.34, 0.21, 1)), "", "MP_BASE_COLOR")
    out(node(d, "Constant", -500, 700, r=1.0), "", "MP_ROUGHNESS")
    MEL.recompile_material(d)
    save(MATERIALS + "/M_WAR_LRV_DustStreak")


def build_fog_material():
    """Two layers of the dust texture, five mips down: soft clouds that slide along the channel and into each other."""
    d = empty("M_WAR_LRV_MarshFog")
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("two_sided", True), ("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL),
                 ("cast_dynamic_shadow_as_masked", False)):
        d.set_editor_property(k, v)
    uv, time, where = node(d, "TextureCoordinate", -1500, 0), node(d, "Time", -1500, 120), node(d, "ObjectPositionWS", -1500, 240)
    at = custom(d, -1250, 0, """float k = frac(dot(Where.xy, float2(0.00037, 0.00061)));
return float4(UV.x * 0.45 - T * 0.016 + k, UV.y * 0.22 + 0.03 * sin(UV.x * 5.0 - T * 0.35) + 3.0 * k, UV.x * 0.8 - T * 0.030 + 2.0 * k, UV.y * 0.33 + 0.5 + 0.04 * sin(UV.x * 8.0 - T * 0.5));""",
                [("UV", uv, ""), ("T", time, ""), ("Where", where, "")], 4, "Two slow layers, other clouds at every place")
    samples = []
    for k in range(2):
        mask = node(d, "ComponentMask", -1000, 200 * k, r=k == 0, g=k == 0, b=k == 1, a=k == 1)
        link(at, "", mask, "")
        s = node(d, "TextureSampleParameter2D", -800, 200 * k, parameter_name="Streaks", texture=unreal.load_asset(MATERIALS + "/T_WAR_LRV_Dust"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
                 mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=4)
        link(mask, "", s, "UVs")
        samples.append(s)
    density = node(d, "ScalarParameter", -800, 520, parameter_name="Density", default_value=0.36)
    alpha = custom(d, -500, 200, """float edge = saturate(1.0 - length((UV - 0.5) * 2.0));      // round: no straight edge to be seen
float cloud = smoothstep(0.03, 0.47, A * 0.55 + B * 0.45);
return smoothstep(0.12, 1.0, cloud * 0.62 + edge * 0.95 - 0.22) * smoothstep(0.0, 0.35, edge) * Density;""", [("UV", uv, ""), ("A", samples[0], "R"), ("B", samples[1], "R"), ("Density", density, "")], 1, "Clouds, eaten away towards the rim")
    fade = node(d, "DepthFade", -250, 200, fade_distance_default=45.0)
    link(alpha, "", fade, "Opacity")
    out(fade, "", "MP_OPACITY")
    out(node(d, "VectorParameter", -500, -100, parameter_name="Colour", default_value=unreal.LinearColor(0.32, 0.32, 0.27, 1)), "", "MP_BASE_COLOR")
    out(node(d, "Constant", -500, 700, r=1.0), "", "MP_ROUGHNESS")
    MEL.recompile_material(d)
    save(MATERIALS + "/M_WAR_LRV_MarshFog")


def instance(name, parent, scalars, vectors, textures, opaque):
    mi = get_or_make(name, MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in textures.items():
        MEL.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset(v))
    for k, v in vectors.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    if opaque:
        o = mi.get_editor_property("base_property_overrides")
        for k, v in (("override_blend_mode", True), ("blend_mode", unreal.BlendMode.BLEND_OPAQUE), ("override_two_sided", True), ("two_sided", False)):
            o.set_editor_property(k, v)
        mi.set_editor_property("base_property_overrides", o)
    MEL.update_material_instance(mi)
    for k, v in scalars.items():
        if abs(MEL.get_material_instance_scalar_parameter_value(mi, k) - v) > 1e-4:
            error("scalar not set", name, k)
    save(MATERIALS + "/" + name)
    return mi


# ---- meshes -----------------------------------------------------------------------------------------------------------
def fbx_options(colours):
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                 ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        ui.set_editor_property(k, v)
    data = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("one_convex_hull_per_ucx", True), ("generate_lightmap_u_vs", False), ("remove_degenerates", False),
                 ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        data.set_editor_property(k, v)
    if colours:
        data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
    return ui


def build_meshes():
    info = json.load(open(FBX + "../build_info.json"))
    grow = json.load(open(SAVED + "test/motion_report.json"))
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    REPORT["meshes"] = {}
    whole = [n for n in info if "_LOD" not in n and (not KEYS or n.replace("SM_WAR_LRV_", "") in KEYS)]
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in whole:
            mesh = import_file(FBX + name + ".FBX", MESHES, name, fbx_options("Reed" in name))
            for k in (1, 2):
                if "%s_LOD%d" % (name, k) in info:
                    got = sms.import_lod(mesh, k, FBX + "%s_LOD%d.FBX" % (name, k))
                    if got != k:
                        error(name, "LOD", k, "import returned", got)
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name in whole:
        want, short = info[name], name.replace("SM_WAR_LRV_", "")
        mesh, plant = unreal.load_asset(MESHES + "/" + name), "Reed" in name
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            wanted = str(slot.get_editor_property("imported_material_slot_name"))
            mi = MATERIALS + "/" + (wanted + "Streak" if wanted.endswith("_Dust") else wanted.replace(*PREFIXES))
            mesh.set_material(i, unreal.load_asset(mi))
        for lod in range(mesh.get_num_lods()):
            settings = sms.get_lod_build_settings(mesh, lod)
            for k, v in (("use_full_precision_u_vs", True), ("generate_lightmap_u_vs", False), ("recompute_normals", False), ("remove_degenerates", False)):
                settings.set_editor_property(k, v)
            sms.set_lod_build_settings(mesh, lod, settings)
        if mesh.get_num_lods() > 1:
            # screen size = 1.78 * bounds radius / distance at 90 degrees: LOD1 from 65 m, LOD2 from 130 m
            radius = mesh.get_bounds().sphere_radius
            sms.set_lod_screen_sizes(mesh, [1.0, 0.025] if plant else [1.0, 1.78 * radius / 6500, 1.78 * radius / 13000])
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if plant or short == "DustSnake":
            sms.remove_collisions(mesh)
        if not plant and short != "DustSnake":
            mesh.set_editor_property("light_map_coordinate_index", 1)
            mesh.set_editor_property("negative_bounds_extension", unreal.Vector(*[float(v) for v in grow[short]["grow_neg"]]))
            mesh.set_editor_property("positive_bounds_extension", unreal.Vector(*[float(v) for v in grow[short]["grow_pos"]]))
        mesh.modify()
        save(MESHES + "/" + name)
        box = mesh.get_bounding_box()
        r = dict(tris=[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], uv=[sms.get_num_uv_channels(mesh, i) for i in range(mesh.get_num_lods())],
                 boxes=sms.get_simple_collision_count(mesh) + sms.get_convex_collision_count(mesh), screens=[round(v, 3) for v in sms.get_lod_screen_sizes(mesh)],
                 materials=[str(s.get_editor_property("material_interface").get_name()) for s in mesh.get_editor_property("static_materials")],
                 box=[round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)])
        REPORT["meshes"][name] = r
        want_tris = [want["tris"]] + [info["%s_LOD%d" % (name, k)]["tris"] for k in (1, 2) if "%s_LOD%d" % (name, k) in info]
        if r["tris"] != want_tris or r["boxes"] != len(want["boxes"]) or (not plant and short != "DustSnake" and set(r["uv"]) != {7}):
            error("mesh", name, r, "wanted", want_tris, len(want["boxes"]))
        log(name, r)


# ---- sounds -----------------------------------------------------------------------------------------------------------
def build_sounds():
    for name, (inner, falloff) in ({} if KEYS else ATT).items():
        a = get_or_make(name, SOUNDS, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
        s = a.get_editor_property("attenuation")
        for k, v in (("attenuate", True), ("spatialize", True), ("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND), ("attenuation_shape", unreal.AttenuationShape.SPHERE),
                     ("attenuation_shape_extents", unreal.Vector(inner, 0, 0)), ("falloff_distance", falloff), ("d_b_attenuation_at_max", -34.0),
                     ("falloff_mode", unreal.NaturalSoundFalloffMode.SILENT), ("attenuate_with_lpf", True), ("lpf_radius_min", inner), ("lpf_radius_max", inner + falloff),
                     ("lpf_frequency_at_min", 20000.0), ("lpf_frequency_at_max", 3500.0), ("enable_listener_focus", False), ("enable_occlusion", False), ("enable_reverb_send", False)):
            s.set_editor_property(k, v)
        a.set_editor_property("attenuation", s)
        save(SOUNDS + "/" + name)
    limits = {} if KEYS else {"SC_WAR_LRV": 5, "SC_WAR_LRV_ReedBed": 2}
    limits.update({"SC_WAR_LRV_" + k: o[5] for k, o in CHOSEN.items()})
    for name, count in limits.items():
        c = get_or_make(name, SOUNDS, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
        s = c.get_editor_property("concurrency")
        s.set_editor_property("max_count", count)
        s.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
        c.set_editor_property("concurrency", s)
        save(SOUNDS + "/" + name)
    REPORT["sounds"] = {}
    for key in list(CHOSEN) + ([] if KEYS else ["ReedBed"]):
        name = "S_WAR_LRV_" + key
        w = import_file(SAVED + "audio/" + name + ".wav", SOUNDS, name)
        for k, v in (("looping", True), ("sound_class_object", unreal.load_asset(CLASS_AMBIENCE)), ("virtualization_mode", unreal.VirtualizationMode.RESTART)):
            w.set_editor_property(k, v)
        save(SOUNDS + "/" + name)
        REPORT["sounds"][name] = round(w.get_editor_property("duration"), 3)
        if abs(w.get_editor_property("duration") - motion.LOOP) > 0.001:
            error("length", name, w.get_editor_property("duration"))
    log("sounds", len(REPORT["sounds"]), "limits", limits)


# ---- blueprints ------------------------------------------------------------------------------------------------------
def d(cat, act, **args):
    raw = unreal.UECPScriptBridge.dispatch(cat, act, json.dumps(args))
    try:
        j = json.loads(raw)
    except Exception:  # noqa: BLE001
        j = {"ok": False, "raw": raw}
    if not j.get("ok", False) or j.get("error"):
        error(cat + "." + act, args.get("function") or args.get("variable_name") or args.get("component_name"), raw[:1500])
    return j


def new_blueprint(path, parent):
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", parent)
    bp = TOOLS.create_asset(path.split("/")[-1], HOME, unreal.Blueprint, f)
    if bp is None:
        raise RuntimeError("could not create " + path)
    return bp


def generated(path):
    return unreal.load_object(None, "%s.%s_C" % (path, path.split("/")[-1]))


def asset(path):
    return path + "." + path.split("/")[-1]


def setup_mesh(comp, mesh, shadow, far):
    for k, v in (("static_mesh", mesh), ("mobility", unreal.ComponentMobility.MOVABLE), ("can_ever_affect_navigation", False), ("receives_decals", False), ("cast_shadow", shadow),
                 ("ld_max_draw_distance", float(far)), ("shadow_cache_invalidation_behavior", unreal.ShadowCacheInvalidationBehavior.RIGID)):
        comp.set_editor_property(k, v)


def build_base():
    """Children keep their parent class when the base is made again only if they are made again too: main() does both."""
    for key in OBJECTS:
        if ASSETS.does_asset_exist(HOME + "/BP_WAR_LRV_" + key):
            ASSETS.delete_asset(HOME + "/BP_WAR_LRV_" + key)
    new_blueprint(BASE, unreal.load_class(None, "/Script/RTS_Survival.DestructableEnvActor"))
    for cls, part, parent in (("SceneComponent", "Root", None), ("StaticMeshComponent", "MainMesh", "Root"), ("AudioComponent", "Sound", "Root"), ("BoxComponent", "NavBlock", "Root")):
        d("component", "add_component", blueprint_path=BASE, component_class=cls, component_name=part, **({"attach_to": parent} if parent else {}))

    def var(name, kind, default=None, editable=True, tip="", **more):
        args = dict(blueprint_path=BASE, variable_name=name, variable_type=kind, instance_editable=editable, category="Living river", tooltip=tip, **more)
        if default is not None:
            args["default_value"] = default
        d("blueprint", "add_variable", **args)
    var("PhaseSeconds", "float", "-1.0", tip="Offset of the motion and its sound in the 24 s loop. Below 0: random at BeginPlay")
    var("SoundVolume", "float", "0.7", tip="Volume of the loop; 0 = silent copy")
    var("CrushDestructionType", "ECrushDestructionType", tip="The lightest tank that drives over it")
    var("CrushTipSpeedScale", "float", "0.1", tip="How fast it falls over; long things take a very small value")
    var("CrushSinkDeltaZ", "float", "300.0")
    var("CrushSinkTime", "float", "2.6")
    var("CrushSound", "object", sub_type="SoundBase", tip="Played once when it is crushed or shot to pieces")
    var("NoGeometryComponents", "object", editable=False, sub_type="GeometryCollectionComponent", is_array=True, tip="Always empty")
    var("Restarting", "bool", "false", editable=False, tip="True between the stop and the new start of the loop, and for ever once it is destroyed")

    def graph(name, body, **more):
        d("blueprint", "synthesize_graph", blueprint=BASE, function=name, body=body, **more)
    # The sound plays from the place in the loop where the mesh is now. A voice cut by distance comes back at its old start time, so
    # it is started again, in two steps outside the engine's own event (a new voice finds no place while the old one holds it).
    graph("PlayInStep", [
        {"op": "call", "func": "GameplayStatics.GetTimeSeconds", "as": "Now"},
        {"op": "call", "func": "Play", "target": "$Sound", "args": {"StartTime": "=fmod($Now + $PhaseSeconds, 24.0)"}},
        {"op": "set_var", "var": "Restarting", "value": "false"}])
    graph("RestartInStep", [
        {"op": "branch", "condition": "=!$Restarting", "then": [
            {"op": "set_var", "var": "Restarting", "value": "true"},
            {"op": "call", "func": "Stop", "target": "$Sound"},
            {"op": "timer", "function": "PlayInStep", "time": "0.1", "looping": False}]}])
    graph("SetupMotion", [
        {"op": "branch", "condition": "=$PhaseSeconds < 0.0", "then": [
            {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "24.0"}, "as": "R"},
            {"op": "set_var", "var": "PhaseSeconds", "value": "$R"}]},
        {"op": "call", "func": "SetCustomPrimitiveDataFloat", "target": "$MainMesh", "args": {"DataIndex": str(motion.PHASE_SLOT), "Value": "$PhaseSeconds"}},
        {"op": "call", "func": "SetVolumeMultiplier", "target": "$Sound", "args": {"NewVolumeMultiplier": "$SoundVolume"}},
        {"op": "branch", "condition": "=$SoundVolume > 0.0", "then": [{"op": "call", "func": "PlayInStep"}]}])
    graph("SetupCrush", [
        {"op": "make_array", "as": "Meshes", "items": ["$MainMesh"]},
        {"op": "call", "func": "SetupComponentCollisions", "args": {"MeshComponents": "$Meshes", "GeometryComponents": "$NoGeometryComponents", "bOverlapTanks": True}},
        {"op": "call", "func": "ConfigureVerticalCollapse", "args": {"TargetPrimitive": "$MainMesh", "CollapseSpeedScale": "$CrushTipSpeedScale", "CollapseSound": "$CrushSound",
                                                                     "Attenuation": asset(COLLAPSE + "Att_Collapse"), "Concurrency": asset(COLLAPSE + "SC_Collapse")}},
        {"op": "call", "func": "SetupCrushDestructionOverlap", "args": {"OverlapComponent": "$MainMesh", "DestructionType": "$CrushDestructionType", "CrushDeathType": "VerticalCollapse"}}])
    graph("SinkAway", [
        {"op": "set_var", "var": "Restarting", "value": "true"},                 # no restart after this
        {"op": "call", "func": "FadeOut", "target": "$Sound", "args": {"FadeOutDuration": "0.25", "FadeVolumeLevel": "0.0"}},
        {"op": "make_struct", "struct": "RTSVerticalCollapseSettings", "fields": {"DeltaZ": "$CrushSinkDeltaZ", "CollapseTime": "$CrushSinkTime", "bDestroyPostVerticalCollapse": True}, "as": "Sink"},
        {"op": "make_struct", "struct": "CollapseFX", "fields": {"CollapseVfx": asset(SMOKE), "FxLocationOffset": "0,0,40"}, "as": "Fx"},
        {"op": "call", "func": "VerticalDestruction", "args": {"CollapseSettings": "$Sink", "CollapseFX": "$Fx"}}])
    fall = [{"op": "call", "func": "VerticalCollapseInRandomDirection"}, {"op": "call", "func": "SinkAway"}]
    graph("HandleDeath", [{"op": "switch_enum", "on": "$DeathType", "cases": {
        "Scavenging": [{"op": "call", "func": "SinkAway"}],                      # crushed: C++ already tips it away from the tank
        "Kinetic": fall, "FireOrLaser": fall, "Radiation": fall}}], inputs=[{"name": "DeathType", "type": "ERTSDeathType"}])
    graph("EventGraph", [
        {"op": "event", "name": "BeginPlay", "body": [{"op": "call", "func": "SetupMotion"}, {"op": "call", "func": "SetupCrush"}]},
        {"op": "event", "name": "BP_OnUnitDies", "as": {"DeathType": "dt"}, "body": [{"op": "call", "func": "HandleDeath", "args": {"DeathType": "$dt"}}]},
        {"op": "on_event", "component": "Sound", "dispatcher": "OnAudioVirtualizationChanged", "body": [
            {"op": "branch", "condition": "=!$bIsVirtualized && !$Restarting", "then": [{"op": "timer", "function": "RestartInStep", "time": "0.1", "looping": False}]}]}], mode="append")
    r = d("asset_management", "compile_blueprint", blueprint_path=BASE)
    log("base compile", json.dumps(r)[:400])
    named = cb._named(unreal.load_asset(BASE))
    a = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(named["Sound"][1])
    a.set_editor_property("auto_activate", False)
    save(BASE)


def build_child(key, spec):
    att, volume, height, shadow, far, _n, rule, health, cue, tip, sink, sink_time = spec
    path = HOME + "/BP_WAR_LRV_" + key
    bp = new_blueprint(path, generated(BASE))
    named = cb._named(bp)
    mesh = unreal.load_asset(MESHES + "/SM_WAR_LRV_" + key)
    setup_mesh(cb._own(bp, named, "MainMesh"), mesh, shadow, far)
    a = cb._own(bp, named, "Sound")
    for k, v in (("sound", unreal.load_asset(SOUNDS + "/S_WAR_LRV_" + key)), ("auto_activate", False), ("attenuation_settings", unreal.load_asset(SOUNDS + "/" + att)),
                 ("concurrency_set", [unreal.load_asset(SOUNDS + "/SC_WAR_LRV"), unreal.load_asset(SOUNDS + "/SC_WAR_LRV_" + key)]), ("volume_multiplier", volume),
                 ("relative_location", unreal.Vector(0, 0, height))):
        a.set_editor_property(k, v)
    # infantry walk round the first collision box (the body); every tank that may crush the thing paths straight through it
    info = json.load(open(FBX + "../build_info.json"))["SM_WAR_LRV_" + key]["boxes"]
    b = max(info, key=lambda q: q["size"][0] * q["size"][1]) if key != "Gangway" else info[1]
    x, y, z = b["at"]
    top = max(z + b["size"][2] / 2, 80.0)
    cb.setup_nav_box(cb._own(bp, named, "NavBlock"), dict(cx=x, cy=-y, hu=b["size"][0] / 2, hv=b["size"][1] / 2, yaw=0.0, z0=(-350.0 if key == "Gangway" else 0.0), z1=min(top, 200.0)),
                     cb.nav_area_class(cb.CRUSH_NAV_AREA[rule]))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    lo, hi = mesh.get_bounding_box().min, mesh.get_bounding_box().max
    values = dict(SoundVolume=volume, CrushDestructionType=getattr(unreal.CrushDestructionType, rule), CrushTipSpeedScale=tip, CrushSinkDeltaZ=float(sink), CrushSinkTime=sink_time,
                  CrushSound=unreal.load_asset(CUES + cue), health=float(health), damage_reduction=4.0)
    for k, v in values.items():
        cdo.set_editor_property(k, v)
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(0, 0, round(min(max(hi.z * 0.4, 30), 200)))])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(path)
    cdo = unreal.get_default_object(generated(path))
    got = {k: str(cdo.get_editor_property(k)) for k in ("SoundVolume", "CrushDestructionType", "CrushSinkDeltaZ", "health")}
    own = cb._own(unreal.load_asset(path), cb._named(unreal.load_asset(path)), "MainMesh")
    if own.get_editor_property("static_mesh") != mesh or abs(cdo.get_editor_property("health") - health) > 0.1:
        error("child lost its values", key, got)
    REPORT.setdefault("blueprints", {})[key] = got
    log(key, got, "cue", cdo.get_editor_property("CrushSound").get_name())


def build_sheet(key, material, scale, far):
    """An actor with one soft sheet: nothing to hit, to hear or to walk round."""
    path = HOME + "/BP_WAR_LRV_" + key
    new_blueprint(path, unreal.Actor)
    d("component", "add_component", blueprint_path=path, component_class="SceneComponent", component_name="Root")
    d("component", "add_component", blueprint_path=path, component_class="StaticMeshComponent", component_name="Mesh", attach_to="Root")
    bp = unreal.load_asset(path)
    m = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(cb._named(bp)["Mesh"][1])
    setup_mesh(m, unreal.load_asset(MESHES + "/SM_WAR_LRV_DustSnake"), False, far)
    m.set_editor_property("override_materials", [unreal.load_asset(MATERIALS + "/" + material)])
    m.set_editor_property("relative_scale3d", unreal.Vector(*scale))
    m.set_collision_profile_name("NoCollision")
    m.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    m.set_editor_property("generate_overlap_events", False)
    d("asset_management", "compile_blueprint", blueprint_path=path)
    save(path)
    log("sheet", key, m.get_editor_property("static_mesh").get_name(), material, scale, far)


def build_fog():
    """Cold gas over the sludge: a sheet of 28 x 15 m at knee height, slow, never denser than a third (units stay readable)."""
    build_fog_material()
    build_sheet("MarshFog", "M_WAR_LRV_MarshFog", (1.75, 3.0, 1.0), 16000)


def build_plain():
    """The soft sheets, and the reed bed (child of the wheat field: plants fall one by one under tracks)."""
    build_dust_material()
    build_sheet("DustStreak", "M_WAR_LRV_DustStreak", DUST_SCALE, 12000)
    build_fog()
    path = HOME + "/BP_WAR_LRV_ReedBed"
    bp = new_blueprint(path, generated(WHEAT))
    d("component", "add_component", blueprint_path=path, component_class="AudioComponent", component_name="Rustle")
    a = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(cb._named(bp)["Rustle"][1])
    for k, v in (("sound", unreal.load_asset(SOUNDS + "/S_WAR_LRV_ReedBed")), ("auto_activate", True), ("attenuation_settings", unreal.load_asset(SOUNDS + "/Att_WAR_LRV_Faint")),
                 ("concurrency_set", [unreal.load_asset(SOUNDS + "/SC_WAR_LRV"), unreal.load_asset(SOUNDS + "/SC_WAR_LRV_ReedBed")]), ("volume_multiplier", 0.55),
                 ("relative_location", unreal.Vector(0, 0, 150))):
        a.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    variants = []
    for letter, weight in (("A", 1.0), ("B", 0.6)):
        v = unreal.CrushableCropVariant()
        v.set_editor_property("intact_mesh", unreal.load_asset(MESHES + "/SM_WAR_LRV_Reed_" + letter))
        v.set_editor_property("crushed_mesh", unreal.load_asset(MESHES + "/SM_WAR_LRV_Reed_Crushed"))
        v.set_editor_property("weight", weight)
        variants.append(v)
    cdo.set_editor_property("variants", variants)
    layout = unreal.CrushableCropLayout()
    for k, v in dict(row_spacing=150.0, plant_spacing=140.0, position_jitter=0.42, edge_inset=20.0, missing_plant_chance=0.16, min_scale=0.8, max_scale=1.15, random_yaw=True,
                     yaw_jitter_degrees=0.0, random_seed=1976).items():
        layout.set_editor_property(k, v)
    cdo.set_editor_property("layout", layout)
    cdo.set_editor_property("crush_destruction_type", unreal.CrushDestructionType.ANY_TANK)
    cdo.set_editor_property("standing_plants_nav_area", None)
    cdo.set_editor_property("material_override", None)
    cdo.set_editor_property("standing_plants_cast_shadow", True)
    cdo.set_editor_property("crushed_plants_cast_shadow", False)
    spline = cdo.get_editor_property("field_outline")
    spline.clear_spline_points(False)
    points = [(-430, -120), (-250, -290), (40, -330), (330, -230), (450, 10), (300, 250), (-20, 300), (-330, 210)]
    for p in points:
        spline.add_spline_point(unreal.Vector(p[0], p[1], 0), unreal.SplineCoordinateSpace.LOCAL, False)
    for i in range(len(points)):
        spline.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)
    spline.set_closed_loop(True, False)
    spline.update_spline()
    save(path)
    log("ReedBed variants", len(cdo.get_editor_property("variants")), "outline", cdo.get_editor_property("field_outline").get_number_of_spline_points())


def held():
    """Files of ours that another editor holds (it has the map open): replacing one would fail halfway."""
    result = []
    for folder, _dirs, files in os.walk(HOME.replace("/Game/", ROOT + "Content/")):
        for name in files:
            if KEYS and not any(k in name for k in KEYS):
                continue
            try:
                open(os.path.join(folder, name), "r+b").close()
            except OSError:
                result.append(name)
    return result


def build_blueprints():
    for key, spec in CHOSEN.items():
        build_child(key, spec)
    if not KEYS:
        build_plain()


def wait_for(name):
    """Every editor with the map open holds our files: another one may let go for a moment only."""
    import time
    for _ in range(60):
        try:
            open(disk(name), "r+b").close()
            return
        except OSError:
            time.sleep(3)


def build_atlas():
    """Only the atlas, after a change of its drawing (nothing else has to be made again)."""
    wait_for(MATERIALS + "/T_WAR_LRV_Atlas")
    build_textures("T_WAR_LRV_Atlas")


def build_dust_look():
    """Only the looks of the two soft sheets. The Blueprints stay the same files, so placed ones follow."""
    dust = HOME + "/BP_WAR_LRV_DustStreak"
    for path in (MATERIALS + "/M_WAR_LRV_DustStreak", MATERIALS + "/M_WAR_LRV_MarshFog", dust):
        wait_for(path)
    build_dust_material()
    build_fog_material()
    bp = unreal.load_asset(dust)
    m = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(cb._named(bp)["Mesh"][1])
    m.set_editor_property("relative_scale3d", unreal.Vector(*DUST_SCALE))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(dust)
    log("dust", m.get_editor_property("relative_scale3d"), [x.get_name() for x in m.get_editor_property("override_materials")])


STEPS = {"atlas": build_atlas, "dustlook": build_dust_look, "fog": build_fog, "textures": build_textures, "materials": build_materials, "meshes": build_meshes, "sounds": build_sounds, "base": build_base, "blueprints": build_blueprints}


def main():
    busy = held() if set(STEPS_WANTED) - {"fog", "atlas", "dustlook"} else []
    if busy:
        error("nothing built, held by another editor:", busy)
        return log("DONE errors:", len(REPORT["errors"]))
    for folder in (HOME, MESHES, MATERIALS, SOUNDS):
        ASSETS.make_directory(folder)
    for step in STEPS:
        if step in STEPS_WANTED:
            try:
                STEPS[step]()
            except Exception:  # noqa: BLE001
                error(step, traceback.format_exc())
                break
    json.dump(REPORT, open(SAVED + "build_report.json", "w"), indent=1)
    log("DONE errors:", len(REPORT["errors"]))


if __name__ == "__main__":
    main()
