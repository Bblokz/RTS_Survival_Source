"""Textures, sounds, materials, meshes and haze of the Cloud Chimney (headless, can be run again): bash ue.sh ue_chimney_assets.py
PDC_ONLY=textures,sounds,materials,meshes,haze takes some of them. Report: Saved/PurpleFaction/base/chimney/ue_chimney_assets.log"""
import json, os, sys, traceback
import unreal
R = "D:/UE5Projects/RTS_Survival/"
exec(compile(open(R + "Source/Tools/PurpleDeathGrowth/build_assets.py").read().split("\ndef common(g):")[0], "build_assets.py", "exec"))
SRC, HERE = R + "Saved/PurpleFaction/base/chimney/", R + "Source/Tools/PurpleDeathBase/chimney/"            # after the helper, which has a SRC of its own
HOME = "/Game/RTS_Survival/Buildings/PurpleDeath/CloudChimney"                       # Graph writes in HOME
ONLY = [s for s in os.environ.get("PDC_ONLY", "textures,sounds,materials,meshes,haze").split(",") if s]
INFO, MESH = json.load(open(SRC + "manifest.json")), json.load(open(SRC + "mesh.json"))
CT, ST = E.TextureCompressionSettings, E.MaterialSamplerType
log = lambda *a: E.log("PDCHIMNEY " + " ".join(str(x) for x in a))
load = lambda p: E.load_asset(p)
GLOW_MAX = 5.6                                                                       # skin.py


def bad(ok, what):
    if not ok: out["errors"].append(what)
    return ok


def take(file, folder, name, options=None):
    task = E.AssetImportTask()
    for k, v in dict(filename=file, destination_path=HOME + folder, destination_name=name, automated=True, replace_existing=True, save=False, options=options).items():
        task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task]); a = load(HOME + folder + "/" + name); bad(a, "import " + name); return a


def textures():
    for k, srgb, c in (("D", True, CT.TC_DEFAULT), ("N", False, CT.TC_NORMALMAP), ("M", False, CT.TC_MASKS)):
        n = "T_PD_CloudChimney_" + k; t = take(SRC + "tex/%s.png" % n, "/Textures", n)
        t.set_editor_property("srgb", srgb); t.set_editor_property("compression_settings", c); t.set_editor_property("flip_green_channel", False); save(HOME + "/Textures/" + n)
    for k, ext, c, group in (("Offset", "exr", CT.TC_HDR, E.TextureGroup.TEXTUREGROUP_16_BIT_DATA), ("Turn", "png", CT.TC_VECTOR_DISPLACEMENTMAP, E.TextureGroup.TEXTUREGROUP_8_BIT_DATA)):
        n = "T_PD_CloudChimney_" + k; t = take(SRC + "tex/%s.%s" % (n, ext), "/Textures", n)
        # The group first: setting it puts mips and filter back to those of the group.
        want = dict(lod_group=group, srgb=False, compression_settings=c, mip_gen_settings=E.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True, filter=E.TextureFilter.TF_NEAREST, power_of_two_mode=E.TexturePowerOfTwoSetting.NONE)
        for key, v in want.items(): t.set_editor_property(key, v)
        for key, v in want.items(): bad(t.get_editor_property(key) == v, "%s: %s is %s" % (n, key, t.get_editor_property(key)))
        size = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]; bad(size == INFO["texture"], "%s is %s, wanted %s" % (n, size, INFO["texture"])); save(HOME + "/Textures/" + n)


def sounds():
    cls = load("/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"); bad(cls, "sound class")
    for n in ("Breath", "Release", "Fall", "Wake"):
        w = take(SRC + "sounds/S_PD_Chimney_%s.wav" % n, "/Sounds", "S_PD_Chimney_" + n); w.set_editor_property("sound_class_object", cls); save(HOME + "/Sounds/S_PD_Chimney_" + n)
    name = "SC_PD_CloudChimney"; path = HOME + "/Sounds/" + name
    a = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Sounds", E.SoundConcurrency, E.SoundConcurrencyFactory())
    s = a.get_editor_property("concurrency"); s.set_editor_property("max_count", 6); s.set_editor_property("resolution_rule", E.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST); a.set_editor_property("concurrency", s); save(path)


# ------------------------------------------------------------------------------------------------ materials
CODE = open(HERE + "chimney.hlsl").read()
for k, v in dict(WIDTH=INFO["texture"][0], BLOCKS=INFO["blocks"], LOOP_ROWS=INFO["loop"], LAMPS_FROM=INFO["lamps_from"], ROWS=INFO["rows"]).items(): CODE = CODE.replace("(%s)" % k, str(v))
MOVE = CODE + """
float4 M = C.Moved(Pose.x, Middle.x);
if (Pose.z > 0.001) { M = lerp(M, C.Moved(Pose.y, Middle.x), Pose.z); }
Light = M.w * Place.y;
return M.xyz;
"""
TURN = CODE + """
float3 N0 = Parameters.TangentToWorld[2], T0 = Parameters.TangentToWorld[0];
float4 L = C.Turned(Pose.x);
if (Pose.z > 0.001) { L = lerp(L, C.Turned(Pose.y), Pose.z); }
WorldT = T0;
if (L.w < 0.5) { return N0; }
float3 N = normalize(TransformLocalVectorToWorld(Parameters, L.xyz * 2 - 1));
// The tangent turns with the normal, by the shortest way.
float3 Axis = cross(N0, N); float Cos = dot(N0, N);
if (Cos > -0.98) { WorldT = T0 * Cos + cross(Axis, T0) + Axis * dot(Axis, T0) / (1 + Cos); }
return N;
"""
SKIN = """
float3 N = normalize(WorldN), T = normalize(WorldT - N * dot(N, WorldT));
float Hand = dot(cross(Parameters.TangentToWorld[2], Parameters.TangentToWorld[0]), Parameters.TangentToWorld[1]) < 0 ? -1 : 1;
Normal = normalize(T * Relief.x + cross(N, T) * Hand * Relief.y + N * Relief.z);
float Wither = saturate(max(Dead, Pose.w)), Face = saturate(dot(Normal, Parameters.CameraVector));
float3 Ash = lerp(float3(0.030, 0.026, 0.027), float3(0.085, 0.072, 0.066), saturate(dot(D, 4))) * lerp(0.6, 1.15, M.r * 2);
Rough = lerp(M.r, 0.93, Wither); Metal = lerp(M.g, 0, Wither); Spec = lerp(0.5, 0.08, Wither);
// The threads glow most where one looks straight at them, so they stay round; everything else only catches some of their light.
Glow = GlowColour * (M.b * M.b * GLOW_MAX * pow(max(Light, 0) + 0.0001, 1.38) * lerp(1, pow(Face + 0.0001, 1.4), Thread) * GlowStrength * (1 - Wither));
return lerp(D * Lift, Ash, Wither);
""".replace("GLOW_MAX", str(GLOW_MAX))
OUTS = [("Normal", F3), ("Rough", F1), ("Metal", F1), ("Spec", F1), ("Glow", F3)]


def scalar(g, name, value): return g.node(E.MaterialExpressionScalarParameter, -900, parameter_name=name, default_value=value)


def flesh(name, moves):
    g = Graph(name, dict(blend_mode=E.BlendMode.BLEND_OPAQUE, tangent_space_normal=False))
    zero = g.node(E.MaterialExpressionConstant, -900, r=0.0); poses = []
    if moves:
        place, middle = (g.node(E.MaterialExpressionTextureCoordinate, -1700, coordinate_index=i) for i in (1, 2)); maps = []
        for k in ("Offset", "Turn"): maps.append(g.node(E.MaterialExpressionTextureObjectParameter, -1700, parameter_name=k, texture=load(HOME + "/Textures/T_PD_CloudChimney_" + k), sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR))
        for n, slot in (("Pose", 20), ("LastPose", 24)):
            p = g.node(E.MaterialExpressionVectorParameter, -1700, parameter_name=n, default_value=E.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=slot)
            full = g.node(E.MaterialExpressionAppendVector, -1500); g.wire(p, "", full, "A"); g.wire(p, "A", full, "B"); poses.append(full)
        given = [("OffsetMap", maps[0], ""), ("TurnMap", maps[1], ""), ("Place", place, ""), ("Middle", middle, "")]; moved = []
        for n, p in zip(("Now", "Last frame"), poses):
            c = g.custom(MOVE, F3, given + [("Pose", p, "")], -1200, [("Light", F1)], "Movement: " + n)
            w = g.node(E.MaterialExpressionTransform, -1000, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            g.wire(c, "return", w, ""); moved.append((c, w))
        switch = g.node(E.MaterialExpressionPreviousFrameSwitch, -800); g.wire(moved[0][1], "", switch, "Current Frame"); g.wire(moved[1][1], "", switch, "Previous Frame")
        if not E.NomadicDeployEditorLibrary.connect_world_position_offset(switch, ""): out["errors"].append(g.path + ": offset")
        turn = g.custom(TURN, F3, given + [("Pose", poses[0], "")], -1200, [("WorldT", F3)], "Normal and tangent of this moment"); made = []
        for src, pin in ((moved[0][0], "Light"), (turn, "return"), (turn, "WorldT")):
            v = g.node(E.MaterialExpressionVertexInterpolator, -800); g.wire(src, pin, v, ""); made.append(v)
        light, normal, tangent = made
    else:
        light, normal, tangent = zero, g.node(E.MaterialExpressionVertexNormalWS, -900), g.node(E.MaterialExpressionVertexTangentWS, -900)
        poses = [g.node(E.MaterialExpressionConstant4Vector, -900, constant=E.LinearColor(0, 0, 0, 1))]
    d, n, m = (g.node(E.MaterialExpressionTextureSampleParameter2D, -900, parameter_name=k, texture=load(HOME + "/Textures/T_PD_CloudChimney_" + k), sampler_type=t)
               for k, t in (("D", ST.SAMPLERTYPE_COLOR), ("N", ST.SAMPLERTYPE_NORMAL), ("M", ST.SAMPLERTYPE_MASKS)))
    red = g.node(E.MaterialExpressionVectorParameter, -900, parameter_name="GlowColour", default_value=E.LinearColor(0.85, 0.012, 0.016, 1)); parts = g.node(E.MaterialExpressionVertexColor, -900)
    s = g.custom(SKIN, F3, [("D", d, "RGB"), ("Relief", n, "RGB"), ("M", m, "RGB"), ("Light", light, ""), ("WorldN", normal, ""), ("WorldT", tangent, ""), ("Pose", poses[0], ""), ("GlowColour", red, ""), ("Thread", parts, "R"),
                            ("GlowStrength", scalar(g, "GlowStrength", 0.6), ""), ("Lift", scalar(g, "Lift", 1.5), ""), ("Dead", scalar(g, "Dead", 0.0 if moves else 1.0), "")], -400, OUTS, "Skin")
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Rough", MP.MP_ROUGHNESS), ("Metal", MP.MP_METALLIC), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR)): g.prop(s, pin, p)
    g.finish()


def instance(name, parent, scalars, colours={}):
    path = HOME + "/Materials/" + name
    m = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Materials", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(m, load(HOME + "/Materials/" + parent))
    for k, v in scalars.items(): bad(MEL.set_material_instance_scalar_parameter_value(m, k, v) or abs(MEL.get_material_instance_scalar_parameter_value(m, k) - v) < 1e-4, name + "." + k)
    for k, v in colours.items(): MEL.set_material_instance_vector_parameter_value(m, k, E.LinearColor(*v, 1))
    MEL.update_material_instance(m); save(path)


def materials():
    flesh("M_PD_CloudChimney", True); flesh("M_PD_CloudChimney_Husk", False)
    instance("MI_PD_CloudChimney", "M_PD_CloudChimney", {}); instance("MI_PD_CloudChimney_Husk", "M_PD_CloudChimney_Husk", {})


# ------------------------------------------------------------------------------------------------ meshes
SM = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)
SCREENS = (1.0, 0.45, 0.22, 0.10)


def meshes():
    E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    rest, every = INFO["rest_box"], INFO["all_box"]; low = [max(0, rest[0][i] - every[0][i]) + 10 for i in range(3)]; high = [max(0, every[1][i] - rest[1][i]) + 10 for i in range(3)]
    for name, material, moves in (("SM_PD_CloudChimney", "MI_PD_CloudChimney", True), ("SM_PD_CloudChimney_Husk", "MI_PD_CloudChimney_Husk", False)):
        o = E.FbxImportUI(); levels = len(MESH["levels"])
        for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=E.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False).items(): o.set_editor_property(k, v)
        d = o.get_editor_property("static_mesh_import_data")
        for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False, build_nanite=False, import_uniform_scale=100.0,
                         vertex_color_import_option=E.VertexColorImportOption.REPLACE, normal_import_method=E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items(): d.set_editor_property(k, v)
        path = HOME + "/" + name
        if os.environ.get("PDC_FRESH") and A.does_asset_exist(path): A.delete_asset(path)       # importing over a mesh with levels can leave empty ones
        mesh = take(SRC + "fbx/%s.fbx" % name, "", name, o)
        if not mesh: continue
        for k in range(1, levels): bad(SM.import_lod(mesh, k, SRC + "fbx/%s_LOD%d.fbx" % (name, k)) == k, "%s level %d" % (name, k))
        for k in range(levels):
            s = SM.get_lod_build_settings(mesh, k)
            for key, v in dict(use_full_precision_u_vs=True, remove_degenerates=False, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items(): s.set_editor_property(key, v)
            SM.set_lod_build_settings(mesh, k, s)
        slots = mesh.get_editor_property("static_materials"); bad(len(slots) == 1, "%s has %d slots" % (name, len(slots)))
        mesh.set_editor_property("static_materials", [E.StaticMaterial(load(HOME + "/Materials/" + material), s.get_editor_property("material_slot_name")) for s in slots])
        mesh.set_editor_property("light_map_coordinate_index", 0); mesh.set_editor_property("support_ray_tracing", False)
        if moves: mesh.set_editor_property("positive_bounds_extension", E.Vector(*high)); mesh.set_editor_property("negative_bounds_extension", E.Vector(*low))
        body = mesh.get_editor_property("body_setup"); body.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")); bad(hulls == (MESH["hulls"] if moves else 0), "%s has %d hulls" % (name, hulls))
        bad(SM.set_lod_screen_sizes(mesh, SCREENS[:levels]), name + " screen sizes"); save(path); verify(mesh, name, levels, hulls)


def verify(mesh, name, levels, hulls):
    """Every corner of every level must lie where its column of the textures belongs: the columns are checked against the shape that build_chimney.py stored."""
    tris = [mesh.get_num_triangles(k) for k in range(levels)]; verts = [SM.get_number_verts(mesh, k) for k in range(levels)]; channels = [SM.get_num_uv_channels(mesh, k) for k in range(levels)]; b = mesh.get_bounding_box()
    log(name, "tris", tris, "verts", verts, "uv", channels, "hulls", hulls, "box", [round(x) for x in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])
    bad(tris == MESH["levels"], "%s triangles %s" % (name, tris)); q = E.GeometryScript_MeshQueries; first = lambda x, c: [v for v in x if isinstance(v, c)]
    where = json.load(open(SRC + "columns.json"))["asleep" if "Husk" in name else "rest"]
    for level in range(levels):
        back, r = E.DynamicMesh(), E.GeometryScriptMeshReadLOD(); r.lod_type, r.lod_index = E.GeometryScriptLODType.RENDER_DATA, level
        E.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh, back, E.GeometryScriptCopyMeshFromAssetOptions(), r); n, worst, seen = q.get_num_triangle_i_ds(back), 0, 0
        for t in range(0, n, max(1, n // 1200)):
            ps, us = first(q.get_triangle_positions(back, t), E.Vector), first(q.get_triangle_u_vs(back, 1, t), E.Vector2D)
            for p, u in zip(ps, us):
                c = round(u.x)
                if c < len(where): w = where[c]; worst = max(worst, abs(p.x - w[0]) + abs(p.y - w[1]) + abs(p.z - w[2])); seen += 1
        log("  level", level, "corners checked", seen, "farthest from its column %.2f cm" % worst); bad(seen > 200 and worst < 1.0, "%s level %d: %.2f cm" % (name, level, worst))


# ------------------------------------------------------------------------------------------------ haze
RECIPE = SRC + "haze_recipe.json"
HAZE = """
Alpha2 = saturate(Puff.r * Hardness) * Particle.a;
// Red of the particle = how much of the red light is left in it.
Glow = GlowColour * Particle.r * lerp(1.15, 0.55, Puff.g);
return Body * lerp(1.0, 0.72, Puff.g);
"""


def haze_material():
    g = Graph("M_PD_ChimneyHaze", dict(blend_mode=E.BlendMode.BLEND_TRANSLUCENT, two_sided=True, tangent_space_normal=False, used_with_niagara_sprites=True,
                                       translucency_lighting_mode=E.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING, translucency_pass=E.MaterialTranslucencyPass.MTP_BEFORE_DOF))
    import atmosphere_build as ab
    puff = g.node(E.MaterialExpressionParticleSubUV, -900, texture=load(ab.PUFFS), blend=False, sampler_type=ST.SAMPLERTYPE_MASKS); p = g.node(E.MaterialExpressionParticleColor, -900)
    pa = g.node(E.MaterialExpressionAppendVector, -700); g.wire(p, "", pa, "A"); g.wire(p, "A", pa, "B")
    body = g.node(E.MaterialExpressionVectorParameter, -900, parameter_name="Body", default_value=E.LinearColor(0.085, 0.030, 0.150, 1)); red = g.node(E.MaterialExpressionVectorParameter, -900, parameter_name="GlowColour", default_value=E.LinearColor(0.035, 0.002, 0.050, 1))
    s = g.custom(HAZE, F3, [("Puff", puff, "RGB"), ("Particle", pa, ""), ("Body", body, ""), ("GlowColour", red, ""), ("Hardness", scalar(g, "Hardness", 1.5), "")], -500, [("Alpha2", F1), ("Glow", F3)], "Haze")
    fade = ab.depth_fade(g.m, -200, 400, clamp_of(g, s), 80.0); g.wire(scalar(g, "FadeCm", 80.0), "", fade, "FadeDistance")
    up = g.node(E.MaterialExpressionConstant3Vector, -300, constant=E.LinearColor(0, 0, 1, 0)); one = g.node(E.MaterialExpressionConstant, -300, r=1.0); none = g.node(E.MaterialExpressionConstant, -300, r=0.0)
    for n, pin, prop in ((s, "return", MP.MP_BASE_COLOR), (s, "Glow", MP.MP_EMISSIVE_COLOR), (fade, "", MP.MP_OPACITY), (up, "", MP.MP_NORMAL), (one, "", MP.MP_ROUGHNESS), (none, "", MP.MP_SPECULAR)): g.prop(n, pin, prop)
    g.finish()
    instance("MI_PD_ChimneySpore", "M_PD_ChimneyHaze", dict(Hardness=7.0, FadeCm=5.0), dict(Body=(0.05, 0.012, 0.055), GlowColour=(0.32, 0.004, 0.010)))


def clamp_of(g, s):
    c = g.node(E.MaterialExpressionSaturate, -300); g.wire(s, "Alpha2", c, ""); return c


def emitter(ab, name, material, times, each, life, size, speed, spread, box, alpha, grow, light, drag, drift, bounds):
    """Clouds along the system's own up, which is where the crown points; then the wind of the map takes them."""
    unit = [(0, 1), (1, 1)]
    e = ab.layer(name, HOME + "/Materials/" + material, 1.0, life, size, (1, 1, 1, 1), (1, 1, 1, 1), ab.v3range((-spread, -spread, speed[0]), (spread, spread, speed[1])), (box, box, 0.5 * box), 0.0, alpha, grow, bounds, drag,
                 tuple(tuple(v * k * drag for v in drift) for k in (0.7, 1.2)), (-9, 9), (light, unit, unit), sort=True)
    e["modules"]["AccelerationForce"]["CoordinateSpace"] = "World"; p = e["emitter_properties"]
    p["EmitterState"] = "(InactiveResponse=Complete,LoopBehavior=Once,LoopCount=1,LoopDurationMode=Fixed,LoopDuration=%s)" % ab.frange(times[-1] + life[1])
    p["SpawnInfos"] = "(%s)" % ",".join("(Type=Burst,SpawnTime=%.3f,Amount=(Mode=UniformRange,Min=%d,Max=%d),bEnabled=True)" % (t, *each) for t in times)
    return e


def haze():
    """Sizes and times are those of sketch/haze_events.py. One system is one crown; the component places it."""
    sys.path.insert(0, R + "Source/Tools/BerlinMap/atmosphere"); import atmosphere_build as ab
    haze_material(); WIND = (-42, -16, 30); systems = []
    for name, big in (("Breath", False), ("Burst", True)):
        s = 1.45 if big else 0.80; reach = 1600 if big else 1000; bounds = ((-reach, -reach, -500), (reach, reach, reach)); decay = 1.1 if big else 0.8; life = (4.2, 5.7) if big else (3.4, 4.6); mid = 0.5 * sum(life)
        light = [(k / 8, (0.5 if big else 0.3) * (0.62 if big else 1.0) * 2.718 ** (-k / 8 * mid / decay)) for k in range(9)]
        cloud = emitter(ab, "Haze", "M_PD_ChimneyHaze", [k * (.11 if big else .16) for k in range(9 if big else 6)], (1, 1), life, (125 * s, 185 * s), ((330 if big else 260) * s, (400 if big else 310) * s), 55 * s, 20 * s,
                        [(0, 0), (0.12, 0.42), (0.25, 0.62), (0.5, 0.36), (1, 0)], [(0, 1.0), (0.2, 2.0), (0.5, 2.9), (1, 3.6)], light, 1.5, WIND, bounds)
        spores = emitter(ab, "Spores", "MI_PD_ChimneySpore", [0.0, 0.3, 0.6, 0.9], (5, 8) if big else (2, 4), (3.0, 6.0), (6, 13), (240 * s, 470 * s), 85 * s, 25 * s, [(0, 1), (0.75, 1), (1, 0)], [(0, 1), (1, 1)],
                         [(k / 8, 2.718 ** (-k / 8 * 4.5 / 1.6)) for k in range(9)], 1.2, tuple(1.2 * v for v in WIND), bounds)
        systems.append({"target": HOME + "/Effects/NS_PD_Chimney" + name, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": [cloud, spores]})
    json.dump({"systems": systems}, open(RECIPE, "w"), indent=1); E.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + RECIPE)
    for s in systems:
        n = load(s["target"])
        if bad(n, "not built " + s["target"]): n.set_editor_property("warmup_time", 0.0); save(s["target"])


sys.path.insert(0, R + "Source/Tools/BerlinMap/atmosphere")
try:
    for step in ("textures", "sounds", "materials", "meshes", "haze"):
        if step in ONLY: globals()[step]()
except Exception:
    out["errors"].append(traceback.format_exc())
for k, v in out.items():
    if k != "saved": log(k, v)
log("saved", len(out["saved"])); log("PDC_DONE errors=%d" % len(out["errors"]))
