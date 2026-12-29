"""Light from the cracks of the broken ground of a tusk, scythe or quill (SM_PD_Bulge_L): the warning under a tank must be readable in the violet dusk of Coop_Paris.

    PD_CRACK=trial   copies in Tests/Look (M_PD_SpineCrack, MI_PD_Bulge_L_Crack); the game's files stay as they are
    PD_CRACK=live    adds the nodes to M_PD_Spine and switches them on in MI_PD_Bulge_L only

Adds to M_PD_Spine the static switch UseCrackLight (off) and the numbers CrackGlow (0) and CrackColor, CrackCore. Off means: the same shader as before, no cost for the spines.
The light follows the pose frame of the instance (custom data 0): grows with the swelling, clear from frame 16, before 0.5 s, full from 38, gone at 55, where the ground of a scythe rests.
Run it again after "sp_import.py" has built M_PD_Spine or MI_PD_Bulge_L anew: that clears both. Map: crack_map.py. A second run changes nothing but the numbers."""
import os
import unreal as E

LIVE = os.environ["PD_CRACK"] == "live"
ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/"
ORG, TRIAL = ROOT + "Materials/Organisms/", ROOT + "Tests/Look/"
PNG = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/T_PD_Bulge_L_Crack.png"
MASTER, INSTANCE = (ORG + "M_PD_Spine", ORG + "MI_PD_Bulge_L") if LIVE else (TRIAL + "M_PD_SpineCrack", TRIAL + "MI_PD_Bulge_L_Crack")
TEXTURE = (ORG + "Textures/" if LIVE else TRIAL) + "T_PD_Bulge_L_Crack"
GLOW = float(os.environ.get("PD_CRACK_GLOW", "1.6"))
A, L, MP = E.EditorAssetLibrary, E.MaterialEditingLibrary, E.MaterialProperty
fails = []

STATE = """
// Where on the closed dome (5.12 m wide map), and how much light the movement gives now.
float Rise = 0.85 * smoothstep(2, 16, Frame) + 0.15 * smoothstep(16, 38, Frame);
float Turn = Random * 6.283;
float Side = 1 + 0.55 * clamp(dot(V.xy, float2(cos(Turn), sin(Turn))) / 110.0, -1, 1);          // each slab is hotter on a side of its own
float Live = 0.88 + 0.12 * sin(Time * 5 + Turn * 3 + V.x * 0.02);
return float3(V.xy / 512.0 + 0.5, Rise * (1 - smoothstep(46, 55, Frame)) * Side * Live * saturate(1 - Wither));
"""
LIGHT = """
// Hot in the depth of a crack, dark red at its lips; ridges of the skin (Relief = open to the sky) stand before the light.
float C = saturate(Crack * 1.35 - 0.35 * Relief * (1 - Crack));
return Skin + lerp(Edge.rgb * C, Core.rgb, C * C * C) * (C * Glow * S.z);
"""


def check(ok, what):
    if not ok:
        fails.append(what); E.log_error("PDCRACK FAIL " + what)
    return ok


def texture():
    task = E.AssetImportTask()
    folder, name = TEXTURE.rsplit("/", 1)
    for k, v in dict(filename=PNG, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    E.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = E.load_asset(TEXTURE)
    if check(t, "texture"):
        for k, v in dict(srgb=False, compression_settings=E.TextureCompressionSettings.TC_GRAYSCALE, address_x=E.TextureAddress.TA_CLAMP, address_y=E.TextureAddress.TA_CLAMP, lod_group=E.TextureGroup.TEXTUREGROUP_WORLD).items():
            t.set_editor_property(k, v)
        check(A.save_asset(TEXTURE, False), "save texture")
    return t


def sources(m, call):
    names = [str(n) for n in L.get_material_expression_input_names(call)]
    return dict(zip(names, L.get_inputs_for_material_expression(m, call)))


def master(t):
    if not LIVE:
        for p in (INSTANCE, MASTER):
            if A.does_asset_exist(p):
                A.delete_asset(p)
        A.duplicate_asset(ORG + "M_PD_Spine", MASTER)
    m = E.load_asset(MASTER)
    if "UseCrackLight" in [str(n) for n in L.get_static_switch_parameter_names(m)]:
        E.log("PDCRACK the master has it already"); return m
    before = L.get_num_material_expressions(m)
    calls = {c.get_editor_property("material_function").get_name(): c for c in E.ObjectIterator(E.MaterialExpressionMaterialFunctionCall) if c.get_outer() == m and c.get_editor_property("material_function")}
    skin, pose = calls.get("MF_PD_Skin"), calls.get("MF_PD_SpinePose")
    if not check(skin and pose, "calls %s" % list(calls)) or not check(L.get_material_property_input_node(m, MP.MP_EMISSIVE_COLOR) == skin, "emissive comes from the skin"):
        return None
    frame, wither = sources(m, pose).get("PoseFrame"), sources(m, skin).get("Wither")
    masks = next((e for e in E.ObjectIterator(E.MaterialExpressionTextureSampleParameter2D) if e.get_outer() == m and str(e.get_editor_property("parameter_name")) == "MaskMap"), None)
    if not check(masks, "MaskMap"):
        return None
    # the interpolator of Wither lies in the pixel shader; the vertex shader takes what goes into it
    wither = wither and next(iter(L.get_inputs_for_material_expression(m, wither)), None)
    if not check(frame and wither, "frame %s wither %s" % (frame, wither)):
        return None

    def node(cls, y, **props):
        e = L.create_material_expression(m, getattr(E, "MaterialExpression" + cls), 600, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(a, out, b, pin):
        check(L.connect_material_expressions(a, out, b, pin), "link %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def custom(code, y, title, inputs):
        e = node("Custom", y, code=code, output_type=E.CustomMaterialOutputType.CMOT_FLOAT3, description=title)
        pins = []
        for n, _, _ in inputs:
            p = E.CustomInput(); p.set_editor_property("input_name", n); pins.append(p)
        e.set_editor_property("inputs", pins)
        for n, s, out in inputs:
            link(s, out, e, n)
        return e

    G = "4 Light in the cracks"
    state = custom(STATE, 1400, "Place on the dome, light of the movement", [("V", node("PreSkinnedPosition", 1500), ""), ("Frame", frame, ""), ("Wither", wither, ""), ("Time", node("Time", 1600), ""), ("Random", node("PerInstanceRandom", 1550), "")])
    carry = node("VertexInterpolator", 1400); link(state, "", carry, "")
    uv = node("ComponentMask", 1500, r=True, g=True, b=False, a=False); link(carry, "", uv, "")
    crack = node("TextureSampleParameter2D", 1600, parameter_name="CrackMap", texture=t, sampler_type=E.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, group=G); link(uv, "", crack, "UVs")
    light = custom(LIGHT, 1400, "Light in the cracks", [
        ("Skin", skin, "Emissive"), ("Crack", crack, "R"), ("Relief", masks, "R"), ("S", carry, ""), ("Glow", node("ScalarParameter", 1700, parameter_name="CrackGlow", default_value=0.0, group=G), ""),
        ("Edge", node("VectorParameter", 1800, parameter_name="CrackColor", default_value=E.LinearColor(0.55, 0.010, 0.20, 1), group=G), ""),
        ("Core", node("VectorParameter", 1900, parameter_name="CrackCore", default_value=E.LinearColor(1.0, 0.085, 0.40, 1), group=G), "")])
    switch = node("StaticSwitchParameter", 1300, parameter_name="UseCrackLight", default_value=False, group=G)
    link(light, "", switch, "True"); link(skin, "Emissive", switch, "False")
    check(L.connect_material_property(switch, "", MP.MP_EMISSIVE_COLOR), "emissive")
    L.recompile_material(m)
    E.log("PDCRACK nodes %d -> %d" % (before, L.get_num_material_expressions(m)))
    return m


def instance(m):
    if not LIVE:
        A.duplicate_asset(ORG + "MI_PD_Bulge_L", INSTANCE)
    i = E.load_asset(INSTANCE)
    if not LIVE:
        L.set_material_instance_parent(i, m)
    L.set_material_instance_static_switch_parameter_value(i, "UseCrackLight", True)
    L.set_material_instance_scalar_parameter_value(i, "CrackGlow", GLOW)
    L.update_material_instance(i)
    check(L.get_material_instance_static_switch_parameter_value(i, "UseCrackLight") and abs(L.get_material_instance_scalar_parameter_value(i, "CrackGlow") - GLOW) < 1e-3, "values of the instance")
    return i


def numbers(name, x):
    s = L.get_statistics(x)
    E.log("PDCRACK %s: vertex %d, pixel %d instructions, samplers %d" % (name, s.num_vertex_shader_instructions, s.num_pixel_shader_instructions, s.num_samplers))


numbers("before master", E.load_asset(ORG + "M_PD_Spine")); numbers("before slab", E.load_asset(ORG + "MI_PD_Bulge_L"))
t = texture()
m = t and master(t)
i = m and instance(m)
if not fails and i:
    check(A.save_asset(MASTER, False), "save master"); check(A.save_asset(INSTANCE, False), "save instance")
    numbers("after master", m); numbers("after slab", i)
E.log("PDCRACK_DONE live=%s fails=%d %s" % (LIVE, len(fails), fails))
