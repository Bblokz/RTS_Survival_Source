"""Imports the spines of the Purple Death (Coop_Paris) and builds the material that moves them.

    bash sp_run.sh sp_import.py                          textures, materials, meshes
    SP_ONLY=Scythe,Quill SP_STEPS=textures,meshes ...    a part of it
    SP_STEPS=instances                                   only the settings of the MI_PD_*
    SP_STEPS=master SP_MASTER=rebuild                    builds M_PD_Spine again, in a run of its own (its surface belongs to pd-look: ask first)

Sources: CustomMapItems/Environment/ParisDeathSpines (generate_spines.py). Meshes SM_PD_* in PurpleDeathGrowth/Meshes, material functions
MF_PD_SpinePose and MF_PD_SpineTurn (movement), master M_PD_Spine, instances MI_PD_* and textures in PurpleDeathGrowth/Materials/Organisms.
Meshes are deleted and imported again: importing over a mesh with LODs leaves empty LODs.
"""
import json
import os

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisDeathSpines/"
ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
MESHES, MATS = ROOT + "/Meshes", ROOT + "/Materials/Organisms"
TEXTURES, FUNCTIONS = MATS + "/Textures", ROOT + "/Materials/Functions"
TABLE = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/mesh_table.json"
ONLY = [n for n in os.environ.get("SP_ONLY", "").split(",") if n]
STEPS = os.environ.get("SP_STEPS", "textures,materials,meshes").split(",")
COLUMNS = 48
ORDER = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/next_import.json"          # {"only": [...], "steps": [...]}: changes a run that already waits in the queue; read once
if os.path.exists(ORDER):
    order = json.load(open(ORDER))
    ONLY, STEPS = order.get("only", ONLY), order.get("steps", STEPS)
    os.rename(ORDER, ORDER + ".done") if not os.path.exists(ORDER + ".done") else os.replace(ORDER, ORDER + ".done")

POSED = ["Lancet_A", "Lancet_B", "Lancet_C", "Tusk", "Scythe", "Quill", "Bulge_S", "Bulge_L", "ScytheStump", "QuillStump", "TuskStump"]
STILL = ["Needle", "NeedleStuck"]                                      # M_PD_Spine without movement, texture of the quill
ORGANISM = ["RootCord", "RootCord_B", "RootKnot"]          # M_PD_Organism
MOUNDS = ["Swallowed_Light", "Swallowed_Medium", "Swallowed_Heavy"]                                           # M_PD_Spine without movement; alpha = bare steel
SURFACE_OF = {"ScytheStump": "Scythe", "QuillStump": "Quill", "Needle": "Quill", "NeedleStuck": "Quill"}
FRAMES = {n: json.load(open(SRC + "Work/SM_PD_%s.json" % n))["frames"] for n in POSED if os.path.exists(SRC + "Work/SM_PD_%s.json" % n)}
# share of triangles and screen size per LOD
STANDING = [(1.0, 1.0), (.5, .22), (.2, .08)]
SMALL = [(1.0, 1.0), (.45, .10), (.2, .035)]
CORD = [(1.0, 1.0), (.45, .12)]
QUILLS = [(1.0, 1.0), (.55, .14), (.25, .06)]                          # full needles until about 75 m: reduced ones turn to splinters
LODS = {"Scythe": STANDING, "Quill": QUILLS, "Tusk": STANDING, "ScytheStump": STANDING, "QuillStump": STANDING, "RootCord": CORD, "RootCord_B": CORD, "Needle": [(1.0, 1.0)], "NeedleStuck": [(1.0, 1.0)]}

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        unreal.log_error("SP_FAIL " + what)
    return ok


def wanted(name):
    return not ONLY or name in ONLY


# -------------------------------------------------------------------------------------------------- textures
def import_file(filename, asset):
    task = unreal.AssetImportTask()
    for key, value in dict(filename=filename, destination_path=TEXTURES, destination_name=asset, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(TEXTURES + "/" + asset)
    check(texture, "texture " + asset)
    return texture


def import_textures():
    count = 0
    for name in POSED + ORGANISM + MOUNDS:
        if not wanted(name):
            continue
        for kind in "NM" if name not in SURFACE_OF else "":
            asset = "T_PD_%s_%s" % (name, kind)
            texture = import_file(SRC + "Textures/%s.png" % asset, asset)
            if not texture:
                continue
            texture.set_editor_property("srgb", False)
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if kind == "N" else unreal.TextureCompressionSettings.TC_MASKS)
            texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else unreal.TextureGroup.TEXTUREGROUP_WORLD)
            check(eal.save_asset(TEXTURES + "/" + asset, False), "save " + asset)
            count += 1
        if name in POSED:
            asset = "T_PD_%s_Pose" % name
            texture = import_file(SRC + "Textures/%s.exr" % asset, asset)
            if not texture:
                continue
            for key, value in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_HDR, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, filter=unreal.TextureFilter.TF_BILINEAR,
                                   address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP, never_stream=True, lod_group=unreal.TextureGroup.TEXTUREGROUP_16_BIT_DATA,
                                   power_of_two_mode=unreal.TexturePowerOfTwoSetting.NONE).items():
                texture.set_editor_property(key, value)
            size = (texture.blueprint_get_size_x(), texture.blueprint_get_size_y())
            check(size == (2 * COLUMNS, FRAMES[name] + 1), "%s size %s" % (asset, size))
            check(eal.save_asset(TEXTURES + "/" + asset, False), "save " + asset)
            count += 1
    print("SP textures", count)


# -------------------------------------------------------------------------------------------------- material
POSE = """
// One row per frame, one column per place on the body. Row 0 = the rest: P0 | T0. Row f + 1: dP, swing | rotation vector, scale.
float2 size = float2(%d.0, Frames + 1.0);
float x = (Column + 0.5) / size.x;
float y = (clamp(Frame, 0.0, Frames - 1.0) + 1.5) / size.y;
float3 p0 = Pose.SampleLevel(PoseSampler, float2(x, 0.5 / size.y), 0).xyz;
float3 t0 = normalize(Pose.SampleLevel(PoseSampler, float2(x + 0.5, 0.5 / size.y), 0).xyz);
float4 a = Pose.SampleLevel(PoseSampler, float2(x, y), 0);
float4 b = Pose.SampleLevel(PoseSampler, float2(x + 0.5, y), 0);
// needles get thicker with the distance to the camera, or they flicker: at 40 m a bare one is half a pixel wide. In the rest pose, so the fat moves along
float3 d = V - p0 + N * (Column > WidenFrom ? clamp(Distance * Widen - 1.0, 0.0, 4.5) : 0.0);
float3 k = cross(t0, d);
k /= max(length(k), 0.0001);
float s, c;
sincos(a.w, s, c);
float3 e = (d * c + cross(k, d) * s + k * dot(k, d) * (1.0 - c)) * b.w;          // a bristle turns against its mast and grows
float angle = length(b.xyz);
k = b.xyz / max(angle, 0.0001);
sincos(angle, s, c);
e = e * c + cross(k, e) * s + k * dot(k, e) * (1.0 - c);
Turn = b.xyz;
return a.xyz + e - (V - p0);
""" % (2 * COLUMNS)
STILL_WIDEN = "return N * (Column > WidenFrom ? clamp(Distance * Widen - 1.0, 0.0, 4.5) : 0.0);"
TURN = """
float angle = length(Turn);
float3 k = Turn / max(angle, 0.0001);
float s, c;
sincos(angle, s, c);
return N * c + cross(k, N) * s + k * dot(k, N) * (1.0 - c);
"""
BEAT = """
float x = frac(T * Rate - Order * Delay);
return smoothstep(0.0, 0.28, x) * (1.0 - smoothstep(0.28, 0.95, x));
"""
SURFACE = """
// plain stand-in until pd-look's MF_PD_Skin is there: wet plum skin, dark horn with paler worn parts, dry ash when it dies
float w = saturate(Wither);
float3 skin = lerp(lerp(float3(0.012, 0.0065, 0.0135), float3(0.028, 0.0085, 0.025), M.g), float3(0.050, 0.042, 0.041), w);
float3 horn = lerp(HornDark, HornPale, M.r * M.r) * lerp(1.0, 0.8, w);
float3 col = lerp(skin * lerp(0.3, 1.0, M.r), horn, M.a);
return float4(col, lerp(lerp(lerp(0.42, 0.21, M.g), HornRough, M.a), 0.88, w));
"""


class Graph:
    """Nodes in a material or in a material function."""

    def __init__(self, owner):
        self.owner, self.function = owner, isinstance(owner, unreal.MaterialFunction)

    def node(self, cls, x, y, **props):
        make = mel.create_material_expression_in_function if self.function else mel.create_material_expression
        e = make(self.owner, getattr(unreal, "MaterialExpression" + cls), x, y)
        for key, value in props.items():
            e.set_editor_property(key, value)
        return e

    def link(self, a, out, b, pin):
        check(mel.connect_material_expressions(a, out, b, pin), "link %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def custom(self, code, inputs, kind, x, y, title, extra=()):
        e = self.node("Custom", x, y, code=code, output_type=kind, description=title)
        pins, outs = [], []
        for name, _, _ in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        for name, output in extra:
            out = unreal.CustomOutput()
            out.set_editor_property("output_name", name)
            out.set_editor_property("output_type", output)
            outs.append(out)
        e.set_editor_property("inputs", pins)
        if outs:
            e.set_editor_property("additional_outputs", outs)
        for name, source, out in inputs:
            self.link(source, out, e, name)
        return e


F1, F3, F4 = (unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
LOCAL, WORLD, TANGENT = (unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT)
TO_WORLD, TO_TANGENT = unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD, unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT


def fresh_function(name, description):
    path = FUNCTIONS + "/" + name
    if eal.does_asset_exist(path):
        function = unreal.load_asset(path)
        for _ in range(30):                                                      # one call removes only every second node: what stays doubles the pins
            if mel.get_num_material_expressions_in_function(function) == 0:
                break
            mel.delete_all_material_expressions_in_function(function)
        check(mel.get_num_material_expressions_in_function(function) == 0, name + " is not empty")
    else:
        function = tools.create_asset(name, FUNCTIONS, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    function.set_editor_property("description", description)
    function.set_editor_property("expose_to_library", True)
    return function


def build_functions():
    """MF_PD_SpinePose: vertex shader. MF_PD_SpineTurn: turns the pixel's normal with the body."""
    f = fresh_function("MF_PD_SpinePose", "Moves a spine of the Purple Death to a frame of its pose strip. Offset goes to World Position Offset, Turn through a vertex interpolator into MF_PD_SpineTurn.")
    g = Graph(f)
    kind = unreal.FunctionInputType
    pose = g.node("FunctionInput", -900, 0, input_name="PoseMap", input_type=kind.FUNCTION_INPUT_TEXTURE2D, sort_priority=0)
    default = g.node("TextureObject", -1200, 0, texture=unreal.load_asset(TEXTURES + "/T_PD_Scythe_Pose"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    check(mel.connect_material_expressions(default, "", pose, ""), "preview of PoseMap")
    pose.set_editor_property("use_preview_value_as_default", True)
    frames = g.node("FunctionInput", -900, 150, input_name="PoseFrames", input_type=kind.FUNCTION_INPUT_SCALAR, sort_priority=1)
    frame = g.node("FunctionInput", -900, 300, input_name="PoseFrame", input_type=kind.FUNCTION_INPUT_SCALAR, sort_priority=2)
    column = g.node("ComponentMask", -650, 450, r=True, g=False, b=False, a=False)
    g.link(g.node("TextureCoordinate", -900, 450, coordinate_index=1), "", column, "")
    widen = g.node("FunctionInput", -900, 680, input_name="Widen", input_type=kind.FUNCTION_INPUT_SCALAR, sort_priority=3)
    widen_from = g.node("FunctionInput", -900, 800, input_name="WidenFrom", input_type=kind.FUNCTION_INPUT_SCALAR, sort_priority=4)
    away = g.node("Distance", -650, 920)
    g.link(g.node("WorldPosition", -900, 920, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), "", away, "A")
    g.link(g.node("CameraPositionWS", -900, 1020), "", away, "B")
    fat = [("N", g.node("PreSkinnedNormal", -900, 1120), ""), ("Column", column, ""), ("Distance", away, ""), ("Widen", widen, ""), ("WidenFrom", widen_from, "")]
    move = g.custom(POSE, [("Pose", pose, ""), ("Frames", frames, ""), ("Frame", frame, ""), ("V", g.node("PreSkinnedPosition", -900, 560), "")] + fat, F3, -400, 100, "frame of the pose strip", extra=[("Turn", F3)])
    still = g.custom(STILL_WIDEN, fat, F3, -400, 500, "needles without a pose strip")
    for n, (name, source, out, y) in enumerate((("Offset", move, "return", 0), ("Turn", move, "Turn", 250), ("StillOffset", still, "", 500))):
        t = g.node("Transform", 0, y, transform_source_type=LOCAL, transform_type=TO_WORLD)
        g.link(source, out, t, "")
        g.link(t, "", g.node("FunctionOutput", 300, y, output_name=name, sort_priority=n), "")
    mel.update_material_function(f)
    check(eal.save_asset(FUNCTIONS + "/MF_PD_SpinePose", False), "save MF_PD_SpinePose")
    f = fresh_function("MF_PD_SpineTurn", "Pixel shader: a tangent space normal, turned with the body of a posed spine. Turn = MF_PD_SpinePose.Turn through a VertexInterpolator.")
    g = Graph(f)
    normal = g.node("FunctionInput", -900, 0, input_name="Normal", input_type=kind.FUNCTION_INPUT_VECTOR3, sort_priority=0)
    turn = g.node("FunctionInput", -900, 200, input_name="Turn", input_type=kind.FUNCTION_INPUT_VECTOR3, sort_priority=1)
    a = g.node("Transform", -600, 0, transform_source_type=TANGENT, transform_type=TO_WORLD)
    g.link(normal, "", a, "")
    r = g.custom(TURN, [("N", a, ""), ("Turn", turn, "")], F3, -350, 50, "rotation vector")
    b = g.node("Transform", 0, 0, transform_source_type=WORLD, transform_type=TO_TANGENT)
    g.link(r, "", b, "")
    g.link(b, "", g.node("FunctionOutput", 300, 0, output_name="Normal"), "")
    mel.update_material_function(f)
    check(eal.save_asset(FUNCTIONS + "/MF_PD_SpineTurn", False), "save MF_PD_SpineTurn")
    print("SP functions built: SpinePose %d nodes, SpineTurn %d" % tuple(mel.get_num_material_expressions_in_function(unreal.load_asset(FUNCTIONS + "/" + n)) for n in ("MF_PD_SpinePose", "MF_PD_SpineTurn")))


def build_master():
    path = MATS + "/M_PD_Spine"
    if eal.does_asset_exist(path):
        if os.environ.get("SP_MASTER") != "rebuild":
            print("SP master kept")
            return
        print("SP_CRACK needed: master built anew")
        material = unreal.load_asset(path)
        for _ in range(30):
            if mel.get_num_material_expressions(material) == 0:
                break
            mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_PD_Spine", MATS, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_instanced_static_meshes", True)
    g = Graph(material)
    look, move, state = "1 Look", "2 Movement", "3 State (set by the game)"
    scalar = lambda name, value, group, y: g.node("ScalarParameter", -1700, y, parameter_name=name, default_value=value, group=group)
    normal = g.node("TextureSampleParameter2D", -1300, -900, parameter_name="NormalMap", sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, texture=unreal.load_asset(TEXTURES + "/T_PD_Scythe_N"), group=look)
    masks = g.node("TextureSampleParameter2D", -1300, -600, parameter_name="MaskMap", sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, texture=unreal.load_asset(TEXTURES + "/T_PD_Scythe_M"), group=look)
    colour = g.node("VertexColor", -1700, 700)
    # state: a parameter plus the instance's own number (0 = PoseFrame, 1 = Wither)
    sums = {}
    for name, index, y in (("PoseFrame", 0, 0), ("Wither", 1, 200)):
        add = g.node("Add", -1400, y)
        g.link(scalar(name, 0.0, state, y), "", add, "A")
        g.link(g.node("PerInstanceCustomData", -1700, y + 90, const_default_value=0.0, data_index=index), "", add, "B")
        sums[name] = add
    wither = g.node("VertexInterpolator", -1100, 200)
    g.link(sums["Wither"], "", wither, "")
    pose = g.node("MaterialFunctionCall", -1000, 0)
    check(pose.set_material_function(unreal.load_asset(FUNCTIONS + "/MF_PD_SpinePose")), "call MF_PD_SpinePose")
    g.link(g.node("TextureObjectParameter", -1700, -150, parameter_name="PoseMap", texture=unreal.load_asset(TEXTURES + "/T_PD_Scythe_Pose"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, group=move), "", pose, "PoseMap")
    g.link(scalar("PoseFrames", 322.0, move, -60), "", pose, "PoseFrames")
    g.link(sums["PoseFrame"], "", pose, "PoseFrame")
    g.link(scalar("Widen", 0.0006, move, 1150), "", pose, "Widen")                   # cm of extra radius per cm of distance
    g.link(scalar("WidenFrom", 1000.0, move, 1240), "", pose, "WidenFrom")           # columns above this are needles; 1000 = nothing is
    zero = g.node("Constant3Vector", -1000, 260, constant=unreal.LinearColor(0, 0, 0, 0))
    switched = {}
    for out, y in (("Offset", 0), ("Turn", 150)):
        s = g.node("StaticSwitchParameter", -700, y, parameter_name="UsePose", default_value=True, group=move)
        g.link(pose, out, s, "True")
        g.link(pose if out == "Offset" else zero, "StillOffset" if out == "Offset" else "", s, "False")
        switched[out] = s
    # a slow swelling of the muscles
    beat = g.custom(BEAT, [("T", g.node("Time", -1700, 850), ""), ("Rate", scalar("SwellRate", 0.45, move, 900), ""), ("Order", colour, "A"), ("Delay", scalar("TipDelay", 0.3, move, 980), "")], F1, -1300, 850, "beat 0..1")
    beat_pixel = g.node("VertexInterpolator", -1000, 950)
    g.link(beat, "", beat_pixel, "")
    swell = g.custom("return N * (Beat * Weight * Amount * saturate(1.0 - Wither));", [("N", g.node("VertexNormalWS", -1300, 1100), ""), ("Beat", beat, ""), ("Weight", colour, "R"), ("Amount", scalar("SwellAmount", 3.0, move, 1060), ""), ("Wither", sums["Wither"], "")], F3, -1000, 800, "swelling")
    offset = g.node("Add", -450, 300)
    g.link(switched["Offset"], "", offset, "A")
    g.link(swell, "", offset, "B")
    check(unreal.NomadicDeployEditorLibrary.connect_world_position_offset(offset, ""), "world position offset")
    turn = g.node("VertexInterpolator", -500, 150)
    g.link(switched["Turn"], "", turn, "")
    turned = g.node("MaterialFunctionCall", -250, -300)
    check(turned.set_material_function(unreal.load_asset(FUNCTIONS + "/MF_PD_SpineTurn")), "call MF_PD_SpineTurn")
    g.link(turn, "", turned, "Turn")
    skin_path = FUNCTIONS + "/MF_PD_Skin"
    prop = unreal.MaterialProperty
    if eal.does_asset_exist(skin_path):
        skin = g.node("MaterialFunctionCall", -700, -700)
        check(skin.set_material_function(unreal.load_asset(skin_path)), "call MF_PD_Skin")
        for a, out, pin in ((masks, "RGBA", "Masks"), (normal, "RGB", "NormalMap"), (wither, "", "Wither"), (beat_pixel, "", "Beat")):
            g.link(a, out, skin, pin)
        g.link(skin, "Normal", turned, "Normal")
        for out, target in (("BaseColor", prop.MP_BASE_COLOR), ("Roughness", prop.MP_ROUGHNESS), ("Specular", prop.MP_SPECULAR), ("AO", prop.MP_AMBIENT_OCCLUSION), ("Emissive", prop.MP_EMISSIVE_COLOR)):
            check(mel.connect_material_property(skin, out, target), "skin " + out)
        print("SP master uses MF_PD_Skin")
    else:
        vector = lambda name, value, y: g.node("VectorParameter", -1300, y, parameter_name=name, default_value=unreal.LinearColor(*value), group=look)
        surface = g.custom(SURFACE, [("M", masks, "RGBA"), ("Wither", wither, ""), ("HornDark", vector("HornDark", (.028, .020, .017, 1), -1100), ""), ("HornPale", vector("HornPale", (.175, .130, .090, 1), -1200), ""),
                                     ("HornRough", scalar("HornRough", .42, look, -1300), "")], F4, -700, -700, "stand-in surface")
        for channels, target in (("rgb", prop.MP_BASE_COLOR), ("a", prop.MP_ROUGHNESS)):
            m = g.node("ComponentMask", -400, -700 if channels == "rgb" else -600, **{c: c in channels for c in "rgba"})
            g.link(surface, "", m, "")
            mel.connect_material_property(m, "", target)
        g.link(normal, "RGB", turned, "Normal")
        mel.connect_material_property(masks, "R", prop.MP_AMBIENT_OCCLUSION)
        glow = g.custom("return float3(0.25, 0.019, 0.225) * (M.b * (0.45 + 0.55 * Beat) * saturate(1.0 - Wither));", [("M", masks, "RGBA"), ("Beat", beat_pixel, ""), ("Wither", wither, "")], F3, -700, -450, "light in the cracks")
        mel.connect_material_property(glow, "", prop.MP_EMISSIVE_COLOR)
        print("SP master uses its stand-in surface")
    check(mel.connect_material_property(turned, "Normal", prop.MP_NORMAL), "normal")
    mel.layout_material_expressions(material)
    mel.recompile_material(material)
    check(eal.save_asset(path, False), "save master")
    st = mel.get_statistics(material)
    print("SP master nodes %d, vertex %d, pixel %d instructions, samplers %d" % (mel.get_num_material_expressions(material), st.num_vertex_shader_instructions, st.num_pixel_shader_instructions, st.num_samplers))


WET_BONE = .32                                                          # roughness of bone: slime stands on it
SCALARS = {"Scythe": dict(SwellAmount=4.0, HornRough=WET_BONE), "Quill": dict(SwellAmount=3.5, WidenFrom=23.5), "QuillStump": dict(SwellAmount=0.0, WidenFrom=23.5), "Needle": dict(SwellAmount=0.0, WidenFrom=-1.0), "Bulge_S": dict(SwellAmount=0.0), "Bulge_L": dict(SwellAmount=0.0)}
SCALARS.update({n: dict(SwellAmount=0.0, HornRough=WET_BONE) for n in ("Lancet_A", "Lancet_B", "Lancet_C", "Tusk", "TuskStump", "ScytheStump")})
SCALARS.update({n: dict(SwellAmount=4.0, SwellRate=.30, HornRough=.46) for n in MOUNDS})
QUILL_HORN = {"HornDark": (.045, .035, .030, 1.0), "HornPale": (.50, .41, .30, 1.0)}         # thin needles need more light than a thick bone
STEEL = {"HornDark": (.030, .017, .010, 1.0), "HornPale": (.115, .105, .092, 1.0)}          # on the mounds alpha is bare steel: rust in the dark parts
ORGANISM_SCALARS = {n: dict(SwellAmount=7.0, SwellRate=0.55, PulseLength=600.0, TipDelay=0.0, GlowStrength=1.0) for n in ("RootCord", "RootCord_B")}
LOOK = {"FleshColor": (0.016, 0.0070, 0.019, 1.0), "VesselColor": (0.036, 0.0090, 0.032, 1.0), "GlowColor": (0.25, 0.019, 0.225, 1.0), "DryFleshColor": (0.050, 0.042, 0.041, 1.0), "DryVesselColor": (0.034, 0.028, 0.029, 1.0)}


BEAT_GLOW = {"RootCord": 0.6, "RootCord_B": 0.6, "RootKnot": 0.0}          # the beat runs along the cord as light; numbers from pd-look (26 Dec)


# The wet look has a parent of its own, made by pd-look. Cords and knots hang on it since 26 Dec 08:46; SP_WET=0 puts them back on the old one. The mounds stay on M_PD_Spine.
ORGANISM_PARENT = MATS + ("/M_PD_OrganismWet" if os.environ.get("SP_WET", "1") != "0" else "/M_PD_Organism")


def build_instances():
    if not check(unreal.load_asset(ORGANISM_PARENT), "parent " + ORGANISM_PARENT):
        return
    vectors = [str(n) for n in mel.get_vector_parameter_names(unreal.load_asset(MATS + "/M_PD_Spine"))]
    scalars = [str(n) for n in mel.get_scalar_parameter_names(unreal.load_asset(MATS + "/M_PD_Spine"))]
    for name in POSED + STILL + ORGANISM + MOUNDS:
        if not wanted(name) or name == "NeedleStuck":
            continue
        path = MATS + "/MI_PD_" + name
        if not eal.does_asset_exist(path):
            tools.create_asset("MI_PD_" + name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        instance = unreal.load_asset(path)
        organism = name in ORGANISM
        mel.set_material_instance_parent(instance, unreal.load_asset(ORGANISM_PARENT if organism else MATS + "/M_PD_Spine"))
        if name == "Bulge_L":
            print("SP_CRACK needed: " + name)                                   # sp_run.sh then runs pd-look's build_crack_light.py, in a process of its own
        mel.clear_all_material_instance_parameters(instance)                    # nothing stays behind that the parent no longer has
        surface = SURFACE_OF.get(name, name)
        for key, kind in (("NormalMap", "N"), ("MaskMap", "M")):
            mel.set_material_instance_texture_parameter_value(instance, key, unreal.load_asset("%s/T_PD_%s_%s" % (TEXTURES, surface, kind)))
        values = dict(ORGANISM_SCALARS.get(name, dict(SwellAmount=3.0, SwellRate=.35)), RoughnessFlesh=.42, RoughnessVessel=.21) if organism else {k: v for k, v in SCALARS.get(name, dict(SwellAmount=0.0)).items() if k in scalars}
        if organism and ORGANISM_PARENT.endswith("Wet"):                         # the old parent has no BeatGlow
            values["BeatGlow"] = BEAT_GLOW[name]
        if name in POSED:
            mel.set_material_instance_texture_parameter_value(instance, "PoseMap", unreal.load_asset("%s/T_PD_%s_Pose" % (TEXTURES, name)))
            values["PoseFrames"] = float(FRAMES[name])
        if name in STILL + MOUNDS:
            mel.set_material_instance_static_switch_parameter_value(instance, "UsePose", False)
        if name in MOUNDS or "WidenFrom" in SCALARS.get(name, {}):
            for key, value in (STEEL if name in MOUNDS else QUILL_HORN).items():
                if key in vectors:
                    mel.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value))
        if organism:
            for key, value in LOOK.items():
                mel.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value))
        for key, value in values.items():
            mel.set_material_instance_scalar_parameter_value(instance, key, value)
            check(abs(mel.get_material_instance_scalar_parameter_value(instance, key) - value) < 1e-3, "%s %s" % (name, key))
        if not organism:                                                        # MF_PD_Skin shows bone only when asked. Also set before the function has it: no moment without bone
            mel.set_material_instance_scalar_parameter_value(instance, "BoneFromAlpha", 1.0)
        mel.update_material_instance(instance)
        check(eal.save_asset(path, False), "save MI " + name)
    print("SP instances done")


# -------------------------------------------------------------------------------------------------- meshes
def options():
    o = unreal.FbxImportUI()
    for key, value in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False).items():
        o.set_editor_property(key, value)
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, one_convex_hull_per_ucx=True, import_uniform_scale=100.0, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                           vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        o.static_mesh_import_data.set_editor_property(key, value)
    return o


def set_bounds(mesh, name, record):
    """Room for every pose. Y is mirrored: Unreal's Y is Blender's -Y."""
    lo, hi = record.get("pose_min_cm") or record["morph_box_min_cm"], record.get("pose_max_cm") or record["morph_box_max_cm"]
    slack = 0.0 if name in STILL else 12.0
    up = [slack + max(0.0, hi[n] - record["max_cm"][n]) for n in range(3)]
    down = [slack + max(0.0, record["min_cm"][n] - lo[n]) for n in range(3)]
    up[1], down[1] = down[1], up[1]
    down[2] = min(down[2], 60.0)                                               # what waits under the street needs no box
    if name.startswith("RootCord"):
        up[0] = down[0] = 0.0                                                  # a spline mesh stretches the box: room along X opens the joints
    mesh.set_editor_property("positive_bounds_extension", unreal.Vector(*up))
    mesh.set_editor_property("negative_bounds_extension", unreal.Vector(*down))


def import_meshes():
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    table = json.load(open(TABLE)) if os.path.exists(TABLE) else {}
    for name in POSED + STILL + ORGANISM + MOUNDS:
        source = SRC + "Work/SM_PD_%s.json" % name
        if not wanted(name) or not os.path.exists(source):
            continue
        record = json.load(open(source))
        path = "%s/SM_PD_%s" % (MESHES, name)
        if eal.does_asset_exist(path):
            users = [str(r) for r in eal.find_package_referencers_for_asset(path, False)]
            if users:
                print("SP note: %s is used by %s" % (name, users[:4]))
            eal.delete_asset(path)
        task = unreal.AssetImportTask()
        for key, value in dict(filename=SRC + "FBX/SM_PD_%s.FBX" % name, destination_path=MESHES, destination_name="SM_PD_" + name, automated=True, replace_existing=True, save=False, options=options()).items():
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
        build = subsystem.get_lod_build_settings(mesh, 0)
        build.set_editor_property("generate_lightmap_u_vs", False)
        build.set_editor_property("use_full_precision_u_vs", True)                # UV1.x is a column number from 0 to 47
        build.set_editor_property("distance_field_resolution_scale", 0.0)      # it moves: a frozen distance field would throw a wrong shade
        subsystem.set_lod_build_settings(mesh, 0, build)
        lods = LODS.get(name, SMALL)
        reduce = unreal.EditorScriptingMeshReductionOptions()
        reduce.set_editor_property("auto_compute_lod_screen_size", False)
        reduce.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(percent_triangles=p, screen_size=s) for p, s in lods])
        subsystem.set_lods(mesh, reduce)
        for index in range(len(mesh.static_materials)):
            mesh.set_material(index, unreal.load_asset(MATS + "/MI_PD_" + ("Needle" if name == "NeedleStuck" else name)))
        set_bounds(mesh, name, record)
        subsystem.set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        count = subsystem.get_lod_count(mesh)
        triangles = [mesh.get_num_triangles(n) for n in range(count)]
        check(count == len(lods) and all(triangles) and all(b < a for a, b in zip(triangles, triangles[1:])), "%s LODs %s" % (name, triangles))
        hulls = subsystem.get_convex_collision_count(mesh)
        check(hulls == len(record["hulls"]), "%s hulls %d of %d" % (name, hulls, len(record["hulls"])))
        channels = subsystem.get_num_uv_channels(mesh, 0)
        check(channels == (3 if name in ORGANISM else 2) and subsystem.has_vertex_colors(mesh), "%s uv channels %d, colours %s" % (name, channels, subsystem.has_vertex_colors(mesh)))
        check(eal.save_asset(path, False), "save mesh " + name)
        box = mesh.get_bounding_box()
        table["SM_PD_" + name] = dict(path=path, triangles_per_lod=triangles, screen_sizes=[s for _, s in lods], hulls=hulls, rest_min_cm=record["min_cm"], rest_max_cm=record["max_cm"], frames=record.get("frames", 1), clips=record.get("clips", {}), notes=record["notes"])
        print("SP mesh %s tris %s hulls %d box %s .. %s" % (name, triangles, hulls, [round(v) for v in (box.min.x, box.min.y, box.min.z)], [round(v) for v in (box.max.x, box.max.y, box.max.z)]))
    json.dump(table, open(TABLE, "w"), indent=1)


eal.make_directory(FUNCTIONS)
if "textures" in STEPS:
    import_textures()
if "functions" in STEPS or ("materials" in STEPS and not eal.does_asset_exist(FUNCTIONS + "/MF_PD_SpinePose")):
    build_functions()
if "materials" in STEPS or "master" in STEPS:
    build_master()
if "materials" in STEPS or "instances" in STEPS:
    build_instances()
if "meshes" in STEPS:
    import_meshes()
print("SP_DONE fails=%d %s" % (len(fails), fails))
