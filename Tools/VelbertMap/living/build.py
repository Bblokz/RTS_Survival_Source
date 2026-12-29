"""Builds every asset of the living things of Ger_Velbert (headless DebugGame commandlet, can be run again).

    bash Source/Tools/VelbertMap/living/run_cmdlet.sh build.py build [render]
Before it: textures.py, sounds.py, generate.py (Blender), pose.py.  Env VEL_ONLY = comma list of textures,materials,meshes,sounds,fx,props,train
(default all).  VEL_KINDS = comma list of kinds.  Writes only below HOME.
"""
import json
import math
import os
import sys
import traceback

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
TOOL = ROOT + "Source/Tools/VelbertMap/living"
sys.path[:0] = [TOOL, ROOT + "Source/Tools/BerlinMap/ruinkit", ROOT + "Source/Tools/BerlinMap/atmosphere"]
import motion                       # noqa: E402
import kinds as K                   # noqa: E402
import cover_build as cb            # noqa: E402  (component templates, nav box, nav area classes)
import atmosphere_build as ab       # noqa: E402  (Niagara recipe helpers; its output folder is set to ours below)

DROP = "V:/RR_Velbert/living/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living"
MESHES, MATERIALS, SOUNDS, FX = (HOME + "/" + f for f in ("Meshes", "Materials", "Sounds", "Fx"))
CLOCK = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/Motion/MF_BF_MotionClock"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
CUES = "/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_"
COLLAPSE = "/Game/RTS_Survival/Sounds/Settings/Collapse/"
DUST = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Dusty"
PUFFS = "/Game/RTS_Survival/Blueprints/Environment/AmbientFx/T_AmbientDust_Puffs"
EFFECT_TYPE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/NET_BerlinAtmosphere"      # shared, read only: pauses beyond 150 m
STEPS = [s for s in os.environ.get("VEL_ONLY", "textures,materials,meshes,sounds,fx,props,train").split(",") if s]
PALER = os.environ.get("VEL_PALER") == "1"      # proposal for the round 7 window: paler, denser steam and stump smoke; the assets in the project still have the other values
FX_ONLY = [k for k in os.environ.get("VEL_FX", "").split(",") if k]           # names of effects without NS_VEL_LIV_; empty = all
TRIAL = HOME + "_Work"              # trial.py builds effects here first; nothing in the map refers to it
CHOSEN = [k for k in os.environ.get("VEL_KINDS", "").split(",") if k]
LOD_FROM = (6500.0, 13000.0)        # cm from the camera
ASSETS, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
REPORT = {"errors": []}
ab.FOLDER, ab.RECIPE_FILE = FX, DROP + "recipe.json"


def log(*a):
    unreal.log_warning("VELLIV " + " ".join(str(x) for x in a))


def error(*a):
    REPORT["errors"].append(" ".join(str(x) for x in a)[:1500])
    log("ERROR", REPORT["errors"][-1])


def setp(o, **values):
    for k, v in values.items():
        o.set_editor_property(k, v)
    return o


def save(path):
    if not path.startswith((HOME + "/", TRIAL + "/")):
        raise RuntimeError("not ours: " + path)
    if not (ASSETS.save_asset(path, only_if_is_dirty=False) and os.path.exists(path.replace("/Game/", ROOT + "Content/") + ".uasset")):
        error("not saved", path)


def get_or_make(name, folder, cls, factory):
    path = folder + "/" + name
    return unreal.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(name, folder, cls, factory)


def need(path):
    a = unreal.load_asset(path)
    if a is None:
        raise RuntimeError("missing " + path)
    return a


def import_file(filename, folder, name, options=None):
    task = setp(unreal.AssetImportTask(), filename=filename, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False)
    if options:
        task.options = options
    TOOLS.import_asset_tasks([task])
    return need(folder + "/" + name)


def wanted(name):
    return not CHOSEN or name in CHOSEN


# ---- materials --------------------------------------------------------------------------------------------------------
def build_textures():
    c, g = unreal.TextureCompressionSettings, unreal.TextureGroup
    for name, srgb, comp, group in (("Atlas_BC", True, c.TC_DEFAULT, g.TEXTUREGROUP_WORLD), ("Atlas_N", False, c.TC_NORMALMAP, g.TEXTUREGROUP_WORLD_NORMAL_MAP), ("Atlas_ORM", False, c.TC_MASKS, g.TEXTUREGROUP_WORLD),
                                    ("Light", False, c.TC_GRAYSCALE, g.TEXTUREGROUP_WORLD)):
        name = "T_VEL_LIV_" + name
        t = setp(import_file(DROP + "textures/" + name + ".png", MATERIALS, name), srgb=srgb, compression_settings=comp, lod_group=group)
        if name.endswith("_BC"):
            setp(t, alpha_coverage_thresholds=unreal.Vector4(0, 0, 0, 0.3333), do_scale_mips_for_alpha_coverage=True)
        save(MATERIALS + "/" + name)


def node(m, cls, x, y, **props):
    return setp(MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y), **props)


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def out(e, name, prop):
    if not MEL.connect_material_property(e, name, getattr(unreal.MaterialProperty, prop)):
        raise RuntimeError("output not wired " + prop)


def custom(m, x, y, code, inputs, size, text):
    c = node(m, "Custom", x, y, code=code, output_type=getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % size), description=text)
    c.set_editor_property("inputs", [setp(unreal.CustomInput(), input_name=n) for n, _s, _o in inputs])
    for name, source, o in inputs:
        link(source, o, c, name)
    return c


def empty(name, folder=MATERIALS):
    m = get_or_make(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(20):
        if MEL.get_num_material_expressions(m) == 0:
            break
        MEL.delete_all_material_expressions(m)
    return m


def to_world(m, vector, x, y):
    e = node(m, "Transform", x, y, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(vector, "", e, "")
    return e


def interpolated(m, source, x, y):
    """Computed per vertex, read per pixel."""
    e = node(m, "VertexInterpolator", x, y)
    link(source, "", e, "")
    return e


def moving_parts(m):
    """The motion, the turned normal and the glow, all in the vertex shader."""
    def slot(name, y):
        return node(m, "ScalarParameter", -2300, y, parameter_name=name, default_value=0.0, use_custom_primitive_data=True, primitive_data_index=motion.SLOTS[name])
    cpd = {n: slot(n, 1500 + 90 * i) for i, n in enumerate(("Phase", "Stop", "GlowFrom", "GlowTo", "GlowTime", "Soot", "Distance"))}
    uv = {k: node(m, "TextureCoordinate", -2300, 700 + 90 * i, coordinate_index=1 + i) for i, k in enumerate("GABCDE")}
    clock = node(m, "MaterialFunctionCall", -2300, 2200)
    clock.set_material_function(need(CLOCK))
    time, place, normal = node(m, "Time", -2300, 1300), node(m, "LocalPosition", -2300, 1380), node(m, "PreSkinnedNormal", -2300, 1440)

    def moved(where, y, text):
        return custom(m, -1500, y, motion.HLSL_MOTION, [(k, uv[k], "") for k in "ABCDE"] + [("L", where, ""), ("T", time, ""), ("Phase", cpd["Phase"], ""), ("Stop", cpd["Stop"], ""),
                      ("GlowTo", cpd["GlowTo"], ""), ("Gate", clock, "Gate"), ("Dist", cpd["Distance"], "")], 3, text)
    offset = moved(place, 800, "Motion of this vertex (motion.py)")
    ahead = custom(m, -1900, 1400, "return L + 10.0 * N;", [("L", place, ""), ("N", normal, "")], 3, "A point 10 cm along the normal")
    turned = custom(m, -1200, 1100, "float3 n = 10.0 * N + B - A;\nreturn dot(n, n) > 0.01 ? normalize(n) : N;",
                    [("A", offset, ""), ("B", moved(ahead, 1200, "The same motion for a point on the normal"), ""), ("N", normal, "")], 3, "Normal after the motion")
    glow = custom(m, -1500, 1700, motion.HLSL_GLOW, [("G", uv["G"], ""), ("T", time, ""), ("Phase", cpd["Phase"], ""), ("Stop", cpd["Stop"], ""), ("GlowFrom", cpd["GlowFrom"], ""),
                  ("GlowTo", cpd["GlowTo"], ""), ("GlowTime", cpd["GlowTime"], "")], 3, "Light of this part (motion.py)")
    return offset, turned, glow, cpd, uv["G"]


def finish(m, offset):
    lib = unreal.NomadicDeployEditorLibrary
    if not lib.connect_world_position_offset(to_world(m, offset, -650, 900), ""):
        raise RuntimeError("World Position Offset not wired")
    lib.refresh_material(m)
    MEL.recompile_material(m)
    log("WPO", m.get_name(), lib.describe_world_position_offset(m))
    save(MATERIALS + "/" + m.get_name())


NORMAL_HLSL = """// The normal map on a surface that moves: its frame comes from the screen, so it is right for every part and both sides.
float3 p1 = ddx(P);
float3 p2 = ddy(P);
float3 face = cross(p1, p2);
face = face / max(length(face), 1e-6);
face = dot(face, V) < 0.0 ? -face : face;
float3 n = normalize(N);
n = dot(n, V) < 0.0 && TwoSided > 0.5 ? -n : n;
n = normalize(lerp(n, face, FromFace));
float2 u1 = ddx(UV);
float2 u2 = ddy(UV);
float3 c2 = cross(p2, n);
float3 c1 = cross(n, p1);
float3 t = c2 * u1.x + c1 * u2.x;
float3 b = c2 * u1.y + c1 * u2.y;
float side = dot(t, p1 * u1.x + p2 * u2.x) < 0.0 ? -1.0 : 1.0;
float size = side * rsqrt(max(max(dot(t, t), dot(b, b)), 1e-14));
return normalize(t * (size * Map.x * Strength) + b * (size * Map.y * Strength) + n * Map.z);"""


def build_solid():
    m = setp(empty("M_VEL_LIV"), blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True, tangent_space_normal=False)
    offset, turned, glow, cpd, _g = moving_parts(m)
    s = unreal.MaterialSamplerType
    uv = node(m, "TextureCoordinate", -1500, -300, coordinate_index=0)
    tex = {}
    for i, (k, kind) in enumerate((("BC", s.SAMPLERTYPE_COLOR), ("N", s.SAMPLERTYPE_NORMAL), ("ORM", s.SAMPLERTYPE_MASKS))):
        tex[k] = node(m, "TextureSampleParameter2D", -1200, -500 + 260 * i, parameter_name=k, texture=need(MATERIALS + "/T_VEL_LIV_Atlas_" + k), sampler_type=kind)
        link(uv, "", tex[k], "UVs")
    soot = interpolated(m, cpd["Soot"], -1200, 350)
    tint = node(m, "VectorParameter", -1200, -700, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    out(custom(m, -700, -400, "return C * Tint * lerp(1.0, 0.16, saturate(Soot));", [("C", tex["BC"], "RGB"), ("Tint", tint, ""), ("Soot", soot, "")], 3, "Atlas colour, black where it burnt"), "", "MP_BASE_COLOR")
    out(tex["BC"], "A", "MP_OPACITY_MASK")
    orm = custom(m, -700, -150, "return float3(O.r, lerp(O.g, 0.94, saturate(Soot)), O.b * (1.0 - saturate(Soot)));", [("O", tex["ORM"], "RGB"), ("Soot", soot, "")], 3, "Soot is dull and hides the metal")
    for i, prop in enumerate(("MP_AMBIENT_OCCLUSION", "MP_ROUGHNESS", "MP_METALLIC")):
        mask = node(m, "ComponentMask", -450, -200 + 80 * i, r=i == 0, g=i == 1, b=i == 2, a=False)
        link(orm, "", mask, "")
        out(mask, "", prop)
    light = node(m, "Multiply", -450, 100)
    link(interpolated(m, glow, -900, 200), "", light, "A")
    link(tex["BC"], "RGB", light, "B")
    out(light, "", "MP_EMISSIVE_COLOR")

    def knob(name, value, y):
        return node(m, "ScalarParameter", -1200, y, parameter_name=name, default_value=value)
    normal = custom(m, -700, 420, NORMAL_HLSL, [
        ("P", node(m, "WorldPosition", -1200, 440, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ""), ("V", node(m, "CameraVectorWS", -1200, 500), ""),
        ("N", interpolated(m, to_world(m, turned, -1000, 560), -900, 560), ""), ("UV", uv, ""), ("Map", tex["N"], "RGB"),
        ("FromFace", knob("NormalFromFace", 0.0, 640), ""), ("TwoSided", knob("FlipBackside", 0.0, 700), ""), ("Strength", knob("NormalStrength", 1.0, 760), "")], 3, "Normal map on the moved surface")
    out(normal, "", "MP_NORMAL")
    finish(m, offset)
    instance("MI_VEL_LIV_Solid", m, {}, True, False)
    instance("MI_VEL_LIV_Cloth", m, {"NormalFromFace": 0.5, "FlipBackside": 1.0}, False, True)
    theirs = {k: "/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/Textures/T_VEL_GUN_Machines_" + k for k in ("BC", "N", "ORM")}      # read only
    if not all(ASSETS.does_asset_exist(p) for p in theirs.values()):
        error("textures of guns not there yet: searchlight and horns wear my own atlas; run materials again later")
        theirs = None
    instance("MI_VEL_LIV_Own", m, {}, True, False, theirs)


def build_light():
    m = setp(empty("M_VEL_LIV_Light"), blend_mode=unreal.BlendMode.BLEND_ADDITIVE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, translucency_pass=unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF,
             use_translucency_vertex_fog=False)
    offset, turned, glow, _cpd, program = moving_parts(m)
    tex = node(m, "TextureSampleParameter2D", -1200, -400, parameter_name="Shapes", texture=need(MATERIALS + "/T_VEL_LIV_Light"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    colour = custom(m, -700, -200, """float beam = (G.x > 6.5 && G.x < 7.5) || G.x > 9.5 ? 1.0 : 0.0;
float edge = pow(saturate(abs(dot(normalize(N), V))), 1.5);      // a beam has no hard outline
float near = saturate((Depth - 500.0) / 1500.0);                  // and never fills the lens
return Glow * Shape * lerp(1.0, edge * near, beam);""", [
        ("Glow", interpolated(m, glow, -900, 200), ""), ("Shape", tex, "R"), ("G", program, ""), ("N", interpolated(m, to_world(m, turned, -1000, 560), -900, 560), ""),
        ("V", node(m, "CameraVectorWS", -1200, 300), ""), ("Depth", node(m, "PixelDepth", -1200, 380), "")], 3, "Soft light shapes")
    out(colour, "", "MP_EMISSIVE_COLOR")
    out(node(m, "DepthFade", -450, 0, opacity_default=1.0, fade_distance_default=14.0), "", "MP_OPACITY")
    finish(m, offset)
    instance("MI_VEL_LIV_Light", m, {}, None, None)


def instance(name, parent, scalars, opaque, two_sided, textures=None):
    mi = get_or_make(name, MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, need(v))
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        if abs(MEL.get_material_instance_scalar_parameter_value(mi, k) - v) > 1e-4:
            error("scalar not set", name, k)
    o = mi.get_editor_property("base_property_overrides")
    if opaque:
        setp(o, override_blend_mode=True, blend_mode=unreal.BlendMode.BLEND_OPAQUE)
    if two_sided is not None:
        setp(o, override_two_sided=True, two_sided=two_sided)
    mi.set_editor_property("base_property_overrides", o)
    MEL.update_material_instance(mi)
    save(MATERIALS + "/" + name)
    return mi


MOON = (-0.3999, -0.6400, 0.6561)       # towards the moon (light rig version 2)


def build_puff():
    """`workshop` uses this material for its own smoke: keep its name, parameters and brightness. Smoke and steam: soft unlit balls, a little lighter towards the moon. The particle colour is the colour seen."""
    m = setp(empty("M_VEL_LIV_Puff"), blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, used_with_niagara_sprites=True,
             use_translucency_vertex_fog=False, translucency_pass=unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    puff = node(m, "ParticleSubUV", -1100, 0, texture=need(PUFFS), blend=False, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    colour = node(m, "ParticleColor", -1100, 250)
    where = node(m, "WorldPosition", -1100, 400, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    out(custom(m, -600, 100, "float lit = saturate(0.5 + 0.62 * dot((P - C) / max(R, 1.0), float3(%.4f, %.4f, %.4f)));\nreturn Tint * lerp(0.62, 1.35, lit) * lerp(1.0, 0.74, Billow);" % MOON,
               [("P", where, ""), ("C", node(m, "ParticlePositionWS", -1100, 480), ""), ("R", node(m, "ParticleRadius", -1100, 560), ""), ("Tint", colour, "RGB"), ("Billow", puff, "G")], 3, "Smoke in the moonlight"), "", "MP_EMISSIVE_COLOR")
    alpha = custom(m, -600, 350, "return saturate(A * B * saturate((Depth - 400.0) / 900.0));", [("A", puff, "R"), ("B", colour, "A"), ("Depth", node(m, "PixelDepth", -1100, 640), "")], 1, "Never on the lens")
    fade = node(m, "DepthFade", -350, 350, fade_distance_default=45.0)
    link(alpha, "", fade, "")
    out(fade, "", "MP_OPACITY")
    MEL.recompile_material(m)
    save(MATERIALS + "/M_VEL_LIV_Puff")


def build_materials():
    failed = 0
    for make in (build_solid, build_light, build_puff):                    # one run shows the mistakes of all three
        try:
            make()
        except Exception:  # noqa: BLE001
            failed += 1
            error(make.__name__, traceback.format_exc())
    if failed:
        raise RuntimeError("%d materials failed" % failed)


# ---- meshes -----------------------------------------------------------------------------------------------------------
def fbx_options():
    ui = setp(unreal.FbxImportUI(), import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH)
    setp(ui.get_editor_property("static_mesh_import_data"), combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False,
         normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return ui


def build_meshes():
    info, grow = json.load(open(DROP + "fbx/info.json")), json.load(open(DROP + "test/motion_report.json"))
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    names = [n for n in info if wanted(n)]
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for n in names:
            mesh = import_file(DROP + "fbx/SM_VEL_LIV_%s.FBX" % n, MESHES, "SM_VEL_LIV_" + n, fbx_options())
            for k in range(1, len(info[n]["tris"])):
                if sms.import_lod(mesh, k, DROP + "fbx/SM_VEL_LIV_%s_LOD%d.FBX" % (n, k)) != k:
                    error(n, "LOD", k, "not imported")
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    REPORT["meshes"] = {}
    for n in names:
        path = MESHES + "/SM_VEL_LIV_" + n
        mesh = need(path)
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            mesh.set_material(i, need(MATERIALS + "/MI_" + str(slot.get_editor_property("imported_material_slot_name"))))
        for lod in range(mesh.get_num_lods()):
            sms.set_lod_build_settings(mesh, lod, setp(sms.get_lod_build_settings(mesh, lod), use_full_precision_u_vs=True, generate_lightmap_u_vs=False, recompute_normals=False, remove_degenerates=False))
        if mesh.get_num_lods() > 1:
            radius = mesh.get_bounds().sphere_radius                                                # screen size = 1.78 * radius / distance at 90 degrees
            sms.set_lod_screen_sizes(mesh, [1.0] + [1.78 * radius / d for d in LOD_FROM[:mesh.get_num_lods() - 1]])
        nanite = setp(mesh.get_editor_property("nanite_settings"), enabled=False)
        setp(mesh, nanite_settings=nanite, light_map_coordinate_index=1, negative_bounds_extension=unreal.Vector(*[float(v) for v in grow[n]["grow_neg"]]),
             positive_bounds_extension=unreal.Vector(*[float(v) for v in grow[n]["grow_pos"]]))
        mesh.modify()
        save(path)
        r = dict(tris=[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], uv=[sms.get_num_uv_channels(mesh, i) for i in range(mesh.get_num_lods())],
                 boxes=sms.get_simple_collision_count(mesh) + sms.get_convex_collision_count(mesh), screens=[round(v, 3) for v in sms.get_lod_screen_sizes(mesh)],
                 materials=[s.get_editor_property("material_interface").get_name() for s in mesh.get_editor_property("static_materials")])
        REPORT["meshes"][n] = r
        if r["tris"] != info[n]["tris"] or r["boxes"] != len(info[n]["boxes"]) or set(r["uv"]) != {7}:
            error("mesh", n, r, "wanted", info[n]["tris"], len(info[n]["boxes"]))
    log("meshes", len(REPORT["meshes"]), json.dumps(REPORT["meshes"].get("SwingLamp")))


# ---- sounds -----------------------------------------------------------------------------------------------------------
def build_sounds():
    for name, (inner, falloff) in list(K.ATT.items()) + [("Train", (1800.0, 2700.0))]:
        a = get_or_make("Att_VEL_LIV_" + name, SOUNDS, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
        s = setp(a.get_editor_property("attenuation"), attenuate=True, spatialize=True, distance_algorithm=unreal.AttenuationDistanceModel.NATURAL_SOUND, attenuation_shape=unreal.AttenuationShape.SPHERE,
                 attenuation_shape_extents=unreal.Vector(inner, 0, 0), falloff_distance=falloff, d_b_attenuation_at_max=-34.0, falloff_mode=unreal.NaturalSoundFalloffMode.SILENT, attenuate_with_lpf=True,
                 lpf_radius_min=inner, lpf_radius_max=inner + falloff, lpf_frequency_at_min=20000.0, lpf_frequency_at_max=3500.0, enable_listener_focus=False, enable_occlusion=False, enable_reverb_send=False)
        a.set_editor_property("attenuation", s)
        save(SOUNDS + "/Att_VEL_LIV_" + name)
    for name, count in [("SC_VEL_LIV", 8)] + [("SC_VEL_LIV_" + k, 2) for k, v in K.KINDS.items() if v["att"] and (not v["wave"] or k == "Generator")]:
        c = get_or_make(name, SOUNDS, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
        c.set_editor_property("concurrency", setp(c.get_editor_property("concurrency"), max_count=count, resolution_rule=unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST))
        save(SOUNDS + "/" + name)
    for key in [k for k, v in K.KINDS.items() if v["att"] and not v["wave"]] + ["Train", "TrainFire", "TrainDerail"]:
        name = "S_VEL_LIV_" + key
        w = setp(import_file(DROP + "audio/" + name + ".wav", SOUNDS, name), looping=key != "TrainDerail", sound_class_object=need(CLASS_AMBIENCE), virtualization_mode=unreal.VirtualizationMode.DISABLED)
        if key == "TrainDerail":
            w.set_editor_property("attenuation_settings", need(SOUNDS + "/Att_VEL_LIV_Train"))
        save(SOUNDS + "/" + name)
        length = w.get_editor_property("duration")
        if key != "TrainDerail" and abs(length - motion.LOOP) > 0.001:
            error("length", name, length)
        if w.get_editor_property("num_channels") != 1:
            error("not mono", name)
    log("sounds done")


# ---- particles --------------------------------------------------------------------------------------------------------
def smoke(name, tint, rate, life, size, rise, lean, alpha, grow, box, drag=0.3):
    """tint: the colour seen; the night ground is about 0.04, so smoke in the moonlight must be at least 0.13. Rises, slows, drifts to the north-east (local +X +Y; the things stand unturned or nearly so) and thins out. alpha stays low: smoke must never hide a unit."""
    end = life[1]
    far = lean / drag * (end - (1 - math.exp(-drag * end)) / drag) + 150
    top, wide = rise[1] / drag * (1 - math.exp(-drag * end)) + 200, box + size[1] * grow
    return ab.layer(name, MATERIALS + "/M_VEL_LIV_Puff", rate=rate, lifetime=life, size=size, color_low=tuple(0.9 * v for v in tint) + (1.0,), color_high=tint + (1.0,), velocity=ab.v3range((-8, -8, rise[0]), (8, 8, rise[1])),
                    box=(box, box, min(box, 30)), centre_z=0, alpha_curve=[(0, 0.0), (0.08, alpha), (0.4, alpha * 0.6), (1, 0.0)], size_curve=[(0, 1.0), (0.3, 1 + (grow - 1) * 0.5), (1, grow)],
                    bounds=((-wide - 60, -wide - 60, -80), (wide + far, wide + far, top)), drag=drag, acceleration=((lean * 0.55, lean * 0.4, 0), (lean * 0.8, lean * 0.6, 0)), rotation_rate=(-12, 12))


def build_fx():
    base = ab.FOUNTAIN.split(".")[0]
    behind = smoke("Smoke", (0.170, 0.182, 0.210), 9.0, (1.8, 2.9), (38, 58), (120, 170), 0, 0.40, 3.8, 8)
    behind["modules"]["AccelerationForce"] = {"bModuleEnabled": "True", "CoordinateSpace": "Local", "AccelerationDistribution": ab.v3range((-260, -20, 0), (-190, 20, 0))}      # the smoke of the train stays behind it
    behind["emitter_properties"]["FixedBounds"] = "(Min=(X=-1100,Y=-300,Z=-80),Max=(X=200,Y=300,Z=520),IsValid=True)"
    systems = {
        "TarSmoke": [smoke("Foot", (0.018, 0.016, 0.015), 5.0, (0.7, 1.1), (24, 36), (100, 140), 30, 0.42, 1.8, 12), smoke("Smoke", (0.150, 0.156, 0.175), 4.5, (3.2, 4.6), (38, 58), (110, 160), 45, 0.36, 4.0, 14)],      # black only at the foot
        "ForgeSmoke": [smoke("Smoke", (0.175, 0.186, 0.212), 4.5, (3.2, 4.6), (34, 52), (90, 130), 45, 0.38, 4.2, 8)],
        "Exhaust": [smoke("Puffs", (0.170, 0.186, 0.218), 11.0, (0.9, 1.5), (18, 27), (60, 130), 60, 0.36, 4.4, 6)],
        "Steam": [smoke("Steam", (0.260, 0.300, 0.350), 9.0, (3.6, 5.6), (60, 105), (45, 80), 20, 0.48, 3.0, 150) if PALER else smoke("Steam", (0.180, 0.208, 0.245), 6.0, (3.6, 5.6), (60, 105), (45, 80), 20, 0.36, 3.0, 190)],
        "EmberSmoke": [smoke("Thread", (0.260, 0.270, 0.300), 5.0, (3.2, 4.8), (22, 34), (85, 125), 45, 0.55, 4.6, 9) if PALER else smoke("Thread", (0.165, 0.172, 0.190), 3.6, (2.8, 4.2), (17, 26), (75, 115), 45, 0.38, 4.6, 9)],      # a stump that burns inside
        "StackSmoke": [behind],
        "HouseSmoke": [smoke("Thread", (0.200, 0.212, 0.240), 5.0, (3.6, 5.4), (22, 34), (70, 110), 50, 0.36, 4.8, 5)],      # a stove in the village: thin, never dense
    }
    recipe = [{"target": FX + "/NS_VEL_LIV_" + n, "base": base, "disable": ["Fountain"], "stateless": layers} for n, layers in systems.items()]
    if not ASSETS.does_asset_exist(FX + "/NS_VEL_LIV_WreckFire"):                          # the ruins of `workshop` burn with it: never changed again
        recipe.append({"target": FX + "/NS_VEL_LIV_WreckFire", "base": ab.FIRE_WRECK_BASE, "disable": ["Smoke_"],
                       "stateless": [smoke("Column", (0.022, 0.019, 0.018), 6.0, (3.4, 5.0), (60, 90), (190, 260), 50, 0.50, 3.4, 50)]})
    recipe.append({"target": FX + "/NS_VEL_LIV_TrainFire", "base": ab.FIRE_WRECK_BASE, "disable": ["Smoke_"],
                   "stateless": [smoke("Foot", (0.022, 0.019, 0.018), 6.0, (1.0, 1.6), (60, 85), (170, 230), 40, 0.50, 1.8, 45), smoke("Column", (0.130, 0.134, 0.148), 5.0, (3.6, 5.2), (70, 105), (190, 260), 50, 0.42, 3.4, 50)]})
    recipe = [q for q in recipe if not FX_ONLY or q["target"].split("NS_VEL_LIV_")[1] in FX_ONLY]
    json.dump({"systems": recipe}, open(ab.RECIPE_FILE, "w"), indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + ab.RECIPE_FILE)
    kind = need(EFFECT_TYPE)
    for s in recipe:
        n = unreal.load_asset(s["target"])
        if n is None:
            error("not built", s["target"])
            continue
        n.set_editor_property("effect_type", kind)
        save(s["target"])
    log("systems", len(recipe))


# ---- blueprints ------------------------------------------------------------------------------------------------------
def new_blueprint(name, parent_class):
    """An existing Blueprint is changed in place, so placed copies keep it."""
    path = HOME + "/" + name
    cls = unreal.load_class(None, parent_class)
    if cls is None:
        raise RuntimeError("this editor does not know " + parent_class)
    if ASSETS.does_asset_exist(path):
        bp = unreal.load_asset(path)
        for part, (handle, _data) in cb._named(bp).items():
            if part.startswith(("Fx_", "Light_")):
                cb.SDS.delete_subobject(cb._named(bp)["__root__"][0], handle, bp)
        return bp, path
    bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, setp(unreal.BlueprintFactory(), parent_class=cls))
    if bp is None:
        raise RuntimeError("could not create " + path)
    return bp, path


def part_of(bp, named, name):
    """The Blueprint's own template of a component that C++ makes."""
    t = cb._own(bp, named, name) if name in named else None
    if t is None:
        raise RuntimeError("no part %s in %s, only %s" % (name, bp.get_name(), sorted(named)))
    return t


def setup_mesh(comp, mesh, shadow, far):
    setp(comp, static_mesh=mesh, mobility=unreal.ComponentMobility.MOVABLE, receives_decals=False, cast_shadow=shadow, ld_max_draw_distance=float(far), shadow_cache_invalidation_behavior=unreal.ShadowCacheInvalidationBehavior.RIGID)
    for slot in ("GlowFrom", "GlowTo"):                  # lit in the editor as well; the game writes its own values
        comp.set_default_custom_primitive_data_float(motion.SLOTS[slot], 1.0)


def setup_sound(comp, name, att, volume):
    setp(comp, sound=need(SOUNDS + "/S_VEL_LIV_" + (K.KINDS.get(name, {}).get("wave") or name)), auto_activate=False, attenuation_settings=need(SOUNDS + "/Att_VEL_LIV_" + att), volume_multiplier=volume)


def add_part(bp, cls, name, at):
    named = cb._named(bp)
    root = named.get("Root") or named["__root__"]
    comp = cb.SDL.get_object(cb.SDL.get_data(cb._add_component(bp, root[0], cls, name)))
    comp.set_editor_property("relative_location", unreal.Vector(*[float(v) for v in at]))
    return comp


def look(values):
    visible, runs, sounds, effects, glow, soot = values
    return setp(unreal.VelbertLivingLook(), is_visible=visible, runs=runs, sounds=sounds, has_effects=effects, glow=glow, soot=soot)


def screen_colour(linear):
    r, g, b = (round(255 * v ** (1 / 2.2)) for v in linear)
    return unreal.Color(r=r, g=g, b=b, a=255)


def build_prop(name):
    spec = K.KINDS[name]
    bp, path = new_blueprint("BP_VEL_LIV_" + name, "/Script/RTS_Survival.VelbertLivingProp")
    named = cb._named(bp)
    info = json.load(open(DROP + "fbx/info.json")).get(name)
    if name not in K.NO_MESH:
        setup_mesh(part_of(bp, named, "MainMesh"), need(MESHES + "/SM_VEL_LIV_" + name), spec["shadow"], spec["far"])
    if spec["att"]:
        comp = part_of(bp, named, "Sound")
        setup_sound(comp, name, spec["att"], spec["volume"])
        setp(comp, relative_location=unreal.Vector(0, 0, spec["ear"]), concurrency_set=[need(SOUNDS + "/SC_VEL_LIV"), need(SOUNDS + "/SC_VEL_LIV_" + (spec["wave"] if spec["wave"] and name != "Generator" else name))])
    if spec["hit"]:
        (x, y, z), (sx, sy, sz) = max(info["boxes"], key=lambda q: q[1][0] * q[1][1])
        cb.setup_nav_box(part_of(bp, named, "NavBlock"), dict(cx=x, cy=-y, hu=sx / 2, hv=sy / 2, yaw=0.0, z0=0.0, z1=min(max(z + sz / 2, 80.0), 200.0)), cb.nav_area_class(cb.CRUSH_NAV_AREA[spec["hit"][0]]))
    for i, (system, *at) in enumerate(spec["fx"]):
        setp(add_part(bp, unreal.NiagaraComponent, "Fx_%d" % i, at), asset=need(FX + "/NS_VEL_LIV_" + system), auto_activate=True, ld_max_draw_distance=15000.0)
    for i, (x, y, z, colour, candela, reach) in enumerate(spec["lights"]):
        setp(add_part(bp, unreal.PointLightComponent, "Light_%d" % i, (x, y, z)), mobility=unreal.ComponentMobility.MOVABLE, intensity_units=unreal.LightUnits.CANDELAS, intensity=candela, attenuation_radius=float(reach),
             light_color=screen_colour(colour), cast_shadows=False, max_draw_distance=11000.0, max_distance_fade_range=2000.0, affect_reflection=False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    fall = cdo.get_editor_property("fall")
    if spec["hit"]:
        rule, health, cue, tip, sink, seconds = spec["hit"]
        setp(fall, crushed_by=getattr(unreal.CrushDestructionType, rule), tip_speed_scale=tip, sink_depth=float(sink), sink_seconds=seconds, sound=need(CUES + cue), attenuation=need(COLLAPSE + "Att_Collapse"),
             concurrency=need(COLLAPSE + "SC_Collapse"), dust=need(DUST))
        setp(cdo, health=float(health), damage_reduction=4.0, aim_offset_points=[unreal.Vector(0, 0, round(min(max(info["size"][2] * 0.4, 30), 200)))])
    setp(cdo, fall=fall, can_be_hit=bool(spec["hit"]), default_look=look(K.ON), hear_distance=sum(K.ATT[spec["att"]]) if spec["att"] else 0.0)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(path)
    cdo = unreal.get_default_object(unreal.load_object(None, path + "." + path.split("/")[-1] + "_C"))
    mesh = cdo.get_editor_property("main_mesh").get_editor_property("static_mesh")
    parts = sorted(k for k in cb._named(unreal.load_asset(path)) if k.startswith(("Fx_", "Light_")))
    if (mesh is None) != (name in K.NO_MESH) or len(parts) != len(spec["fx"]) + len(spec["lights"]) or cdo.get_editor_property("can_be_hit") != bool(spec["hit"]):
        error("prop lost its values", name, mesh, parts)
    REPORT.setdefault("props", {})[name] = dict(mesh=mesh.get_name() if mesh else None, parts=parts, hear=cdo.get_editor_property("hear_distance"))


def build_props():
    for name in K.KINDS:
        if wanted(name):
            try:
                build_prop(name)
            except Exception:  # noqa: BLE001
                error(name, traceback.format_exc())
    log("props", json.dumps(REPORT.get("props")))


def build_train():
    bp, path = new_blueprint("BP_VEL_LIV_Train", "/Script/RTS_Survival.VelbertDecoyTrain")
    named = cb._named(bp)
    info, ring = json.load(open(DROP + "fbx/info.json")), json.load(open("V:/RR_Velbert/decoy/ring_track.json"))["lies"]["1"]
    cars_of = {}                                                        # the cars are one array in C++: all carry the variable name "Cars", so go by the object's own name
    for handle in cb._handles(bp):
        data = cb.SDL.get_data(handle)
        template = cb.SDL.get_object(data)
        if isinstance(template, unreal.StaticMeshComponent):
            cars_of[template.get_name().split("_GEN_VARIABLE")[0]] = data
    for i in range(len(K.CARS)):
        if "Car_%d" % i not in cars_of:
            raise RuntimeError("no part Car_%d, only %s" % (i, sorted(cars_of)))
        setup_mesh(cb.SDL.get_object_for_blueprint(cars_of["Car_%d" % i], bp), need(MESHES + "/SM_VEL_LIV_" + K.CARS[i][0]), True, 26000)
    setup_sound(part_of(bp, named, "RollingSound"), "Train", "Train", 0.8)
    setup_sound(part_of(bp, named, "WreckSound"), "TrainFire", "Train", 0.8)
    setp(part_of(bp, named, "StackSmoke"), asset=need(FX + "/NS_VEL_LIV_StackSmoke"), auto_activate=False, relative_location=unreal.Vector(146, 0, 226), ld_max_draw_distance=15000.0)
    setp(part_of(bp, named, "Fire"), asset=need(FX + "/NS_VEL_LIV_TrainFire"), auto_activate=False, ld_max_draw_distance=22000.0)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cars, back = [], 0.0
    for i, (name, (forward, right, up, pitch, yaw, roll)) in enumerate(K.CARS):
        if i:
            back += (info[K.CARS[i - 1][0]]["size"][0] + info[name]["size"][0]) / 2 + K.GAP
        place = unreal.Transform(location=unreal.Vector(forward, right, up), rotation=unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw), scale=unreal.Vector(1, 1, 1))
        cars.append(setp(unreal.VelbertTrainCar(), mesh=need(MESHES + "/SM_VEL_LIV_" + name), wreck_mesh=need(MESHES + "/SM_VEL_LIV_%sWreck" % name), distance_behind=back, axle_distance=180.0, wreck_offset=place))
    centre = ring["centre"]
    setp(cdo, car_setups=cars, ring_points=[unreal.Vector(p["x"] - centre[0], p["y"] - centre[1], 0) for p in ring["points"]], derail_sound=need(SOUNDS + "/S_VEL_LIV_TrainDerail"))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(path)
    cdo = unreal.get_default_object(unreal.load_object(None, path + "." + path.split("/")[-1] + "_C"))
    meshes = [c.get_editor_property("static_mesh") for c in cdo.get_components_by_class(unreal.StaticMeshComponent)]
    if len([m for m in meshes if m]) != len(K.CARS):
        error("train lost its meshes", meshes)
    log("train", len(cdo.get_editor_property("car_setups")), "cars", len(cdo.get_editor_property("ring_points")), "points", [round(c.get_editor_property("distance_behind")) for c in cdo.get_editor_property("car_setups")])


def held():
    """Files of ours that another editor holds: replacing one would fail halfway."""
    busy = []
    for folder, _d, files in os.walk(HOME.replace("/Game/", ROOT + "Content/")):
        for name in files:
            try:
                open(os.path.join(folder, name), "r+b").close()
            except OSError:
                busy.append(name)
    return busy


def owner_status():
    """Asked inside the slot: a job may have waited an hour. All assets here are new and our own, so only HANDS_OFF stops us."""
    import subprocess
    answer = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ROOT + "Source/Tools/AgentEditor/status.ps1"], capture_output=True, text=True).stdout
    log("owner:", answer.strip()[:200])
    return next((word for word in ("HANDS_OFF", "PLAYTESTING", "WORKING", "AWAY") if answer.strip().startswith(word)), "UNKNOWN")


def main():
    if owner_status() in ("HANDS_OFF", "UNKNOWN"):
        return error("nothing built, the owner keeps us out or the status is not known")
    busy = [f for f in held() if not ("WreckFire" in f or ("M_VEL_LIV_Puff" in f and "materials" not in STEPS))]      # shared with the workshop, only read here
    if busy:
        error("nothing built, held by another editor:", busy[:6])
    else:
        for folder in (HOME, MESHES, MATERIALS, SOUNDS, FX):
            ASSETS.make_directory(folder)
        for name, make in (("textures", build_textures), ("materials", build_materials), ("meshes", build_meshes), ("sounds", build_sounds), ("fx", build_fx), ("props", build_props), ("train", build_train)):
            if name in STEPS:
                try:
                    make()
                    log("STEP", name, "done")
                except Exception:  # noqa: BLE001
                    error(name, traceback.format_exc())            # goes on: the later steps show their own mistakes in the same run
    json.dump(REPORT, open(DROP + "build_report.json", "w"), indent=1)
    log("DONE errors:", len(REPORT["errors"]))


if __name__ == "__main__":
    main()
