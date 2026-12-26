"""Step 1: textures, material, meshes of the catacomb package. Commandlet (-AllowCommandletRendering for the shaders).
Idempotent. A changed FBX replaces the mesh by delete + fresh import, which only works while no Blueprint uses it: then the
Blueprints are deleted first (ue_blueprints.py makes them again). Last line: PARIS_CATA RESULT import OK | FAIL"""
import sys
import traceback

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/catacombs")
import cata_ue_common as c  # noqa: E402

TCS = unreal.TextureCompressionSettings
KINDS = {"BC": (True, TCS.TC_DEFAULT), "N": (False, TCS.TC_NORMALMAP), "ORM": (False, TCS.TC_MASKS)}
LODS = {"entrance": [(1.0, 1.0), (0.5, 0.28), (0.2, 0.09)], "plant": [(1.0, 1.0), (0.5, 0.14), (0.25, 0.05)],
        "crush": [(1.0, 1.0), (0.4, 0.09)], "remnant": [(1.0, 1.0), (0.4, 0.09)]}
LIT_CODE = """float steady = saturate((A - 0.72) * 8.0);
float beacon = saturate((A - 0.25) * 8.0) * (1.0 - steady);
float beat = saturate(sin(T * 3.2));
return R * (steady + beacon * (0.10 + 1.6 * beat * beat));"""


def textures():
    made = 0
    for atlas in ("Stone", "Harvest"):
        for kind, (srgb, compression) in KINDS.items():
            name = f"T_ParisCata_{atlas}_{kind}"
            path, source = c.TEXTURES + "/" + name, c.SOURCE + f"Textures/{name}.png"
            if c.EAL.does_asset_exist(path) and c.tag(c.load(path)) == c.sha1(source):
                continue
            task = unreal.AssetImportTask()
            for key, value in dict(filename=source, destination_path=c.TEXTURES, destination_name=name, automated=True, replace_existing=True, save=False).items():
                task.set_editor_property(key, value)
            c.TOOLS.import_asset_tasks([task])
            tex = c.load(path)
            for key, value in dict(compression_settings=compression, srgb=srgb, flip_green_channel=False, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD).items():
                tex.set_editor_property(key, value)
            c.EAL.set_metadata_tag(tex, c.SHA_TAG, c.sha1(source))
            c.save(tex)
            made += 1
    return made


def master():
    path = c.MATERIALS + "/" + c.MASTER
    if c.EAL.does_asset_exist(path):
        return c.load(path)
    m = c.TOOLS.create_asset(c.MASTER, c.MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_static_lighting", True)
    ST, P = unreal.MaterialSamplerType, unreal.MaterialProperty
    failed = []

    def node(cls, x, y, **props):
        n = c.MEL.create_material_expression(m, cls, x, y)
        for key, value in props.items():
            n.set_editor_property(key, value)
        return n

    def link(a, pin, b, into):
        if not c.MEL.connect_material_expressions(a, pin, b, into):
            failed.append(f"{pin}->{into}")

    def out(a, pin, prop):
        if not c.MEL.connect_material_property(a, pin, prop):
            failed.append(str(prop))

    def sample(kind, sampler, y):
        return node(unreal.MaterialExpressionTextureSampleParameter2D, -1200, y, parameter_name=kind, texture=c.load(c.TEXTURES + "/T_ParisCata_Harvest_" + kind), sampler_type=sampler)

    bc, normal, orm = sample("BC", ST.SAMPLERTYPE_COLOR, -300), sample("N", ST.SAMPLERTYPE_NORMAL, 500), sample("ORM", ST.SAMPLERTYPE_MASKS, 800)
    running = node(unreal.MaterialExpressionScalarParameter, -1200, 0, parameter_name="Running", default_value=1.0, use_custom_primitive_data=True, primitive_data_index=c.RUNNING_SLOT)
    glow = node(unreal.MaterialExpressionScalarParameter, -700, 250, parameter_name="Glow", default_value=2.0)
    time = node(unreal.MaterialExpressionTime, -1200, 160)
    pins = []
    for name in ("A", "R", "T"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    lit = node(unreal.MaterialExpressionCustom, -850, 0, code=LIT_CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="lamps on, beacon beating", inputs=pins)
    link(bc, "A", lit, "A")
    link(running, "", lit, "R")
    link(time, "", lit, "T")
    strength, emissive = node(unreal.MaterialExpressionMultiply, -500, 60), node(unreal.MaterialExpressionMultiply, -300, 0)
    link(lit, "", strength, "A")
    link(glow, "", strength, "B")
    link(bc, "RGB", emissive, "A")
    link(strength, "", emissive, "B")
    # a dead lamp or gauge is also darker: base colour x lerp(1, lerp(0.3, 1, Running), alpha)
    dark = node(unreal.MaterialExpressionLinearInterpolate, -850, -520, const_a=0.3, const_b=1.0)
    share = node(unreal.MaterialExpressionLinearInterpolate, -650, -450, const_a=1.0)
    base = node(unreal.MaterialExpressionMultiply, -400, -350)
    link(running, "", dark, "Alpha")
    link(dark, "", share, "B")
    link(bc, "A", share, "Alpha")
    link(bc, "RGB", base, "A")
    link(share, "", base, "B")
    out(base, "", P.MP_BASE_COLOR)
    out(emissive, "", P.MP_EMISSIVE_COLOR)
    out(normal, "RGB", P.MP_NORMAL)
    out(orm, "R", P.MP_AMBIENT_OCCLUSION)
    out(orm, "G", P.MP_ROUGHNESS)
    out(orm, "B", P.MP_METALLIC)
    if failed:
        raise RuntimeError("material links failed: " + ", ".join(failed))
    c.MEL.recompile_material(m)
    c.save(m)
    return m


def instances(parent):
    for atlas, name in (("Harvest", c.HARVEST), ("Stone", c.STONE)):
        path = c.MATERIALS + "/" + name
        mi = c.load(path) if c.EAL.does_asset_exist(path) else c.TOOLS.create_asset(name, c.MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        c.MEL.set_material_instance_parent(mi, parent)
        for kind in KINDS:
            c.MEL.set_material_instance_texture_parameter_value(mi, kind, c.load(c.TEXTURES + f"/T_ParisCata_{atlas}_{kind}"))
        c.MEL.update_material_instance(mi)
        c.save(mi)


def import_mesh(row):
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property("static_mesh_import_data")
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=unreal.VertexColorImportOption.IGNORE).items():
        data.set_editor_property(key, value)
    task = unreal.AssetImportTask()
    for key, value in dict(filename=c.SOURCE + row["fbx"], destination_path=c.MESHES, destination_name=row["name"], automated=True, save=False, replace_existing=False, options=ui).items():
        task.set_editor_property(key, value)
    c.TOOLS.import_asset_tasks([task])
    mesh = c.load(c.MESHES + "/" + row["name"])
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.enabled = False
    mesh.set_editor_property("nanite_settings", nanite)
    if row["hulls"] == 0:
        sub.remove_collisions(mesh)
    options, steps = unreal.StaticMeshReductionOptions(), []
    options.auto_compute_lod_screen_size = False
    for share, screen in LODS[row["group"]]:
        step = unreal.StaticMeshReductionSettings()
        step.percent_triangles, step.screen_size = share, screen
        steps.append(step)
    options.reduction_settings = steps
    sub.set_lods(mesh, options)
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        mesh.set_material(i, c.load(c.MATERIALS + "/" + c.SLOTS[str(slot.get_editor_property("material_slot_name"))]))
    mesh.set_editor_property("light_map_coordinate_index", 1)
    mesh.set_editor_property("light_map_resolution", 128)
    c.EAL.set_metadata_tag(mesh, c.SHA_TAG, c.sha1(c.SOURCE + row["fbx"]))
    mesh.modify()
    c.save(mesh)


def check_mesh(row, mesh):
    bad = []
    slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
    if slots != row["slots"]:
        bad.append(f"slots {slots}")
    if [mesh.get_material(i).get_name() for i in range(len(slots))] != [c.SLOTS[s] for s in slots]:
        bad.append("wrong materials")
    body = mesh.get_editor_property("body_setup")
    hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
    if hulls != row["hulls"]:
        bad.append(f"hulls {hulls} instead of {row['hulls']}")
    box = mesh.get_bounding_box()
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    if any(abs(a - b) > 1.5 for a, b in zip(got, row["bounds_min"] + row["bounds_max"])):
        bad.append(f"bounds {[round(v) for v in got]}")
    tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    if tris[0] < row["tris"] * .97 or len(tris) != len(LODS[row["group"]]) or min(tris) < 1:
        bad.append(f"triangles {tris}")
    return bad, tris


def run():
    problems, report = [], {}
    try:
        log = {"textures": textures()}
        instances(master())
        pieces = c.table("pieces.json")["pieces"]
        stale = [r for n, r in pieces.items() if not c.EAL.does_asset_exist(c.MESHES + "/" + n) or c.tag(c.load(c.MESHES + "/" + n)) != c.sha1(c.SOURCE + r["fbx"])]
        old = [r["name"] for r in stale if c.EAL.does_asset_exist(c.MESHES + "/" + r["name"])]
        if old:                                                  # our own Blueprints hold them
            for path in c.EAL.list_assets(c.HOME, recursive=False):
                if "/BP_Paris" in path:
                    c.EAL.delete_asset(path.split(".")[0])
            for name in old:
                if not c.EAL.delete_asset(c.MESHES + "/" + name):
                    raise RuntimeError("could not delete the old " + name)
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            for row in stale:
                import_mesh(row)
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
        for name, row in pieces.items():
            bad, report[name] = check_mesh(row, c.load(c.MESHES + "/" + name))
            problems += [f"{name}: {b}" for b in bad]
        c.log(f"textures {log['textures']}, meshes imported {len(stale)} of {len(pieces)}, replaced {len(old)}")
    except Exception as error:  # noqa: BLE001
        c.log(traceback.format_exc())
        problems.append(repr(error))
    c.write("import_report.json", dict(meshes=report, problems=problems))
    for name, tris in report.items():
        c.log(f"{name} {tris}")
    c.log("RESULT import " + ("OK" if not problems else "FAIL " + "; ".join(problems)[:1800]))


run()
