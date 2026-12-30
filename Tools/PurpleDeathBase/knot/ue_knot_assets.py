"""Textures, sounds, materials and meshes of the Nerve Knot (headless, can be run again): bash ue.sh ue_knot_assets.py
PDK_ONLY=textures,sounds,materials,meshes takes some of them. Report: Saved/PurpleFaction/base/knot/ue_knot_assets.log"""
import json, os, re, sys, traceback
import unreal
R = "D:/UE5Projects/RTS_Survival/"
exec(compile(open(R + "Source/Tools/PurpleDeathGrowth/build_assets.py").read().split("\ndef common(g):")[0], "build_assets.py", "exec"))
SRC, HERE = R + "Saved/PurpleFaction/base/knot/", R + "Source/Tools/PurpleDeathBase/knot/"            # after the helper, which has a SRC of its own
HOME = "/Game/RTS_Survival/Buildings/PurpleDeath/NerveKnot"                       # Graph writes in HOME
ONLY = [s for s in os.environ.get("PDK_ONLY", "textures,sounds,materials,meshes").split(",") if s]
INFO, MESH = json.load(open(SRC + "manifest.json")), json.load(open(SRC + "mesh.json"))
CT, ST = E.TextureCompressionSettings, E.MaterialSamplerType
log = lambda *a: E.log("PDKNOT " + " ".join(str(x) for x in a))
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
    for k, srgb, c in (("D", True, CT.TC_DEFAULT), ("N", False, CT.TC_NORMALMAP), ("M", False, CT.TC_MASKS)):
        n = "T_PD_NerveKnot_" + k; t = take(SRC + "tex/%s.png" % n, "/Textures", n)
        t.set_editor_property("srgb", srgb); t.set_editor_property("compression_settings", c); t.set_editor_property("flip_green_channel", False); save(HOME + "/Textures/" + n)
    for k, ext, c, group in (("Offset", "exr", CT.TC_HDR, E.TextureGroup.TEXTUREGROUP_16_BIT_DATA), ("Turn", "png", CT.TC_VECTOR_DISPLACEMENTMAP, E.TextureGroup.TEXTUREGROUP_8_BIT_DATA)):
        n = "T_PD_NerveKnot_" + k; t = take(SRC + "tex/%s.%s" % (n, ext), "/Textures", n)
        # The group first: setting it puts mips and filter back to those of the group.
        want = dict(lod_group=group, srgb=False, compression_settings=c, mip_gen_settings=E.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True, filter=E.TextureFilter.TF_NEAREST, power_of_two_mode=E.TexturePowerOfTwoSetting.NONE)
        for key, v in want.items(): t.set_editor_property(key, v)
        for key, v in want.items(): bad(t.get_editor_property(key) == v, "%s: %s is %s" % (n, key, t.get_editor_property(key)))
        size = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]; bad(size == INFO["texture"], "%s is %s, wanted %s" % (n, size, INFO["texture"])); save(HOME + "/Textures/" + n)


def sounds():
    cls = load("/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"); bad(cls, "sound class")
    for n in ("Turn", "Alarm", "Research", "Fall", "Wake"):
        w = take(SRC + "sounds/S_PD_Knot_%s.wav" % n, "/Sounds", "S_PD_Knot_" + n); w.set_editor_property("sound_class_object", cls); save(HOME + "/Sounds/S_PD_Knot_" + n)
    name = "SC_PD_NerveKnot"; path = HOME + "/Sounds/" + name
    a = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Sounds", E.SoundConcurrency, E.SoundConcurrencyFactory())
    s = a.get_editor_property("concurrency"); s.set_editor_property("max_count", 6); s.set_editor_property("resolution_rule", E.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST); a.set_editor_property("concurrency", s); save(path)


# ------------------------------------------------------------------------------------------------ materials
CODE = open(HERE + "knot.hlsl").read()
for k, v in dict(WIDTH=INFO["texture"][0], BLOCKS=INFO["blocks"], ROWS=INFO["rows"], WEDGE_FROM=INFO["wedge"][0], WEDGE_TO=INFO["wedge"][1]).items(): CODE = re.sub(r"\b%s\b" % k, str(v), CODE)
MOVE = CODE + "return K.Moved(Pose, Alarm.xyz, Light, Red);"
TURN = CODE + """
float3 N0 = Parameters.TangentToWorld[2], T0 = Parameters.TangentToWorld[0];
float3 N = normalize(TransformLocalVectorToWorld(Parameters, K.Normal(Pose, Alarm.xyz)));
// The tangent turns with the normal, by the shortest way.
float3 Axis = cross(N0, N); float Cos = dot(N0, N); WorldT = T0;
if (Cos > -0.98) { WorldT = T0 * Cos + cross(Axis, T0) + Axis * dot(Axis, T0) / (1 + Cos); }
return N;
"""
RELIEF = """
float3 N = normalize(WorldN), T = normalize(WorldT - N * dot(N, WorldT));
float Hand = dot(cross(Parameters.TangentToWorld[2], Parameters.TangentToWorld[0]), Parameters.TangentToWorld[1]) < 0 ? -1 : 1;
Normal = normalize(T * Relief.x + cross(N, T) * Hand * Relief.y + N * Relief.z);
float Wither = saturate(max(Dead, Pose.w)), Face = saturate(dot(Normal, Parameters.CameraVector));
float3 Ash = lerp(float3(0.030, 0.026, 0.027), float3(0.085, 0.072, 0.066), saturate(dot(D.rgb, 4))) * lerp(0.6, 1.15, M.r * 2);
"""
SKIN = RELIEF + """
float L = max(Light, 0), Horn = Parts.r, Thread = Parts.b, Flesh = saturate(1 - Horn - Thread), Cells = M.a;
// The hard shell splits open where light passes and shows wet flesh.
float Closed = M.b * 2 - 1, Edge = Closed - 0.45 * min(L, 1.2) * Flesh, Shell = smoothstep(0.02, 0.14, Edge);
float Open = saturate(smoothstep(0.02, 0.14, Closed) - Shell) * Flesh, Rim = 1 - smoothstep(0.03, 0.13, Edge);
float Power = pow(L + 0.0001, 1.5) * (1 - Shell) * (0.10 + 1.1 * pow(Cells + 0.0001, 1.5)) * 1.15 + pow(L + 0.0001, 1.25) * smoothstep(-0.30, 0, Edge) * Rim * 1.5
	+ pow(L + 0.0001, 1.7) * smoothstep(-0.75, 0, Edge) * Rim * (0.12 + Cells) * 1.15 + L * Shell * D.a * 1.6;
// The thread glows most where one looks straight at it, so it stays round.
Power = Flesh * Power + Horn * L * Cells * 0.55 + Thread * pow(L + 0.0001, 1.35) * pow(Face + 0.0001, 1.8) * Cells * 2.1;
Glow = lerp(GlowColour, AlarmColour, saturate(max(Red, Thread))) * Power * GlowStrength * (1 - Wither);
Rough = lerp(lerp(M.r, 0.25, Open), 0.93, Wither); Metal = lerp(M.g * (1 - Open), 0, Wither); Spec = lerp(0.5, 0.08, Wither);
return lerp(lerp(D.rgb, float3(0.030, 0.006, 0.038), Open) * Lift, Ash, Wither);
"""
# The glass of the knot: clear in the middle, black and polished at the rim, veins of flesh on it. A dead one is grey and closed.
GLASS = RELIEF + """
Rough = lerp(0.06, 0.93, Wither); Metal = 0; Spec = lerp(0.6, 0.08, Wither); Glow = 0;
Opacity2 = lerp(saturate(lerp(0.85, 0.14, smoothstep(0.10, 0.70, Face)) + 0.6 * M.a), 1, Wither);
return lerp(D.rgb * Lift, Ash, Wither);
"""
OUTS = [("Normal", F3), ("Rough", F1), ("Metal", F1), ("Spec", F1), ("Glow", F3)]


def scalar(g, name, value): return g.node(E.MaterialExpressionScalarParameter, -900, parameter_name=name, default_value=value)


def flesh(name, moves, glass=False):
    more = dict(blend_mode=E.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=E.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING) if glass else dict(blend_mode=E.BlendMode.BLEND_OPAQUE)
    g = Graph(name, dict(more, tangent_space_normal=False))
    zero = g.node(E.MaterialExpressionConstant, -900, r=0.0)
    if moves:
        place = g.node(E.MaterialExpressionTextureCoordinate, -1700, coordinate_index=1); maps, data = [], {}
        for k in ("Offset", "Turn"): maps.append(g.node(E.MaterialExpressionTextureObjectParameter, -1700, parameter_name=k, texture=load(HOME + "/Textures/T_PD_NerveKnot_" + k), sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR))
        for n, slot in (("Pose", 20), ("LastPose", 24), ("Alarm", 28), ("LastAlarm", 32)):
            p = g.node(E.MaterialExpressionVectorParameter, -1700, parameter_name=n, default_value=E.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=slot)
            full = g.node(E.MaterialExpressionAppendVector, -1500); g.wire(p, "", full, "A"); g.wire(p, "A", full, "B"); data[n] = full
        given = [("OffsetMap", maps[0], ""), ("TurnMap", maps[1], ""), ("Place", place, "")]; moved = []
        for n, last in (("Now", ""), ("Last frame", "Last")):
            c = g.custom(MOVE, F3, given + [("Pose", data[last + "Pose"], ""), ("Alarm", data[last + "Alarm"], "")], -1200, [("Light", F1), ("Red", F1)], "Movement: " + n)
            w = g.node(E.MaterialExpressionTransform, -1000, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            g.wire(c, "return", w, ""); moved.append((c, w))
        switch = g.node(E.MaterialExpressionPreviousFrameSwitch, -800); g.wire(moved[0][1], "", switch, "Current Frame"); g.wire(moved[1][1], "", switch, "Previous Frame")
        if not E.NomadicDeployEditorLibrary.connect_world_position_offset(switch, ""): out["errors"].append(g.path + ": offset")
        turn = g.custom(TURN, F3, given + [("Pose", data["Pose"], ""), ("Alarm", data["Alarm"], "")], -1200, [("WorldT", F3)], "Normal and tangent of this moment"); made = []
        for src, pin in ((moved[0][0], "Light"), (moved[0][0], "Red"), (turn, "return"), (turn, "WorldT"))[2 if glass else 0:]:
            v = g.node(E.MaterialExpressionVertexInterpolator, -800); g.wire(src, pin, v, ""); made.append(v)
        light, red, normal, tangent = [zero, zero] * glass + made; pose = data["Pose"]
    else:
        light, red, normal, tangent = zero, zero, g.node(E.MaterialExpressionVertexNormalWS, -900), g.node(E.MaterialExpressionVertexTangentWS, -900)
        pose = g.node(E.MaterialExpressionConstant4Vector, -900, constant=E.LinearColor(0, 0, 0, 1))
    d, n, m = (g.node(E.MaterialExpressionTextureSampleParameter2D, -900, parameter_name=k, texture=load(HOME + "/Textures/T_PD_NerveKnot_" + k), sampler_type=t)
               for k, t in (("D", ST.SAMPLERTYPE_COLOR), ("N", ST.SAMPLERTYPE_NORMAL), ("M", ST.SAMPLERTYPE_MASKS)))
    given = [("D", d, "RGBA"), ("Relief", n, "RGB"), ("M", m, "RGBA"), ("WorldN", normal, ""), ("WorldT", tangent, ""), ("Pose", pose, ""), ("Lift", scalar(g, "Lift", 1.5), ""), ("Dead", scalar(g, "Dead", 0.0 if moves else 1.0), "")]
    if glass:
        s = g.custom(GLASS, F3, given, -400, OUTS + [("Opacity2", F1)], "Glass"); g.prop(s, "Opacity2", MP.MP_OPACITY)
    else:
        colours = [g.node(E.MaterialExpressionVectorParameter, -900, parameter_name=k, default_value=E.LinearColor(*c, 1)) for k, c in (("GlowColour", (0.42, 0.035, 0.85)), ("AlarmColour", (0.85, 0.012, 0.016)))]; parts = g.node(E.MaterialExpressionVertexColor, -900)
        s = g.custom(SKIN, F3, given + [("Light", light, ""), ("Red", red, ""), ("GlowColour", colours[0], ""), ("AlarmColour", colours[1], ""), ("Parts", parts, ""), ("GlowStrength", scalar(g, "GlowStrength", 1.6), "")], -400, OUTS, "Skin")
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
    flesh("M_PD_NerveKnot", True); flesh("M_PD_NerveKnot_Glass", True, True); flesh("M_PD_NerveKnot_Husk", False)
    for k in ("", "_Glass", "_Husk"): instance("MI_PD_NerveKnot" + k, "M_PD_NerveKnot" + k, {})


# ------------------------------------------------------------------------------------------------ meshes
SM = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)
SCREENS = (1.0, 0.45, 0.22, 0.10)


def meshes():
    E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    rest, every = INFO["rest_box"], INFO["all_box"]; low = [max(0, rest[0][i] - every[0][i]) + 10 for i in range(3)]; high = [max(0, every[1][i] - rest[1][i]) + 10 for i in range(3)]
    for name, material, moves in (("SM_PD_NerveKnot", ["MI_PD_NerveKnot", "MI_PD_NerveKnot_Glass"], True), ("SM_PD_NerveKnot_Husk", ["MI_PD_NerveKnot_Husk"], False)):
        o = E.FbxImportUI(); levels = len(MESH["levels"])
        for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=E.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False).items(): o.set_editor_property(k, v)
        d = o.get_editor_property("static_mesh_import_data")
        for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False, build_nanite=False, import_uniform_scale=100.0,
                         vertex_color_import_option=E.VertexColorImportOption.REPLACE, normal_import_method=E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items(): d.set_editor_property(k, v)
        path = HOME + "/" + name
        if os.environ.get("PDK_FRESH") and A.does_asset_exist(path): A.delete_asset(path)       # importing over a mesh with levels can leave empty ones
        mesh = take(SRC + "fbx/%s.fbx" % name, "", name, o)
        if not mesh: continue
        for k in range(1, levels): bad(SM.import_lod(mesh, k, SRC + "fbx/%s_LOD%d.fbx" % (name, k)) == k, "%s level %d" % (name, k))
        for k in range(levels):
            s = SM.get_lod_build_settings(mesh, k)
            for key, v in dict(use_full_precision_u_vs=True, remove_degenerates=False, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items(): s.set_editor_property(key, v)
            SM.set_lod_build_settings(mesh, k, s)
        slots = mesh.get_editor_property("static_materials"); names = [str(x.get_editor_property("material_slot_name")) for x in slots]; bad(names == ["Knot", "KnotGlass"][:len(material)], "%s has the slots %s" % (name, names))
        mesh.set_editor_property("static_materials", [E.StaticMaterial(load(HOME + "/Materials/" + m), s.get_editor_property("material_slot_name")) for m, s in zip(material, slots)])
        mesh.set_editor_property("light_map_coordinate_index", 0); mesh.set_editor_property("support_ray_tracing", False)
        if moves: mesh.set_editor_property("positive_bounds_extension", E.Vector(*high)); mesh.set_editor_property("negative_bounds_extension", E.Vector(*low))
        body = mesh.get_editor_property("body_setup"); body.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")); bad(hulls == (MESH["hulls"] if moves else 0), "%s has %d hulls" % (name, hulls))
        bad(SM.set_lod_screen_sizes(mesh, SCREENS[:levels]), name + " screen sizes"); save(path); verify(mesh, name, levels, hulls)


def verify(mesh, name, levels, hulls):
    """Every corner of every level must lie where its column of the textures belongs: the columns are checked against the shape that build_knot.py and movement.py stored."""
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


try:
    for step in ("textures", "sounds", "materials", "meshes"):
        if step in ONLY: globals()[step]()
except Exception:
    out["errors"].append(traceback.format_exc())
for k, v in out.items():
    if k != "saved": log(k, v)
log("saved", len(out["saved"])); log("PDK_DONE errors=%d" % len(out["errors"]))
