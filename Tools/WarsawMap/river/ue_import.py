"""Imports the Warsaw River package (Blender: CustomMapItems/Environment/WarsawRiver) into /Game/RTS_Survival/Blueprints/Environment/Warsaw/River.
Rerunnable; writes only in that folder. Commandlet:  sh ue.sh ue_import.py import     WR_STAGES=tex,mat,sludge,mesh,holes,bp,ships   WR_ONLY=name,name

Materials: instances of the brewery's M_BerlinBrewery_Glaze (vertex red = soot, blue = dust), M_WAR_RIV_Sludge (own, small, the only moving one) and
instances of M_BerlinBrewery_Glaze_WallHoles for the ships' shell holes. Ships are children of BP_BerlinRuin_Base, whose death graph leaves a remnant.
"""
import os
import time
import sys

import unreal

sys.dont_write_bytecode = True
exec(open(os.path.dirname(os.path.abspath(__file__)) + "/wr_assets.py").read())
MASTER = "/Game/RTS_Survival/Blueprints/Environment/Berlin/BreweryEnclave/Materials/M_BerlinBrewery_Glaze"
RUIN_BASE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_Base"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
STAGES = os.environ.get("WR_STAGES", "tex,mat,sludge,mesh,holes,bp,ships").split(",")
ONLY = [n for n in os.environ.get("WR_ONLY", "").split(",") if n]
PROBLEMS, HELD = [], []


def log(*a):
    unreal.log_warning("RIVER " + " ".join(str(x) for x in a))


def save(asset):
    if not asset.get_path_name().startswith(HOME + "/"):
        raise RuntimeError("not mine: " + asset.get_path_name())
    if not EAL.save_loaded_asset(asset, False):
        HELD.append(asset)                                                   # another editor has the map, and with it this file, open


def save_held():
    for _ in range(36):                                                      # up to 12 minutes
        HELD[:] = [a for a in HELD if not EAL.save_loaded_asset(a, False)]
        if not HELD:
            return
        time.sleep(20)
    PROBLEMS.extend("NOT SAVED, held by another editor: " + a.get_name() for a in HELD)


def asset_or_new(name, folder, cls, factory):
    path = folder + "/" + name
    return unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, folder, cls, factory)


def textures():
    names = [f[:-4] for f in sorted(os.listdir(SRC + "Textures")) if f.startswith("T_WAR_RIV_") and f.endswith(".png")]
    names = [n for n in names if not ONLY or n in ONLY]
    disk = lambda n: "D:/UE5Projects/RTS_Survival/Content/" + HOME[6:] + "/Textures/%s.uasset" % n
    names = [n for n in names if not os.path.exists(disk(n)) or os.path.getmtime(disk(n)) < os.path.getmtime(SRC + "Textures/%s.png" % n)]     # only new or changed ones
    for name in names:
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = SRC + "Textures/%s.png" % name, HOME + "/Textures", name
        task.automated, task.replace_existing, task.save = True, True, False
        TOOLS.import_asset_tasks([task])
        tex, nrm = unreal.load_asset(HOME + "/Textures/" + name), name.endswith("_N")
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if nrm else unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("srgb", not nrm)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if nrm else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(tex)
    log("textures", len(names))


def materials():
    master = unreal.load_asset(HOME + "/Materials/M_WAR_RIV_Glaze")
    for name, c in MATS.items():
        if ONLY and name not in ONLY:
            continue
        mi = asset_or_new(name, HOME + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, master)
        for par, suf in (("BaseTex", "D"), ("NormalTex", "N")):
            tex = unreal.load_asset(HOME + "/Textures/T_WAR_RIV_%s_%s" % (c["tex"], suf))
            MEL.set_material_instance_texture_parameter_value(mi, par, tex)
            if tex is None or MEL.get_material_instance_texture_parameter_value(mi, par) != tex:
                raise RuntimeError("%s: %s did not take %s" % (name, par, tex))
        for par, v in (("SootAmount", c["soot"]), ("DustAmount", c["dust"]), ("Metallic", c["metal"]), ("RoughnessMul", c["rough"])):
            MEL.set_material_instance_scalar_parameter_value(mi, par, v)
        MEL.set_material_instance_vector_parameter_value(mi, "DustColor", unreal.LinearColor(*c["dustcol"], 1.0))
        MEL.update_material_instance(mi)
        save(mi)
    log("materials", sorted(MATS))


def sludge_master():
    """Opaque and lit, four texture reads: two layers of the sludge drift slowly along the channel (UV x), vertex red turns the shore into cracked mud."""
    path = HOME + "/Materials/M_WAR_RIV_Sludge"
    if EAL.does_asset_exist(path) and "sludgemaster" not in STAGES:          # WR_STAGES=sludge,sludgemaster builds my own master again
        log("sludge master exists")
        m = unreal.load_asset(path)
    else:
        m = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset("M_WAR_RIV_Sludge", HOME + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
        for _ in range(20):                                                  # one call leaves part of the old graph behind, and with it double parameters
            if MEL.get_num_material_expressions(m) == 0:
                break
            MEL.delete_all_material_expressions(m)
        if MEL.get_num_material_expressions(m):
            raise RuntimeError("old graph not empty: %d" % MEL.get_num_material_expressions(m))
        E = lambda cls, x, y: MEL.create_material_expression(m, cls, x, y)
        C = MEL.connect_material_expressions
        P = unreal.MaterialProperty

        def scalar(name, v, x, y):
            e = E(unreal.MaterialExpressionScalarParameter, x, y)
            e.set_editor_property("parameter_name", name)
            e.set_editor_property("default_value", v)
            return e

        def tex(name, asset, nrm, x, y):
            e = E(unreal.MaterialExpressionTextureSampleParameter2D, x, y)
            e.set_editor_property("parameter_name", name)
            e.set_editor_property("texture", unreal.load_asset(HOME + "/Textures/" + asset))
            e.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if nrm else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
            return e

        def op(cls, a, b, x, y, ao="", bo="", an="A", bn="B"):
            e = E(cls, x, y)
            C(a, ao, e, an)
            C(b, bo, e, bn)
            return e

        def lerp(a, b, k, x, y, ko="", ao="", bo=""):
            e = op(unreal.MaterialExpressionLinearInterpolate, a, b, x, y, ao, bo)
            C(k, ko, e, "Alpha")
            return e

        def pan(tile, sx, sy, x, y):
            uv = E(unreal.MaterialExpressionTextureCoordinate, x, y)
            uv.set_editor_property("u_tiling", tile[0])
            uv.set_editor_property("v_tiling", tile[1])
            p = E(unreal.MaterialExpressionPanner, x + 180, y)
            p.set_editor_property("speed_x", sx)
            p.set_editor_property("speed_y", sy)
            C(uv, "", p, "Coordinate")
            return p
        a, b = pan((.55, .8), .0045, .0004, -1500, -200), pan((1.4, 1.9), .0090, -.0007, -1500, 200)
        d1, n1, n2 = tex("SludgeTex", "T_WAR_RIV_Sludge_D", False, -1050, -300), tex("SludgeNormal", "T_WAR_RIV_Sludge_N", True, -1050, 0), tex("SludgeNormal2", "T_WAR_RIV_Sludge_N", True, -1050, 260)
        for uv, t in ((a, d1), (a, n1), (b, n2)):
            C(uv, "", t, "UVs")
        still = E(unreal.MaterialExpressionTextureCoordinate, -1500, 560)
        crust = tex("CrustTex", "T_WAR_RIV_Mud_D", False, -1050, 520)
        C(still, "", crust, "UVs")
        vc = E(unreal.MaterialExpressionVertexColor, -1050, 800)
        # the crust breaks up along its own cracks: mask = saturate(red * 1.8 + mud brightness - 0.75)
        k = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, vc, scalar("CrustWidth", 1.8, -1050, 960), -800, 800, "R"), crust, -640, 720, "", "R")
        cut = op(unreal.MaterialExpressionSubtract, k, scalar("CrustEdge", .75, -800, 960), -500, 720)
        k = E(unreal.MaterialExpressionSaturate, -360, 720)
        C(cut, "", k, "")
        tint = E(unreal.MaterialExpressionVectorParameter, -800, -420)
        tint.set_editor_property("parameter_name", "SludgeTint")
        tint.set_editor_property("default_value", unreal.LinearColor(2.0, 1.6, 1.15, 1))
        damp = E(unreal.MaterialExpressionVectorParameter, -800, 520)
        damp.set_editor_property("parameter_name", "CrustTint")
        damp.set_editor_property("default_value", unreal.LinearColor(.42, .39, .35, 1))
        base = lerp(op(unreal.MaterialExpressionMultiply, d1, tint, -600, -360), op(unreal.MaterialExpressionMultiply, crust, damp, -600, 520), k, -160, -240)
        MEL.connect_material_property(base, "", P.MP_BASE_COLOR)
        blend = op(unreal.MaterialExpressionAdd, n1, n2, -700, 100)
        flat = E(unreal.MaterialExpressionConstant3Vector, -700, 260)
        flat.set_editor_property("constant", unreal.LinearColor(0, 0, 2.4, 0))
        nrm = E(unreal.MaterialExpressionNormalize, -380, 140)
        C(op(unreal.MaterialExpressionAdd, blend, flat, -540, 140), "", nrm, "VectorInput")
        up = E(unreal.MaterialExpressionConstant3Vector, -380, 300)
        up.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 0))
        MEL.connect_material_property(lerp(nrm, up, op(unreal.MaterialExpressionMultiply, k, scalar("CrustFlat", .75, -380, 420), -260, 360), -160, 160), "", P.MP_NORMAL)
        # base colour is nearly black, so all brightness is shine: never below roughness 0.40 (sun peak well under white), and only in broken streaks
        wet = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, d1, scalar("FilmRoughness", 28.0, -900, -120), -640, -160, "R"), scalar("OilRoughness", .34, -900, -60), -500, -140)
        cap = E(unreal.MaterialExpressionClamp, -380, -140)
        cap.set_editor_property("min_default", .40)
        cap.set_editor_property("max_default", .82)
        C(wet, "", cap, "")
        MEL.connect_material_property(lerp(cap, scalar("CrustRoughness", .88, -500, 40), k, -160, 60), "", P.MP_ROUGHNESS)
        MEL.connect_material_property(scalar("Specular", .22, -160, 220), "", P.MP_SPECULAR)
        MEL.layout_material_expressions(m)
        MEL.recompile_material(m)
        save(m)
    mi = asset_or_new("MI_WAR_RIV_SludgeFlow", HOME + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, m)
    # the shore: wet dark mud, not dry plates; it meets the wet band that terrain's ground material draws just above the sludge
    MEL.set_material_instance_vector_parameter_value(mi, "CrustTint", unreal.LinearColor(.42, .42, .42, 1))
    MEL.set_material_instance_vector_parameter_value(mi, "SludgeTint", unreal.LinearColor(1.15, .98, .80, 1))      # oil black to dark brown, not coffee
    for k, v in dict(CrustRoughness=.66, CrustWidth=1.5, CrustEdge=.45).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    save(mi)
    want = dict(CrustRoughness=.66, CrustWidth=1.5, CrustEdge=.45, CrustFlat=.75, OilRoughness=.34, FilmRoughness=28.0, Specular=.22)
    got = {k: round(MEL.get_material_instance_scalar_parameter_value(mi, k), 3) for k in want}
    if any(abs(got[k] - want[k]) > .001 for k in want):
        PROBLEMS.append("sludge parameters %s, wanted %s" % (got, want))
    st = MEL.get_statistics(m)
    log("sludge master: expressions", MEL.get_num_material_expressions(m), "pixel instructions", st.get_editor_property("num_pixel_shader_instructions"), "samplers", st.get_editor_property("num_samplers"))


def import_mesh(name):
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                     mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, build_nanite=False,
                     remove_degenerates=True, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        d.set_editor_property(k, v)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = SRC + "FBX/%s.fbx" % name, HOME + "/Meshes", name
    task.automated, task.replace_existing, task.save, task.options = True, True, False, ui
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(HOME + "/Meshes/" + name)
    if mesh is None:
        raise RuntimeError("import failed " + name)
    ns = mesh.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", ns)
    slots = []
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(s.get_editor_property("material_slot_name"))
        key = next((k for k in MATS if slot.startswith(k)), None)
        use = "MI_WAR_RIV_SludgeFlow" if name.startswith(SM + "Sludge_") else key
        mi = unreal.load_asset(HOME + "/Materials/" + use) if use else None
        if mi is None:
            raise RuntimeError("%s slot %s has no material" % (name, slot))
        mesh.set_material(i, mi)
        slots.append(use)
    want = MESHES[name]
    if want["tris"] > 2000:
        o = unreal.StaticMeshReductionOptions()
        o.set_editor_property("auto_compute_lod_screen_size", False)
        rs = []
        for pct, scr in ((1.0, 1.0), (0.5, LOD_SCREEN[0]), (0.2, LOD_SCREEN[1])):
            r = unreal.StaticMeshReductionSettings()
            r.set_editor_property("percent_triangles", pct)
            r.set_editor_property("screen_size", scr)
            rs.append(r)
        o.set_editor_property("reduction_settings", rs)
        SMS.set_lods_with_notification(mesh, o, False)
    if not want["hulls"]:
        SMS.remove_collisions(mesh)
    prof = PROFILES.get(name, "BlockAll") if want["hulls"] else "NoCollision"
    body = mesh.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        inst = body.get_editor_property("default_instance")
        inst.set_editor_property("collision_profile_name", prof)
        body.set_editor_property("default_instance", inst)
    if prof == "NoCollision":
        mesh.set_editor_property("has_navigation_data", False)
    save(mesh)
    b = mesh.get_bounding_box()
    got = [round(v, 1) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)]
    hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
    ok = all(abs(p - q) < 1.0 for p, q in zip(got, want["min"] + want["max"])) and hulls == want["hulls"]
    if not ok:
        PROBLEMS.append("%s size %s hulls %d, wanted %s hulls %d" % (name, got, hulls, want["min"] + want["max"], want["hulls"]))
    log("mesh", name, "OK" if ok else "MISMATCH", "tris", [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], "hulls", hulls, prof, slots)


HOLES = {k: k + "_Holes" for k in ("MI_WAR_RIV_Hull", "MI_WAR_RIV_Paint", "MI_WAR_RIV_Wood")}


def hole_materials():
    ns = {"__name__": "holes_library"}
    exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/make_wall_holes_material.py").read(), ns)
    if not EAL.does_asset_exist(MASTER + "_WallHoles"):
        raise RuntimeError("the hole master is gone; not built here because it lies in another package")
    mesh = unreal.load_asset(HOME + "/Meshes/" + SM + "Steamer")
    for src, name in HOLES.items():
        mi = ns["make_holes_instance"](HOME + "/Materials/" + src, HOME + "/Materials", mesh, grid_axis=None, two_sided=True, name=name)
        log("holes", mi.get_name(), "parent", mi.get_editor_property("parent").get_name())
    for i in range(4):                                                       # thrown as Niagara mesh particles: the plain master lacks that flag
        m = unreal.load_asset(HOME + "/Meshes/%sDebris_%d" % (SM, i))
        for k, s in enumerate(m.get_editor_property("static_materials")):
            key = s.get_editor_property("material_interface").get_name()
            if key in HOLES:
                m.set_material(k, unreal.load_asset(HOME + "/Materials/" + HOLES[key]))
        save(m)


def new_blueprint(name, parent):
    """Own asset, rebuilt from the table. An existing one keeps its class, so placed actors stay valid; its components are replaced."""
    path = HOME + "/Blueprints/" + name
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", parent)
    return TOOLS.create_asset(name, HOME + "/Blueprints", unreal.Blueprint, f)


def parts_of(bp):
    """{component name: (handle, template)}, '__root__', '__actor__'."""
    out = {}
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        d = SDL.get_data(h)
        o = SDL.get_object_for_blueprint(d, bp)
        if o is None or isinstance(o, unreal.Actor):
            out.setdefault("__actor__", (h, o))
            continue
        out[str(SDL.get_variable_name(d))] = (h, o)
        if isinstance(o, unreal.SceneComponent) and SDL.is_root_component(d):
            out["__root__"] = (h, o)
    if "__root__" not in out:
        out["__root__"] = out.get("DefaultSceneRoot", out["__actor__"])
    return out


def ensure(bp, want):
    """want = {name: class}; missing ones are added below the root, others of mine removed."""
    have = parts_of(bp)
    for n, cls in want.items():
        if n not in have:
            up = have["__root__"][0] if issubclass(cls, unreal.SceneComponent) else have["__actor__"][0]
            h, why = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=up, new_class=cls, blueprint_context=bp))
            if not why.is_empty():
                raise RuntimeError("%s: %s failed: %s" % (bp.get_name(), n, why))
            SDS.rename_subobject(h, unreal.Text(n))
    have = parts_of(bp)
    for n in [n for n in have if n not in want and not n.startswith("__") and n != "DefaultSceneRoot"]:
        SDS.delete_subobject(have["__actor__"][0], have[n][0], bp)
    return parts_of(bp)


def blueprint(name, parts):
    bp = new_blueprint(name, unreal.Actor)
    want = {p[0]: unreal.StaticMeshComponent for p in parts}
    boxes = MESHES[parts[0][1]]["boxes"] if name.startswith(("BP_WAR_Pier", "BP_WAR_Span")) else []          # the navmesh would grow inside a hollow body
    want.update({"NavBlock_%02d" % i: unreal.BoxComponent for i in range(len(boxes))})
    have = ensure(bp, want)
    if boxes:
        lib = {"__name__": "ruin_library"}
        exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/ruin_blueprints_build.py").read(), lib)
        for i, b in enumerate(boxes):
            lib["setup_nav_box"](have["NavBlock_%02d" % i][1], b)
    for comp, mesh, loc, rot, profile, nav, shadow in parts:
        o, sm = have[comp][1], unreal.load_asset(HOME + "/Meshes/" + mesh)
        if sm is None:
            raise RuntimeError("missing mesh " + mesh)
        o.set_editor_property("static_mesh", sm)
        o.set_editor_property("relative_location", unreal.Vector(*loc))
        o.set_editor_property("relative_rotation", unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
        o.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        o.set_collision_profile_name(profile)
        o.set_editor_property("can_ever_affect_navigation", nav)
        o.set_editor_property("cast_shadow", shadow)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log("blueprint", name, len(parts), "components", len(boxes), "nav boxes")


def ship(kind):
    """Child of the ruin kit's base: hull with holes, nav blockers from its collision hulls that stay when it is dead."""
    health, reduction, per_mm, biggest, sink, pieces = SHIPS[kind]
    base = unreal.load_asset(RUIN_BASE)
    bp = new_blueprint("BP_WAR_" + kind, base.generated_class())
    mesh = unreal.load_asset(HOME + "/Meshes/" + SM + kind)
    boxes = [b for b in MESHES[SM + kind]["boxes"] if b[2] < 120]
    want = {"StaticMesh": unreal.StaticMeshComponent, "WallHoleDamage": unreal.WallHoleDamageComponent}
    want.update({"NavBlock_%02d" % i: unreal.BoxComponent for i in range(len(boxes))})
    have = ensure(bp, want)
    lib = {"__name__": "ruin_library"}
    exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/ruin_blueprints_build.py").read(), lib)
    lib["setup_mesh_template"](have["StaticMesh"][1], mesh)                  # the collision every destructible piece gets at BeginPlay
    for i, b in enumerate(boxes):
        lib["setup_nav_box"](have["NavBlock_%02d" % i][1], b, True)
    c = have["WallHoleDamage"][1]
    slots = [s.get_editor_property("material_interface").get_name() for s in mesh.get_editor_property("static_materials")]
    c.set_editor_property("WallMeshComponentName", "StaticMesh")
    c.set_editor_property("DamagedMaterials", [unreal.load_asset(HOME + "/Materials/" + HOLES[s]) if s in HOLES else None for s in slots])
    c.set_editor_property("DebrisMeshes", [unreal.load_asset(HOME + "/Meshes/%sDebris_%d" % (SM, i)) for i in range(4)])
    h = c.get_editor_property("HoleSettings")
    h.set_editor_property("hole_radius_per_calibre_mm", per_mm)
    h.set_editor_property("max_hole_radius", float(biggest))
    c.set_editor_property("HoleSettings", h)
    g = c.get_editor_property("GridSettings")
    for k, v in dict(grid_axis=unreal.WallHoleGridAxis.NO_GRID, hole_centre_outset_share=0.0, min_hole_radius=15.0, area_per_debris_piece=5000.0, max_pieces_per_hit=4, max_collapse_pieces=pieces).items():
        g.set_editor_property(k, v)
    c.set_editor_property("GridSettings", g)
    s = c.get_editor_property("CollapseSettings")
    s.set_editor_property("collapse_into_chunks_on_death", False)            # the base's graph sinks it a little and leaves it there
    s.set_editor_property("death_speed_scale", .6)
    c.set_editor_property("CollapseSettings", s)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo, box = unreal.get_default_object(bp.generated_class()), mesh.get_bounding_box()
    dx, dy = box.max.x - box.min.x, box.max.y - box.min.y
    scale = 1.5 if kind == "Steamer" else 1.1
    values = {"health": float(health), "damage_reduction": float(reduction),
              "aim_offset_points": [unreal.Vector((b[0] + b[3]) / 2, (b[1] + b[4]) / 2, max(60.0, b[5] * .6)) for b in MESHES[SM + kind]["boxes"][:4]],
              "SinkOnDeath": True, "LeaveRemnant": True, "SinkDeltaZ": float(round(min(box.max.z, 600) * sink)), "SinkTime": 3.0, "SinkMinTilt": .5, "SinkMaxTilt": 1.5, "SinkMinYaw": 0.0, "SinkMaxYaw": 1.0,
              "HeapDustDelay": .5, "HeapDustLead": .35, "DustPulseInterval": 1.2, "DustSpreadX": round(dx * .3), "DustSpreadY": round(dy * .3), "DeathVfxOffset": unreal.Vector(0, 0, 60),
              "DeathDustScale": unreal.Vector(scale, scale, scale), "DeathHeapDustScale": unreal.Vector(1, 1, 1), "DeathDustColor": unreal.LinearColor(.20, .17, .14, 1), "DeathDustSpeed": .6,
              "DeathDustVfx": unreal.load_asset(lib["PUFF"]), "DeathSound": unreal.load_asset(lib["COLLAPSE_CUE"]), "DeathHeapsSmall": [], "DeathHeapsLarge": []}
    for k, v in values.items():
        cdo.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log("ship", bp.get_name(), "health", health, "nav boxes", len(boxes), "slots", slots)


if "tex" in STAGES:
    textures()
if "mat" in STAGES:
    materials()
if "sludge" in STAGES:
    sludge_master()
if "mesh" in STAGES:
    for n in sorted(MESHES):
        if not ONLY or n in ONLY:
            import_mesh(n)
if "holes" in STAGES:
    hole_materials()
if "bp" in STAGES:
    for n, p in BPS.items():
        if not ONLY or n in ONLY:
            blueprint(n, p)
if "ships" in STAGES:
    for n in SHIPS:
        if not ONLY or "BP_WAR_" + n in ONLY:
            ship(n)
if HELD:
    log("held by another editor, trying again:", [a.get_name() for a in HELD])
    save_held()
log("problems", PROBLEMS or "none")
log("done", STAGES)
