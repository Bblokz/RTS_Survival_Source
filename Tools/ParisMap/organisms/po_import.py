"""Imports the Purple Death bodies of Coop_Paris and builds their one master material.

    bash po_run.sh po_import.py                      everything
    PO_ONLY=NestBody,HeartCore bash po_run.sh ...    some meshes
    PO_STEPS=textures,materials,meshes               some steps

Sources: CustomMapItems/Environment/ParisOrganisms (FBX, Textures, Work/*.json from generate_organisms.py).
Meshes   /Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_*
Material /Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/M_PD_Organism + MI_PD_*, textures beside it.
Meshes are always imported fresh (the old asset is deleted first): reimporting over an asset with LODs leaves empty LODs.
"""
import json
import os

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisOrganisms/"
ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
MESHES, MATS = ROOT + "/Meshes", ROOT + "/Materials/Organisms"
TEXTURES = MATS + "/Textures"
TABLE = "D:/UE5Projects/RTS_Survival/Saved/Paris/organisms/mesh_table.json"
ONLY = [n for n in os.environ.get("PO_ONLY", "").split(",") if n]
AGAIN = [n for n in os.environ.get("PO_AGAIN", "").split(",") if n]          # meshes (with their textures) to import when the other steps cover everything
STEPS = os.environ.get("PO_STEPS", "textures,materials,meshes").split(",")

SMALL = ["Boil", "Pustules_A", "Pustules_B", "VeinFan_A", "VeinFan_B", "Skirt_A", "Skirt_B", "Tendril"]
OWN = ["NestBody", "NestBud", "NestFlap", "NestHusk", "HeartBody", "HeartCore", "HeartShell", "HeartHusk", "ArterySegment",
       "ArterySegment_B", "ArteryWeakSpot", "ArteryStump"]
# reduction per LOD (share of triangles, screen size); the camera is 20 to 60 m away
BIG = [(1.0, 1.0), (0.45, 0.28), (0.16, 0.12)]
MEDIUM = [(1.0, 1.0), (0.45, 0.14)]
LITTLE = [(1.0, 1.0), (0.45, 0.05)]
LODS = {"HeartBody": BIG, "NestBody": BIG, "HeartHusk": BIG, "NestHusk": BIG, "HeartCore": MEDIUM}

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        unreal.log_error("PO_FAIL " + what)
    return ok


def wanted(name):
    return not ONLY or name in ONLY


# -------------------------------------------------------------------------------------------------- textures
def import_textures():
    names = AGAIN or [n for n in OWN if wanted(n)] + (["Small"] if not ONLY or any(n in SMALL for n in ONLY) else [])
    for name in names:
        for kind in "NM":
            asset = "T_PD_%s_%s" % (name, kind)
            task = unreal.AssetImportTask()
            for key, value in dict(filename=SRC + "Textures/%s.png" % asset, destination_path=TEXTURES, destination_name=asset, automated=True,
                                   replace_existing=True, save=False).items():
                task.set_editor_property(key, value)
            tools.import_asset_tasks([task])
            texture = unreal.load_asset(TEXTURES + "/" + asset)
            if not check(texture, "texture " + asset):
                continue
            texture.set_editor_property("srgb", False)
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if kind == "N"
                                        else unreal.TextureCompressionSettings.TC_MASKS)
            texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N"
                                        else unreal.TextureGroup.TEXTUREGROUP_WORLD)
            check(eal.save_asset(TEXTURES + "/" + asset, False), "save " + asset)
    print("PO textures", len(names) * 2)


# -------------------------------------------------------------------------------------------------- material
OFFSET = """
// slow beat: a quick swell, a long sinking; it runs outward from PulseOrigin and from root to tip
float x = frac(T * Rate - (Length > 1.0 ? Dist / Length : 0.0) - Order * Delay);
float beat = smoothstep(0.0, 0.28, x) * (1.0 - smoothstep(0.28, 0.95, x));
return beat;
"""
MOVE = """
// UV1 / UV2 hold the second shape (metres, Blender axes; the importer stored V as 1 - v)
float3 second = float3(U1.x, -(1.0 - U1.y), U2.x) * 100.0 * Morph;
float g = saturate((Grow * 1.35 - Order) / 0.35);
return second + Sink * (1.0 - g);
"""
SURFACE = """
float3 wet = lerp(Flesh, Vessel, M.g);
float3 dry = lerp(DryFlesh, DryVessel, M.g);
float w = saturate(Wither);
float3 col = lerp(wet, dry, w) * lerp(0.3, 1.0, M.r);
float rough = lerp(lerp(RoughFlesh, RoughVessel, M.g), 0.88, w);
return float4(col, rough);
"""


def build_master():
    path = MATS + "/M_PD_Organism"
    if eal.does_asset_exist(path):
        if os.environ.get("PO_MASTER") != "rebuild":
            print("PO master kept (PO_MASTER=rebuild builds it again, in a run of its own: PO_STEPS=master)")
            return
        check("meshes" not in STEPS and "materials" not in STEPS, "a rebuild of the master needs its own run, without its instances in memory")
        if fails:
            return
        material = unreal.load_asset(path)
        for _ in range(30):
            if mel.get_num_material_expressions(material) == 0:
                break
            mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_PD_Organism", MATS, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    for usage in ("used_with_instanced_static_meshes", "used_with_spline_meshes"):
        material.set_editor_property(usage, True)

    def node(cls, x, y, **props):
        e = mel.create_material_expression(material, getattr(unreal, "MaterialExpression" + cls), x, y)
        for key, value in props.items():
            e.set_editor_property(key, value)
        return e

    def link(a, out, b, pin):
        check(mel.connect_material_expressions(a, out, b, pin), "link %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def scalar(name, value, group, y, low=0.0, high=1.0):
        return node("ScalarParameter", -1500, y, parameter_name=name, default_value=value, group=group, slider_min=low, slider_max=high)

    def vector(name, value, group, y):
        return node("VectorParameter", -1500, y, parameter_name=name, default_value=unreal.LinearColor(*value), group=group)

    def custom(code, inputs, kind, x, y, title):
        e = node("Custom", x, y, code=code, output_type=kind, description=title)
        pins = []
        for name, _source, _out in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        e.set_editor_property("inputs", pins)
        for name, source, out in inputs:
            link(source, out, e, name)
        return e

    def mask(source, channels, x, y):
        e = node("ComponentMask", x, y, **{c: c in channels for c in "rgba"})
        link(source, "", e, "")
        return e

    def binary(cls, a, b, x, y, a_out="", b_out=""):
        e = node(cls, x, y)
        link(a, a_out, e, "A")
        link(b, b_out, e, "B")
        return e

    f1, f3, f4 = (unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    look, move, state = "1 Look", "2 Movement", "3 State (set by the game)"
    normal = node("TextureSampleParameter2D", -1100, -700, parameter_name="NormalMap", sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
                  texture=unreal.load_asset(TEXTURES + "/T_PD_NestBody_N"), group=look)
    masks = node("TextureSampleParameter2D", -1100, -400, parameter_name="MaskMap", sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
                 texture=unreal.load_asset(TEXTURES + "/T_PD_NestBody_M"), group=look)
    colour = node("VertexColor", -1500, 900)
    # ---- state: a material parameter, plus per-instance data on instanced growth (0 = grow, default 1; 1 = wither, default 0)
    wither_parameter = scalar("Wither", 0.0, state, 300)
    wither_instance = node("PerInstanceCustomData", -1500, 380, const_default_value=0.0, data_index=1)
    wither_sum = binary("Add", wither_parameter, wither_instance, -1250, 330)
    wither_vertex = node("VertexInterpolator", -1100, 330)
    link(wither_sum, "", wither_vertex, "")
    grow_parameter = scalar("GrowIn", 1.0, state, 460)
    grow_instance = node("PerInstanceCustomData", -1500, 540, const_default_value=1.0, data_index=0)
    grow = binary("Multiply", grow_parameter, grow_instance, -1250, 500)
    # ---- beat
    world = node("WorldPosition", -1500, 1050, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    origin = vector("PulseOrigin", (0, 0, 0, 0), move, 1150)
    distance = binary("Distance", world, origin, -1250, 1080)
    beat = custom(OFFSET, [("T", node("Time", -1500, 1300), ""), ("Rate", scalar("SwellRate", 0.35, move, 1380, 0, 2), ""),
                           ("Length", scalar("PulseLength", 0.0, move, 1460, 0, 5000), ""), ("Dist", distance, ""), ("Order", colour, "A"),
                           ("Delay", scalar("TipDelay", 0.18, move, 1500), "")], f1, -1000, 1200, "beat 0..1")
    beat_vertex = node("VertexInterpolator", -800, 1300)
    link(beat, "", beat_vertex, "")
    alive = node("OneMinus", -1000, 420)
    alive_clamp = node("Saturate", -1100, 420)
    link(wither_sum, "", alive_clamp, "")
    link(alive_clamp, "", alive, "")
    swell = binary("Multiply", beat, colour, -760, 1100, "", "R")
    swell = binary("Multiply", swell, scalar("SwellAmount", 9.0, move, 1540, 0, 40), -620, 1100)
    swell = binary("Multiply", swell, alive, -480, 1100)
    along_normal = binary("Multiply", swell, node("VertexNormalWS", -620, 1250), -340, 1150)
    shape = custom(MOVE, [("U1", node("TextureCoordinate", -1500, 1700, coordinate_index=1), ""), ("U2", node("TextureCoordinate", -1500, 1780, coordinate_index=2), ""),
                          ("Morph", scalar("Morph", 0.0, state, 1860), ""), ("Grow", grow, ""), ("Sink", vector("GrowSink", (0, 0, -60, 0), move, 1940), ""),
                          ("Order", colour, "A")], f3, -1000, 1750, "second shape + growing in")
    to_world = node("Transform", -760, 1750, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                    transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(shape, "", to_world, "")
    offset = binary("Add", along_normal, to_world, -200, 1300)
    check(unreal.NomadicDeployEditorLibrary.connect_world_position_offset(offset, ""), "world position offset")
    # ---- surface
    surface = custom(SURFACE, [("M", masks, "RGB"), ("Flesh", vector("FleshColor", (0.016, 0.0070, 0.019, 1), look, -1100), ""),
                               ("Vessel", vector("VesselColor", (0.036, 0.0090, 0.032, 1), look, -1000), ""),
                               ("DryFlesh", vector("DryFleshColor", (0.050, 0.042, 0.041, 1), look, -900), ""),
                               ("DryVessel", vector("DryVesselColor", (0.034, 0.028, 0.029, 1), look, -800), ""),
                               ("Wither", wither_vertex, ""), ("RoughFlesh", scalar("RoughnessFlesh", 0.42, look, -700), ""),
                               ("RoughVessel", scalar("RoughnessVessel", 0.21, look, -620), "")], f4, -700, -700, "wet to dry")
    mel.connect_material_property(mask(surface, "rgb", -450, -700), "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(mask(surface, "a", -450, -600), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(scalar("Specular", 0.4, look, -540), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(masks, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    glow = custom("return Colour * (M.b * Strength * (0.45 + 0.55 * Beat) * saturate(1.0 - Wither));",
                  [("M", masks, "RGB"), ("Colour", vector("GlowColor", (0.25, 0.019, 0.225, 1), look, -200), ""),
                   ("Strength", scalar("GlowStrength", 1.0, look, -100, 0, 10), ""), ("Beat", beat_vertex, ""), ("Wither", wither_vertex, "")],
                  f3, -700, -300, "light from inside the cracks")
    mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.layout_material_expressions(material)
    mel.recompile_material(material)
    check(eal.save_asset(path, False), "save master")
    print("PO master nodes", mel.get_num_material_expressions(material))


# scalars and vectors that differ from the master's defaults
INSTANCES = {
    "NestBody": dict(SwellAmount=11.0, GlowStrength=1.0), "NestBud": dict(SwellAmount=9.0, SwellRate=0.5), "NestFlap": dict(SwellAmount=5.0),
    "NestHusk": dict(Wither=1.0, SwellAmount=0.0, GlowStrength=0.0), "HeartBody": dict(SwellAmount=20.0, SwellRate=0.28, GlowStrength=1.0),
    "HeartCore": dict(SwellAmount=22.0, SwellRate=0.55, GlowStrength=1.0), "HeartShell": dict(SwellAmount=7.0, SwellRate=0.28),
    "HeartHusk": dict(Wither=1.0, SwellAmount=0.0, GlowStrength=0.0),
    "ArterySegment": dict(SwellAmount=9.0, SwellRate=0.55, PulseLength=1800.0, TipDelay=0.0), "ArterySegment_B": dict(SwellAmount=9.0, SwellRate=0.55, PulseLength=1800.0, TipDelay=0.0),
    "ArteryWeakSpot": dict(SwellAmount=14.0, SwellRate=0.55, PulseLength=1800.0, TipDelay=0.0, GlowStrength=1.0), "ArteryStump": dict(Wither=0.7, SwellAmount=0.0, GlowStrength=0.0),
    "Boil": dict(SwellAmount=6.0, SwellRate=0.45, GlowStrength=1.0), "Small": dict(SwellAmount=2.5), "SmallWall": dict(SwellAmount=2.0), "SmallTall": dict(SwellAmount=2.5)}
# chosen from pictures in Unreal (dark and wet: the haze of the Paris map lifts everything); a rebuilt master gets the same defaults
LOOK_COLOURS = {"FleshColor": (0.016, 0.0070, 0.019, 1.0), "VesselColor": (0.036, 0.0090, 0.032, 1.0), "GlowColor": (0.25, 0.019, 0.225, 1.0),
                "DryFleshColor": (0.050, 0.042, 0.041, 1.0), "DryVesselColor": (0.034, 0.028, 0.029, 1.0)}          # close to the spreading cover's own colours
LOOK_SCALARS = {"RoughnessFlesh": 0.42, "RoughnessVessel": 0.21}
SINK = {"SmallTall": (0.0, 0.0, -235.0, 0.0), "SmallWall": (-85.0, 0.0, 0.0, 0.0), "Small": (0.0, 0.0, -75.0, 0.0), "Boil": (0.0, 0.0, -175.0, 0.0)}


def texture_of(name):
    return "Small" if name in SMALL or name in ("SmallWall", "SmallTall") else name


def build_instances():
    parent = unreal.load_asset(MATS + "/M_PD_Organism")
    for name, values in INSTANCES.items():
        if ONLY and name not in ONLY and not (texture_of(name) == "Small" and any(n in SMALL for n in ONLY)):
            continue
        path = MATS + "/MI_PD_" + name
        if not eal.does_asset_exist(path):
            tools.create_asset("MI_PD_" + name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        instance = unreal.load_asset(path)
        mel.set_material_instance_parent(instance, parent)
        for key, value in values.items():
            mel.set_material_instance_scalar_parameter_value(instance, key, value)      # always returns False in this engine
            check(abs(mel.get_material_instance_scalar_parameter_value(instance, key) - value) < 1e-4, "%s %s" % (name, key))
        for key, value in LOOK_SCALARS.items():
            mel.set_material_instance_scalar_parameter_value(instance, key, value)
        for key, value in LOOK_COLOURS.items():
            mel.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value))
        if name in SINK:
            mel.set_material_instance_vector_parameter_value(instance, "GrowSink", unreal.LinearColor(*SINK[name]))
        for key, kind in (("NormalMap", "N"), ("MaskMap", "M")):
            texture = unreal.load_asset("%s/T_PD_%s_%s" % (TEXTURES, texture_of(name), kind))
            if check(texture, "texture for " + name):
                mel.set_material_instance_texture_parameter_value(instance, key, texture)
        mel.update_material_instance(instance)
        check(eal.save_asset(path, False), "save MI " + name)
    print("PO instances", len(INSTANCES))


GUIDE = {
    "units": "cm, Unreal axes, pivots as in Saved/Paris/death/mesh_list.json",
    "material": MATS + "/M_PD_Organism (one opaque master; every slot already carries its MI_PD_*). Drive a dynamic instance per actor.",
    "parameters": {
        "Morph": "0..1 second shape. NestBody: folds pulled shut. NestHusk, HeartHusk: 1 = still standing, run to 0 for the slump. HeartBody: rim clenched. "
                 "HeartCore, ArteryWeakSpot: burst and fallen in. Other meshes have none.",
        "Wither": "0..1 dry grey-mauve; also stops the beat and the glow. Per-instance custom data 1 adds to it.",
        "GrowIn": "0..1 pieces rise out of the ground (skirts out of the wall), root first. Per-instance custom data 0 multiplies it (default 1).",
        "SwellAmount": "cm along the normal at the top of a beat", "SwellRate": "beats per second (changing it jumps the phase: change it while SwellAmount is low)",
        "PulseOrigin": "world position the beat runs from (vector)", "PulseLength": "cm between two beats along the way; 0 = the whole body at once",
        "TipDelay": "share of a beat by which the tips follow the root; must stay 0 on artery pieces or their joints open",
        "GlowStrength": "light in the cracks; 1 = calm and faint, about 4 for a flare"},
    "instanced_growth": {"0": "GrowIn (give it 1 when custom data is used)", "1": "Wither"},
    "hinges": {
        "SM_PD_NestFlap": {"parent": "SM_PD_NestBody", "count": 6, "radius_cm": 280, "z_cm": 165, "yaw_deg": [0, 60, 120, 180, 240, 300], "scale": [1.0, 0.86, 1.08, 0.93, 1.04, 0.82], "open_pitch_deg": [-152, -120, -160, -141, -128, -155]},
        "SM_PD_HeartShell": {"parent": "SM_PD_HeartBody", "count": 5, "radius_cm": 395, "z_cm": 705, "yaw_deg": [0, 72, 144, 216, 288], "open_pitch_deg": [-192, -184, -200, -188, -196]}},
    "arrival_yaws_deg": {"Artery_0": 5, "Artery_1": 140, "Artery_2": 262},
    "collision": "convex hulls on the bodies, the artery pieces, the stump, the weak spot and the boil (see convex_hulls); none on flaps, plates, the bud and the small pieces. "
                 "The hulls do not move with Morph or WPO. Whether a component blocks shots or the nav mesh is the actor's choice."}


# -------------------------------------------------------------------------------------------------- meshes
def options():
    o = unreal.FbxImportUI()
    for key, value in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True,
                           import_as_skeletal=False, import_materials=False, import_textures=False).items():
        o.set_editor_property(key, value)
    data = o.static_mesh_import_data
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, one_convex_hull_per_ucx=True, import_uniform_scale=100.0,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                           vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        data.set_editor_property(key, value)
    return o


def set_bounds(mesh, name, record):
    """Room for the second shape and the swelling, which leave the rest box."""
    swell = 25.0
    up = [swell + max(0.0, record["morph_box_max_cm"][n] - record["max_cm"][n]) for n in range(3)]
    down = [swell + max(0.0, record["min_cm"][n] - record["morph_box_min_cm"][n]) for n in range(3)]
    up[1], down[1] = down[1], up[1]                                            # Unreal's Y is Blender's -Y
    if name.startswith("ArterySegment"):
        up[0] = down[0] = 0.0                                                 # a spline mesh stretches the bounds: room along X would open every joint
    mesh.set_editor_property("positive_bounds_extension", unreal.Vector(*up))
    mesh.set_editor_property("negative_bounds_extension", unreal.Vector(*down))
    return up, down


def refresh_bounds():
    for name in OWN + SMALL:
        if wanted(name):
            path = "%s/SM_PD_%s" % (MESHES, name)
            mesh = unreal.load_asset(path)
            set_bounds(mesh, name, json.load(open(SRC + "Work/SM_PD_%s.json" % name)))
            box = mesh.get_bounding_box()
            check(eal.save_asset(path, False), "save " + name)
            print("PO bounds %s X %.1f..%.1f" % (name, box.min.x, box.max.x))


def import_meshes():
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    table = json.load(open(TABLE)) if os.path.exists(TABLE) else {}
    table.setdefault("meshes", {})
    table.update(GUIDE)
    for name in OWN + SMALL:
        source = SRC + "Work/SM_PD_%s.json" % name
        if not wanted(name) or (AGAIN and name not in AGAIN) or not os.path.exists(source):
            continue
        record = json.load(open(source))
        path = "%s/SM_PD_%s" % (MESHES, name)
        if eal.does_asset_exist(path):
            referencers = [str(r) for r in eal.find_package_referencers_for_asset(path, False)]
            if referencers:
                print("PO note: %s is used by %s" % (name, referencers[:4]))
            eal.delete_asset(path)
        task = unreal.AssetImportTask()
        for key, value in dict(filename=SRC + "FBX/SM_PD_%s.FBX" % name, destination_path=MESHES, destination_name="SM_PD_" + name, automated=True,
                               replace_existing=True, save=False, options=options()).items():
            task.set_editor_property(key, value)
        # the new importer (Interchange) drops the UCX hulls and ignores these options
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            tools.import_asset_tasks([task])
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
        mesh = unreal.load_asset(path)
        if not check(mesh, "mesh " + name):
            continue
        reduce = unreal.EditorScriptingMeshReductionOptions()
        reduce.set_editor_property("auto_compute_lod_screen_size", False)
        reduce.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(percent_triangles=p, screen_size=s)
                                                          for p, s in LODS.get(name, LITTLE if name in SMALL else MEDIUM)])
        subsystem.set_lods(mesh, reduce)
        for index, slot in enumerate(mesh.static_materials):
            instance = {"Pustules_A": "Small", "Pustules_B": "Small", "VeinFan_A": "Small", "VeinFan_B": "Small", "Tendril": "SmallTall",
                        "Skirt_A": "SmallWall", "Skirt_B": "SmallWall"}.get(name, name)
            mesh.set_material(index, unreal.load_asset(MATS + "/MI_PD_" + instance))
        for socket_name, at in record["sockets_cm"].items():
            socket = unreal.StaticMeshSocket(outer=mesh)
            socket.set_editor_property("socket_name", socket_name)
            socket.set_editor_property("relative_location", unreal.Vector(*at))
            socket.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=unreal.MathLibrary.deg_atan2(at[1], at[0]) if "Artery" in socket_name else 0))
            mesh.add_socket(socket)
        up, down = set_bounds(mesh, name, record)
        subsystem.set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        lods = subsystem.get_lod_count(mesh)
        triangles = [mesh.get_num_triangles(n) for n in range(lods)]
        box = mesh.get_bounding_box()
        size = [round(box.max.x - box.min.x), round(box.max.y - box.min.y), round(box.max.z - box.min.z)]
        ext = [up[n] + down[n] for n in range(3)]
        should = [round(record["max_cm"][n] - record["min_cm"][n]) for n in range(3)]
        close = all(abs(size[n] - should[n]) < 3 or abs(size[n] - ext[n] - should[n]) < 3 for n in range(3))
        check(close, "%s size %s, Blender %s" % (name, size, should))
        check(all(triangles) and all(b < a for a, b in zip(triangles, triangles[1:])) and lods == len(LODS.get(name, MEDIUM)), "%s LODs %s" % (name, triangles))
        hulls = subsystem.get_convex_collision_count(mesh)
        check(hulls == len(record["hulls"]), "%s hulls %d of %d" % (name, hulls, len(record["hulls"])))
        missing = [s for s in record["sockets_cm"] if mesh.find_socket(s) is None]
        channels = subsystem.get_num_uv_channels(mesh, 0)
        check(channels == 3 and subsystem.has_vertex_colors(mesh), "%s uv channels %d, vertex colours %s" % (name, channels, subsystem.has_vertex_colors(mesh)))
        check(not missing, "%s sockets missing %s" % (name, missing))
        slots = [str(s.material_slot_name) for s in mesh.static_materials]
        check(slots == record["slots"], "%s slots %s" % (name, slots))
        check(eal.save_asset(path, False), "save mesh " + name)
        table["meshes"]["SM_PD_" + name] = {
            "path": path, "min_cm": record["min_cm"], "max_cm": record["max_cm"], "triangles_per_lod": triangles, "slots": slots,
            "materials": [m.material_interface.get_name() if m.material_interface else None for m in mesh.static_materials],
            "sockets_cm": record["sockets_cm"], "convex_hulls": hulls, "morph_max_cm": record["morph_max_cm"], "notes": record["notes"]}
        print("PO mesh %s tris %s size %s hulls %d slots %s sockets %s" % (name, triangles, size, hulls, slots, sorted(record["sockets_cm"])))
    with open(TABLE, "w") as handle:
        json.dump(table, handle, indent=1)


if "textures" in STEPS:
    import_textures()
if "materials" in STEPS or "master" in STEPS:
    build_master()
if "materials" in STEPS:
    build_instances()
if "bounds" in STEPS:
    refresh_bounds()
if "meshes" in STEPS:
    import_meshes()
print("PO_DONE fails=%d %s" % (len(fails), fails))
