"""Textures, sounds, materials and meshes of the Living Heart (headless, can be run again): bash ue.sh ue_heart_assets.py
PDH_ONLY=textures,sounds,materials,meshes takes some of them. Report: Saved/PurpleFaction/base/heart/ue_heart_assets.log"""
import json, os, traceback
import unreal
R = "D:/UE5Projects/RTS_Survival/"
exec(compile(open(R + "Source/Tools/PurpleDeathGrowth/build_assets.py").read().split("\ndef common(g):")[0], "build_assets.py", "exec"))
SRC, HERE = R + "Saved/PurpleFaction/base/heart/", R + "Source/Tools/PurpleDeathBase/heart/"                # after the helper, which has a SRC of its own
GROWTH, HOME = HOME, "/Game/RTS_Survival/Buildings/PurpleDeath/Heart"                # Graph writes in HOME
ONLY = [s for s in os.environ.get("PDH_ONLY", "textures,sounds,materials,meshes").split(",") if s]
INFO = json.load(open(SRC + "manifest.json"))
CT, ST = E.TextureCompressionSettings, E.MaterialSamplerType
log = lambda *a: E.log("PDHEART " + " ".join(str(x) for x in a))
load = lambda p: E.load_asset(p)


def bad(ok, what):
    if not ok: out["errors"].append(what)
    return ok


def take(file, folder, name, options=None):
    task = E.AssetImportTask()
    for k, v in dict(filename=file, destination_path=HOME + folder, destination_name=name, automated=True, replace_existing=True, save=False, options=options).items():
        task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task]); a = load(HOME + folder + "/" + name); bad(a, "import " + name); return a


def textures():
    for n in ("LivingHeart", "HeartEgg"):
        for k, srgb, c in (("D", True, CT.TC_DEFAULT), ("N", False, CT.TC_NORMALMAP), ("M", False, CT.TC_MASKS)):
            t = take(SRC + "tex/T_PD_%s_%s.png" % (n, k), "/Textures", "T_PD_%s_%s" % (n, k))
            t.set_editor_property("srgb", srgb); t.set_editor_property("compression_settings", c); t.set_editor_property("flip_green_channel", False)
            save(HOME + "/Textures/T_PD_%s_%s" % (n, k))


def sounds():
    cls = load("/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"); bad(cls, "sound class")
    for n in ("Fore", "Main", "Open", "LastSqueeze", "Sink"):
        w = take(SRC + "sounds/S_PD_Heart_%s.wav" % n, "/Sounds", "S_PD_Heart_" + n); w.set_editor_property("sound_class_object", cls); save(HOME + "/Sounds/S_PD_Heart_" + n)
    name = "SC_PD_LivingHeart"; path = HOME + "/Sounds/" + name                      # a dub may ring on under the next lub
    a = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Sounds", E.SoundConcurrency, E.SoundConcurrencyFactory())
    s = a.get_editor_property("concurrency"); s.set_editor_property("max_count", 6); s.set_editor_property("resolution_rule", E.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST); a.set_editor_property("concurrency", s); save(path)


# ------------------------------------------------------------------------------------------------ materials
BEAT = open(HERE + "heart_beat.hlsl").read()


def scalar(g, name, value): return g.node(E.MaterialExpressionScalarParameter, -900, parameter_name=name, default_value=value)


def beat(g):
    """Moves the vertices; gives blood and wither to the pixels."""
    uv = [(("U%d" % i), g.node(E.MaterialExpressionTextureCoordinate, -1600, coordinate_index=i), "") for i in range(1, 8)]
    colour, sink = g.node(E.MaterialExpressionVertexColor, -1600), scalar(g, "SinkCm", 0.0)
    rgb = g.custom("return C;", F3, [("C", colour, "")], -1450, text="Blood weights"); made = []
    for name, slot in (("Pose", 20), ("LastPose", 24)):
        p = g.node(E.MaterialExpressionVectorParameter, -1600, parameter_name=name, default_value=E.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=slot)
        full = g.node(E.MaterialExpressionAppendVector, -1450); g.wire(p, "", full, "A"); g.wire(p, "A", full, "B")
        c = g.custom(BEAT, F3, uv + [("Colour", rgb, ""), ("Pose", full, ""), ("SinkCm", sink, "")], -1200, [("Blood", F1)], "Heart beat, " + name)
        world_ = g.node(E.MaterialExpressionTransform, -1000, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        g.wire(c, "return", world_, ""); made.append((c, world_, p))
    switch = g.node(E.MaterialExpressionPreviousFrameSwitch, -800); g.wire(made[0][1], "", switch, "Current Frame"); g.wire(made[1][1], "", switch, "Previous Frame")
    if not E.NomadicDeployEditorLibrary.connect_world_position_offset(switch, ""): out["errors"].append(g.path + ": offset")
    blood = g.node(E.MaterialExpressionVertexInterpolator, -800); g.wire(made[0][0], "Blood", blood, "")
    return blood, made[0][2]


def sample(g, name, texture_, kind, uv=None, x=-900):
    n = g.node(E.MaterialExpressionTextureSampleParameter2D, x, parameter_name=name, texture=texture_, sampler_type=kind)
    if uv: g.wire(uv, "", n, "UVs")
    return n


def end(g, code, inputs):
    s = g.custom(code, F3, inputs, -400, [("Rough", F1), ("Spec", F1), ("Glow", F3), ("Metal", F1)], "Skin")
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Rough", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR), ("Metal", MP.MP_METALLIC)): g.prop(s, pin, p)
    return s


FLESH = """
float Vessel = M.g, Horn = M.b, Wither = saturate(max(Dead, Pose.a));
float3 Skin = lerp(D * Lift, BloodColour, saturate(Blood) * BloodMost * (1 - Horn));
float3 Ash = lerp(float3(0.036, 0.030, 0.031), float3(0.075, 0.062, 0.058), Vessel) + Horn * D * 0.5;
Rough = lerp(lerp(RoughWet, RoughHorn, Horn), 0.93, Wither);
Spec = lerp(0.45, 0.08, Wither); Metal = 0;
// Blood gives the thick vessels a little light of its own; GlowStrength 0 takes it away.
Glow = (BloodColour * Blood * (0.35 + Vessel) + Skin * ShadeLift) * GlowStrength * (1 - Wither) * (1 - Horn);
return lerp(Skin, Ash, Wither) * lerp(0.55, 1, M.r);
"""


def flesh():
    g = Graph("M_PD_LivingHeart", dict(blend_mode=E.BlendMode.BLEND_OPAQUE)); blood, pose = beat(g)
    d, n, m = (sample(g, k, load(HOME + "/Textures/T_PD_LivingHeart_" + k), t) for k, t in (("D", ST.SAMPLERTYPE_COLOR), ("N", ST.SAMPLERTYPE_NORMAL), ("M", ST.SAMPLERTYPE_MASKS)))
    red = g.node(E.MaterialExpressionVectorParameter, -900, parameter_name="BloodColour", default_value=E.LinearColor(0.085, 0.0045, 0.010, 1))
    numbers = [(k, scalar(g, k, v), "") for k, v in (("BloodMost", 0.72), ("Lift", 1.0), ("RoughWet", 0.34), ("RoughHorn", 0.5), ("GlowStrength", 0.5), ("ShadeLift", 0.3), ("Dead", 0.0))]
    end(g, FLESH, [("D", d, "RGB"), ("M", m, "RGB"), ("Blood", blood, ""), ("Pose", full_pose(g, pose), ""), ("BloodColour", red, "")] + numbers)
    g.prop(n, "RGB", MP.MP_NORMAL); g.prop(m, "R", MP.MP_AMBIENT_OCCLUSION); g.finish()


def full_pose(g, pose):
    a = g.node(E.MaterialExpressionAppendVector, -900); g.wire(pose, "", a, "A"); g.wire(pose, "A", a, "B"); return a


GROUND = """
float Vessel = Pk.y, Fold = Pk.w, Wither = saturate(max(Dead, Pose.a));
float3 Alive = lerp(float3(0.017, 0.0075, 0.021), float3(0.040, 0.010, 0.036), Vessel * 0.8) * lerp(0.45, 1.35, Fold) * Lift;
Alive = lerp(Alive, BloodColour, saturate(Blood) * BloodMost * lerp(0.45, 1, Vessel));
float3 Ash = lerp(float3(0.036, 0.030, 0.031), float3(0.060, 0.050, 0.048), Pk.x) * lerp(0.5, 1.2, Fold);
Rough = lerp(lerp(0.75, 0.55, Pk.z), 0.93, Wither); Spec = lerp(0.12, 0.08, Wither); Metal = 0;
Glow = (BloodColour * Blood * Vessel + Alive * ShadeLift) * GlowStrength * (1 - Wither);
return lerp(Alive, Ash, Wither);
"""


def ground():
    g = Graph("M_PD_HeartGround", dict(blend_mode=E.BlendMode.BLEND_OPAQUE)); blood, pose = beat(g)
    pk = sample(g, "Pack", load(GROWTH + "/Textures/T_PD_Cover_Pack"), ST.SAMPLERTYPE_MASKS); n = sample(g, "N", load(GROWTH + "/Textures/T_PD_Cover_N"), ST.SAMPLERTYPE_NORMAL)
    red = g.node(E.MaterialExpressionVectorParameter, -900, parameter_name="BloodColour", default_value=E.LinearColor(0.042, 0.004, 0.009, 1))
    numbers = [(k, scalar(g, k, v), "") for k, v in (("BloodMost", 0.8), ("Lift", 1.8), ("GlowStrength", 0.5), ("ShadeLift", 0.3), ("Dead", 0.0))]
    end(g, GROUND, [("Pk", pk, "RGBA"), ("Blood", blood, ""), ("Pose", full_pose(g, pose), ""), ("BloodColour", red, "")] + numbers); g.prop(n, "RGB", MP.MP_NORMAL); g.finish()


LOAD = """
float3 Ore = float3(0.55, 0.20, 0.018), Steel = float3(0.16, 0.15, 0.14);
Rough = lerp(0.42, 0.22, C.r); Spec = 0.5; Metal = 1 - C.r;
Glow = Ore * C.r * OreGlow;
return lerp(Steel, Ore, C.r);
"""


def ore():
    g = Graph("M_PD_HeartLoad", dict(blend_mode=E.BlendMode.BLEND_OPAQUE)); beat(g)
    end(g, LOAD, [("C", g.node(E.MaterialExpressionVertexColor, -900), ""), ("OreGlow", scalar(g, "OreGlow", 0.35), "")]); g.finish()


def instance(name, parent, scalars, tex=None):
    path = HOME + "/Materials/" + name
    m = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Materials", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(m, load(HOME + "/Materials/" + parent))
    for k, v in scalars.items(): bad(MEL.set_material_instance_scalar_parameter_value(m, k, v) or abs(MEL.get_material_instance_scalar_parameter_value(m, k) - v) < 1e-4, name + "." + k)
    for k in "DNM" if tex else "": MEL.set_material_instance_texture_parameter_value(m, k, load(HOME + "/Textures/T_PD_%s_%s" % (tex, k)))
    MEL.update_material_instance(m); save(path)


def materials():
    flesh(); ground(); ore()
    instance("MI_PD_LivingHeart", "M_PD_LivingHeart", {})
    instance("MI_PD_LivingHeart_Husk", "M_PD_LivingHeart", dict(Dead=1.0))
    instance("MI_PD_HeartEgg", "M_PD_LivingHeart", dict(SinkCm=260.0, RoughWet=0.26), "HeartEgg")
    instance("MI_PD_HeartGround", "M_PD_HeartGround", dict(SinkCm=0.0))
    instance("MI_PD_HeartGround_Husk", "M_PD_HeartGround", dict(Dead=1.0))
    instance("MI_PD_HeartLoad", "M_PD_HeartLoad", dict(SinkCm=130.0))


# ------------------------------------------------------------------------------------------------ meshes
SM = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)
#        name                      levels, material, room above and below (cm), screen sizes, collision
MESHES = [("SM_PD_LivingHeart", 4, "MI_PD_LivingHeart", ((90, 90, 90), (90, 90, 30)), (1.0, 0.45, 0.22, 0.10), True),
          ("SM_PD_LivingHeart_Husk", 4, "MI_PD_LivingHeart_Husk", ((0, 0, 0), (0, 0, 0)), (1.0, 0.45, 0.22, 0.10), False),
          ("SM_PD_HeartEgg_A", 2, "MI_PD_HeartEgg", ((200, 200, 120), (200, 200, 480)), (1.0, 0.05), False), ("SM_PD_HeartEgg_B", 2, "MI_PD_HeartEgg", ((200, 200, 120), (200, 200, 480)), (1.0, 0.05), False),
          ("SM_PD_HeartEgg_C", 2, "MI_PD_HeartEgg", ((200, 200, 120), (200, 200, 480)), (1.0, 0.05), False), ("SM_PD_HeartLoad", 1, "MI_PD_HeartLoad", ((60, 60, 80), (60, 60, 220)), (1.0,), False),
          ("SM_PD_HeartGround", 2, "MI_PD_HeartGround", ((30, 30, 70), (30, 30, 90)), (1.0, 0.30), False)]


def meshes():
    E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for name, levels, material, (up, down), screens, solid in MESHES:
        o = E.FbxImportUI()
        for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=E.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False).items(): o.set_editor_property(k, v)
        d = o.get_editor_property("static_mesh_import_data")
        for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False, build_nanite=False, import_uniform_scale=100.0, vertex_color_import_option=E.VertexColorImportOption.REPLACE,
                         normal_import_method=E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items(): d.set_editor_property(k, v)
        path = HOME + "/" + name
        if os.environ.get("PDH_FRESH") and A.does_asset_exist(path): A.delete_asset(path)       # importing over a mesh with levels can leave empty ones
        mesh = take(SRC + "fbx/%s.fbx" % name, "", name, o)
        if not mesh: continue
        for k in range(1, levels): bad(SM.import_lod(mesh, k, SRC + "fbx/%s_LOD%d.fbx" % (name, k)) == k, "%s level %d" % (name, k))
        for k in range(levels):
            s = SM.get_lod_build_settings(mesh, k)
            for key, v in dict(use_full_precision_u_vs=True, remove_degenerates=False, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items(): s.set_editor_property(key, v)
            SM.set_lod_build_settings(mesh, k, s)
        slots = mesh.get_editor_property("static_materials")
        mesh.set_editor_property("static_materials", [E.StaticMaterial(load(HOME + "/Materials/" + material), s.get_editor_property("material_slot_name")) for s in slots])
        mesh.set_editor_property("light_map_coordinate_index", 0); mesh.set_editor_property("support_ray_tracing", False)
        mesh.set_editor_property("positive_bounds_extension", E.Vector(*up)); mesh.set_editor_property("negative_bounds_extension", E.Vector(*down))
        body = mesh.get_editor_property("body_setup"); body.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")); bad(hulls == (15 if solid else 0), "%s has %d hulls" % (name, hulls))
        if levels > 1: bad(SM.set_lod_screen_sizes(mesh, screens), name + " screen sizes")
        if name == "SM_PD_LivingHeart":
            for s, at in [("Egg_%d" % (i + 1), p) for i, p in enumerate(INFO["eggs"])] + [("Bowl", INFO["bowl"])]:
                socket = mesh.find_socket(s)
                if not socket: socket = E.new_object(E.StaticMeshSocket, mesh); socket.set_editor_property("socket_name", s); mesh.add_socket(socket)
                socket.set_editor_property("relative_location", E.Vector(*at))
        save(path); verify(mesh, name, levels, hulls)


def verify(mesh, name, levels, hulls):
    b = mesh.get_bounding_box(); tris = [mesh.get_num_triangles(k) for k in range(levels)]; verts = [SM.get_number_verts(mesh, k) for k in range(levels)]
    channels = [SM.get_num_uv_channels(mesh, k) for k in range(levels)]; bad(all(c == 8 for c in channels) and all(tris), "%s channels %s triangles %s" % (name, channels, tris))
    log(name, "tris", tris, "verts", verts, "uv", channels, "hulls", hulls, "slots", len(mesh.static_materials), "box", [round(x) for x in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])
    # The numbers the shader reads must be those that build_heart.py wrote: LivingHeart's sag ends in the husk's shape.
    q = E.GeometryScript_MeshQueries; first = lambda x, c: [v for v in x if isinstance(v, c)]
    for level in range(levels):
        back, r = E.DynamicMesh(), E.GeometryScriptMeshReadLOD(); r.lod_type, r.lod_index = E.GeometryScriptLODType.RENDER_DATA, level
        E.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh, back, E.GeometryScriptCopyMeshFromAssetOptions(), r)
        n = q.get_num_triangle_i_ds(back); far = [[], []]
        for t in range(0, n, max(1, n // 1200)):
            p, u6, u7 = first(q.get_triangle_positions(back, t), E.Vector)[0], first(q.get_triangle_u_vs(back, 6, t), E.Vector2D)[0], first(q.get_triangle_u_vs(back, 7, t), E.Vector2D)[0]
            far[0].append((p.x, p.y, p.z)); far[1].append((p.x + 100 * u6.x, p.y + 100 * u6.y, p.z + 100 * u7.x))
        top = [max(v[2] for v in f) for f in far]; wide = [[round(f_(v[i] for v in f)) for f_ in (min, max) for i in (0, 1)] for f in far]
        log("  level", level, "height alive %d, sunk %d; plan alive %s sunk %s" % (top[0], top[1], wide[0], wide[1]))
        if name == "SM_PD_LivingHeart":                      # blood weights of all three parts, and not some other colours of the file
            got = [c for t in range(0, n, max(1, n // 1200)) for c in first(q.get_triangle_vertex_colors(back, t), E.LinearColor)[:1]]
            most = [round(max(getattr(c, k) for c in got), 2) for k in "rgb"]; log("  level", level, "blood", most); bad(min(most) > 0.8, "blood weights %s" % most)
        if name.startswith("SM_PD_LivingHeart"): bad(abs(top[1] - INFO["sag"][1][2] * 100) < 40, "sunk height %d, wanted %d" % (top[1], INFO["sag"][1][2] * 100))


try:
    for step in ("textures", "sounds", "materials", "meshes"):
        if step in ONLY: globals()[step]()
except Exception:
    out["errors"].append(traceback.format_exc())
for k, v in out.items():
    if k != "saved": log(k, v)
log("saved", len(out["saved"])); log("PDH_DONE errors=%d" % len(out["errors"]))
