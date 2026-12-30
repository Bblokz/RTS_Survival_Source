"""Textures, sounds, materials and meshes of the Glass Kiln and its bow (headless, can be run again): bash ue.sh ue_kiln_assets.py, after meshes.sh and kiln_sounds.py
PDK_ONLY=textures,sounds,materials,body,spine,bow takes some of them. Report: Saved/PurpleFaction/base/kiln/ue_kiln_assets.log"""
import json, os, traceback
import unreal
R = "D:/UE5Projects/RTS_Survival/"
exec(compile(open(R + "Source/Tools/PurpleDeathGrowth/build_assets.py").read().split("\ndef common(g):")[0], "build_assets.py", "exec"))
SRC = R + "Saved/PurpleFaction/base/kiln/"                                                             # after the helper, which has a SRC of its own
HOME = "/Game/RTS_Survival/Buildings/PurpleDeath/GlassKiln"                                            # Graph writes in HOME
STEPS = ("textures", "sounds", "materials", "body", "spine", "bow"); ONLY = [s for s in os.environ.get("PDK_ONLY", ",".join(STEPS)).split(",") if s]
BODY, BOW = json.load(open(SRC + "body_info.json")), json.load(open(SRC + "bow_info.json"))
CT, ST = E.TextureCompressionSettings, E.MaterialSamplerType
log = lambda *a: E.log("PDKILN " + " ".join(str(x) for x in a))
load = lambda p: E.load_asset(p)


def bad(ok, what):
    if not ok: out["errors"].append(what)
    return ok


def take(file, folder, name, options=None):
    task = E.AssetImportTask()
    for k, v in dict(filename=SRC + file, destination_path=HOME + folder, destination_name=name, automated=True, replace_existing=True, save=False, options=options).items(): task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task]); a = load(HOME + folder + "/" + name); bad(a, "import " + name); return a


def textures():
    for part in ("GlassKiln", "HornBow"):
        for k, srgb, c in (("D", True, CT.TC_DEFAULT), ("N", False, CT.TC_NORMALMAP), ("M", False, CT.TC_MASKS), ("L", False, CT.TC_MASKS)):
            n = "T_PD_%s_%s" % (part, k); t = take("tex/%s.png" % n, "/Textures", n)
            t.set_editor_property("srgb", srgb); t.set_editor_property("compression_settings", c); t.set_editor_property("flip_green_channel", False); save(HOME + "/Textures/" + n)


def sounds():
    cls = load("/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"); bad(cls, "sound class"); shots = []
    for n in ("Draw", "Shot", "Shot_T2", "Shot_T3", "Sleep", "Death"):
        w = take("sounds/S_PD_Kiln_%s.wav" % n, "/Sounds", "S_PD_Kiln_" + n); w.set_editor_property("sound_class_object", cls); save(HOME + "/Sounds/S_PD_Kiln_" + n); shots += [w] if "Shot" in n else []
    path = HOME + "/Sounds/Cue_PD_HornBowShot"
    if not A.does_asset_exist(path):
        f = E.SoundCueFactoryNew(); f.set_editor_property("initial_sound_waves", shots); c = TOOLS.create_asset("Cue_PD_HornBowShot", HOME + "/Sounds", E.SoundCue, f); c.set_editor_property("sound_class_object", cls); save(path)
    path = HOME + "/Sounds/SC_PD_GlassKiln"
    a = load(path) if A.does_asset_exist(path) else TOOLS.create_asset("SC_PD_GlassKiln", HOME + "/Sounds", E.SoundConcurrency, E.SoundConcurrencyFactory())
    s = a.get_editor_property("concurrency"); s.set_editor_property("max_count", 4); s.set_editor_property("resolution_rule", E.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST); a.set_editor_property("concurrency", s); save(path)


# ------------------------------------------------------------------------------------------------ material: one for body, bow, flying spine and husk
SKIN = """
// State: x = purple charge, y = red light (bud of the bow, embers of the body), z = withering, w = breath.
// M: roughness, glow of the embers, shade. L: grooves, bud, embers; the light is stored at half strength.
float Wither = saturate(max(Dead, State.z)), Flesh = saturate((M.r - 0.17) * 20);
float3 Alive = D * Lift;
float3 Ash = lerp(D * Lift * 0.7 + 0.004, lerp(float3(0.030, 0.026, 0.027), float3(0.085, 0.072, 0.066), saturate(dot(D, 8))), Flesh);
Rough = lerp(M.r, lerp(0.42, 0.93, Flesh), Wither); Spec = lerp(0.5, 0.12, Wither * Flesh); Occlusion = M.b;
// Strong light turns paler in its middle.
float3 Purple = L.r * 2 * saturate(State.x) * lerp(PurpleLight, float3(0.80, 0.42, 1.0), saturate(L.r * 2 - 0.9) * 0.6);
float3 Red = (L.g + L.b) * 2 * saturate(State.y) * RedLight;
Glow = Alive * ShadeLift * M.b * (1 - Wither) + (Purple * PurpleGlow + Red * RedGlow) * (1 - Wither);
return lerp(Alive, Ash, Wither) * lerp(0.6, 1, M.b);
"""
OUTS = [("Rough", F1), ("Spec", F1), ("Glow", F3), ("Occlusion", F1)]


def scalar(g, name, value): return g.node(E.MaterialExpressionScalarParameter, -900, parameter_name=name, default_value=value)


def materials():
    g = Graph("M_PD_GlassKiln", dict(blend_mode=E.BlendMode.BLEND_OPAQUE, used_with_skeletal_mesh=True, used_with_niagara_mesh_particles=True))
    p = g.node(E.MaterialExpressionVectorParameter, -1500, parameter_name="State", default_value=E.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=20)
    state = g.node(E.MaterialExpressionAppendVector, -1300); g.wire(p, "", state, "A"); g.wire(p, "A", state, "B")
    d, n, m, l = (g.node(E.MaterialExpressionTextureSampleParameter2D, -900, parameter_name=k, texture=load(HOME + "/Textures/T_PD_GlassKiln_" + k), sampler_type=t) for k, t in (("D", ST.SAMPLERTYPE_COLOR), ("N", ST.SAMPLERTYPE_NORMAL), ("M", ST.SAMPLERTYPE_MASKS), ("L", ST.SAMPLERTYPE_MASKS)))
    purple, red = (g.node(E.MaterialExpressionVectorParameter, -900, parameter_name=k, default_value=E.LinearColor(*c, 1)) for k, c in (("PurpleLight", (.36, .022, .80)), ("RedLight", (.62, .010, .006))))
    s = g.custom(SKIN, F3, [("D", d, "RGB"), ("M", m, "RGB"), ("L", l, "RGB"), ("State", state, ""), ("PurpleLight", purple, ""), ("RedLight", red, ""), ("Lift", scalar(g, "Lift", 1.5), ""), ("ShadeLift", scalar(g, "ShadeLift", .15), ""),
                            ("PurpleGlow", scalar(g, "PurpleGlow", 5.0), ""), ("RedGlow", scalar(g, "RedGlow", 3.0), ""), ("Dead", scalar(g, "Dead", 0.0), "")], -400, OUTS, "Skin of the Glass Kiln")
    for pin, q in (("return", MP.MP_BASE_COLOR), ("Rough", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR), ("Occlusion", MP.MP_AMBIENT_OCCLUSION)): g.prop(s, pin, q)
    g.prop(n, "RGB", MP.MP_NORMAL)
    # The upper body swells a little when it breathes in; the second UV says how much. On the bow it is 0.
    soft, normal = g.node(E.MaterialExpressionTextureCoordinate, -900, coordinate_index=1), g.node(E.MaterialExpressionVertexNormalWS, -900)
    breath = g.custom("return N * (Soft.x * State.w * BreathCm);", F3, [("N", normal, ""), ("Soft", soft, ""), ("State", state, ""), ("BreathCm", scalar(g, "BreathCm", 7.0), "")], -400, (), "Breath")
    bad(E.NomadicDeployEditorLibrary.connect_world_position_offset(breath, ""), "offset"); g.finish(); bad(MEL.has_material_usage(g.m, E.MaterialUsage.MATUSAGE_SKELETAL_MESH), "usage skeletal")
    for part in ("GlassKiln", "HornBow"):
        for end in ("", "_Husk"):
            name = "MI_PD_" + part + end; path = HOME + "/Materials/" + name; i = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Materials", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(i, g.m)
            for k in "DNML": MEL.set_material_instance_texture_parameter_value(i, k, load(HOME + "/Textures/T_PD_%s_%s" % (part, k)))
            MEL.set_material_instance_scalar_parameter_value(i, "Dead", 1.0 if end else 0.0); bad(abs(MEL.get_material_instance_scalar_parameter_value(i, "Dead") - (1.0 if end else 0.0)) < .01, name + " Dead"); MEL.update_material_instance(i); save(path)


# ------------------------------------------------------------------------------------------------ meshes
SM = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)


def still(name, material, tris, hulls, screens, room):
    E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0"); o = E.FbxImportUI()
    for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=E.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False).items(): o.set_editor_property(k, v)
    d = o.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False, build_nanite=False, import_uniform_scale=100.0, normal_import_method=E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items(): d.set_editor_property(k, v)
    path = HOME + "/" + name
    if A.does_asset_exist(path): A.delete_asset(path)                                          # importing over a mesh with levels can leave empty ones
    mesh = take("fbx/%s.fbx" % name, "", name, o)
    if not mesh: return
    s = SM.get_lod_build_settings(mesh, 0); s.set_editor_property("distance_field_resolution_scale", 0.0); SM.set_lod_build_settings(mesh, 0, s)      # or every level computes the distance field again, for minutes
    for k in range(1, len(tris)): bad(SM.import_lod(mesh, k, SRC + "fbx/%s_LOD%d.fbx" % (name, k)) == k, "%s level %d" % (name, k))
    for k in range(len(tris)):
        s = SM.get_lod_build_settings(mesh, k)
        for key, v in dict(use_full_precision_u_vs=False, remove_degenerates=False, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items(): s.set_editor_property(key, v)
        SM.set_lod_build_settings(mesh, k, s)
    mesh.set_editor_property("static_materials", [E.StaticMaterial(load(HOME + "/Materials/" + material), s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")])
    mesh.set_editor_property("light_map_coordinate_index", 0); mesh.set_editor_property("support_ray_tracing", False)
    if room: mesh.set_editor_property("positive_bounds_extension", E.Vector(room, room, room)); mesh.set_editor_property("negative_bounds_extension", E.Vector(room, room, 0))
    body = mesh.get_editor_property("body_setup"); body.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX); got = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems"))
    bad(got == hulls, "%s has %d hulls" % (name, got)); bad(SM.set_lod_screen_sizes(mesh, screens), name + " screen sizes"); save(path)
    have, b = [mesh.get_num_triangles(k) for k in range(len(tris))], mesh.get_bounding_box(); bad(all(0 <= w - h <= 3 for h, w in zip(have, tris)), "%s triangles %s, wanted %s" % (name, have, tris)); bad(len(mesh.static_materials) == 1, name + " slots")
    log(name, "tris", have, "uv", SM.get_num_uv_channels(mesh, 0), "hulls", got, "box", [round(x) for x in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])


def body(): still("SM_PD_GlassKiln", "MI_PD_GlassKiln", BODY["levels"], BODY["hulls"], (1.0, 0.45, 0.22, 0.10), 10)


def spine():
    still("SM_PD_KilnSpine", "MI_PD_HornBow", BOW["spine_levels"], 0, (1.0, 0.2, 0.08), 0); b = load("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_Needle").get_bounding_box()
    log("the needle of the Quill Walker, for its axes:", [round(x) for x in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])


def bow():
    """The functions of the unit meshes, with the names and places of this one."""
    code = open(R + "Source/Tools/PurpleDeathUnits/models/import_units.py").read(); code = code[:code.index("\nfor name in UNITS:")]; os.environ.setdefault("PDU_UNITS", "Crawler"); os.environ["PDU_STEPS"] = "none"; space = dict(__name__="kiln"); exec(compile(code, "import_units.py", "exec"), space)
    names = dict(SK="SK_PD_HornBow", SKEL="SKEL_PD_HornBow", SEED="SK_PD_HornBow_Seed"); space["asset"] = lambda unit, kind: HOME + "/" + names[kind]; space["material"] = lambda unit, slot: HOME + "/Materials/MI_PD_HornBow"
    # It bends: the drawn cords reach back, the horns swing up and down.
    space["SCREEN"], space["BODIES"], space["ROOM"] = dict(Bow=(1.0, .45, .22, .10)), {}, dict(Bow=((60, 60, 250), (60, 60, 250)))
    if A.does_asset_exist(HOME + "/SK_PD_HornBow"): A.delete_asset(HOME + "/SK_PD_HornBow")
    d = json.load(open(SRC + "bow.json")); space["mesh_asset"]("Bow", d); out["errors"] += space["fails"]; mesh = load(HOME + "/SK_PD_HornBow")
    if not bad(mesh, "bow"): return
    b = mesh.get_bounds(); log("bow", mesh.get_name(), "middle", b.origin, "half size", b.box_extent, "materials", [m.material_interface.get_name() for m in mesh.materials])
    bad([m.material_interface.get_name() for m in mesh.materials] == ["MI_PD_HornBow"], "material of the bow")


try:
    for step in STEPS:
        if step in ONLY: globals()[step]()
except Exception: out["errors"].append(traceback.format_exc())
for k, v in out.items():
    if k != "saved": log(k, v)
log("saved", len(out["saved"])); log("PDKILN_DONE errors=%d" % len(out["errors"]))
