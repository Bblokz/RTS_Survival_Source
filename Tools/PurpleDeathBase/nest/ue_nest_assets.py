"""Textures, sounds, materials and meshes of the Nest (headless, can be run again): bash ue.sh ue_nest_assets.py, after meshes.sh and nest_sounds.py
PDN_ONLY=textures,sounds,materials,meshes takes some of them, PDN_FRESH=1 makes the meshes new. Report: Saved/PurpleFaction/base/nest/ue_nest_assets.log"""
import json, os, traceback
import unreal
R = "D:/UE5Projects/RTS_Survival/"
exec(compile(open(R + "Source/Tools/PurpleDeathGrowth/build_assets.py").read().split("\ndef common(g):")[0], "build_assets.py", "exec"))
SRC, HERE = R + "Saved/PurpleFaction/base/nest/", R + "Source/Tools/PurpleDeathBase/nest/"                  # after the helper, which has a SRC of its own
HOME, N_ = "/Game/RTS_Survival/Buildings/PurpleDeath/Nest", "PD_Nest"                          # Graph writes in HOME
ONLY = [s for s in os.environ.get("PDN_ONLY", "textures,sounds,materials,meshes").split(",") if s]
INFO, MESH = json.load(open(SRC + "manifest.json")), json.load(open(SRC + "mesh.json"))
CT, ST = E.TextureCompressionSettings, E.MaterialSamplerType
log = lambda *a: E.log("PDNEST " + " ".join(str(x) for x in a))
load = lambda p: E.load_asset(p)


def bad(ok, what):
    if not ok: out["errors"].append(what)
    return ok


def take(file, folder, name, options=None):
    task = E.AssetImportTask()
    for k, v in dict(filename=SRC + file, destination_path=HOME + folder, destination_name=name, automated=True, replace_existing=True, save=False, options=options).items(): task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task]); a = load(HOME + folder + "/" + name); bad(a, "import " + name); return a


def textures():
    for k, srgb, c in (("D", True, CT.TC_DEFAULT), ("N", False, CT.TC_NORMALMAP), ("M", False, CT.TC_MASKS)):
        n = "T_%s_%s" % (N_, k); t = take("tex/%s.png" % n, "/Textures", n)
        t.set_editor_property("srgb", srgb); t.set_editor_property("compression_settings", c); t.set_editor_property("flip_green_channel", False); save(HOME + "/Textures/" + n)
    for k, ext, c, group in (("Offset", "exr", CT.TC_HDR, E.TextureGroup.TEXTUREGROUP_16_BIT_DATA), ("Turn", "png", CT.TC_VECTOR_DISPLACEMENTMAP, E.TextureGroup.TEXTUREGROUP_8_BIT_DATA)):
        n = "T_%s_%s" % (N_, k); t = take("tex/%s.%s" % (n, ext), "/Textures", n)
        # The group comes first, because setting it resets the levels and the filter.
        for key, v in dict(lod_group=group, srgb=False, compression_settings=c, mip_gen_settings=E.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True, filter=E.TextureFilter.TF_NEAREST, power_of_two_mode=E.TexturePowerOfTwoSetting.NONE).items(): t.set_editor_property(key, v)
        size = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]; bad(size == INFO["texture"], "%s is %s, wanted %s" % (n, size, INFO["texture"])); save(HOME + "/Textures/" + n)


def sounds():
    cls = load("/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"); bad(cls, "sound class")
    for n in ("Hatch", "Ripe", "Cut", "Wake"):
        w = take("sounds/S_PD_Nest_%s.wav" % n, "/Sounds", "S_PD_Nest_" + n); w.set_editor_property("sound_class_object", cls); save(HOME + "/Sounds/S_PD_Nest_" + n)
    name = "SC_PD_Nest"; path = HOME + "/Sounds/" + name
    a = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Sounds", E.SoundConcurrency, E.SoundConcurrencyFactory())
    s = a.get_editor_property("concurrency"); s.set_editor_property("max_count", 4); s.set_editor_property("resolution_rule", E.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST); a.set_editor_property("concurrency", s); save(path)


# ------------------------------------------------------------------------------------------------ materials
CLIPS = INFO["clips"]; LAST = lambda n: CLIPS[n][0] + CLIPS[n][1] - 1
CODE = open(HERE + "nest.hlsl").read()
for k, v in dict(IDLE_LAST=LAST("idle"), HATCH_LAST=LAST("hatch"), CUT_START=CLIPS["cut"][0], CUT_ROWS=CLIPS["cut"][1] - 1, SWELL_ROW=CLIPS["swell"][0]).items(): CODE = CODE.replace("(%s)" % k, str(v))
MOVE = CODE + """
C.Map = OffsetMap;
// In a cup the light stands as high as the egg is far: 0 to 1 red, 1 = ripe, 1 to 2 purple that dies away.
float L = Which ? Cups.w : Cups.z, G = L > 1 ? 2 - L : L, H = 1 - CupUV.y, Share = CupUV.x - 2 * Which;
Hue = L > 1 ? 1 - FPDNest::Ease(1.7, 2, L) : FPDNest::Ease(0.9, 1, L);
float Full = 1 - FPDNest::Ease(-1.6 + 1.75 * G, -1 + 1.75 * G, H), Seconds = Pose.z / 6;
float Lit = (G > 0.985 ? 1 : 0.10 + 0.85 * Full) * (0.88 + 0.12 * FPDNest::Beat(Pose.y - 1.6 * Place.y));
Light = Lit * Share * FPDNest::Alive(Pose.z) * (1 + 0.25 * sin(Seconds * 21) * (1 - FPDNest::Ease(0, 1, Seconds)));
return C.Sum(Pose, Which ? Cups.y : Cups.x, Place.y).xyz;
"""
TURN = CODE + """
C.Map = TurnMap;
// How far the normal turns away from the mesh's own, summed over the layers; 128 / 255 in the texture is nothing.
float3 N0 = Parameters.TangentToWorld[2], T0 = Parameters.TangentToWorld[0];
float Cut = min(Pose.z, CUT), Alive = FPDNest::Alive(Pose.z), Parts = Alive * (1 + FPDNest::Beat(Pose.y - Place.y)) + 2;
float3 D = (C.Sum(Pose, Which ? Cups.y : Cups.x, Place.y).xyz * 255 - 128 * Parts) / 127;
float3 N = normalize(N0 + TransformLocalVectorToWorld(Parameters, D));
WorldT = T0;
// The tangent turns with the normal, by the shortest way.
float3 Axis = cross(N0, N); float Cos = dot(N0, N);
if (Cos > -0.98) { WorldT = T0 * Cos + cross(Axis, T0) + Axis * dot(Axis, T0) / (1 + Cos); }
return N;
""".replace("CUT", str(CLIPS["cut"][1] - 1))
SKIN = """
float3 N = normalize(WorldN), T = normalize(WorldT - N * dot(N, WorldT));
float Hand = dot(cross(Parameters.TangentToWorld[2], Parameters.TangentToWorld[0]), Parameters.TangentToWorld[1]) < 0 ? -1 : 1;
Normal = normalize(T * Relief.x + cross(N, T) * Hand * Relief.y + N * Relief.z);
float Wither = saturate(max(Dead, Pose.z - CUT));
float3 Alive = D * Lift, Ash = lerp(float3(0.030, 0.026, 0.027), float3(0.105, 0.090, 0.082), saturate(dot(D, 4)));
Rough = lerp(M.r, 0.93, Wither); Metal = M.g * (1 - Wither); Spec = lerp(0.5, 0.08, Wither);
// Where light comes out (M.b), its strength and colour from the state of the cup; hot in the middle, pure colour at the edges.
float Li = M.b * LIT_MAX * max(Light, 0), Hot = smoothstep(0.35, 1, Li);
float3 Colour = lerp(lerp(float3(0.72, 0.002, 0.004), float3(1.0, 0.030, 0.018), Hot), lerp(float3(0.27, 0.006, 0.80), float3(0.50, 0.075, 1.0), Hot), saturate(Hue));
Glow = (Colour * Li * GlowStrength + Alive * ShadeLift) * (1 - Wither);           // as the skin of the Heart: shade is never black
return lerp(Alive, Ash, Wither);
""".replace("CUT", str(CLIPS["cut"][1] - 1)).replace("LIT_MAX", str(INFO["lit_max"]))
OUTS = [("Normal", F3), ("Rough", F1), ("Metal", F1), ("Spec", F1), ("Glow", F3)]


def scalar(g, name, value): return g.node(E.MaterialExpressionScalarParameter, -900, parameter_name=name, default_value=value)


def slot(g, name, index, x=-1700):
    p = g.node(E.MaterialExpressionVectorParameter, x, parameter_name=name, default_value=E.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=index)
    full = g.node(E.MaterialExpressionAppendVector, x + 200); g.wire(p, "", full, "A"); g.wire(p, "A", full, "B"); return full


def flesh(name, moves):
    g = Graph(name, dict(blend_mode=E.BlendMode.BLEND_OPAQUE, tangent_space_normal=False))
    if moves:
        place, cup = g.node(E.MaterialExpressionTextureCoordinate, -1700, coordinate_index=1), g.node(E.MaterialExpressionTextureCoordinate, -1700, coordinate_index=2); maps = {}
        for k in ("Offset", "Turn"): maps[k] = g.node(E.MaterialExpressionTextureObjectParameter, -1700, parameter_name=k, texture=load(HOME + "/Textures/T_%s_%s" % (N_, k)), sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR)
        given = [("Place", place, ""), ("CupUV", cup, "")]; moved = []
        poses = [(slot(g, "Pose", 20), slot(g, "Cups", 24)), (slot(g, "LastPose", 28), slot(g, "LastCups", 32))]
        for n, (p, c_) in zip(("Now", "Last frame"), poses):
            c = g.custom(MOVE, F3, given + [("OffsetMap", maps["Offset"], ""), ("Pose", p, ""), ("Cups", c_, "")], -1200, [("Light", F1), ("Hue", F1)], "Movement and light: " + n)
            w = g.node(E.MaterialExpressionTransform, -1000, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            g.wire(c, "return", w, ""); moved.append((c, w))
        switch = g.node(E.MaterialExpressionPreviousFrameSwitch, -800); g.wire(moved[0][1], "", switch, "Current Frame"); g.wire(moved[1][1], "", switch, "Previous Frame")
        bad(E.NomadicDeployEditorLibrary.connect_world_position_offset(switch, ""), name + ": offset")
        turn = g.custom(TURN, F3, given + [("TurnMap", maps["Turn"], ""), ("Pose", poses[0][0], ""), ("Cups", poses[0][1], "")], -1200, [("WorldT", F3)], "Normal and tangent of this moment"); made = []
        for src, pin in ((moved[0][0], "Light"), (moved[0][0], "Hue"), (turn, "return"), (turn, "WorldT")):
            v = g.node(E.MaterialExpressionVertexInterpolator, -800); g.wire(src, pin, v, ""); made.append(v)
        light, hue, normal, tangent = made; pose = poses[0][0]
    else:
        light = hue = g.node(E.MaterialExpressionConstant, -900, r=0.0); normal, tangent = g.node(E.MaterialExpressionVertexNormalWS, -900), g.node(E.MaterialExpressionVertexTangentWS, -900)
        pose = g.node(E.MaterialExpressionConstant4Vector, -900, constant=E.LinearColor(0, 0, 0, 0))
    d, n, m = (g.node(E.MaterialExpressionTextureSampleParameter2D, -900, parameter_name=k, texture=load(HOME + "/Textures/T_%s_%s" % (N_, k)), sampler_type=t) for k, t in (("D", ST.SAMPLERTYPE_COLOR), ("N", ST.SAMPLERTYPE_NORMAL), ("M", ST.SAMPLERTYPE_MASKS)))
    s = g.custom(SKIN, F3, [("D", d, "RGB"), ("Relief", n, "RGB"), ("M", m, "RGB"), ("Light", light, ""), ("Hue", hue, ""), ("WorldN", normal, ""), ("WorldT", tangent, ""), ("Pose", pose, ""),
                            ("GlowStrength", scalar(g, "GlowStrength", 2.1), ""), ("Lift", scalar(g, "Lift", 1.5), ""), ("ShadeLift", scalar(g, "ShadeLift", 0.15), ""), ("Dead", scalar(g, "Dead", 0.0 if moves else 1.0), "")], -400, OUTS, "Skin")
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Rough", MP.MP_ROUGHNESS), ("Metal", MP.MP_METALLIC), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR)): g.prop(s, pin, p)
    g.finish()


def materials():
    for end, moves in (("", True), ("_Husk", False)):
        flesh("M_" + N_ + end, moves); path = HOME + "/Materials/MI_" + N_ + end
        m = load(path) if A.does_asset_exist(path) else TOOLS.create_asset("MI_" + N_ + end, HOME + "/Materials", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(m, load(HOME + "/Materials/M_" + N_ + end)); MEL.update_material_instance(m); save(path)


# ------------------------------------------------------------------------------------------------ meshes
SM = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)
SCREENS = (1.0, 0.45, 0.22, 0.10)


def meshes():
    E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    rest, every = INFO["rest_box"], INFO["all_box"]; low = [max(0, rest[0][i] - every[0][i]) + 10 for i in range(3)]; high = [max(0, every[1][i] - rest[1][i]) + 10 for i in range(3)]
    for end, moves in (("", True), ("_Husk", False)):
        name = "SM_" + N_ + end; o = E.FbxImportUI(); levels = len(MESH["levels"])
        for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=E.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False).items(): o.set_editor_property(k, v)
        d = o.get_editor_property("static_mesh_import_data")
        for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False, build_nanite=False, import_uniform_scale=100.0,
                         normal_import_method=E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items(): d.set_editor_property(k, v)
        path = HOME + "/" + name
        if os.environ.get("PDN_FRESH") and A.does_asset_exist(path): A.delete_asset(path)       # importing over a mesh with levels can leave empty ones
        mesh = take("fbx/%s.fbx" % name, "", name, o)
        if not mesh: continue
        for k in range(1, levels): bad(SM.import_lod(mesh, k, SRC + "fbx/%s_LOD%d.fbx" % (name, k)) == k, "%s level %d" % (name, k))
        for k in range(levels):
            s = SM.get_lod_build_settings(mesh, k)
            for key, v in dict(use_full_precision_u_vs=True, remove_degenerates=False, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items(): s.set_editor_property(key, v)
            SM.set_lod_build_settings(mesh, k, s)
        slots = mesh.get_editor_property("static_materials"); bad(len(slots) == 1, "%s has %d slots" % (name, len(slots)))
        mesh.set_editor_property("static_materials", [E.StaticMaterial(load(HOME + "/Materials/MI_" + N_ + end), s.get_editor_property("material_slot_name")) for s in slots])
        mesh.set_editor_property("light_map_coordinate_index", 0); mesh.set_editor_property("support_ray_tracing", False)
        if moves: mesh.set_editor_property("positive_bounds_extension", E.Vector(*high)); mesh.set_editor_property("negative_bounds_extension", E.Vector(*low))
        body = mesh.get_editor_property("body_setup"); body.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")); bad(hulls == (MESH["hulls"] if moves else 0), "%s has %d hulls" % (name, hulls))
        bad(SM.set_lod_screen_sizes(mesh, SCREENS[:levels]), name + " screen sizes"); save(path); verify(mesh, name, levels, hulls)


def verify(mesh, name, levels, hulls):
    """Every corner of every level must lie where its column of the textures belongs."""
    tris = [mesh.get_num_triangles(k) for k in range(levels)]; b = mesh.get_bounding_box()
    log(name, "tris", tris, "verts", [SM.get_number_verts(mesh, k) for k in range(levels)], "uv", [SM.get_num_uv_channels(mesh, k) for k in range(levels)], "hulls", hulls, "box", [round(x) for x in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])
    bad(tris == MESH["levels"], "%s triangles %s" % (name, tris)); q = E.GeometryScript_MeshQueries; first = lambda x, c: [v for v in x if isinstance(v, c)]
    where = json.load(open(SRC + "columns.json"))["dead" if "Husk" in name else "rest"]
    for level in range(levels):
        back, r = E.DynamicMesh(), E.GeometryScriptMeshReadLOD(); r.lod_type, r.lod_index = E.GeometryScriptLODType.RENDER_DATA, level
        E.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh, back, E.GeometryScriptCopyMeshFromAssetOptions(), r); n, worst, seen = q.get_num_triangle_i_ds(back), 0, 0
        for t in range(0, n, max(1, n // 1200)):
            for p, u in zip(first(q.get_triangle_positions(back, t), E.Vector), first(q.get_triangle_u_vs(back, 1, t), E.Vector2D)):
                c = round(u.x)
                if c < len(where): w = where[c]; worst = max(worst, abs(p.x - w[0]) + abs(p.y - w[1]) + abs(p.z - w[2])); seen += 1
        log("  level", level, "corners checked", seen, "farthest from its column %.2f cm" % worst); bad(seen > 200 and worst < 1.0, "%s level %d: %.2f cm" % (name, level, worst))


try:
    for step in ("textures", "sounds", "materials", "meshes"):
        if step in ONLY: globals()[step]()
except Exception: out["errors"].append(traceback.format_exc())
for k, v in out.items():
    if k != "saved": log(k, v)
log("saved", len(out["saved"])); log("PDNEST_DONE errors=%d" % len(out["errors"]))
