"""Builds the materials and meshes of the three units without a body. Run by run_ue.sh, headless.   PDC_STEPS=masters: M_PD_Cloud* (a process of its own, no instance loaded); fog: only M_PD_CloudFog, the same way;
instances: MI_PD_<Unit>_<Slot>; meshes: SM_PD_<Unit>. Writes only these, below /Game/RTS_Survival/Units/PurpleDeath."""
import json
import os
import sys
import traceback

TOOLS_DIR = "D:/UE5Projects/RTS_Survival/Source/Tools/"
HERE = TOOLS_DIR + "PurpleDeathUnits/clouds"
sys.dont_write_bytecode = True
sys.path[:0] = [HERE, TOOLS_DIR + "PurpleDeathGrowth", TOOLS_DIR + "PurpleDeathGrowth/glass"]
for k in ("PD_LIVE", "PD_TRIAL", "PD_ONLY"):
    os.environ.pop(k, None)
import unreal as E
import build_wet_look as B
import cloud_shader as S

HOME = "/Game/RTS_Survival/Units/PurpleDeath"
SHARED = HOME + "/Shared"
DATA = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/"
STEPS = os.environ.get("PDC_STEPS", "instances,meshes").split(",")
A, MEL, MP, errors = E.EditorAssetLibrary, E.MaterialEditingLibrary, E.MaterialProperty, B.out["errors"]
TYPE = {1: B.F1, 2: B.F2, 3: B.F3, 4: B.F4}
FROM, TO, POS = E.MaterialVectorCoordTransformSource, E.MaterialVectorCoordTransform, E.MaterialPositionTransformSource
BY_GAME = "1 Set by the game"
HIGHEST = dict(Health=1, Burn=1, Dive=1, DiveShare=1, GroundKnown=1, Veil=.95, Swell=.5, Tilt=.5, Seed=100)
written = []


def check(ok, what):
    if not ok:
        errors.append(what)
    return ok


def save(path):
    check(A.save_asset(path, only_if_is_dirty=False), "save " + path)
    written.append(path)


# ------------------------------------------------------------------------------------------------ masters
def custom(g, code, ins, outs, given, text, x=-700, kind=B.F3):
    """One Custom node; what is not given becomes a parameter, shared by name between the nodes of a material."""
    wires = []
    for name, k, value in ins:
        if name not in given:
            group = BY_GAME if name in S.STATE else "2 Look"
            if k == "T":
                given[name] = g.node("TextureObjectParameter", -1500, parameter_name=name, texture=E.load_asset(B.TEX + "/T_PD_Field_Default"), sampler_type=B.LINEAR, group=group)
            elif k == 3:
                given[name] = g.node("VectorParameter", -1500, parameter_name=name, default_value=E.LinearColor(*value, 0), group=group)
            else:
                given[name] = g.scalar(name, value, group, high=HIGHEST.get(name, max(1.0, value * 4)))
        wires.append((name, given[name]))
    return g.custom(code, kind, wires, x, [(n, TYPE[k]) for n, k in outs], text)


def flat(g, src):
    n = g.node("TruncateLWC", -1100)
    g.wire(src, "", n, "")
    return n


def start(name, **props):
    using = [i.get_path_name() for i in E.ObjectIterator(E.MaterialInstanceConstant) if i.get_editor_property("parent") and i.get_editor_property("parent").get_name() == name]
    if using:
        raise RuntimeError("%s is in use by %s" % (name, using))
    g = B.Graph(SHARED, name, dict(two_sided=False, used_with_instanced_static_meshes=True, **props))
    uv = {k: g.node("TextureCoordinate", -1500, coordinate_index=k) for k in range(4)}
    at = g.node("TransformPosition", -1300, transform_source_type=POS.TRANSFORMPOSSOURCE_LOCAL, transform_type=POS.TRANSFORMPOSSOURCE_WORLD)
    g.wire(g.node("Constant3Vector", -1500, constant=E.LinearColor(0, 0, 0, 0)), "", at, "")
    given = dict(Local=g.node("LocalPosition", -1500, local_origin=E.LocalPositionOrigin.INSTANCE_PRE_SKINNING), Origin=flat(g, at), World=g.pos(True), Time=g.node("Time", -1500), Uv0=uv[0], Uv1=uv[1], Uv2=uv[2], Uv3=uv[3])
    return g, given


def bodies(name, code, ins, outs):
    g, given = start(name, blend_mode=E.BlendMode.BLEND_OPAQUE, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, tangent_space_normal=False)
    turn = g.node("Transform", -1300, transform_source_type=FROM.TRANSFORMSOURCE_WORLD, transform_type=TO.TRANSFORM_INSTANCE)
    g.wire(g.node("VertexNormalWS", -1500), "", turn, "")
    given["LocalN"] = turn
    move = custom(g, S.SWARM, S.SWARM_IN, S.SWARM_OUT, given, "Way of every body")
    g.offset(move, "return")
    paint, both = g.node("VertexColor", -1500), g.node("AppendVector", -1300)
    g.wire(paint, "", both, "A"), g.wire(paint, "A", both, "B")
    given.update(Paint=both, WorldN=g.interp(move, "NormalW"))
    k = custom(g, B.WET + code, ins, outs, given, "Surface", -300)
    for pin, p in [("return", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Glow", MP.MP_EMISSIVE_COLOR), ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR)] + ([("Metallic", MP.MP_METALLIC)] if len(outs) > 4 else []):
        g.prop(k, pin, p)
    g.finish()


def fog():
    # Under the fog of war like the other ground fogs, which are drawn before depth of field.
    g, given = start("M_PD_CloudFog", blend_mode=E.BlendMode.BLEND_TRANSLUCENT, shading_model=E.MaterialShadingModel.MSM_DEFAULT_LIT, translucency_lighting_mode=E.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL,
                     translucency_pass=E.MaterialTranslucencyPass.MTP_BEFORE_DOF, use_translucency_vertex_fog=False)
    g.m.set_editor_property("two_sided", True)
    given["WorldN"] = g.node("VertexNormalWS", -1500)
    g.offset(custom(g, S.BANK_MOVE, S.BANK_MOVE_IN, [], given, "Cloths over the ground"), "")
    k = custom(g, S.BANK % S.fog_noise(), S.BANK_IN, S.BANK_OUT, given, "Haze", -300, kind=B.F1)
    soft = g.node("DepthFade", -100)
    g.wire(k, "return", soft, "Opacity") if MEL.connect_material_expressions(k, "return", soft, "Opacity") else g.wire(k, "return", soft, "InOpacity")
    g.wire(g.scalar("SoftCm", 170.0, "2 Look", 10, 600), "", soft, "FadeDistance")
    for n, pin, p in ((k, "Colour", MP.MP_BASE_COLOR), (k, "Glow", MP.MP_EMISSIVE_COLOR), (soft, "", MP.MP_OPACITY), (g.node("Constant", -100, r=1.0), "", MP.MP_ROUGHNESS), (g.node("Constant", -100, r=0.0), "", MP.MP_SPECULAR)):
        g.prop(n, pin, p)
    g.finish()


# ------------------------------------------------------------------------------------------------ instances
def instance(unit, slot, master, numbers, colours):
    name = "MI_PD_%s_%s" % (unit, slot)
    path = "%s/%s/%s" % (HOME, unit, name)
    mi = E.load_asset(path) if A.does_asset_exist(path) else B.TOOLS.create_asset(name, HOME + "/" + unit, E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, E.load_asset(SHARED + "/" + master))
    known = [str(n) for n in MEL.get_scalar_parameter_names(mi)] + [str(n) for n in MEL.get_vector_parameter_names(mi)] + [str(n) for n in MEL.get_texture_parameter_names(mi)]
    want = [n for n in S.STATE if not (master == "M_PD_CloudFog" and n in ("Dive", "DiveTarget"))]
    check(all(n in known for n in want), "%s lacks %s" % (name, [n for n in want if n not in known]))
    MEL.clear_all_material_instance_parameters(mi)
    for k, v in numbers.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        check(abs(MEL.get_material_instance_scalar_parameter_value(mi, k) - v) < 1e-3, "%s %s" % (name, k))
    for k, v in colours.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, E.LinearColor(*v, 1))
        check(abs(MEL.get_material_instance_vector_parameter_value(mi, k).b - v[2]) < 1e-3, "%s %s" % (name, k))
    MEL.update_material_instance(mi)
    save(path)


# ------------------------------------------------------------------------------------------------ meshes
def only(result, kind):
    return next((x for x in (result if isinstance(result, tuple) else (result,)) if isinstance(x, kind)), None)


def turned_over():
    """True when Unreal wants the corners of a triangle the other way round (as in models/import_units.py)."""
    b, mesh = E.GeometryScriptSimpleMeshBuffers(), E.DynamicMesh()
    b.vertices = [E.Vector(*p) for p in ((0, 0, 0), (1, 0, 0), (0, -1, 0), (0, 0, 1))]
    b.triangles = [E.IntVector(*t) for t in ((0, 2, 1), (0, 1, 3), (1, 2, 3), (2, 0, 3))]
    E.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, 0)
    return [x for x in E.GeometryScript_MeshQueries.get_mesh_volume_area(mesh) if isinstance(x, float)][1] < 0


def dynamic(level, flip):
    mesh = E.DynamicMesh()
    for s in sorted(set(level["s"])):
        faces = [t for t, k in zip(level["t"], level["s"]) if k == s]
        index = {}
        for t in faces:
            for v in t:
                index.setdefault(v, len(index))
        ids, b = list(index), E.GeometryScriptSimpleMeshBuffers()
        b.vertices, b.normals = [E.Vector(*level["p"][v]) for v in ids], [E.Vector(*level["n"][v]) for v in ids]
        b.uv0, b.uv1, b.uv2, b.uv3 = ([E.Vector2D(*level[k][v]) for v in ids] for k in ("uv", "uv1", "uv2", "uv3"))
        b.vertex_colors = [E.LinearColor(*level["c"][v]) for v in ids]
        b.triangles = [E.IntVector(index[t[0]], index[t[2 if flip else 1]], index[t[1 if flip else 2]]) for t in faces]
        E.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, s)
    return mesh


# Room around the resting cloud in cm (above, below): trailing 5 m/s x 0.8 s, a victim 8 m away, walls of 4.5 m, slopes.
ROOM = dict(PurpleSwarm=((550, 550, 480), (550, 550, 380)), RustSwarm=((550, 550, 480), (550, 550, 380)), SporeFog=((260, 260, 480), (260, 260, 420)))
FROM_CM = dict(PurpleSwarm=(0, 1700, 4000, 6500), RustSwarm=(0, 1700, 4000, 6500), SporeFog=(0, 2000, 4500, 7500))      # camera distance from which each level is shown
editor = E.get_editor_subsystem(E.StaticMeshEditorSubsystem)


def still(unit, d):
    path, flip = "%s/%s/SM_PD_%s" % (HOME, unit, unit), turned_over()
    levels = [dynamic(q, flip) for q in d["lods"]]
    mesh = E.load_asset(path) if A.does_asset_exist(path) else None
    if not mesh:
        o = E.GeometryScriptCreateNewStaticMeshAssetOptions()
        o.enable_recompute_normals, o.enable_recompute_tangents, o.enable_nanite, o.enable_collision = False, True, False, False
        mesh = only(E.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(levels[0], path, o), E.StaticMesh)
        if not check(mesh, "mesh " + unit):
            return
    if editor.get_lod_count(mesh) != len(levels):
        r = E.EditorScriptingMeshReductionOptions()
        r.auto_compute_lod_screen_size, r.reduction_settings = False, [E.EditorScriptingMeshReductionSettings(1.0, 1.0 - .2 * k) for k in range(len(levels))]
        check(editor.set_lods_with_notification(mesh, r, False) == len(levels), "places for levels")
    for k in range(len(levels)):
        s = editor.get_lod_build_settings(mesh, k)
        for key, value in dict(use_full_precision_u_vs=True, remove_degenerates=False, recompute_normals=False, recompute_tangents=False, generate_lightmap_u_vs=False, distance_field_resolution_scale=0.0, max_lumen_mesh_cards=0).items():
            s.set_editor_property(key, value)
        editor.set_lod_build_settings(mesh, k, s)
    w = E.GeometryScriptCopyMeshToAssetOptions()
    w.enable_recompute_normals, w.enable_recompute_tangents, w.enable_remove_degenerates, w.replace_materials, w.emit_transaction = False, True, False, False, False
    for k, q in enumerate(levels):
        lod = E.GeometryScriptMeshWriteLOD()
        lod.lod_index = k
        E.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(q, mesh, w, lod)
    mesh.set_editor_property("static_materials", [E.StaticMaterial(E.load_asset("%s/%s/MI_PD_%s_%s" % (HOME, unit, unit, s)), s) for s in d["slots"]])
    for key, value in zip(("positive_bounds_extension", "negative_bounds_extension"), ROOM[unit]):
        mesh.set_editor_property(key, E.Vector(*value))
    mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)      # it has no simple shape: nothing hits it
    mesh.set_editor_property("support_ray_tracing", False)
    radius = mesh.get_bounds().sphere_radius
    screen = [1.78 * radius / max(c, 400) for c in FROM_CM[unit]]                                    # a picture 90 degrees wide, as in models/unit_common.py
    check(editor.set_lod_screen_sizes(mesh, screen), "screen sizes")
    save(path)
    # read back what the shader reads
    for k, q in enumerate(d["lods"]):
        back, r = E.DynamicMesh(), E.GeometryScriptMeshReadLOD()
        r.lod_type, r.lod_index = E.GeometryScriptLODType.RENDER_DATA, k
        E.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh, back, E.GeometryScriptCopyMeshFromAssetOptions(), r)
        n = E.GeometryScript_MeshQueries.get_num_triangle_i_ds(back)
        check(abs(n - len(q["t"])) <= 0, "%s level %d has %d triangles, wanted %d" % (unit, k, n, len(q["t"])))
        rows = {tuple(round(x, 1) for x in p): (u1, u2, u3) for p, u1, u2, u3 in zip(q["p"], q["uv1"], q["uv2"], q["uv3"])}
        worst, seen = 0.0, 0
        for t in range(0, n, max(1, n // 200)):
            at = only_vectors(E.GeometryScript_MeshQueries.get_triangle_positions(back, t))[0]
            key = tuple(round(x, 1) for x in (at.x, at.y, at.z))
            if key not in rows:
                continue
            for channel in (1, 2, 3):
                u = [x for x in E.GeometryScript_MeshQueries.get_triangle_u_vs(back, channel, t) if isinstance(x, E.Vector2D)][0]
                a = rows[key][channel - 1]
                worst = max(worst, abs(u.x - a[0]), abs(u.y - a[1]))
            seen += 1
        check(seen > 100 and worst < .01, "%s level %d: numbers of the bodies differ by %.3f (%d looked at)" % (unit, k, worst, seen))
        E.log("PDC mesh %s level %d triangles %d numbers of the bodies within %.4f (%d looked at)" % (unit, k, n, worst, seen))
    b = mesh.get_bounds()
    E.log("PDC mesh %s bounds radius %d box %s screen %s slots %s" % (unit, b.sphere_radius, [round(x) for x in (b.box_extent.x, b.box_extent.y, b.box_extent.z)], [round(x, 2) for x in screen], [str(m.material_slot_name) for m in mesh.static_materials]))


def only_vectors(result):
    return [x for x in result if isinstance(x, E.Vector)]


try:
    if "fog" in STEPS:                                                            # only the fog; the other two masters stay as they are
        fog()
        check(set(B.to_save) == {SHARED + "/M_PD_CloudFog"}, "would write %s" % B.to_save)
        if not errors:
            save(SHARED + "/M_PD_CloudFog")
    if "masters" in STEPS:
        bodies("M_PD_CloudGlass", S.GLASS, S.GLASS_IN, S.SURFACE_OUT)
        bodies("M_PD_CloudRust", S.RUST, S.RUST_IN, S.RUST_OUT)
        fog()
        allowed = {SHARED + "/" + n for n in ("M_PD_CloudGlass", "M_PD_CloudRust", "M_PD_CloudFog")}
        check(set(B.to_save) == allowed, "would write %s" % B.to_save)
        for p in sorted(allowed) if not errors else ():
            save(p)
    for unit, u in S.UNITS.items():
        if "instances" in STEPS:
            for slot, what in u["slots"].items():
                instance(unit, slot, *what)
        if "meshes" in STEPS:
            still(unit, json.load(open(DATA + unit + ".json")))
except Exception:
    errors.append(traceback.format_exc())
E.log("PDC " + json.dumps({k: v for k, v in B.out.items() if k not in ("errors",)}))
for e in errors:
    E.log_error("PDC_FAIL %s" % e)
E.log("PDC written %s" % [w.split("/")[-1] for w in written])
E.log("PDC_DONE bad=%d" % len(errors))
