"""Mesh, animation textures and materials of the egg (headless, can be run again): bash ue.sh ue_egg_assets.py, after build_egg.py and write_textures.py.
Report: Saved/PurpleFaction/base/egg/ue_egg_assets.log"""
import json, os, traceback
import unreal
R = "D:/UE5Projects/RTS_Survival/"
exec(compile(open(R + "Source/Tools/PurpleDeathGrowth/build_assets.py").read().split("\ndef common(g):")[0], "build_assets.py", "exec"))
SRC, HERE = R + "Saved/PurpleFaction/base/egg/", R + "Source/Tools/PurpleDeathBase/egg/"
HOME = "/Game/RTS_Survival/Buildings/PurpleDeath/Egg"
INFO = json.load(open(SRC + "manifest.json"))
SM = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)
log = lambda *a: E.log("PDEGG " + " ".join(str(x) for x in a))
load = lambda p: E.load_asset(p)


def bad(ok, what):
    if not ok: out["errors"].append(what)
    return ok


def take(file, folder, name, options=None):
    task = E.AssetImportTask()
    for k, v in dict(filename=SRC + file, destination_path=HOME + folder, destination_name=name, automated=True, replace_existing=True, save=False, options=options).items(): task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task]); a = load(HOME + folder + "/" + name); bad(a, "import " + name); return a


def textures():
    for name in ("T_PD_Egg_Offset", "T_PD_Egg_Normal"):
        t = take(name + ".exr", "/Textures", name)
        # The group comes first, because setting it resets the levels and the filter.
        for k, v in dict(lod_group=E.TextureGroup.TEXTUREGROUP_16_BIT_DATA, srgb=False, compression_settings=E.TextureCompressionSettings.TC_HDR, mip_gen_settings=E.TextureMipGenSettings.TMGS_NO_MIPMAPS, filter=E.TextureFilter.TF_NEAREST, never_stream=True,
                         power_of_two_mode=E.TexturePowerOfTwoSetting.NONE, address_x=E.TextureAddress.TA_CLAMP, address_y=E.TextureAddress.TA_CLAMP).items(): t.set_editor_property(k, v)
        bad((t.blueprint_get_size_x(), t.blueprint_get_size_y()) == (INFO["vertices"], INFO["rows"]), "%s is %d x %d" % (name, t.blueprint_get_size_x(), t.blueprint_get_size_y()))
        save(HOME + "/Textures/" + name)


SKIN = """
float3 Colour = C * C;                                   // stored as its square root
float3 Raw = lerp(Colour, RawColour, 0.93);
float3 Skin = lerp(Raw, Colour, saturate(Ripe)) * Lift;
float Wither = saturate(Dead);
Rough = lerp(RoughWet, 0.93, Wither); Spec = lerp(0.45, 0.08, Wither);
Glow = Skin * ShadeLift * (1 - Wither);                  // as the skin of the Heart: shade is never black
return lerp(Skin, float3(0.045, 0.038, 0.037), Wither);
"""


def material():
    g = Graph("M_PD_Egg", dict(blend_mode=E.BlendMode.BLEND_OPAQUE, tangent_space_normal=False))
    scalar = lambda name, value, x=-1600: g.node(E.MaterialExpressionScalarParameter, x, parameter_name=name, default_value=value)
    def slot(name, index):
        p = g.node(E.MaterialExpressionVectorParameter, -1600, parameter_name=name, default_value=E.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=index)
        a = g.node(E.MaterialExpressionAppendVector, -1450); g.wire(p, "", a, "A"); g.wire(p, "A", a, "B"); return p, a
    maps = []
    for name in ("Offset", "Normal"):
        maps.append(g.node(E.MaterialExpressionTextureObjectParameter, -1600, parameter_name=name + "Texture", texture=load(HOME + "/Textures/T_PD_Egg_" + name), sampler_type=LINEAR))
    uv, now, colour = g.node(E.MaterialExpressionTextureCoordinate, -1600), g.node(E.MaterialExpressionTime, -1600), g.node(E.MaterialExpressionVertexColor, -1600)
    clip, blend = slot("Clip", 28)[1], slot("Blend", 32)[1]
    seconds, sink = scalar("BlendSeconds", 0.25), scalar("SinkCm", 0.0)
    sag = g.node(E.MaterialExpressionVectorParameter, -1600, parameter_name="Sag", default_value=E.LinearColor(0, 0, 0, 0))
    code, made = open(HERE + "egg_vat.hlsl").read(), []
    # The clock runs in the shader and Time knows the last frame by itself; the sinking of the Heart comes from outside and has a slot for each.
    for name, index in (("Pose", 20), ("LastPose", 24)):
        pose = slot(name, index)[0]
        c = g.custom(code, F3, [("OffsetTexture", maps[0], ""), ("NormalTexture", maps[1], ""), ("UV", uv, ""), ("Now", now, ""), ("Clip", clip, ""), ("Blend", blend, ""), ("BlendSeconds", seconds, ""),
                                ("Sag", sag, ""), ("SinkCm", sink, ""), ("Dead", pose, "A")], -1200, [("Ripe", F1), ("Normal", F3)], "Egg shape, " + name)
        w = g.node(E.MaterialExpressionTransform, -1000, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        g.wire(c, "return", w, ""); made.append((c, w, pose))
    switch = g.node(E.MaterialExpressionPreviousFrameSwitch, -800); g.wire(made[0][1], "", switch, "Current Frame"); g.wire(made[1][1], "", switch, "Previous Frame")
    bad(E.NomadicDeployEditorLibrary.connect_world_position_offset(switch, ""), "offset")
    ripe, normal = g.node(E.MaterialExpressionVertexInterpolator, -800), g.node(E.MaterialExpressionVertexInterpolator, -800)
    g.wire(made[0][0], "Ripe", ripe, ""); g.wire(made[0][0], "Normal", normal, "")
    turn = g.node(E.MaterialExpressionTransform, -600, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    unit = g.node(E.MaterialExpressionNormalize, -450); g.wire(normal, "", turn, ""); g.wire(turn, "", unit, "VectorInput"); g.prop(unit, "", MP.MP_NORMAL)
    raw = g.node(E.MaterialExpressionVectorParameter, -900, parameter_name="RawColour", default_value=E.LinearColor(0.040, 0.006, 0.022, 1))
    s = g.custom(SKIN, F3, [("C", colour, ""), ("Ripe", ripe, ""), ("RawColour", raw, ""), ("Dead", made[0][2], "A"), ("Lift", scalar("Lift", 1.0, -900), ""), ("RoughWet", scalar("RoughWet", 0.3, -900), ""),
                            ("ShadeLift", scalar("ShadeLift", 0.15, -900), "")], -400, [("Rough", F1), ("Spec", F1), ("Glow", F3)], "Skin")
    for pin, p in (("return", MP.MP_BASE_COLOR), ("Rough", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR), ("Glow", MP.MP_EMISSIVE_COLOR)): g.prop(s, pin, p)
    g.finish()


def instances():
    for name, cup in [("MI_PD_Egg", None)] + [("MI_PD_Egg_Heart" + k, INFO["cups"][k]) for k in "ABC"]:
        path = HOME + "/Materials/" + name
        m = load(path) if A.does_asset_exist(path) else TOOLS.create_asset(name, HOME + "/Materials", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(m, load(HOME + "/Materials/M_PD_Egg"))
        if cup:                                              # sinks with its cup when the Heart dies
            MEL.set_material_instance_vector_parameter_value(m, "Sag", E.LinearColor(*cup["Sag"], 0)); MEL.set_material_instance_scalar_parameter_value(m, "SinkCm", 260.0)
            got = MEL.get_material_instance_vector_parameter_value(m, "Sag"); bad(abs(got.b - cup["Sag"][2]) < 1e-3, name + " Sag")
        MEL.update_material_instance(m); save(path)


def mesh():
    E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    o = E.FbxImportUI()
    for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=E.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False).items(): o.set_editor_property(k, v)
    d = o.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, remove_degenerates=False, build_nanite=False, import_uniform_scale=100.0, vertex_color_import_option=E.VertexColorImportOption.REPLACE,
                     normal_import_method=E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items(): d.set_editor_property(k, v)
    m = take("SM_PD_Egg.fbx", "", "SM_PD_Egg", o)
    s = SM.get_lod_build_settings(m, 0)
    for k, v in dict(use_full_precision_u_vs=True, remove_degenerates=False, recompute_normals=False, recompute_tangents=True, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items(): s.set_editor_property(k, v)
    SM.set_lod_build_settings(m, 0, s); SM.remove_collisions(m)
    m.set_editor_property("static_materials", [E.StaticMaterial(load(HOME + "/Materials/MI_PD_Egg"), x.get_editor_property("material_slot_name")) for x in m.get_editor_property("static_materials")])
    # Below: an egg of the Heart sinks with it.
    m.set_editor_property("positive_bounds_extension", E.Vector(90, 130, 90)); m.set_editor_property("negative_bounds_extension", E.Vector(90, 130, 480))
    m.set_editor_property("light_map_coordinate_index", 0); m.set_editor_property("support_ray_tracing", False); save(HOME + "/SM_PD_Egg"); verify(m)


def verify(m):
    """The mesh in the game must have the vertices of the textures: same place, same column, same colour."""
    bad((SM.get_number_verts(m, 0), m.get_num_triangles(0)) == (INFO["vertices"], INFO["triangles"]), "%d vertices, %d triangles" % (SM.get_number_verts(m, 0), m.get_num_triangles(0)))
    b = m.get_bounding_box(); box = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]; log("box", [round(x) for x in box])
    q = E.GeometryScript_MeshQueries; first = lambda x, c: [v for v in x if isinstance(v, c)]
    back, r = E.DynamicMesh(), E.GeometryScriptMeshReadLOD(); r.lod_type, r.lod_index = E.GeometryScriptLODType.RENDER_DATA, 0
    E.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(m, back, E.GeometryScriptCopyMeshFromAssetOptions(), r)
    points = json.load(open(SRC + "check.json")); far, columns = 0.0, set()
    for t in range(q.get_num_triangle_i_ds(back)):
        for p, uv in zip(first(q.get_triangle_positions(back, t), E.Vector), first(q.get_triangle_u_vs(back, 0, t), E.Vector2D)):
            c = int(uv.x * INFO["vertices"]); columns.add(c); w = points[c]; far = max(far, abs(p.x - w[0]), abs(p.y - w[1]), abs(p.z - w[2]))
    log("columns", len(columns), "farthest from the bake", round(far, 4), "cm"); bad(len(columns) == INFO["vertices"] and far < 0.05, "columns %d, far %.3f" % (len(columns), far))


try:
    for step in (textures, material, instances, mesh): step()
except Exception: out["errors"].append(traceback.format_exc())
for k, v in out.items():
    if k != "saved": log(k, v)
log("saved", len(out["saved"])); log("PDEGG_DONE errors=%d" % len(out["errors"]))
