"""Builds every asset of the second Paris living set (headless, can be run again; only touches HOME).

    sh Source/Tools/ParisMap/living2/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/living2_build.py build
Before it: living2_textures.py, sims.py, living2_sounds.py, generate_paris_living2.py. Env LIV2_ONLY = textures,materials,meshes,sounds,blueprints,birds
"""
import json, os, sys, traceback
import unreal
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if p not in sys.path: sys.path.insert(0, p)
import living_build as B
import living_motion as motion

SAVED = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/"
FBX = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisLiving2/FBX/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2"
MESHES, MATERIALS, SOUNDS, VAT = HOME + "/Meshes", HOME + "/Materials", HOME + "/Sounds", HOME + "/Vat"
OLD_SOUNDS = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/Sounds"
SPOTS = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_"
BIRDS = "/Game/RTS_Survival/Blueprints/Environment/Animated/Birds/DesertFlocks/"
ONLY = [s for s in os.environ.get("LIV2_ONLY", "textures,materials,meshes,sounds,blueprints,birds").split(",") if s]
_NEXT = SAVED + "logs/steps_next.txt"                              # steps wanted by a later correction, for a run that already waits in the queue; used once
if os.path.exists(_NEXT): ONLY = open(_NEXT).read().strip().split(","); os.remove(_NEXT)
ASSETS, MEL, node, link, d, templates, save, error, log = B.ASSETS, B.MEL, B.node, B.link, B.d, None, B.save, B.error, lambda *a: unreal.log("PARLIV2 " + " ".join(str(x) for x in a))
FRAMES, FPS = 480, 20.0

# attenuation (inner, falloff) in cm from the ground ear
ATT = {"Att_ParisLiving2_Small": (900.0, 1500.0), "Att_ParisLiving2": (1200.0, 2300.0), "Att_ParisLiving2_Wide": (2000.0, 3000.0)}
# kind: vat?, sound, attenuation, volume, sound height, shadow, max draw distance, voices
KINDS = {
    "WallBanner": (True, "WallBanner", "Att_ParisLiving2", 0.62, -450, True, 20000, 2),
    "Curtain": (True, "Curtain", "Att_ParisLiving2", 0.50, -300, True, 18000, 1),
    "Parachute": (True, "Parachute", "Att_ParisLiving2", 0.60, 120, True, 20000, 1),
    "FieldPost": (True, "FieldPost", "Att_ParisLiving2", 0.55, 130, True, 18000, 1),
    "LiveCable": (True, "LiveCable", "Att_ParisLiving2", 0.62, 80, True, 18000, 1),
    "MetroBreath": (True, "MetroBreath", "Att_ParisLiving2", 0.70, 40, False, 14000, 1),
    "PigeonsGround": (True, "Roost", "Att_ParisLiving2_Small", 0.55, 60, False, 11000, 1),
    "StorkNest": (True, "Stork", "Att_ParisLiving2_Wide", 0.75, 120, True, 13000, 1),
    "BigTarp": (True, "BigTarp", "Att_ParisLiving2_Wide", 0.66, -60, True, 24000, 1),
    "LiftCage": (True, "LiftCage", "Att_ParisLiving2_Wide", 0.66, -900, True, 24000, 1),
    "Searchlight": (False, "Searchlight", "Att_ParisLiving2", 0.45, 120, True, 22000, 1),
    "RedMill": (False, "RedMill", "Att_ParisLiving2_Wide", 0.75, 550, True, 24000, 1),
    "StationClock": (False, "StationClock", "Att_ParisLiving2", 0.65, 130, True, 16000, 1),
}
# sound spots without a mesh: wave, attenuation, volume, voices
SPOT_KINDS = {"TowerIron": (SPOTS + "GirderGroan", "Att_ParisLiving2_Wide", 0.60, 1), "NaveWind": (SPOTS + "GateWind", "Att_ParisLiving2_Wide", 0.60, 1),
              "BridgeWind": (SOUNDS + "/S_ParisLiving2_BridgeWind", "Att_ParisLiving2_Wide", 0.60, 1), "MetroEmpty": (SOUNDS + "/S_ParisLiving2_MetroEmpty", "Att_ParisLiving2", 0.65, 1)}
VOICES = 6

LOAD = """
uint W, H; Tex.GetDimensions(W, H);
int x = (int)floor(UV.x * W);
float f = fmod(T + Phase, 24.0) * %.1f;
int y0 = (int)floor(f) %% (int)H; int y1 = (y0 + 1) %% (int)H; float q = frac(f);
""" % FPS
OFFSET_HLSL = LOAD + "if (x == 0) return float3(0, 0, 0);\nreturn lerp(Tex.Load(int3(x, y0, 0)).xyz, Tex.Load(int3(x, y1, 0)).xyz, q);"
NORMAL_HLSL = LOAD + "if (x == 0) return float4(0, 0, 1, 0);\nreturn float4(lerp(Tex.Load(int3(x, y0, 0)).xyz, Tex.Load(int3(x, y1, 0)).xyz, q) * 2.0 - 1.0, 1.0);"


def wave(name): return unreal.load_asset(name)


def build_textures():
    t = B.import_file(SAVED + "textures/T_ParisLiving2_Atlas.png", MATERIALS, "T_ParisLiving2_Atlas")
    t.set_editor_property("srgb", True); t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD); save(MATERIALS + "/T_ParisLiving2_Atlas")
    info = json.load(open(FBX + "../build_info.json"))
    for kind, spec in KINDS.items():
        if not spec[0]: continue
        want = info["SM_PAR_LIV2_" + kind]["vat"]
        for part, ext, comp in (("Offset", "exr", unreal.TextureCompressionSettings.TC_HDR), ("Normal", "png", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)):
            name = "T_PAR_LIV2_%s_%s" % (kind, part); t = B.import_file(SAVED + "vat/%s_%s.%s" % (kind, part, ext), VAT, name)
            for k, v in (("srgb", False), ("compression_settings", comp), ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS), ("never_stream", True), ("filter", unreal.TextureFilter.TF_NEAREST),
                         ("lod_group", unreal.TextureGroup.TEXTUREGROUP_16_BIT_DATA if part == "Offset" else unreal.TextureGroup.TEXTUREGROUP_8_BIT_DATA), ("power_of_two_mode", unreal.TexturePowerOfTwoSetting.NONE)):
                t.set_editor_property(k, v)
            save(VAT + "/" + name)
            size = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]
            if size != want: error("vat size", name, size, "wanted", want)


def fresh_material(name):
    m = B.get_or_make(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(20):
        if MEL.get_num_material_expressions(m) == 0: break
        MEL.delete_all_material_expressions(m)
    return m


def phase_node(m, x, y):
    p = node(m, "ScalarParameter", x, y, parameter_name="PhaseSeconds", default_value=0.0)
    p.set_editor_property("use_custom_primitive_data", True); p.set_editor_property("primitive_data_index", motion.PHASE_SLOT)
    return p


def custom(m, x, y, code, out, inputs, text):
    c = node(m, "Custom", x, y, code=code, output_type=out, description=text); pins = []
    for name, _s, _o in inputs:
        pin = unreal.CustomInput(); pin.set_editor_property("input_name", name); pins.append(pin)
    c.set_editor_property("inputs", pins)
    for name, source, o in inputs: link(source, o, c, name)
    return c


def wire_wpo(m, vector):
    world = node(m, "Transform", -650, 800, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(vector, "", world, ""); lib = unreal.NomadicDeployEditorLibrary
    if not lib.connect_world_position_offset(world, ""): raise RuntimeError("World Position Offset not wired")
    lib.refresh_material(m); MEL.recompile_material(m); log(m.get_name(), "WPO", lib.describe_world_position_offset(m))


def surface(m):
    tex = node(m, "TextureSampleParameter2D", -1000, 0, parameter_name="Atlas", texture=unreal.load_asset(MATERIALS + "/T_ParisLiving2_Atlas"))
    tint = node(m, "VectorParameter", -1000, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1)); colour = node(m, "Multiply", -650, -100)
    link(tex, "RGB", colour, "A"); link(tint, "", colour, "B"); MEL.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    glow = node(m, "ScalarParameter", -1000, -400, parameter_name="Glow", default_value=0.0); e = node(m, "Multiply", -450, -300); link(colour, "", e, "A"); link(glow, "", e, "B")
    MEL.connect_material_property(e, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    for k, (name, value, prop) in enumerate((("Roughness", 0.85, unreal.MaterialProperty.MP_ROUGHNESS), ("Specular", 0.35, unreal.MaterialProperty.MP_SPECULAR), ("Metallic", 0.0, unreal.MaterialProperty.MP_METALLIC))):
        MEL.connect_material_property(node(m, "ScalarParameter", -650, 100 + 110 * k, parameter_name=name, default_value=value), "", prop)


def build_materials():
    old = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Paris/Living/Materials/M_ParisLiving")
    # 1 the VAT master
    m = fresh_material("M_ParisLiving2_VAT")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED); m.set_editor_property("two_sided", True); m.set_editor_property("tangent_space_normal", False)
    surface(m)
    uv, time, phase = node(m, "TextureCoordinate", -2000, 700, coordinate_index=2), node(m, "Time", -2000, 850), phase_node(m, -2000, 950)
    off = node(m, "TextureObjectParameter", -2000, 500, parameter_name="VatOffset", texture=unreal.load_asset(VAT + "/T_PAR_LIV2_WallBanner_Offset"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    nrm = node(m, "TextureObjectParameter", -2000, 1100, parameter_name="VatNormal", texture=unreal.load_asset(VAT + "/T_PAR_LIV2_WallBanner_Normal"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    same = [("UV", uv, ""), ("T", time, ""), ("Phase", phase, "")]
    wpo = custom(m, -1300, 700, OFFSET_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("Tex", off, "")] + same, "Offset of this vertex now (cm, local)")
    n4 = custom(m, -1300, 1100, NORMAL_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT4, [("Tex", nrm, "")] + same, "Normal of this vertex now; w = 1 for moving vertices")
    xyz, w = node(m, "ComponentMask", -1050, 1050, r=True, g=True, b=True, a=False), node(m, "ComponentMask", -1050, 1200, r=False, g=False, b=False, a=True)
    link(n4, "", xyz, ""); link(n4, "", w, "")
    world = node(m, "Transform", -900, 1050, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(xyz, "", world, ""); still = node(m, "VertexNormalWS", -900, 1250); mix = node(m, "LinearInterpolate", -700, 1100)
    link(still, "", mix, "A"); link(world, "", mix, "B"); link(w, "", mix, "Alpha")
    interp = node(m, "VertexInterpolator", -520, 1100); link(mix, "", interp, "")
    sign, flip, norm = node(m, "TwoSidedSign", -520, 1250), node(m, "Multiply", -360, 1100), node(m, "Normalize", -220, 1100)
    link(interp, "", flip, "A"); link(sign, "", flip, "B"); link(flip, "", norm, ""); MEL.connect_material_property(norm, "", unreal.MaterialProperty.MP_NORMAL)
    wire_wpo(m, wpo); save(MATERIALS + "/M_ParisLiving2_VAT")
    # 2 the light beam: additive, unlit, with the motion of the first set
    b = fresh_material("M_ParisLiving2_Beam")
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_ADDITIVE), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT), ("two_sided", True),
                 ("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)): b.set_editor_property(k, v)      # the default pass is drawn after the fog of war and shines through it
    uv0 = node(b, "TextureCoordinate", -1200, 0, coordinate_index=0); colour = node(b, "VectorParameter", -1200, 150, parameter_name="Colour", default_value=unreal.LinearColor(1.0, 0.86, 0.62, 1)); power = node(b, "ScalarParameter", -1200, 330, parameter_name="Strength", default_value=0.16)
    fres = node(b, "PixelNormalWS", -1200, 430); cam = node(b, "CameraVectorWS", -1200, 520)
    glow = custom(b, -800, 100, "float a = saturate(1.0 - UV.y); float edge = pow(saturate(abs(dot(normalize(N), normalize(V)))), 1.4); return C.rgb * S * edge * (0.12 + 0.88 * a * a) * saturate((1.0 - a) * 60.0 + 1.0) * smoothstep(0.0, 0.18, a);",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("UV", uv0, ""), ("C", colour, ""), ("S", power, ""), ("N", fres, ""), ("V", cam, "")], "Brightest at the lamp, soft at the rim and at the far end")
    MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    clock = node(b, "MaterialFunctionCall", -1400, 1300); clock.set_material_function(unreal.load_asset(B.CLOCK))
    inputs = [(n, node(b, "TextureCoordinate", -1400, 550 + 90 * k, coordinate_index=2 + k), "") for k, n in enumerate("ABCDE")]
    inputs += [("L", node(b, "LocalPosition", -1400, 1000), ""), ("T", node(b, "Time", -1400, 1080), ""), ("Phase", phase_node(b, -1400, 1150), ""), ("Gate", clock, "Gate"), ("Run", clock, "Running")]
    wire_wpo(b, custom(b, -950, 800, motion.HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs, "Paris living motion (living_motion.py)")); save(MATERIALS + "/M_ParisLiving2_Beam")
    # 3 instances
    atlas = unreal.load_asset(MATERIALS + "/T_ParisLiving2_Atlas")

    def instance(name, parent, scalars, opaque, textures=None, vectors=None, two_sided=False):
        mi = B.get_or_make(name, MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); MEL.set_material_instance_parent(mi, parent)
        for k, v in scalars.items(): MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        for k, v in (vectors or {}).items(): MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
        for k, v in (textures or {}).items():
            MEL.set_material_instance_texture_parameter_value(mi, k, v)
            if MEL.get_material_instance_texture_parameter_value(mi, k) != v: error("texture not set", name, k)
        if opaque:
            o = mi.get_editor_property("base_property_overrides")
            for k, v in (("override_blend_mode", True), ("blend_mode", unreal.BlendMode.BLEND_OPAQUE), ("override_two_sided", True), ("two_sided", two_sided)): o.set_editor_property(k, v)
            mi.set_editor_property("base_property_overrides", o)
        MEL.update_material_instance(mi); save(MATERIALS + "/" + name)
    instance("MI_PAR_LIV2_Shader_Solid", old, {"Roughness": 0.80}, True, {"Atlas": atlas})
    instance("MI_PAR_LIV2_Shader_Cloth", old, {"Roughness": 0.95, "Specular": 0.15}, False, {"Atlas": atlas})
    instance("MI_PAR_LIV2_Shader_Beam", b, {"Strength": 0.16}, False)
    lamp = unreal.load_asset(MATERIALS + "/M_ParisLiving2_Beam"); instance("MI_PAR_LIV2_Shader_Glow", lamp, {"Strength": 9.0}, False)
    for kind, spec in KINDS.items():
        if not spec[0]: continue
        tx = {"VatOffset": unreal.load_asset(VAT + "/T_PAR_LIV2_%s_Offset" % kind), "VatNormal": unreal.load_asset(VAT + "/T_PAR_LIV2_%s_Normal" % kind)}
        for slot, scalars in (("Solid", {"Roughness": 0.55 if kind == "ZincSheet" else 0.82, "Metallic": 0.35 if kind == "ZincSheet" else 0.0}), ("Cloth", {"Roughness": 0.45 if kind == "QuarantineScreen" else 0.92, "Specular": 0.2}), ("Glow", {"Glow": 60.0})):
            if slot == "Glow" and kind != "LiveCable": continue
            instance("MI_PAR_LIV2_%s_%s" % (kind, slot), m, scalars, slot != "Cloth", tx, two_sided=slot == "Glow" or kind == "ZincSheet")


def build_meshes():
    wish = [k for k in os.environ.get("LIV2_KINDS", "").split(",") if k]                     # empty: all kinds
    info = {n: v for n, v in json.load(open(FBX + "../build_info.json")).items() if n.replace("SM_PAR_LIV2_", "") in (wish or KINDS)}; sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem); ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)): ui.set_editor_property(k, v)
    data = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("remove_degenerates", False), ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)): data.set_editor_property(k, v)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0"); report = {}
    try:
        for name in info: B.import_file(FBX + name + ".FBX", MESHES, name, ui)
    finally: unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name, want in info.items():
        mesh, kind = unreal.load_asset(MESHES + "/" + name), name.replace("SM_PAR_LIV2_", "")
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            s = str(slot.get_editor_property("imported_material_slot_name")).replace("M_PAR_LIV_", ""); mi = unreal.load_asset(MATERIALS + "/MI_PAR_LIV2_%s_%s" % (kind if KINDS[kind][0] else "Shader", s))
            if mi is None: error("no material", name, s)
            mesh.set_material(i, mi)
        settings = sms.get_lod_build_settings(mesh, 0)
        for k, v in (("use_full_precision_u_vs", True), ("generate_lightmap_u_vs", False), ("recompute_normals", False), ("remove_degenerates", False)): settings.set_editor_property(k, v)
        sms.set_lod_build_settings(mesh, 0, settings); nanite = mesh.get_editor_property("nanite_settings"); nanite.set_editor_property("enabled", False); mesh.set_editor_property("nanite_settings", nanite)
        sms.remove_collisions(mesh); body = mesh.get_editor_property("body_setup")
        if body is not None:
            inst = body.get_editor_property("default_instance"); inst.set_editor_property("collision_profile_name", "NoCollision"); body.set_editor_property("default_instance", inst)
        mesh.set_editor_property("light_map_coordinate_index", 1); lo, hi = want["bounds_cm"][:3], want["bounds_cm"][3:]
        if "sweep_cm" in want:                                    # the bounds must hold every frame; Unreal mirrors Y
            a, b = want["sweep_cm"][:3], want["sweep_cm"][3:]; pos = (b[0] - hi[0], lo[1] - a[1], b[2] - hi[2]); neg = (lo[0] - a[0], b[1] - hi[1], lo[2] - a[2])
        elif kind == "Searchlight": pos, neg = (30, 1250, 10), (30, 1250, 10)
        elif kind == "RedMill": pos, neg = (40, 60, 60), (10, 60, 0)
        else: pos, neg = (30, 40, 40), (30, 40, 40)
        mesh.set_editor_property("positive_bounds_extension", unreal.Vector(*[max(5.0, float(v)) for v in pos])); mesh.set_editor_property("negative_bounds_extension", unreal.Vector(*[max(5.0, float(v)) for v in neg]))
        mesh.modify(); save(MESHES + "/" + name); r = dict(tris=mesh.get_num_triangles(0), uv=sms.get_num_uv_channels(mesh, 0), collisions=sms.get_simple_collision_count(mesh), materials=[str(s.get_editor_property("material_interface").get_name()) for s in mesh.get_editor_property("static_materials")])
        report[name] = r; log(name, r)
        if r["uv"] != want["uv"] or r["tris"] != want["tris"] or r["collisions"]: error("mesh", name, r, "wanted", want["tris"], want["uv"])
    if not wish: json.dump(report, open(SAVED + "mesh_report.json", "w"), indent=1)


def build_sounds():
    for name, (inner, falloff) in ATT.items():
        a = B.get_or_make(name, SOUNDS, unreal.SoundAttenuation, unreal.SoundAttenuationFactory()); s = a.get_editor_property("attenuation")
        for k, v in (("attenuate", True), ("spatialize", True), ("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND), ("attenuation_shape", unreal.AttenuationShape.SPHERE), ("attenuation_shape_extents", unreal.Vector(inner, 0, 0)), ("falloff_distance", falloff),
                     ("d_b_attenuation_at_max", -34.0), ("falloff_mode", unreal.NaturalSoundFalloffMode.SILENT), ("attenuate_with_lpf", True), ("lpf_radius_min", inner), ("lpf_radius_max", inner + falloff), ("lpf_frequency_at_min", 20000.0), ("lpf_frequency_at_max", 3500.0),
                     ("enable_listener_focus", False), ("enable_occlusion", False), ("enable_reverb_send", False)): s.set_editor_property(k, v)
        a.set_editor_property("attenuation", s); save(SOUNDS + "/" + name)
    limits = {"SC_ParisLiving2": VOICES, "SC_ParisLiving2_Flock": 2}
    limits.update({"SC_ParisLiving2_" + k: v[7] for k, v in KINDS.items()}); limits.update({"SC_ParisLiving2_" + k: v[3] for k, v in SPOT_KINDS.items()})
    for name, count in limits.items():
        c = B.get_or_make(name, SOUNDS, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory()); s = c.get_editor_property("concurrency"); s.set_editor_property("max_count", count); s.set_editor_property("voice_steal_release_time", 0.25)
        s.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST); c.set_editor_property("concurrency", s); save(SOUNDS + "/" + name)
    for f in sorted(os.listdir(SAVED + "audio")):
        if not f.endswith(".wav") or f[len("S_ParisLiving2_"):-4] in ("QuarantineScreen", "AdColumn", "ZincSheet"): continue      # three kinds were dropped
        disk = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/" + SOUNDS.split("/Game/RTS_Survival/")[1] + "/" + f[:-4] + ".uasset"
        if os.path.exists(disk) and os.path.getmtime(disk) > os.path.getmtime(SAVED + "audio/" + f):          # up to date; a stuck editor may hold the file
            held = None                                               # tested before loading: once loaded, this process holds the file itself
            try: open(disk, "r+b").close()
            except OSError as why: held = why
            w = unreal.load_asset(SOUNDS + "/" + f[:-4])
            if abs(w.get_editor_property("duration") - motion.LOOP) < 0.001 and w.get_editor_property("looping"):
                if w.get_editor_property("virtualization_mode") == unreal.VirtualizationMode.DISABLED: log("sound is up to date", f); continue
                if held: log("NOTE", f, "is held by another process, its old setting stays:", held); continue
                w.set_editor_property("virtualization_mode", unreal.VirtualizationMode.DISABLED); save(SOUNDS + "/" + f[:-4]); log("sound setting", f); continue
        w = B.import_file(SAVED + "audio/" + f, SOUNDS, f[:-4])
        for k, v in (("looping", True), ("sound_class_object", unreal.load_asset(B.CLASS_AMBIENCE)), ("virtualization_mode", unreal.VirtualizationMode.DISABLED)): w.set_editor_property(k, v)
        save(SOUNDS + "/" + f[:-4])
        if abs(w.get_editor_property("duration") - motion.LOOP) > 0.001: error("length", f, w.get_editor_property("duration"))


def make_bp(name, parent, folder=HOME):
    path = folder + "/" + name
    if ASSETS.does_asset_exist(path): ASSETS.delete_asset(path)
    f = unreal.BlueprintFactory(); f.set_editor_property("parent_class", parent); B.TOOLS.create_asset(name, folder, unreal.Blueprint, f)
    return path


def templates(path):
    """The component templates of THIS Blueprint. B.templates (get_object) gives the parent's own object for an inherited component: everything set on it lands in the parent."""
    sds, lib, bp, out = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary, unreal.load_asset(path), {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = sds.k2_find_subobject_data_from_handle(h); o = lib.get_object_for_blueprint(data, bp)
        if o is not None: out[str(lib.get_variable_name(data))] = o
    return out


def generated(path): return unreal.load_object(None, path + "." + path.rsplit("/", 1)[1] + "_C")


def sound_logic(path, loop):
    """The loop plays from the place in time where the mesh is. No restart and no waiting voices: twice a second the thing asks whether the ear is in range
    (a timer, no tick). In range and silent: start in step. Out of range: stop. If the voices are full, the engine refuses the new sound when it is the farthest
    one, or takes the voice of the farthest one; nothing is ever stopped only to start again, so no chain can begin (that was the fault of the first version)."""
    d("blueprint", "synthesize_graph", blueprint=path, function="PlayInStep", body=[
        {"op": "call", "func": "GameplayStatics.GetTimeSeconds", "as": "Now"}, {"op": "call", "func": "FadeIn", "target": "$Sound", "args": {"FadeInDuration": "0.35", "FadeVolumeLevel": "1.0", "StartTime": "=fmod($Now + $PhaseSeconds, %.1f)" % loop}}])
    d("blueprint", "synthesize_graph", blueprint=path, function="ListenCheck", body=[
        {"op": "call", "func": "K2_GetComponentLocation", "target": "$Sound", "as": "Here"}, {"op": "call", "func": "GameplayStatics.AreAnyListenersWithinRange", "args": {"Location": "$Here", "MaximumRange": "$HearRange"}, "as": "Near"},
        {"op": "call", "func": "IsPlaying", "target": "$Sound", "as": "Playing"},
        {"op": "branch", "condition": "=$Near && !$Playing", "then": [{"op": "call", "func": "PlayInStep"}], "else": [{"op": "branch", "condition": "=!$Near && $Playing", "then": [{"op": "call", "func": "Stop", "target": "$Sound"}]}]}])


# the first look comes at a random moment, so that not all things look in the same frame
LISTEN = {"op": "call", "func": "KismetSystemLibrary.K2_SetTimer", "args": {"FunctionName": "ListenCheck", "Time": "0.5", "bLooping": "true", "InitialStartDelay": "0.0", "InitialStartDelayVariance": "0.45"}}


def variables(path):
    for name, kind, value, tip in (("PhaseSeconds", "float", "-1.0", "Offset of motion and sound in the 24 s loop. Below 0: random at BeginPlay"), ("SoundVolume", "float", "0.6", "Volume of the loop; 0 = silent copy"), ("HearRange", "float", "3500.0", "Distance in cm from the ground ear at which the loop is silent; beyond it the loop is stopped")):
        d("blueprint", "add_variable", blueprint_path=path, variable_name=name, variable_type=kind, default_value=value, instance_editable=True, category="Paris living", tooltip=tip)


def build_blueprints():
    for k in ("QuarantineScreen", "AdColumn", "ZincSheet"):             # dropped after the pictures of round 2; own assets
        for path in (HOME + "/BP_PAR_LIV2_" + k, MESHES + "/SM_PAR_LIV2_" + k, SOUNDS + "/S_ParisLiving2_" + k, SOUNDS + "/SC_ParisLiving2_" + k):
            if ASSETS.does_asset_exist(path): ASSETS.delete_asset(path)
    base = make_bp("BP_PAR_LIV2_Base", unreal.Actor)
    for cls, part, parent in (("SceneComponent", "Root", None), ("StaticMeshComponent", "Mesh", "Root"), ("AudioComponent", "Sound", "Root")):
        d("component", "add_component", blueprint_path=base, component_class=cls, component_name=part, **({"attach_to": parent} if parent else {}))
    variables(base); sound_logic(base, 24.0)
    start = [{"op": "branch", "condition": "=$PhaseSeconds < 0.0", "then": [{"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "24.0"}, "as": "R"}, {"op": "set_var", "var": "PhaseSeconds", "value": "$R"}]},
             {"op": "call", "func": "SetCustomPrimitiveDataFloat", "target": "$Mesh", "args": {"DataIndex": str(motion.PHASE_SLOT), "Value": "$PhaseSeconds"}},
             {"op": "call", "func": "SetVolumeMultiplier", "target": "$Sound", "args": {"NewVolumeMultiplier": "$SoundVolume"}}, {"op": "branch", "condition": "=$SoundVolume > 0.0", "then": [LISTEN]}]
    d("blueprint", "synthesize_graph", blueprint=base, function="EventGraph", body=[{"op": "event", "name": "ReceiveBeginPlay", "body": start}])
    t = templates(base); t["Sound"].set_editor_property("auto_activate", False); t["Mesh"].set_editor_property("mobility", unreal.ComponentMobility.MOVABLE); B.quiet(t["Mesh"], False)
    log("base", json.dumps(d("asset_management", "compile_blueprint", blueprint_path=base))[:200]); save(base); parent = generated(base)
    fill_blueprints(True)


def fill_blueprints(new=False):
    """Mesh, sound and limits of each kind. new=False: into the Blueprints that are already there (step \"fill\")."""
    rows = {k: (MESHES + "/SM_PAR_LIV2_" + k, SOUNDS + "/S_ParisLiving2_" + v[1], v[2], v[3], v[4], v[5], v[6]) for k, v in KINDS.items()}
    rows.update({k: (None, v[0], v[1], v[2], 0, False, 0) for k, v in SPOT_KINDS.items()})
    base = HOME + "/BP_PAR_LIV2_Base"; parent = generated(base)
    for kind, (mesh, snd, att, volume, height, shadow, far) in rows.items():
        path = HOME + "/BP_PAR_LIV2_" + kind; path = make_bp("BP_PAR_LIV2_" + kind, parent) if new or not ASSETS.does_asset_exist(path) else path; t = templates(path); m, a = t["Mesh"], t["Sound"]
        if mesh:
            m.set_editor_property("static_mesh", unreal.load_asset(mesh)); B.quiet(m, shadow); m.set_editor_property("ld_max_draw_distance", float(far)); m.set_editor_property("receives_decals", False)
            m.set_editor_property("shadow_cache_invalidation_behavior", unreal.ShadowCacheInvalidationBehavior.ALWAYS if kind in ("WallBanner", "Curtain", "ZincSheet", "Parachute", "BigTarp", "LiftCage") else unreal.ShadowCacheInvalidationBehavior.RIGID)
        w = unreal.load_asset(snd)
        if w is None: error("no sound", kind, snd)
        for k, v in (("sound", w), ("attenuation_settings", unreal.load_asset(SOUNDS + "/" + att)), ("concurrency_set", [unreal.load_asset(SOUNDS + "/SC_ParisLiving2"), unreal.load_asset(SOUNDS + "/SC_ParisLiving2_" + kind)]), ("volume_multiplier", volume), ("relative_location", unreal.Vector(0, 0, height)), ("auto_activate", False)): a.set_editor_property(k, v)
        unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path)); cdo = unreal.get_default_object(generated(path)); cdo.set_editor_property("SoundVolume", volume); cdo.set_editor_property("HearRange", sum(ATT[att])); save(path)
        back = templates(path); got = (str(back["Mesh"].get_editor_property("static_mesh").get_name()) if mesh else None, str(back["Sound"].get_editor_property("sound").get_name()), round(cdo.get_editor_property("SoundVolume"), 2))
        base_mesh = templates(base)["Mesh"].get_editor_property("static_mesh")
        if base_mesh is not None or got[0] != (("SM_PAR_LIV2_" + kind) if mesh else None): error("mesh landed in the wrong Blueprint", kind, got, base_mesh)
        log("BP", kind, got)


# flock: bird, material, count, scale, speed cm/s, sound, volume
FLOCKS = {"Pigeons": ("Dove", "MI_PAR_LIV2_PigeonFlight", 22, (1.5, 1.9), 820.0, "FlockWings", 0.60), "River": ("Dove", "MI_PAR_LIV2_RiverFlight", 18, (1.35, 1.65), 1500.0, "RiverFlock", 0.65), "Stork": ("Paris", "MI_PAR_LIV2_StorkParis", 2, (0.95, 1.05), 620.0, None, 0.0)}


def bird_master(old):
    """Own copy of a shared bird material that also tells the renderer how far the bird flew since the last frame. ABirdFlock moves its birds without that
    information, so the cheap anti-aliasing of the lowest settings dissolved them. The mesh looks along +X and flies there."""
    path = MATERIALS + "/M_PAR_LIV2_" + old.get_name()[2:]
    if not isinstance(old, unreal.Material): error("the bird's parent is not a master", old.get_name())
    if path in DONE: return unreal.load_asset(path)
    if ASSETS.does_asset_exist(path): ASSETS.delete_asset(path)
    m = ASSETS.duplicate_asset(old.get_path_name().split(".")[0], path); LIB = unreal.NomadicDeployEditorLibrary; motion_node, out = LIB.get_world_position_offset_input(m)      # the engine hides this pin from Python
    if motion_node is None: error("no motion in", old.get_name()); return m
    ahead = node(m, "Constant3Vector", -900, 1500, constant=unreal.LinearColor(1, 0, 0, 0)); way = node(m, "Transform", -700, 1500, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD); link(ahead, "", way, "")
    speed = node(m, "ScalarParameter", -700, 1650, parameter_name="FlightSpeed", default_value=820.0); back = node(m, "Custom", -450, 1500, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="FlownSinceLastFrame",
        code="return Now - normalize(Way) * Speed * clamp(View.GameTime - View.PrevFrameGameTime, 0.0, 0.1);", inputs=[custom_input(n) for n in ("Now", "Way", "Speed")])
    link(motion_node, out, back, "Now"); link(way, "", back, "Way"); link(speed, "", back, "Speed")
    switch = MEL.create_material_expression(m, unreal.load_class(None, "/Script/Engine.MaterialExpressionPreviousFrameSwitch"), -150, 1400); link(motion_node, out, switch, "Current Frame"); link(back, "", switch, "Previous Frame")
    if not LIB.connect_world_position_offset(switch, ""): error("motion not connected", path)
    # At the lowest settings the picture is drawn at half size and built up over several frames; old ground then covers a small fast bird. This flag makes the
    # upscaler trust the new frame at the bird. Without it the speed alone did not help (test of 25-12-2026: Saved/Paris/living2/shots/bt0.png, bt1.png).
    m.set_editor_property("has_pixel_animation", True)
    LIB.refresh_material(m); save(path); DONE.add(path); log("bird master", path, "pixel animation", m.get_editor_property("has_pixel_animation"), "motion from", LIB.describe_world_position_offset(m), "instanced", m.get_editor_property("used_with_instanced_static_meshes")); return m


DONE = set()


def custom_input(name):
    c = unreal.CustomInput(); c.set_editor_property("input_name", name); return c


# material: bird, tint (None = the bird's own colour), speed. The first three belong to the resting pigeons and the stork nest. The *Flight ones are for the flocks:
# colour as in the shared material, only the speed and "Has Pixel Animation" are added (decision of 25-12-2026).
BIRD_LOOKS = {"MI_PAR_LIV2_Pigeon": ("Dove", (0.88, 0.90, 0.95, 1), 820.0), "MI_PAR_LIV2_Swift": ("Dove", (0.98, 0.98, 0.98, 1), 1500.0), "MI_PAR_LIV2_Stork": ("WhiteStork", None, 620.0),
              "MI_PAR_LIV2_PigeonFlight": ("Dove", None, 820.0), "MI_PAR_LIV2_RiverFlight": ("Dove", None, 1500.0), "MI_PAR_LIV2_StorkFlight": ("WhiteStork", None, 620.0)}


def bird_look(name, master):
    bird, tint, speed = BIRD_LOOKS[name]; source = BIRDS + "%s/MI_%s_VAT" % (bird, bird); path = MATERIALS + "/" + name
    if ASSETS.does_asset_exist(path): ASSETS.delete_asset(path)
    mi = ASSETS.duplicate_asset(source, path); MEL.set_material_instance_parent(mi, master); MEL.set_material_instance_scalar_parameter_value(mi, "FlightSpeed", speed)
    if tint: MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint))
    MEL.update_material_instance(mi); save(path); log("bird material", name, mi.get_editor_property("parent").get_name(), [str(t.get_editor_property("parameter_info").get_editor_property("name")) for t in mi.get_editor_property("texture_parameter_values")], MEL.get_material_instance_scalar_parameter_value(mi, "FlightSpeed")); return mi


def on_disk(path, word):
    """Is the word in the saved file? Setting the material on the class default object looked right in the editor and was never saved (found 25-12-2026)."""
    with open(path.replace("/Game/", B.ROOT + "Content/") + ".uasset", "rb") as f: return word.encode() in f.read()


def dress(path, mat, snd):
    """Gives a flock its own material and proves it from the saved file. The mesh must stand on the component too: ABirdFlock sets it only when the game starts, and the engine
    throws the materials of a component without a mesh away (that was the fault of the first version)."""
    mesh = unreal.get_default_object(generated(path)).get_editor_property("BirdMesh"); inst = templates(path)["BirdInstances"]; unreal.load_asset(path).modify(); inst.modify()
    inst.set_editor_property("static_mesh", mesh); inst.set_editor_property("override_materials", [unreal.load_asset(MATERIALS + "/" + mat)]); save(path)
    log("dress", path, mesh.get_name(), [m.get_name() for m in inst.get_editor_property("override_materials") if m], "in the file:", on_disk(path, mat))
    if not on_disk(path, mat): error("the flock's material is not in the saved file", path, mat)


FLOCK_START = [{"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "24.0"}, "as": "R"}, {"op": "set_var", "var": "PhaseSeconds", "value": "$R"},
               {"op": "call", "func": "SetVolumeMultiplier", "target": "$Sound", "args": {"NewVolumeMultiplier": "$SoundVolume"}}, {"op": "call", "func": "FollowBird"}, {"op": "timer", "function": "FollowBird", "time": "0.15", "looping": True}, LISTEN]


def build_birds():
    for name, (bird, _, _) in BIRD_LOOKS.items(): bird_look(name, bird_master(unreal.load_asset(BIRDS + "%s/MI_%s_VAT" % (bird, bird)).get_editor_property("parent")))
    flock = unreal.load_class(None, "/Script/RTS_Survival.BirdFlock")
    for kind, (bird, mat, count, scale, speed, snd, volume) in FLOCKS.items():
        path = make_bp("BP_PAR_LIV2_Flock" + kind, flock)
        if snd:
            d("component", "add_component", blueprint_path=path, component_class="AudioComponent", component_name="Sound"); variables(path); sound_logic(path, 24.0)
            # The sound sits on the first bird. A timer moves it seven times a second; no tick of our own.
            d("blueprint", "synthesize_graph", blueprint=path, function="FollowBird", body=[{"op": "call", "func": "GetInstanceTransform", "target": "$BirdInstances", "args": {"InstanceIndex": "0", "bWorldSpace": "true"}, "as": "Bird"},
                {"op": "call", "func": "KismetMathLibrary.TransformLocation", "args": {"T": "$Bird.OutInstanceTransform", "Location": "0,0,0"}, "as": "Place"}, {"op": "call", "func": "K2_SetWorldLocation", "target": "$Sound", "args": {"NewLocation": "$Place", "bSweep": "false", "bTeleport": "true"}}])
            d("blueprint", "synthesize_graph", blueprint=path, function="EventGraph", body=[{"op": "event", "name": "ReceiveBeginPlay", "body": FLOCK_START}])
            a = templates(path)["Sound"]
            for k, v in (("sound", unreal.load_asset(SOUNDS + "/S_ParisLiving2_" + snd)), ("auto_activate", False), ("attenuation_settings", unreal.load_asset(SOUNDS + "/Att_ParisLiving2")), ("concurrency_set", [unreal.load_asset(SOUNDS + "/SC_ParisLiving2"), unreal.load_asset(SOUNDS + "/SC_ParisLiving2_Flock")]), ("volume_multiplier", volume)): a.set_editor_property(k, v)
        r = d("asset_management", "compile_blueprint", blueprint_path=path); cdo = unreal.get_default_object(generated(path)); cdo.set_editor_property("BirdMesh", unreal.load_asset(MESHES + "/" + STORK[0] if bird == "Paris" else BIRDS + "%s/SM_%s_VAT" % (bird, bird)))      # Paris: the own stork, step "stork" first
        s = cdo.get_editor_property("FlightSettings")
        for k, v in (("bird_count", count), ("min_scale", scale[0]), ("max_scale", scale[1]), ("speed", speed), ("flight_height", 1600.0), ("height_spread", 220.0), ("height_drift_amplitude", 160.0), ("formation_width", 650.0 if kind != "Stork" else 900.0), ("formation_length", 0.30), ("speed_variation", 0.02), ("follow_terrain", False)):
            try: s.set_editor_property(k, v)
            except Exception as e: error("flight", kind, k, e)      # noqa: BLE001
        cdo.set_editor_property("FlightSettings", s)
        if snd: cdo.set_editor_property("SoundVolume", volume); cdo.set_editor_property("HearRange", sum(ATT["Att_ParisLiving2"]))
        save(path); log("flock", kind, json.dumps(r)[:160], cdo.get_editor_property("BirdMesh").get_name(), cdo.get_editor_property("FlightSettings").get_editor_property("bird_count"))
        dress(path, mat, snd)


STORK = ("SM_PAR_LIV2_StorkFlight", "MI_PAR_LIV2_StorkParis")


def build_stork():
    """Own stork (generate_paris_stork.py): mesh, wing-beat textures, material. Does not touch the flock Blueprint."""
    info = json.load(open(FBX + "../stork_info.json"))
    for part, ext, comp in (("Offset", "exr", unreal.TextureCompressionSettings.TC_HDR), ("Normal", "png", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)):
        name = "T_PAR_LIV2_StorkFlight_" + part; t = B.import_file(SAVED + "vat/StorkFlight_%s.%s" % (part, ext), VAT, name)
        for k, v in (("srgb", False), ("compression_settings", comp), ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS), ("never_stream", True), ("filter", unreal.TextureFilter.TF_NEAREST),
                     ("lod_group", unreal.TextureGroup.TEXTUREGROUP_16_BIT_DATA if part == "Offset" else unreal.TextureGroup.TEXTUREGROUP_8_BIT_DATA), ("power_of_two_mode", unreal.TexturePowerOfTwoSetting.NONE)): t.set_editor_property(k, v)
        save(VAT + "/" + name); size = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]
        if size != info["vat"]: error("vat size", name, size, "wanted", info["vat"])
    mi = MATERIALS + "/" + STORK[1]
    if ASSETS.does_asset_exist(mi): ASSETS.delete_asset(mi)
    m = ASSETS.duplicate_asset(MATERIALS + "/MI_PAR_LIV2_StorkFlight", mi)
    for k, v in (("ClipNumFrames", float(info["vat"][1])), ("ClipFramesPerSecond", 30.0), ("ClipStartRow", 0.0)): MEL.set_material_instance_scalar_parameter_value(m, k, v)
    for k, part in (("VATOffsetTexture", "Offset"), ("VATNormalTexture", "Normal")): MEL.set_material_instance_texture_parameter_value(m, k, unreal.load_asset(VAT + "/T_PAR_LIV2_StorkFlight_" + part))
    MEL.update_material_instance(m); save(mi)
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)): ui.set_editor_property(k, v)
    data = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("remove_degenerates", False), ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)): data.set_editor_property(k, v)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try: B.import_file(FBX + STORK[0] + ".FBX", MESHES, STORK[0], ui)
    finally: unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem); mesh = unreal.load_asset(MESHES + "/" + STORK[0]); mesh.set_material(0, unreal.load_asset(mi)); settings = sms.get_lod_build_settings(mesh, 0)
    for k, v in (("use_full_precision_u_vs", True), ("generate_lightmap_u_vs", False), ("recompute_normals", False), ("remove_degenerates", False)): settings.set_editor_property(k, v)
    sms.set_lod_build_settings(mesh, 0, settings); nanite = mesh.get_editor_property("nanite_settings"); nanite.set_editor_property("enabled", False); mesh.set_editor_property("nanite_settings", nanite); sms.remove_collisions(mesh)
    lo, hi, a, b = info["bounds_cm"][:3], info["bounds_cm"][3:], info["sweep_cm"][:3], info["sweep_cm"][3:]
    mesh.set_editor_property("positive_bounds_extension", unreal.Vector(b[0] - hi[0] + 5, 5, b[2] - hi[2] + 5)); mesh.set_editor_property("negative_bounds_extension", unreal.Vector(lo[0] - a[0] + 5, 5, lo[2] - a[2] + 5)); mesh.modify(); save(MESHES + "/" + STORK[0])
    box = mesh.get_bounding_box(); log("stork", mesh.get_num_triangles(0), "tris, uv", sms.get_num_uv_channels(mesh, 0), "colours", sms.has_vertex_colors(mesh), "box", box.min.to_tuple(), box.max.to_tuple(), "frames", MEL.get_material_instance_scalar_parameter_value(m, "ClipNumFrames"))
    if mesh.get_num_triangles(0) != info["tris"] or sms.get_num_uv_channels(mesh, 0) != 2 or not sms.has_vertex_colors(mesh): error("stork mesh", mesh.get_num_triangles(0), "wanted", info["tris"])


STEPS = {"textures": build_textures, "materials": build_materials, "meshes": build_meshes, "sounds": build_sounds, "blueprints": build_blueprints, "fill": fill_blueprints, "birds": build_birds, "stork": build_stork}


def main():
    for f in (HOME, MESHES, MATERIALS, SOUNDS, VAT): ASSETS.make_directory(f)
    for step, make in STEPS.items():
        if step in ONLY:
            try: make()
            except Exception:       # noqa: BLE001
                error(step, traceback.format_exc()); break
    for e in B.REPORT["errors"]: log("ERROR", e[:1500])
    log("DONE errors:", len(B.REPORT["errors"]))


if __name__ == "__main__" or not os.environ.get("LIV2_IMPORT"):
    main()
