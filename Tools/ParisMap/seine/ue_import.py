"""Imports the Paris Seine package (Blender: CustomMapItems/Environment/ParisSeine) into
/Game/RTS_Survival/Blueprints/Environment/Paris/Seine. Rerunnable, saves only in that folder.

    PS_STAGES=tex,mat,mesh,bp   PS_ONLY=SM_name,SM_name   sh ue.sh ue <this file> import
Materials are instances of the brewery's M_BerlinBrewery_Glaze (vertex colour R = soot, B = dust).
"""
import json
import os

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisSeine/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Seine"
MASTER = "/Game/RTS_Survival/Blueprints/Environment/Berlin/BreweryEnclave/Materials/M_BerlinBrewery_Glaze"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/seine/"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
STAGES = os.environ.get("PS_STAGES", "tex,mat,mesh,bp").split(",")
ONLY = [n for n in os.environ.get("PS_ONLY", "").split(",") if n]
MESHES = json.load(open(SRC + "meshes.json"))
exec(open(os.path.dirname(os.path.abspath(__file__)) + "/ps_assets.py").read())        # MATS, BPS, NO_COLLISION, PROFILES


def log(*a):
    unreal.log_warning("SEINE " + " ".join(str(x) for x in a))


def save(asset):
    if not EAL.save_loaded_asset(asset, False):
        raise RuntimeError("save failed " + asset.get_path_name())


def asset_or_new(name, folder, cls, factory):
    path = folder + "/" + name
    return unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, folder, cls, factory)


def textures():
    names = [f[:-4] for f in sorted(os.listdir(SRC + "Textures")) if f.startswith("T_PSeine_") and f.endswith(".png")]
    names = [n for n in names if not ONLY or n in ONLY]          # an editor that shows a texture holds its file: import only what changed
    for name in names:
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = SRC + "Textures/%s.png" % name, HOME + "/Textures", name
        task.automated, task.replace_existing, task.save = True, True, False
        TOOLS.import_asset_tasks([task])
        tex = unreal.load_asset(HOME + "/Textures/" + name)
        nrm = name.endswith("_N")
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if nrm else unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("srgb", not nrm)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if nrm else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(tex)
    log("textures", len(names))


def materials():
    master = unreal.load_asset(MASTER)
    have = {str(n) for f in (MEL.get_texture_parameter_names, MEL.get_scalar_parameter_names, MEL.get_vector_parameter_names) for n in f(master)}
    if not {"BaseTex", "NormalTex", "SootAmount", "DustAmount", "Metallic", "RoughnessMul", "DustColor"} <= have:
        raise RuntimeError("the master has only %s" % sorted(have))
    for name, c in MATS.items():
        if ONLY and name not in ONLY:
            continue
        mi = asset_or_new(name, HOME + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, master)
        for par, suf in (("BaseTex", "D"), ("NormalTex", "N")):
            tex = unreal.load_asset(HOME + "/Textures/T_PSeine_%s_%s" % (c["tex"], suf))
            MEL.set_material_instance_texture_parameter_value(mi, par, tex)          # its return value is always False
            if tex is None or MEL.get_material_instance_texture_parameter_value(mi, par) != tex:
                raise RuntimeError("%s: %s did not take %s" % (name, par, tex))
        for par, v in (("SootAmount", c["soot"]), ("DustAmount", c["dust"]), ("Metallic", c["metal"]), ("RoughnessMul", c["rough"])):
            MEL.set_material_instance_scalar_parameter_value(mi, par, v)
        MEL.set_material_instance_vector_parameter_value(mi, "DustColor", unreal.LinearColor(*c["dustcol"], 1.0))
        MEL.update_material_instance(mi)
        save(mi)
    log("materials", sorted(MATS))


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
        mi = unreal.load_asset(HOME + "/Materials/" + key) if key else None
        if mi is None:
            raise RuntimeError("%s slot %s has no material" % (name, slot))
        mesh.set_material(i, mi)
        slots.append(key)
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
    body = mesh.get_editor_property("body_setup")
    if name in NO_COLLISION or not want["hulls"]:
        SMS.remove_collisions(mesh)
        prof = "NoCollision"
    else:
        prof = PROFILES.get(name, "BlockAll")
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
    fit = all(abs(p - q) < 1.0 for p, q in zip(got, want["min"] + want["max"]))
    ok = fit and (hulls == want["hulls"] or prof == "NoCollision")
    log("mesh", name, "OK" if ok else "MISMATCH %s hulls %d/%d" % (got, hulls, want["hulls"]), "tris", [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())],
        "hulls", hulls, "profile", str(body.get_editor_property("default_instance").get_editor_property("collision_profile_name")) if body else None, slots)


def blueprint(name, parts):
    """Plain actor with static mesh components: [(component, mesh path or name, location, rotation (pitch, yaw, roll), profile, affects nav)]."""
    folder = HOME + "/Blueprints"
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", unreal.Actor)
    if EAL.does_asset_exist(folder + "/" + name):
        EAL.delete_asset(folder + "/" + name)               # own asset, rebuilt from the table every time
    bp = TOOLS.create_asset(name, folder, unreal.Blueprint, f)
    sds, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    root = next((h for h in handles if "SceneRoot" in str(lib.get_variable_name(lib.get_data(h)))), handles[-1])
    for comp, mesh, loc, rot, profile, nav in parts:
        h, why = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.StaticMeshComponent, blueprint_context=bp))
        sds.rename_subobject(h, unreal.Text(comp))
        o = lib.get_object_for_blueprint(lib.get_data(h), bp)
        if o is None:
            raise RuntimeError("%s: component %s failed %s" % (name, comp, why))
        sm = unreal.load_asset(mesh if mesh.startswith("/Game") else HOME + "/Meshes/" + mesh)
        if sm is None:
            raise RuntimeError("missing mesh " + mesh)
        o.set_editor_property("static_mesh", sm)
        o.set_editor_property("relative_location", unreal.Vector(*loc))
        o.set_editor_property("relative_rotation", unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
        o.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        o.set_collision_profile_name(profile)
        o.set_editor_property("can_ever_affect_navigation", nav)
        o.set_editor_property("receives_decals", True)
        if "OldCar" in mesh:
            o.set_default_custom_primitive_data_float(12, 1.0)       # M_OldCar: burnt
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log("blueprint", name, len(parts), "components")


def facts(name):
    """What placed actors rely on, to compare a mesh before and after a new import."""
    m = unreal.load_asset(HOME + "/Meshes/" + name)
    b, body = m.get_bounding_box(), m.get_editor_property("body_setup")
    return dict(bounds=[round(v, 1) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)],
                slots=[(str(s.get_editor_property("material_slot_name")), s.get_editor_property("material_interface").get_name()) for s in m.get_editor_property("static_materials")],
                hulls=len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0,
                profile=str(body.get_editor_property("default_instance").get_editor_property("collision_profile_name")) if body else None,
                nav=m.get_editor_property("has_navigation_data"), tris=[m.get_num_triangles(i) for i in range(m.get_num_lods())])


# a file that another editor holds cannot be saved: find out before anything is changed
if ONLY:
    for n in ONLY:
        f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + HOME[len("/Game/"):] + {"S": "/Meshes/", "T": "/Textures/", "M": "/Materials/"}[n[0]] + n + ".uasset"
        if os.path.exists(f):
            open(f, "r+b").close()
    log("no file is held")
BEFORE = {n: facts(n) for n in ONLY if n.startswith("SM_") and EAL.does_asset_exist(HOME + "/Meshes/" + n)}
if "tex" in STAGES:
    textures()
if "mat" in STAGES:
    materials()
if "mesh" in STAGES:
    for n in sorted(MESHES):
        if not ONLY or n in ONLY:
            import_mesh(n)
            if n in BEFORE:
                now = facts(n)
                log("compare", n, "SAME" if now == BEFORE[n] else "CHANGED %s -> %s" % (BEFORE[n], now))
if "bp" in STAGES:
    for n, p in BPS.items():
        blueprint(n, p)
log("done", STAGES)
for p in (T34, CAR + "SM_OldCar_Sedan_Wreck", CAR + "SM_OldCar_PanelVan_Wreck", CAR + "SM_OldCar_Limousine_Wreck"):
    m = unreal.load_asset(p)
    b = m.get_bounding_box()
    log("ref", m.get_name(), [round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])
