"""Decoys of Ger_Velbert in Unreal: textures, master, instances, meshes, Blueprints. Commandlet, DebugGame editor (the C++ classes).
    ue.sh decoy_build.py <log> [DEC_STEPS=textures,materials,meshes,blueprints] [DEC_ONLY=part of a mesh name]
Writes only below /Game/RTS_Survival/Blueprints/Environment/Velbert/Decoy."""
import json
import math
import os
import re
import subprocess
import sys
import time
import traceback

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Source/Tools/"
sys.path[:0] = [ROOT + "VelbertMap/decoy", ROOT + "WallChunks"]
for name in ("shaders", "decoy_layout", "make_wall_holes_material"):
    sys.modules.pop(name, None)
import decoy_layout as DL  # noqa: E402
import make_wall_holes_material as WH  # noqa: E402
import shaders as SH  # noqa: E402

LIVE = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Decoy"
HOME = LIVE + os.environ.get("DEC_SUFFIX", "")                                    # DEC_SUFFIX=_Work: a trial folder that no map uses
MATS, TEXS, MESHES = HOME + "/Materials", HOME + "/Textures", HOME + "/Meshes"
PNG, FBX = "V:/RR_Velbert/decoy/textures/", "V:/RR_Velbert/blender/decoy/fbx/"
EAL, MEL, MP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
AT = unreal.AssetToolsHelpers.get_asset_tools()
SETS = ("Timber", "Cloth", "Tarp", "Felt", "Paint", "Metal", "Char", "Ground")
HOLED = ("Timber", "Cloth", "Tarp", "Felt", "Paint", "Metal")
ONLY = os.environ.get("DEC_ONLY", "")
FAILS = []
V, C = unreal.Vector, unreal.LinearColor


def log(*a):
    unreal.log("DECOY " + " ".join(str(x) for x in a))


def fail(*a):
    FAILS.append(" ".join(str(x) for x in a))
    log("FAILED", *a)


def save(a):
    for _ in range(5):
        if EAL.save_loaded_asset(a, False):
            return
        time.sleep(3)
    fail("save", a.get_path_name())


def need(path):
    a = unreal.load_asset(path)
    if a is None:
        fail("missing", path)
    return a


# ------------------------------------------------------------------ textures
def textures():
    tc, tg = unreal.TextureCompressionSettings, unreal.TextureGroup
    for s in SETS:
        for kind in ("BC", "N", "ORM"):
            n = "T_VEL_Decoy_%s_%s" % (s, kind)
            t = unreal.AssetImportTask()
            t.filename, t.destination_path, t.destination_name = PNG + n + ".png", TEXS, n
            t.automated, t.replace_existing, t.save = True, True, False
            AT.import_asset_tasks([t])
            x = need(TEXS + "/" + n)
            x.set_editor_property("compression_settings", tc.TC_NORMALMAP if kind == "N" else tc.TC_BC7)
            x.set_editor_property("srgb", kind == "BC")
            x.set_editor_property("lod_group", tg.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else tg.TEXTUREGROUP_WORLD)
            save(x)
            log("texture", n, x.blueprint_get_size_x(), x.blueprint_get_size_y())


# ------------------------------------------------------------------ material
def master():
    path = MATS + "/M_VEL_Decoy"
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("M_VEL_Decoy", MATS, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("opacity_mask_clip_value", 0.5)
    m.set_editor_property("used_with_niagara_mesh_particles", True)                  # the splinters of a hit wear Timber, Felt and Metal; without it they are grey in the game

    def X(cls, x, y, **props):
        e = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(a, out, b, pin):
        if not MEL.connect_material_expressions(a, out, b, pin):
            fail("link", a.get_name(), out, b.get_name(), pin)

    def scalar(n, v, y, cpd=None):
        e = X("ScalarParameter", -1500, y, parameter_name=n, default_value=v)
        if cpd is not None:
            e.set_editor_property("use_custom_primitive_data", True)
            e.set_editor_property("primitive_data_index", cpd)
        return e

    def tex(n, asset, y, kind):
        return X("TextureSampleParameter2D", -1900, y, parameter_name=n, texture=need(TEXS + "/T_VEL_Decoy_Timber_" + asset), sampler_type=kind)
    ST = unreal.MaterialSamplerType
    bc, nm, orm = tex("BaseTex", "BC", -600, ST.SAMPLERTYPE_COLOR), tex("NormalTex", "N", -300, ST.SAMPLERTYPE_NORMAL), tex("OrmTex", "ORM", 0, ST.SAMPLERTYPE_LINEAR_COLOR)

    def four(a, y):
        e = X("AppendVector", -1500, y)
        link(a, "RGB" if a is not vc else "", e, "A")
        link(a, "A", e, "B")
        return e
    vc = X("VertexColor", -1900, 300)
    vc4, orm4 = four(vc, 300), four(orm, 0)
    lp, now, nrm = X("LocalPosition", -1900, 500), X("Time", -1900, 600), X("VertexNormalWS", -1900, 700)
    try:
        lp.set_editor_property("included_offsets", unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    except Exception as e:  # noqa: BLE001
        log("local position offsets:", e)
    P = dict(VC=vc4, ORM=orm4, LP=lp, T=now, N=nrm, Base=bc, Alpha=(bc, "A"), Burn=scalar("Burn", 0, 800, 0), Heat=scalar("Heat", 0, 880, 1), Glow=scalar("Glow", 0, 960, 2), Raise=scalar("Raise", 1, 1040, 3),
             Wear=scalar("Wear", .5, 1120, 4), Phase=scalar("Phase", 0, 1200, 5), Fold=scalar("Fold", 0, 1280, 6), Height=scalar("Height", 800, 1360, 7),
             Kind=scalar("Kind", 0, 1440), WindAmount=scalar("WindAmount", 7, 1520), GlowMul=scalar("GlowMul", 0, 1600), EmberMul=scalar("EmberMul", 0, 1680), DitherAmount=scalar("DitherAmount", 0, 1760),
             GlowCol=X("VectorParameter", -1500, 1850, parameter_name="GlowCol", default_value=C(1, .5, .15, 1)), EmberCol=X("VectorParameter", -1500, 2050, parameter_name="EmberCol", default_value=C(1, .2, .03, 1)))

    def custom(code, pins, size, x, y, what):
        e = X("Custom", x, y, code=code, description=what, output_type=getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % size))
        ins = []
        for p in pins:
            i = unreal.CustomInput()
            i.set_editor_property("input_name", p)
            ins.append(i)
        e.set_editor_property("inputs", ins)
        for p in pins:
            a = P[p]
            link(a[0] if isinstance(a, tuple) else a, a[1] if isinstance(a, tuple) else "RGB" if a is bc else "", e, p)
        return e
    noise = need(WH.NOISE)
    xy = X("Custom", -1200, -900, code="return float2(LP.x + LP.y * 0.83, LP.z * 1.1 + LP.y * 0.21) / 420.0;", output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    i = unreal.CustomInput()
    i.set_editor_property("input_name", "LP")
    xy.set_editor_property("inputs", [i])
    link(lp, "", xy, "LP")
    fine = X("Multiply", -1000, -800, const_b=4.7)
    link(xy, "", fine, "A")
    for key, uv, y in (("N1", xy, -1000), ("N2", fine, -800)):
        s = X("TextureSample", -800, y, texture=noise, sampler_type=ST.SAMPLERTYPE_LINEAR_GRAYSCALE)
        link(uv, "", s, "UVs")
        P[key] = (s, "R")
    P["Field"] = custom(SH.FIELD, ["LP", "Height", "Burn", "N1", "N2"], 2, -600, -900, "fire line")
    # DitherTemporalAA as a function call
    dit = X("MaterialFunctionCall", -900, 1700)
    dit.set_material_function(need("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    half = X("Constant", -1100, 1750, r=0.5)
    if not MEL.connect_material_expressions(half, "", dit, "Alpha Threshold"):
        log("dither input:", MEL.get_material_expression_input_names(dit))
    P["Dither"] = dit
    look = custom(SH.LOOK, ["Base", "VC", "ORM", "Wear", "Burn", "Kind", "Field", "N", "N1", "N2", "EmberMul", "Glow", "GlowMul"], 3, -300, -600, "colour, soot, char")
    glow = custom(SH.GLOWS, ["LP", "T", "VC", "ORM", "Burn", "Kind", "Field", "Heat", "Glow", "GlowMul", "GlowCol", "EmberMul", "EmberCol"], 3, -300, -200, "lamps and embers")
    rough = custom(SH.ROUGH, ["ORM", "Burn", "Kind", "Field", "Glow", "GlowMul"], 1, -300, 100, "roughness")
    mask = custom(SH.MASK, ["Alpha", "Dither", "DitherAmount", "Kind", "Burn", "Field", "Fold"], 1, -300, 300, "burnt away")
    shape = custom(SH.SHAPE, ["LP", "VC", "Raise", "Fold", "Kind", "Height"], 3, -300, 900, "raise and fold")
    wind = custom(SH.WIND, ["LP", "VC", "T", "N", "Phase", "WindAmount", "Burn"], 3, -300, 1200, "wind")
    world = X("Transform", 0, 900, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(shape, "", world, "")
    total = X("Add", 200, 1000)
    link(world, "", total, "A")
    link(wind, "", total, "B")
    spec = scalar("Specular", .35, 2250)
    for a, out, prop in ((look, "", MP.MP_BASE_COLOR), (glow, "", MP.MP_EMISSIVE_COLOR), (rough, "", MP.MP_ROUGHNESS), (mask, "", MP.MP_OPACITY_MASK),
                         (nm, "RGB", MP.MP_NORMAL), (orm, "B", MP.MP_METALLIC), (orm, "R", MP.MP_AMBIENT_OCCLUSION), (spec, "", MP.MP_SPECULAR)):
        if not MEL.connect_material_property(a, out, prop):
            fail("property", prop)
    if not unreal.NomadicDeployEditorLibrary.connect_world_position_offset(total, ""):      # Python has no name for this property
        fail("world position offset")
    MEL.recompile_material(m)
    save(m)
    return m


def haze():
    """Unlit, additive: no existing master is a sheet that follows custom primitive data 2 (glow) and fades when seen from the side."""
    path = MATS + "/M_VEL_Decoy_Haze"
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("M_VEL_Decoy_Haze", MATS, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    for k, v in dict(two_sided=True, blend_mode=unreal.BlendMode.BLEND_ADDITIVE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, disable_depth_test=False).items():
        m.set_editor_property(k, v)

    def X(cls, y, **props):
        e = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), -900, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e
    slot = {}
    for i, (name, index) in enumerate((("Glow", 2), ("Burn", 0), ("Heat", 1), ("Fold", 6), ("Phase", 5))):       # VelbertDecoySlots
        slot[name] = X("ScalarParameter", 1000 + 100 * i, parameter_name=name, default_value=0.0)
        slot[name].set_editor_property("use_custom_primitive_data", True)
        slot[name].set_editor_property("primitive_data_index", index)
    pins = dict(UV=X("TextureCoordinate", 0), N=X("VertexNormalWS", 100), V=X("CameraVectorWS", 200), T=X("Time", 1400), FireLight=X("ScalarParameter", 1500, parameter_name="FireLight", default_value=0.0), FireSoft=X("ScalarParameter", 1550, parameter_name="FireSoft", default_value=1.0), **slot, Strength=X("ScalarParameter", 400, parameter_name="Strength", default_value=.045), Pool=X("ScalarParameter", 450, parameter_name="Pool", default_value=0.0),
                HazeCol=X("VectorParameter", 500, parameter_name="HazeCol", default_value=C(1, .60, .27, 1)),
                Ground=X("SceneTexture", 850, scene_texture_id=unreal.SceneTextureId.PPI_BASE_COLOR),
                Cloud=X("TextureSample", 700, texture=need(WH.NOISE), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE))
    pins["Fine"] = X("TextureSample", 1700, texture=need(WH.NOISE), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    place = X("WorldPosition", 1600)
    flat = X("ComponentMask", 1650, r=True, g=True, b=False, a=False)
    MEL.connect_material_expressions(place, "", flat, "")
    for k, size in (("Cloud", 5200.0), ("Fine", 1300.0)):                              # cm for one repeat of the noise on the ground
        scaled = X("Divide", int(size), const_b=size)
        if not (MEL.connect_material_expressions(flat, "", scaled, "A") and MEL.connect_material_expressions(scaled, "", pins[k], "UVs")):
            fail("haze noise", k)
    e = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 200)
    ins = []
    for p in pins:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", p)
        ins.append(i)
    e.set_editor_property("inputs", ins)
    e.set_editor_property("code", SH.HAZE)
    e.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    for p, a in pins.items():
        if not MEL.connect_material_expressions(a, {"Cloud": "R", "Fine": "R", "Ground": "Color"}.get(p, ""), e, p):
            fail("haze link", p)
    if not MEL.connect_material_property(e, "", MP.MP_EMISSIVE_COLOR):
        fail("haze emissive")
    fade = MEL.create_material_expression(m, unreal.MaterialExpressionDepthFade, -400, 500)
    if not MEL.connect_material_expressions(X("ScalarParameter", 600, parameter_name="FadeDistance", default_value=350.0), "", fade, "FadeDistance"):
        fail("haze fade distance")
    if not MEL.connect_material_property(fade, "", MP.MP_OPACITY):
        fail("haze fade")
    MEL.recompile_material(m)
    save(m)
    path = MATS + "/MI_VEL_Decoy_Pool"                                              # the same sheet as lit ground (decoy_kit.Dummy.pool)
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("MI_VEL_Decoy_Pool", MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, m)
    for k, v in dict(Strength=5.6, FireLight=4.0, FireSoft=1.0, Pool=1.0, FadeDistance=4.0).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    save(mi)


LOOKS = {"Timber": dict(Kind=0), "Metal": dict(Kind=0, GlowMul=3.2, Specular=.5), "Cloth": dict(Kind=1), "Tarp": dict(Kind=1), "Felt": dict(Kind=1, WindAmount=5), "Paint": dict(Kind=1, GlowMul=2.2),
         "Char": dict(Kind=2, EmberMul=7.0), "Ground": dict(Kind=2, WindAmount=0, DitherAmount=.96, Specular=.2)}

PINS = (("BaseTex", "BC"), ("NormalTex", "N"), ("OrmTex", "ORM"))


def materials():
    haze()
    m = master()
    EAL.delete_asset(MATS + "/M_VEL_Decoy_WallHoles") if EAL.does_asset_exist(MATS + "/M_VEL_Decoy_WallHoles") else None
    for s in SETS:
        path = MATS + "/MI_VEL_Decoy_" + s
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("MI_VEL_Decoy_" + s, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, m)
        for p, kind in PINS:
            t = need(TEXS + "/T_VEL_Decoy_%s_%s" % (s, kind))
            MEL.set_material_instance_texture_parameter_value(mi, p, t)
            if MEL.get_material_instance_texture_parameter_value(mi, p) != t:
                fail("texture", s, p)
        for k, v in LOOKS[s].items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
        MEL.update_material_instance(mi)
        save(mi)
    path = MATS + "/MI_VEL_Decoy_Bulb"                                              # the opening lamp alone in the field: the same iron, a bulb that can be seen from 20 m
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("MI_VEL_Decoy_Bulb", MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, need(MATS + "/MI_VEL_Decoy_Metal"))
    MEL.set_material_instance_scalar_parameter_value(mi, "GlowMul", 22.0)
    MEL.update_material_instance(mi)
    save(mi)
    swing = unreal.load_asset(MESHES + "/SM_VEL_OpeningLamp_Swing")
    if swing:
        swing.set_material(0, mi)
        save(swing)
    box = unreal.load_asset("/Engine/BasicShapes/Cube")
    for s in HOLED:
        h = WH.make_holes_instance(MATS + "/MI_VEL_Decoy_" + s, MATS, box, grid_axis=None)
        if h.get_editor_property("parent").get_name() != "M_VEL_Decoy_WallHoles":
            fail("holes parent", s)
        for p, kind in PINS:                                                         # an existing holes instance keeps the values of the day it was first copied: other textures than the wall = blurred for 7 s after the first hit
            MEL.set_material_instance_texture_parameter_value(h, p, need(TEXS + "/T_VEL_Decoy_%s_%s" % (s, kind)))
        for k, v in LOOKS[s].items():
            MEL.set_material_instance_scalar_parameter_value(h, k, float(v))
        MEL.update_material_instance(h)
        save(h)
    stats()


def stats():
    """Only an editor with shaders (RHI=-AllowCommandletRendering) gives numbers."""
    for n in ("M_VEL_Decoy", "M_VEL_Decoy_WallHoles", "M_VEL_Decoy_Haze"):
        s = MEL.get_statistics(need(MATS + "/" + n))
        log("STATS %s ps=%d vs=%d tex=%d" % (n, s.num_pixel_shader_instructions, s.num_vertex_shader_instructions, s.num_pixel_texture_samples))
        if s.num_pixel_shader_instructions < 20 and "-nullrhi" not in unreal.SystemLibrary.get_command_line().lower():
            fail("shader of", n, "did not compile")


# ------------------------------------------------------------------ meshes
def import_mesh(name):
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    data = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                     combine_meshes=True, remove_degenerates=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = FBX + name + ".fbx", MESHES, name
    t.automated, t.save, t.replace_existing, t.options = True, False, True, ui
    AT.import_asset_tasks([t])


def meshes():
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    info = {k: v for k, v in json.load(open(FBX + "meshes.json")).items() if re.search(ONLY, k)}
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for k in info:
        import_mesh("SM_VEL_" + k)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    total = 0
    for k, i in info.items():
        mesh = need(MESHES + "/SM_VEL_" + k)
        if not mesh:
            continue
        slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
        for n, s in enumerate(slots):
            mesh.set_material(n, need(MATS + "/M_VEL_Decoy_Haze") if k.startswith("Haze") else need(MATS + "/MI_VEL_Decoy_" + ("Bulb" if k == "OpeningLamp_Swing" else s.replace("VEL_", "").split("_")[0])))
        b = sms.get_lod_build_settings(mesh, 0)
        for key, value in (("generate_lightmap_u_vs", False), ("recompute_normals", False), ("remove_degenerates", False)):
            b.set_editor_property(key, value)
        sms.set_lod_build_settings(mesh, 0, b)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if i["tris"] > 1500 and not k.startswith("Ground"):
            o = unreal.EditorScriptingMeshReductionOptions()
            o.set_editor_property("auto_compute_lod_screen_size", False)
            steps = ((1.0, 1.0), (0.5, 0.30), (0.22, 0.12)) if i["tris"] > 5000 else ((1.0, 1.0), (0.45, 0.16))
            o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(*p) for p in steps])
            sms.set_lods(mesh, o)
        mesh.modify()
        save(mesh)
        box, (lo, hi) = mesh.get_bounding_box(), i["box_enu_m"]
        want = [lo[1], lo[0], lo[2], hi[1], hi[0], hi[2]]
        err = max(abs(a - q * 100) for a, q in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), want))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        tris = [mesh.get_num_triangles(n) for n in range(mesh.get_num_lods())]
        total += tris[0]
        log("MESH %-22s tris %s hulls %d err %.1f slots %s" % (k, tris, hulls, err, slots))
        if err > 6 or hulls != i.get("hulls", 0) or not sms.has_vertex_colors(mesh) or tris[0] < i["tris"] * .95:
            fail("mesh", k, err, hulls, tris)
    log("meshes", len(info), "triangles", total)


def check_slots(home):
    """A reimport over an existing mesh keeps old slot names and materials. Read only: slot names, imported names, material and the slot of every section in every level, against meshes.json."""
    sms, bad, seen = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem), 0, 0
    for k, i in json.load(open(FBX + "meshes.json")).items():
        mesh, wrong = unreal.load_asset(home + "/Meshes/SM_VEL_" + k), []
        if not mesh:
            fail("slots: no mesh", home, k)
            continue
        got = [(str(q.get_editor_property("material_slot_name")), str(q.get_editor_property("imported_material_slot_name")), q.get_editor_property("material_interface")) for q in mesh.get_editor_property("static_materials")]
        short = lambda n: n.replace("VEL_", "").split("_")[0]  # noqa: E731
        if sorted(short(q[1]) for q in got) != sorted(i["slots"]):
            wrong.append("imported %s, model has %s" % ([q[1] for q in got], i["slots"]))
        for n, (name, source, mat) in enumerate(got):
            want = "M_VEL_Decoy_Haze" if k.startswith("Haze") else "MI_VEL_Decoy_" + ("Bulb" if k == "OpeningLamp_Swing" else short(source))
            seen += 1
            if short(name) != short(source) or not mat or mat.get_name() != want or not mat.get_path_name().startswith(home + "/Materials/"):
                wrong.append("slot %d %s from %s has %s, not %s" % (n, name, source, mat.get_path_name() if mat else None, want))
        base = [sms.get_lod_material_slot(mesh, 0, n) for n in range(mesh.get_num_sections(0))]
        if sorted(base) != list(range(len(got))):
            wrong.append("sections %s for %d slots" % (base, len(got)))
        for level in range(1, mesh.get_num_lods()):
            q = [sms.get_lod_material_slot(mesh, level, n) for n in range(mesh.get_num_sections(level))]
            if not set(q) <= set(base) or len(set(q)) != len(q):
                wrong.append("level %d sections %s" % (level, q))
        if wrong:
            bad += 1
            fail("slots of", k, wrong)
    log("SLOTS", home.rsplit("/", 1)[1], "%d slots checked, %d meshes wrong" % (seen, bad))


def check_flags(home):
    """Usage flags: a missing one is the grey stand-in for good in a packaged game. Meshes of this package are plain static meshes (no Nanite, no instances, no splines)."""
    want = {"M_VEL_Decoy": ("used_with_niagara_mesh_particles",), "M_VEL_Decoy_WallHoles": ("used_with_niagara_mesh_particles",), "M_VEL_Decoy_Haze": (), "M_VEL_Decoy_Flame": ("used_with_niagara_sprites",)}
    for n, flags in want.items():
        m = unreal.load_asset(home + "/Materials/" + n)
        for f in flags:
            if not m.get_editor_property(f):
                fail("flag", home, n, f)
    nanite = [k for k in json.load(open(FBX + "meshes.json")) if unreal.load_asset(home + "/Meshes/SM_VEL_" + k).get_editor_property("nanite_settings").get_editor_property("enabled")]
    if nanite:
        fail("Nanite is on", nanite)
    log("FLAGS", home.rsplit("/", 1)[1], "checked")


def check_holes(home):
    """The wall with a hole must be the same wall: same textures (of this folder) and same numbers as the intact instance."""
    bad = 0
    for s in SETS:
        a = unreal.load_asset(home + "/Materials/MI_VEL_Decoy_" + s)
        h = unreal.load_asset(home + "/Materials/MI_VEL_Decoy_%s_WallHoles" % s) if s in HOLED else a
        for p, kind in PINS:
            x, y = [MEL.get_material_instance_texture_parameter_value(q, p) for q in (a, h)]
            if x != y or not x or x.get_path_name().split(".")[0] != home + "/Textures/T_VEL_Decoy_%s_%s" % (s, kind):
                bad += 1
                fail("holes texture", s, p, x.get_path_name() if x else None, y.get_path_name() if y else None)
        for k in ("Kind", "WindAmount", "GlowMul", "EmberMul", "DitherAmount", "Specular"):
            x, y = [MEL.get_material_instance_scalar_parameter_value(q, k) for q in (a, h)]
            if abs(x - y) > 1e-4:
                bad += 1
                fail("holes number", s, k, x, y)
    log("HOLES", home.rsplit("/", 1)[1], "%d instances compared with their wall, %d differences" % (len(HOLED), bad))


def slots():
    check_slots(HOME)
    check_flags(HOME)
    check_holes(HOME)


def holes_live():
    """Read only: does the live folder have the same fault?"""
    n = len(FAILS)
    check_holes(LIVE)
    log("LIVE HOLES", FAILS[n:] or "same as their walls")
    del FAILS[n:]


def slots_both():
    check_slots(LIVE)
    check_slots(LIVE + "_Work")


# ------------------------------------------------------------------ Blueprints
SND, WVX = "/Game/RTS_Survival/Sounds/", "/Game/RTS_Survival/Blueprints/Environment/Warsaw/"
FLAME, WISP, DUST, FALL = [WVX + "Vault/Effects/NS_WAR_Vault_" + n for n in ("FireGround", "FireWisp", "GroundDust", "CollapseSmoke")]
FLAME = WVX + "LivingCity/Atmosphere/NS_WAR_ATM_Flames"                              # small fires that stay in a wreck
TALL, HUGE = HOME + "/Effects/NS_VEL_Decoy_FlamesHall", HOME + "/Effects/NS_VEL_Decoy_FlamesDrum"      # scale only spreads flames, it does not make them taller
COLUMN, THIN = WVX + "LivingCity/Atmosphere/NS_WAR_ATM_Column_Big", WVX + "LivingCity/Atmosphere/NS_WAR_ATM_Column_Thin"
S_FALL, S_SWITCH = SND + "DestructionAndCollapse/CollapsingMetal/TowerCollapse/Cue_MetalResource_TowerCollase_Main", SND + "Crane/Cue_Crane_AO"
S_FIRE = SND + "Ambience/Berlin/Spots/S_BerlinSpot_BusFire"
A_COL, C_COL = SND + "Settings/Collapse/Att_Collapse", SND + "Settings/Collapse/SC_Collapse"
AMBER, FIRE = (1.0, .56, .20), (1.0, .36, .10)
WEAR = {1: .75, 2: .25, 3: .95}


def fx(system=None, at=(0, 0, 0), scale=1.0, delay=0.0, sound=None):
    e = unreal.WarsawPropEffect()
    if system:
        e.set_editor_property("system", need(system))
    if sound:
        e.set_editor_property("sound", need(sound))
    e.set_editor_property("offset", V(*[float(q) for q in at]))
    e.set_editor_property("scale", float(scale))
    e.set_editor_property("delay", float(delay))
    return e


def lamp(at, power, reach=1000.0, colour=AMBER):
    e = unreal.VelbertDecoyLamp()
    e.set_editor_property("place", V(*[float(q) for q in at]))
    e.set_editor_property("intensity", float(power))
    e.set_editor_property("reach", float(reach))
    e.set_editor_property("color", C(*colour, 1))
    return e


def nav(x, y, hx, hy, yaw=0.0, h=300.0):
    b = unreal.WarsawNavBlock()
    b.set_editor_property("center", V(x, y, h / 2 - 50))
    b.set_editor_property("half_size", V(hx, hy, h / 2 + 50))
    b.set_editor_property("yaw", float(yaw))
    return b


def blueprint(name, parent, values):
    path = HOME + "/" + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", parent)
        bp = AT.create_asset(name, HOME, unreal.Blueprint, f)
    if parent == unreal.VelbertDummy:
        holes(bp)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in values.items():
        cdo.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log("BP", name, {k: len(v) if isinstance(v, list) else str(cdo.get_editor_property(k))[:60] for k, v in values.items() if k in ("health", "wear", "burn_seconds") or isinstance(v, list)})
    return bp


SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def find_holes(bp):
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = SDL.get_object_for_blueprint(SDL.get_data(h), bp)
        if isinstance(o, unreal.WallHoleDamageComponent):
            return o
    return None


PIECES = []


def holes(bp):
    comp = find_holes(bp)
    if not comp:
        root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
        p = unreal.AddNewSubobjectParams()
        p.set_editor_property("parent_handle", root)
        p.set_editor_property("new_class", unreal.WallHoleDamageComponent)
        p.set_editor_property("blueprint_context", bp)
        handle, why = SDS.add_new_subobject(p)
        if not str(why) == "":
            fail("hole component", bp.get_name(), why)
        SDS.rename_subobject(handle, unreal.Text("WallHoleDamage"))
        comp = find_holes(bp)
    mesh = need(MESHES + "/SM_VEL_Dummy_%s%s_Stand" % tuple(bp.get_name().split("_")[-2:]))
    slots = [s.get_editor_property("material_interface").get_name() for s in mesh.get_editor_property("static_materials")]
    comp.set_editor_property("WallMeshComponentName", "StaticMesh")
    comp.set_editor_property("DamagedMaterials", [need(MATS + "/" + s + "_WallHoles") if s.split("_")[-1] in HOLED else None for s in slots])
    comp.set_editor_property("DebrisMeshes", PIECES)
    s = comp.get_editor_property("HoleSettings")
    s.set_editor_property("hole_radius_per_calibre_mm", 1.5)                      # cloth: every shell tears wide
    s.set_editor_property("max_hole_radius", 260.0)
    comp.set_editor_property("HoleSettings", s)
    g = comp.get_editor_property("GridSettings")
    for k, v in dict(grid_axis=unreal.WallHoleGridAxis.NO_GRID, hole_centre_outset_share=0.0, min_hole_radius=18.0, area_per_debris_piece=9000.0, max_pieces_per_hit=7, max_collapse_pieces=0).items():
        g.set_editor_property(k, v)
    comp.set_editor_property("GridSettings", g)
    c = comp.get_editor_property("CollapseSettings")
    c.set_editor_property("collapse_into_chunks_on_death", False)
    comp.set_editor_property("CollapseSettings", c)


def flame_material():
    """Unlit flames from the project's flame texture. MI_RTS_BigFire2_DitherAA is a lit material: under the blue moon its reds turn pink."""
    path, src = MATS + "/M_VEL_Decoy_Flame", "/Game/RTS_Survival/SpecialEffects/Dependencies/M5VFXVOL2/Textures/Fireloop/bigfire2"
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("M_VEL_Decoy_Flame", MATS, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    for k, v in dict(two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, used_with_niagara_sprites=True).items():
        m.set_editor_property(k, v)
    X = lambda cls, y: MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), -900, y)  # noqa: E731
    tex, t = X("TextureSample", 0), need(src)
    tex.set_editor_property("texture", t)
    tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if t.get_editor_property("srgb") else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    uv, pc, dit = X("TextureCoordinate", 300), X("ParticleColor", 450), X("MaterialFunctionCall", 700)
    dit.set_material_function(need("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    knobs = []
    for i, (name, value) in enumerate((("TipCol", C(.40, .028, .002, 1)), ("BodyCol", C(2.4, .60, .035, 1)), ("RootCol", C(5.0, 2.2, .30, 1)), ("Brightness", 1.0), ("Cells", 8.0))):
        q = X("ScalarParameter" if isinstance(value, float) else "VectorParameter", 900 + 200 * i)
        q.set_editor_property("parameter_name", name)
        q.set_editor_property("default_value", value)
        knobs.append((name, q, ""))
    for y, code, kind, pins, prop in ((0, SH.FLAME, unreal.CustomMaterialOutputType.CMOT_FLOAT3, (("Tex", tex, "RGB"), ("UV", uv, ""), ("Bright", pc, "R"), *knobs), MP.MP_EMISSIVE_COLOR),
                                      (500, SH.FLAME_MASK, unreal.CustomMaterialOutputType.CMOT_FLOAT1, (("Tex", tex, "RGB"), ("A", tex, "A"), ("Life", pc, "A")), None)):
        e = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, y)
        ins = []
        for name, _, _ in pins:
            q = unreal.CustomInput()
            q.set_editor_property("input_name", name)
            ins.append(q)
        e.set_editor_property("inputs", ins)
        e.set_editor_property("code", code)
        e.set_editor_property("output_type", kind)
        for name, node, pin in pins:
            if not MEL.connect_material_expressions(node, pin, e, name):
                fail("flame link", name)
        if prop is None and not (MEL.connect_material_expressions(e, "", dit, "Alpha Threshold") and MEL.connect_material_property(dit, "", MP.MP_OPACITY_MASK)):
            fail("flame mask")
        if prop is not None and not MEL.connect_material_property(e, "", prop):
            fail("flame colour")
    MEL.recompile_material(m)
    save(m)
    q = MEL.get_statistics(m)
    log("STATS M_VEL_Decoy_Flame ps=%d vs=%d tex=%d, texture %s srgb %s" % (q.num_pixel_shader_instructions, q.num_vertex_shader_instructions, q.num_pixel_texture_samples, t.get_name(), t.get_editor_property("srgb")))
    return path


def effects():
    """Own flames with the tools of Warsaw's vault (read only): the project's fire systems are 1.5 to 3 m tall, lost on a tower of 23 m."""
    sys.path.insert(0, ROOT + "WarsawMap/vault")
    import vault_fx as VF
    ab = VF.ab
    VF.FLAME = flame_material()
    made = []
    for path, wide, tall, box, seconds in ((TALL, (150, 270), (290, 540), 130, 0), (HUGE, (260, 470), (560, 1000), 160, 0), (TALL + "_Top", (150, 270), (290, 540), 110, 9), (HUGE + "_Top", (260, 470), (560, 1000), 130, 9)):
        layers = []
        for name, share, front, rate in (("Body", 1.0, 0, 5.0), ("Tongues", .60, -45, 5.0)):
            e = VF.flames(name, (front, 0, 0), (box, box, 50), tuple(q * share for q in wide), tuple(q * share for q in tall), rate)
            e["modules"]["InitializeParticle"]["ColorDistribution"] = ab.color_range((.8, .8, .8, 1.0), (1.25, 1.25, 1.25, 1.0))
            e["modules"]["AddVelocity"]["LinearVelocityDistribution"] = ab.v3range((1, 5, 15), (3, 13, 32))           # they lean east with the smoke
            if seconds:                                                                   # on roofs and beams: burnt out when the frame falls, nothing hangs in the air
                q = e["emitter_properties"]["EmitterState"]
                e["emitter_properties"]["EmitterState"] = q.replace("LoopBehavior=Infinite", "LoopBehavior=Once").replace("(20)", "(%d)" % seconds).replace("Min=20,Max=20", "Min=%d,Max=%d" % (seconds, seconds))
                assert "Once" in e["emitter_properties"]["EmitterState"] and "Min=%d" % seconds in e["emitter_properties"]["EmitterState"]
            layers.append(e)
        made.append({"target": path, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": layers})
    recipe = "V:/RR_Velbert/decoy/flames.json"
    json.dump({"systems": made}, open(recipe, "w"), indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + recipe)
    kind = need("/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NET_BerlinAtmosphere")          # pauses beyond 150 m; shared, read only
    for s in made:
        n = need(s["target"])
        if n:
            n.set_editor_property("effect_type", kind)
            save(n)
            log("EFFECT", n.get_name())


def hall_fire(W, D, H):
    """Flames where the fire line passes: it starts at the front corner in the west and runs up and east. Sorted by delay."""
    out = [fx(TALL, (-D * .46, -W * .38, 20), 1.3, 0.0), fx(TALL, (-D * .46, -W * .10, 60), 1.5, .08), fx(TALL, (D * .10, -W * .30, 80), 1.7, .13), fx(TALL, (-D * .46, W * .18, 90), 1.6, .20),
           fx(THIN, (0, -W * .15, H * .8), 1.1, .22), fx(TALL, (-D * .2, 0, H * .55), 1.9, .28), fx(TALL, (-D * .46, W * .40, 60), 1.5, .34), fx(TALL, (D * .25, W * .22, H * .5), 1.9, .40), fx(TALL, (0, W * .36, H * .4), 1.8, .50)]
    out += [fx(TALL + "_Top", (x * D, y * W, H * .92), 1.2, t) for x, y, t in ((-.25, -.36, .10), (.05, -.12, .14), (-.2, .14, .18), (.1, .36, .23))]                    # above the roof: seen from the normal camera
    return sorted(out, key=lambda e: e.get_editor_property("delay"))


def gas_fire(R, H):
    """Rings of flame that climb the drum: this is the picture of the mission."""
    out = [fx(HUGE, (-R, 0, 20), 1.7, 0.0), fx(HUGE, (-R * .8, -R * .6, 40), 1.7, .03), fx(HUGE, (-R * .8, R * .6, 40), 1.6, .07)]
    for ring, (z, t) in enumerate(((.18, .12), (.36, .24), (.54, .36), (.72, .47))):
        for i in range(3 if ring % 2 else 2):
            a = math.pi + (i - (1 if ring % 2 else .5)) * 1.15
            out.append(fx(HUGE, (math.cos(a) * R * .98, math.sin(a) * R * .98, H * z), (2.0 + .15 * ring), t + .025 * i))
    # On the top ring of the guide frame (H is the drum, the frame ends at 1.35 H): these stand over the frame until it falls.
    ring = ((3.5, .29), (2.7, .31), (4.4, .32), (1.9, .34), (5.2, .35), (1.1, .37), (6.0, .38), (.3, .40))
    out += [fx((TALL if i % 2 else HUGE) + "_Top", (math.cos(a) * R * 1.07, math.sin(a) * R * 1.07, H * 1.33), 1.0 + .2 * (i % 3), t) for i, (a, t) in enumerate(ring)]
    out += [fx(COLUMN, (0, 0, H * .7), 1.3, .30), fx(HUGE + "_Top", (0, 0, H * .80), 2.0, .44)]
    return sorted(out, key=lambda e: e.get_editor_property("delay"))


def dummies():
    PIECES[:] = WH.make_debris_pieces(MESHES, "SM_VEL_Decoy", need(MATS + "/MI_VEL_Decoy_Timber"))
    for q in PIECES[::2]:
        q.set_material(0, need(MATS + "/MI_VEL_Decoy_Felt"))
        q.set_material(1, need(MATS + "/MI_VEL_Decoy_Cloth"))
        save(q)
    att, con = need(A_COL), need(C_COL)
    for lie in (1, 2, 3):
        for n in (1, 2, 3, 4):
            p, gas = DL.plot(lie, n), n == 4
            W, D = p["size_ew"] - 100, p["size_ns"] - 100
            kind = "gas" if gas else DL.KINDS[lie][n]
            H = W * 1.02 if gas else {"saw": 770, "rolling": 860, "crane": 870}[kind]
            m = MESHES + "/SM_VEL_Dummy_%d%d_" % (lie, n)
            wide = (DL.S[lie] / .78) ** 2                                             # smaller works, weaker lamps
            crane_y = (-1 if lie != 2 else 1) * W * .30                               # the hall of the crane bay stands at one end
            values = dict(standing_asset=need(m + "Stand"), plot_asset=need(m + "Plot"), burnt_asset=need(m + "Burnt"), wear=min(WEAR[lie] + .06 * n, 1.0), health=2500.0, damage_reduction=0.0,
                          aim_offset_points=[V(0, 0, 300), V(-D * .35, -W * .3, 250), V(-D * .35, W * .3, 250)] if kind in ("saw", "rolling") else [V(0, crane_y, 300), V(-D * .3, crane_y - W * .1, 250), V(-D * .3, crane_y + W * .1, 250)] if not gas else [V(0, 0, 500), V(-D * .4, 0, 300)],
                          raise_seconds=9.0 if gas else 7.0, sound_attenuation=att, sound_concurrency=con, fire_sound=need(S_FIRE))
            if gas:
                R = W / 2 - 180
                values.update(burn_seconds=24.0, nav_blocks=[nav(0, 0, W * .46, W * .46 * .42), nav(0, 0, W * .46 * .42, W * .46), nav(0, 0, W * .36, W * .36)],
                              lamps=[lamp((-W * .5 - 350, q * W * .22, 600), 250 * wide, 1200) for q in (-1, 1)], fire_lamp=lamp((-W * .42, 0, 700), 420, 1200, FIRE), fire_loops=gas_fire(R, H * .74),
                              fire_bursts=[fx(sound=S_FALL, delay=.70), fx(FALL, (0, 0, 250), 1.0, .74), fx(DUST, (0, 0, 40), 1.7, .86), fx(DUST, (-W * .2, W * .25, 40), 1.3, .95, S_FALL)],
                              smoulder_loops=[fx(FLAME, (-W * .16, W * .12, 60), 1.0), fx(FLAME, (W * .1, -W * .2, 60), .9), fx(THIN, (0, 0, 200), 1.0)],
                              raise_effects=[fx(DUST, (0, 0, 20), .8, .4, S_SWITCH), fx(DUST, (0, 0, 20), .9, 6.0)])
            else:
                at = crane_y if kind == "crane" else 0
                L = W * .40 if kind == "crane" else W
                fire = [e for e in hall_fire(L, D, H)]
                for e in fire:
                    q = e.get_editor_property("offset")
                    e.set_editor_property("offset", V(q.x, q.y + at, q.z))
                if kind == "crane":
                    fire.append(fx(FLAME, (-D * .3, -at * .6, 40), 1.4, .45))
                values.update(burn_seconds=13.0 + n * .7, nav_blocks=[nav(0, 0, D / 2 - 10, W / 2 - 10)], lamps=[lamp((-D / 2 - 450, at, 600), 264 * wide, 1200)], fire_lamp=lamp((-D * .35, at, 450), 300, 1200, FIRE), fire_loops=fire,
                              fire_bursts=[fx(sound=S_FALL, delay=.70), fx(FALL, (0, at, 120), .8, .73), fx(DUST, (0, at - L * .2, 30), 1.2, .82), fx(DUST, (0, at + L * .25, 30), 1.2, .92)],
                              smoulder_loops=[fx(FLAME, (0, at - L * .12, 40), .9), fx(THIN, (0, at, 120), .8)],
                              raise_effects=[fx(DUST, (0, -W * .25, 10), .7, .3, S_SWITCH), fx(DUST, (0, W * .25, 10), .7, 4.5)])
            blueprint("BP_VEL_Dummy_%d_%d" % (lie, n), unreal.VelbertDummy, values)


def part(mesh, at=(0, 0, 0), yaw=0.0, fallen=None, tip=-1.0, delay=0.0, shadow=True, stops=False):
    e = unreal.VelbertLiePart()
    e.set_editor_property("mesh", need(MESHES + "/SM_VEL_" + mesh))
    if fallen:
        e.set_editor_property("fallen_mesh", need(MESHES + "/SM_VEL_" + fallen))
    for k, v in dict(place=V(*[float(q) for q in at]), yaw=float(yaw), tip_yaw=float(tip), fall_delay=float(delay), casts_shadow=shadow, stops_shells=stops).items():
        e.set_editor_property(k, v)
    return e


def lies():
    info = json.load(open(FBX + "meshes.json"))
    for lie in (1, 2, 3):
        s = DL.S[lie] * 100

        def at(name):
            e, n = info[name]["at_enu_m"][:2]
            return (n * 100, e * 100, 0)
        parts, blocks = [], []
        for k in "ABCDEF":
            parts.append(part("Track_%d%s" % (lie, k), at("Track_%d%s" % (lie, k)), shadow=False, delay=.3))
        parts.append(part("Siding_%d" % lie, at("Siding_%d" % lie), shadow=False))
        parts.append(part("Ground_%d" % lie, shadow=False))
        for i, k in enumerate("ABC"):
            n = "Chimney_%d%s" % (lie, k)
            tip = (90 - math.degrees(DL.fall_angle(lie, i))) % 360
            parts.append(part(n, at(n), fallen="ChimneyFallen_%d%s" % (lie, k), tip=tip, delay=(1.2, 3.1, 5.4)[(i + lie) % 3], stops=True))
            x, y, _ = at(n)
            blocks.append(nav(x, y, 125, 125))
        if lie == 2:                                                                 # over stair s2; stays when the lie falls, no navigation of its own
            parts.append(part("Trestle_2", at("Trestle_2")))
        parts.append(part("Lights_%d" % lie, fallen="LightsFallen_%d" % lie, delay=.5))
        parts.append(part("Haze_%d" % lie, shadow=False))
        parts.append(part("Switch_%d" % lie, at("Switch_%d" % lie), fallen="SwitchFallen_%d" % lie, delay=2.2))
        parts.append(part("Yard_%d" % lie, delay=.2))
        x, y, _ = at("Siding_%d" % lie)
        for e, kind in DL.WAGONS[lie]:
            parts.append(part("Wagon_%d" % kind, (x, y + e * 100, 0), delay=1.0))
            blocks.append(nav(x, y + e * 100, 100, 215))
        sx, sy, _ = at("Switch_%d" % lie)
        blocks.append(nav(sx, sy, 60, 130))
        wide = (DL.S[lie] / .78) ** 2
        lamps = [lamp((sx - 320, sy, 480), 160, 1200)] + [lamp((n * s, e * s, 600), 215 * wide, 1200) for e, n in ((-46, -2), (0, -33), (40, 2))]
        fires = [(at("Chimney_%d%s" % (lie, k))[0], at("Chimney_%d%s" % (lie, k))[1]) for k in "ABC"]
        blueprint("BP_VEL_Lie_%d" % lie, unreal.VelbertLie, dict(parts=parts, lamps=lamps, nav_blocks=blocks, wear=WEAR[lie],
                  switch_effect=fx(at=(sx, sy, 200), sound=S_SWITCH), sound_attenuation=need(A_COL), sound_concurrency=need(C_COL),
                  fall_effects=sorted([fx(DUST, (fires[i][0], fires[i][1], 30), 1.0, (1.2, 3.1, 5.4)[(i + lie) % 3] + 2.0, S_FALL if i == 1 else None) for i in range(3)] + [fx(DUST, (sx, sy, 20), .7, 3.6)], key=lambda e: e.get_editor_property("delay")),
                  smoulder_loops=[fx(FLAME, (fires[0][0], fires[0][1], 30), .9), fx(FLAME, (sx, sy, 40), .7), fx(THIN, (fires[2][0], fires[2][1], 60), .7)]))


def opening_lamp():
    s, d, z = json.load(open(FBX + "meshes.json"))["OpeningLamp_Swing"]["at_enu_m"]
    blueprint("BP_VEL_OpeningLamp", unreal.VelbertOpeningLamp, dict(pole_asset=need(MESHES + "/SM_VEL_OpeningLamp"), swing_asset=need(MESHES + "/SM_VEL_OpeningLamp_Swing"), hook=V(d * 100, s * 100, z * 100),
              lamp=lamp((0, 0, -92), 130, 1100), swing_degrees=9.0))


def blueprints():
    dummies()
    lies()
    opening_lamp()


def live_files():
    root = ROOT.split("/Source/")[0] + "/Content" + LIVE[len("/Game"):]
    return {os.path.join(d, n): (os.stat(os.path.join(d, n)).st_mtime_ns, os.stat(os.path.join(d, n)).st_size) for d, _, names in os.walk(root) for n in names}


BEFORE = live_files()
try:
    if HOME == LIVE and not os.environ.get("DEC_STEPS", "").startswith("slots") and os.environ.get("DEC_INSTALL") != "1":
        raise SystemError("the live folder is written only by install.sh, inside an install window; use DEC_SUFFIX=_Work")
    if HOME == LIVE and not os.environ.get("DEC_STEPS", "").startswith("slots"):                                                              # the step materials deletes before it builds: never while a game shows these actors
        held = subprocess.run(["powershell", "-NoProfile", "-File", ROOT + "VelbertMap/decoy/held.ps1"], capture_output=True, text=True).stdout.strip()
        if held:
            raise SystemError("files held by " + held)
    for step in os.environ.get("DEC_STEPS", "textures,materials,meshes,blueprints").split(","):
        t0 = time.time()
        globals()[step]()
        log("STEP", step, "%.0f s" % (time.time() - t0))
except Exception:  # noqa: BLE001
    fail(traceback.format_exc().replace("\n", " | "))
AFTER = live_files()
TOUCHED = sorted(os.path.basename(k) for k in BEFORE.keys() | AFTER.keys() if BEFORE.get(k) != AFTER.get(k))
log("LIVE FOLDER", len(AFTER), "files,", len(TOUCHED), "written during this run", TOUCHED[:5])
if TOUCHED and os.environ.get("DEC_INSTALL") != "1":
    fail("this run is no install, but the live folder changed", TOUCHED)
log("DONE, failures:", FAILS or "none")
