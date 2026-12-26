"""Warsaw pockets: textures, materials, meshes, Blueprints of the brewery, the power station and the Old Town.

    bash Source/Tools/WarsawMap/pockets/ue.sh <log> [POC_STEPS=textures,materials,meshes,parts,yards] [POC_ONLY=name]

Commandlet; the editor must hold the C++ class AWarsawPocketYard. Writes only below
/Game/RTS_Survival/Blueprints/Environment/Warsaw/Pockets. Berlin and Paris assets are read, copied or referenced, never changed.
"""
import json
import os
import sys
import time
import traceback

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
sys.path[:0] = [TOOLS + "BerlinMap/ruinkit", TOOLS + "WallChunks", TOOLS + "WarsawMap/pockets"]
import pockets_layout as L
import who  # noqa: E402
import ruin_blueprints_build as rb  # noqa: E402

KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPockets/"
PNG = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/pockets/textures/"
HOME = L.HOME
MATS, TEXS, MESHES = HOME + "/Materials", HOME + "/Textures", HOME + "/Meshes"
RUIN, BREW = L.ENV + "Berlin/RuinKit/Materials/", L.ENV + "Berlin/BreweryEnclave/Materials/"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
ONLY = os.environ.get("POC_ONLY", "")
FAILS = []
WAITING = []


def log(text):
    unreal.log("POCKET " + str(text))


def fail(text):
    FAILS.append(str(text))
    log("FAILED " + str(text))


def held(asset):
    """Another editor has the file open. This process keeps what it has loaded open too, but the save lets go of that by itself."""
    path = "D:/UE5Projects/RTS_Survival/Content/" + asset.get_path_name().split(".")[0][len("/Game/"):] + ".uasset"
    return os.path.exists(path) and any(pid != os.getpid() for pid, _app in who.holders([path.replace("/", "\\")]))


def save(asset):
    if held(asset):
        WAITING.append(asset)
    elif not EAL.save_loaded_asset(asset, False):
        WAITING.append(asset)


def save_the_rest(minutes=25):
    """Files that were in use: tried again until the other editor has gone."""
    end, told = time.time() + minutes * 60, None
    while WAITING and time.time() < end:
        if told != len(WAITING):
            told = len(WAITING)
            path = "D:/UE5Projects/RTS_Survival/Content/" + WAITING[0].get_path_name().split(".")[0][len("/Game/"):] + ".uasset"
            log("WAITING for %d files, first %s, held by %s" % (told, WAITING[0].get_name(), who.holders([path.replace("/", "\\")])))
        for asset in list(WAITING):
            if not held(asset) and EAL.save_loaded_asset(asset, False):
                WAITING.remove(asset)
        if WAITING:
            time.sleep(3)
    for asset in WAITING:
        fail("save " + asset.get_path_name())


def need(path):
    asset = unreal.load_asset(path)
    if asset is None:
        fail("missing " + path)
    return asset


def kit():
    return json.load(open(KIT + "warsaw_pockets_kit.json"))["meshes"]


def slots_of(mesh):
    return [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]


# ------------------------------------------------------------------ materials
def textures():
    tc, tg = unreal.TextureCompressionSettings, unreal.TextureGroup
    for name in ("T_WAR_Pocket_Atlas", "T_WAR_Pocket_Roof_D", "T_WAR_Pocket_Roof_N", "T_WAR_Pocket_Roof_Burnt_D", "T_WAR_Pocket_Tar_D"):
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = PNG + name + ".png", TEXS, name
        task.automated, task.replace_existing, task.save = True, True, False
        AT.import_asset_tasks([task])
        tex, nrm = need(TEXS + "/" + name), name.endswith("_N")
        tex.set_editor_property("compression_settings", tc.TC_NORMALMAP if nrm else tc.TC_BC7)
        tex.set_editor_property("srgb", not nrm)
        tex.set_editor_property("lod_group", tg.TEXTUREGROUP_WORLD_NORMAL_MAP if nrm else tg.TEXTUREGROUP_WORLD)
        save(tex)
        log("texture %s %dx%d" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))


def instance(name, parent=None, copy_of=None):
    path = MATS + "/" + name
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    elif copy_of:
        need(copy_of)
        mi = EAL.duplicate_asset(copy_of, path)
    else:
        mi = AT.create_asset(name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if parent:
        MEL.set_material_instance_parent(mi, need(parent))
    return mi


def fill(mi, scalars=None, vectors=None, tex=None):
    scalars, vectors, tex = scalars or {}, vectors or {}, tex or {}
    have = {str(n) for f in (MEL.get_texture_parameter_names, MEL.get_scalar_parameter_names, MEL.get_vector_parameter_names) for n in f(mi)}
    for k in [*scalars, *vectors, *tex]:
        if k not in have:
            fail("%s has no parameter %s" % (mi.get_name(), k))
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in vectors.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v, 1.0))
    for k, v in tex.items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
        if v is None or MEL.get_material_instance_texture_parameter_value(mi, k) != v:
            fail("%s: %s not set" % (mi.get_name(), k))
    MEL.update_material_instance(mi)
    save(mi)


def glow_master():
    """Lit panes and lamps: the atlas as light, nothing else (no existing material of ours glows from a texture)."""
    path = MATS + "/M_WAR_Pocket_Glow"
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset("M_WAR_Pocket_Glow", MATS, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    t = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0)
    t.set_editor_property("parameter_name", "Atlas")
    t.set_editor_property("texture", need(TEXS + "/T_WAR_Pocket_Atlas"))
    s = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 250)
    s.set_editor_property("parameter_name", "Glow")
    s.set_editor_property("default_value", 3.0)
    x = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 0)
    ok = MEL.connect_material_expressions(t, "RGB", x, "A") and MEL.connect_material_expressions(s, "", x, "B")
    ok = ok and MEL.connect_material_property(x, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if not ok:
        fail("glow links")
    MEL.recompile_material(m)
    save(m)


def materials():
    atlas = need(TEXS + "/T_WAR_Pocket_Atlas")
    for look, (plaster, brick) in json.load(open(KIT + "walls.json"))["looks"].items():
        for suffix in ("", "_Holes"):
            mi = instance("MI_WAR_Pocket_Wall_%s%s" % (look.capitalize(), suffix), copy_of=RUIN + "MI_BerlinRuin_Wall" + suffix)
            fill(mi, None, {"RuinPlasterColor": plaster, "RuinBrickColor": brick})
    borrowed = MEL.get_material_instance_vector_parameter_value(need(RUIN + "MI_BerlinRuin_Rubble"), "RuinRubbleColor")
    log("rubble colour of the ruin kit: %.2f %.2f %.2f" % (borrowed.r, borrowed.g, borrowed.b))
    fill(instance("MI_WAR_Pocket_Rubble", copy_of=RUIN + "MI_BerlinRuin_Rubble"), None, {"RuinRubbleColor": (borrowed.r * 0.46, borrowed.g * 0.43, borrowed.b * 0.40)})
    glaze = BREW + "M_BerlinBrewery_Glaze"
    flat = need("/Engine/EngineMaterials/DefaultNormal")
    dust, burnt = {"DustColor": (0.25, 0.225, 0.185)}, {"DustColor": (0.05, 0.045, 0.042)}
    prop = dict(SootAmount=0.8, DustAmount=0.6, Metallic=0.0, RoughnessMul=1.0)
    own = {"BaseTex": atlas, "NormalTex": flat}
    roof = {"BaseTex": need(TEXS + "/T_WAR_Pocket_Roof_D"), "NormalTex": need(TEXS + "/T_WAR_Pocket_Roof_N")}
    fill(instance("MI_WAR_Pocket_Prop", glaze), prop, dust, own)
    fill(instance("MI_WAR_Pocket_Prop_Burnt", glaze), dict(prop, SootAmount=1.6, DustAmount=0.9), burnt, own)
    fill(instance("MI_WAR_Pocket_Roof", glaze), dict(prop, SootAmount=0.9), dust, roof)
    fill(instance("MI_WAR_Pocket_Roof_Burnt", glaze), dict(prop, SootAmount=1.0, DustAmount=0.5), burnt, dict(roof, BaseTex=need(TEXS + "/T_WAR_Pocket_Roof_Burnt_D")))   # more soot than about 2 turns the colour over
    fill(instance("MI_WAR_Pocket_Tar", glaze), dict(prop, SootAmount=0.8, DustAmount=0.3), dust, {"BaseTex": need(TEXS + "/T_WAR_Pocket_Tar_D"), "NormalTex": flat})
    fill(instance("MI_WAR_Pocket_Copper_Burnt", copy_of=BREW + "MI_BerlinBrewery_Copper"), dict(SootAmount=3.5))
    glow_master()
    fill(instance("MI_WAR_Pocket_Cloth", L.LIVING_MASTER), {"Roughness": 0.95, "Specular": 0.15}, None, {"Atlas": atlas})
    for path in EAL.list_assets(MATS, True, False):
        mi = unreal.load_asset(path)
        if isinstance(mi, unreal.MaterialInterface):
            s = MEL.get_statistics(mi)
            log("STATS %s ps=%d vs=%d tex=%d" % (mi.get_name(), s.num_pixel_shader_instructions, s.num_vertex_shader_instructions, s.num_pixel_texture_samples))


def slot_material(mesh_name, slot):
    if slot == "M_WAR_Wall":
        w = json.load(open(KIT + "walls.json"))
        look = w["meshes"].get(mesh_name, w["yards"].get(mesh_name.split("_")[2], "brick"))
        return MATS + "/MI_WAR_Pocket_Wall_" + look.capitalize()
    return {"M_WAR_Rubble": MATS + "/MI_WAR_Pocket_Rubble", "M_WAR_Roof": MATS + "/MI_WAR_Pocket_Roof", "M_WAR_Copper": BREW + "MI_BerlinBrewery_Copper",
            "M_WAR_Steel": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_Crane_WornSteel",
            "M_WAR_Tar": MATS + "/MI_WAR_Pocket_Tar", "M_WAR_Prop": MATS + "/MI_WAR_Pocket_Prop", "M_WAR_Cloth": MATS + "/MI_WAR_Pocket_Cloth", "M_WAR_Glow": MATS + "/M_WAR_Pocket_Glow"}[slot]


# ------------------------------------------------------------------ meshes
def import_mesh(name):
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property("static_mesh_import_data")
    opts = dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE)
    for key, value in dict(opts, combine_meshes=True, remove_degenerates=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    if EAL.does_asset_exist(MESHES + "/" + name):
        aid = unreal.load_asset(MESHES + "/" + name).get_editor_property("asset_import_data")
        for key, value in opts.items():
            aid.set_editor_property(key, value)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = KIT + "FBX/" + name + ".fbx", MESHES, name
    task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
    AT.import_asset_tasks([task])


def meshes():
    k = {n: i for n, i in kit().items() if ONLY in n}
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for name in k:
        import_mesh(name)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    total = 0
    for name, info in k.items():
        mesh = need(MESHES + "/" + name)
        if mesh is None:
            continue
        slots = slots_of(mesh)
        for i, slot in enumerate(slots):
            mesh.set_material(i, need(slot_material(name, slot)))
        settings = SMS.get_lod_build_settings(mesh, 0)
        for key, value in (("generate_lightmap_u_vs", False), ("recompute_normals", False), ("remove_degenerates", False), ("use_full_precision_u_vs", bool(info["moving"]))):
            settings.set_editor_property(key, value)
        SMS.set_lod_build_settings(mesh, 0, settings)
        mesh.set_editor_property("light_map_coordinate_index", 1)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if info["moving"]:
            for prop in ("positive_bounds_extension", "negative_bounds_extension"):
                up = 660.0 if name.endswith("Hoist") and prop.startswith("pos") else 60.0
                mesh.set_editor_property(prop, unreal.Vector(60.0, 60.0, up))
        elif info["tris"] > 2000:
            o = unreal.EditorScriptingMeshReductionOptions()
            o.set_editor_property("auto_compute_lod_screen_size", False)
            o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(*p) for p in ((1.0, 1.0), (0.5, 0.36), (0.2, 0.14))])
            SMS.set_lods(mesh, o)
        mesh.modify()
        save(mesh)
        box = mesh.get_bounding_box()
        lo, hi = info["bounds_m_unreal"]
        err = 0.0 if info["moving"] else max(abs(a - b * 100) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), lo + hi))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        total += tris[0]
        uvs = SMS.get_num_uv_channels(mesh, 0)
        log("MESH %-26s tris %s hulls %d/%d err %.1f cm uv %d" % (name, tris, hulls, info["hulls"], err, uvs))
        if err > 5 or hulls != info["hulls"] or (info["moving"] and uvs != 7) or not SMS.has_vertex_colors(mesh):
            fail("mesh check " + name)
    log("meshes %d, triangles %d" % (len(k), total))


# ------------------------------------------------------------------ houses and halls
def nav(comp, b, stays=False):
    cx, cy, z0, z1, hx, hy, _yaw = b
    rb.setup_nav_box(comp, (cx - hx, cy - hy, z0, cx + hx, cy + hy, z1), stays)


def parts():
    rb.BLUEPRINTS = HOME
    base = need(rb.ROOT + "Blueprints/" + rb.BASE_NAME)
    pieces = rb.debris_meshes()
    for name, info in kit().items():
        if "at_cm" not in info or ONLY not in name:
            continue
        mesh, keeps = need(MESHES + "/" + name), name in L.NEVER_FALLS
        lo, hi = info["bounds_m_unreal"]
        suffix = "E3_WAR" if keeps else "B5_WAR" if hi[2] > 9 else "B2_WAR" if hi[2] > 5 else "B1_WAR"       # death class of the ruin kit
        bp, _created = rb.get_or_create_blueprint(name.replace("SM_", "BP_"), base)
        boxes = info["nav_boxes"]
        named = rb.ensure_components(bp, len(boxes))
        rb.setup_mesh_template(named["StaticMesh"][1], mesh)
        holes = named["WallHoleDamage"][1]
        rb.setup_holes_template(holes, "core", False, pieces, True, suffix)
        holes.set_editor_property("DamagedMaterials", [need(slot_material(name, s) + "_Holes") if s == "M_WAR_Wall" else None for s in slots_of(mesh)])
        for i, b in enumerate(boxes):
            nav(named["NavBlock_%02d" % i][1], b, True)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        values, _info = rb.death_defaults(suffix, mesh)
        if keeps:
            values["SinkOnDeath"] = False
        for key, value in values.items():
            cdo.set_editor_property(key, value)
        health = 14000 if keeps else 6000 if hi[2] > 9 else 4500
        cdo.set_editor_property("health", float(health))
        cdo.set_editor_property("damage_reduction", 20.0 if keeps else 15.0)
        z = min(2.4, hi[2] * 0.5) * 100
        cdo.set_editor_property("aim_offset_points", [unreal.Vector(x * 80, y * 80, z) for x, y in ((lo[0], 0), (hi[0], 0), (0, lo[1]), (0, hi[1]))])
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
        log("PART %s height %.1f m health %d %s nav %d" % (bp.get_name(), hi[2], health, "never falls" if keeps else "sinks %d cm" % values["SinkDeltaZ"], len(boxes)))


# ------------------------------------------------------------------ yards
def tags_of(spec):
    out = [] if len(spec["looks"]) == 3 else [look.capitalize() for look in spec["looks"]]
    if "food" in spec:
        out = ["Food%d" % spec["food"]]
    if "dig" in spec:
        out.append("Dig%d" % spec["dig"])
    return out


def cm(*p):
    return tuple(v * 100 for v in p)


def wanted_components(cfg, k, pieces, yard):
    """[(name, class, values)] of one yard."""
    out = [("Mesh_" + n.split("_", 2)[2], unreal.StaticMeshComponent, dict(mesh=n, at=s["at"], tags=tags_of(s))) for n, s in pieces.items()]
    boxes = [b for n in pieces for b in k[n]["nav_boxes"]] + [[(x0 + x1) * 50, (y0 + y1) * 50, -50, 300, (x1 - x0) * 50, (y1 - y0) * 50, 0] for x0, y0, x1, y1 in cfg["nav"]]
    out += [("NavBlock_%02d" % i, unreal.BoxComponent, dict(box=b)) for i, b in enumerate(boxes)]
    out += [("Lamp_%d" % i, unreal.PointLightComponent, dict(at=cm(x, y, z), tags=t, strength=s, radius=r)) for i, (x, y, z, t, s, r) in enumerate(cfg["lights"])]
    out += [("Effect_%d" % i, unreal.NiagaraComponent, dict(at=cm(x, y, z), system=n, scale=s, tags=t)) for i, (x, y, z, n, s, t) in enumerate(cfg["effects"])]
    out += [("Sound_%d" % i, unreal.AudioComponent, dict(at=cm(x, y, z), sound=n, volume=v, tags=t)) for i, (x, y, z, n, v, t) in enumerate(cfg["sounds"])]
    out += [("Scorch_%02d" % i, unreal.DecalComponent, dict(at=cm(x, y, 0), yaw=yaw, decal=m, scale=z, tags=["Fallen"])) for i, (x, y, yaw, z, m) in enumerate(L.scorch(yard))]
    points = dict(cfg["points"])
    if "GunMount" in points:
        points["GunMount"] = [(x / 100, y / 100, z / 100, 90) for x, y, z in k["SM_WAR_PW_E1"]["guns_cm"]]
    out += [("%s_%02d" % (t, i), unreal.SceneComponent, dict(at=cm(*p[:3]), yaw=p[3], tags=[t])) for t, ps in points.items() for i, p in enumerate(ps)]
    return out


def setup_mesh(comp, spec, k):
    rb.setup_mesh_template(comp, need(MESHES + "/" + spec["mesh"]))
    comp.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
    for channel in (unreal.CollisionChannel.ECC_ENEMY, unreal.CollisionChannel.ECC_PLAYER):                   # no attack target
        comp.set_collision_response_to_channel(channel, unreal.CollisionResponseType.ECR_IGNORE)
    if k[spec["mesh"]]["hulls"]:
        comp.set_editor_property("component_tags", list(spec["tags"]) + ["Solid"])
    else:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("cast_shadow", not spec["mesh"].endswith("Glow"))


def setup(comp, spec, k):
    comp.set_editor_property("relative_location", unreal.Vector(*(list(spec["at"]) + [0.0])[:3]))
    comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=spec.get("yaw", 0.0)))
    comp.set_editor_property("component_tags", list(spec["tags"]))
    comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    if "mesh" in spec:
        setup_mesh(comp, spec, k)
    elif "strength" in spec:
        comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        comp.set_editor_property("intensity", spec["strength"])
        comp.set_editor_property("attenuation_radius", spec["radius"])
        comp.set_editor_property("light_color", unreal.Color(r=255, g=190, b=118, a=255))
        comp.set_editor_property("cast_shadows", False)
    elif "system" in spec:
        comp.set_editor_property("asset", need(spec["system"]))
        comp.set_editor_property("auto_activate", False)
        comp.set_editor_property("relative_scale3d", unreal.Vector(spec["scale"], spec["scale"], spec["scale"]))
    elif "decal" in spec:
        comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=-90, yaw=spec["yaw"]))
        comp.set_editor_property("decal_material", need(spec["decal"]))
        comp.set_editor_property("decal_size", unreal.Vector(80, 200 * spec["scale"], 200 * spec["scale"]))
        comp.set_editor_property("visible", False)                                # shown by the look, never by the default
    elif "sound" in spec:
        comp.set_editor_property("sound", need(spec["sound"]))
        comp.set_editor_property("attenuation_settings", need(L.LOOP_ATTENUATION))
        comp.set_editor_property("concurrency_set", {need(L.LOOP_CONCURRENCY)})
        comp.set_editor_property("volume_multiplier", spec["volume"])
        comp.set_editor_property("auto_activate", False)


def yard_blueprint(name, cls):
    """My own Blueprint: components are made again from the table."""
    path = HOME + "/" + name
    if not EAL.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", cls)
        return AT.create_asset(name, HOME, unreal.Blueprint, factory)
    bp = unreal.load_asset(path)
    named = rb._named(bp)
    for n, (handle, _template) in named.items():
        if not n.startswith("__") and n != "YardRoot":
            rb._delete_component(bp, named["__actor__"][0], handle)
    return bp


def yards():
    k, sets = kit(), json.load(open(KIT + "sets.json"))
    cls = unreal.load_class(None, "/Script/RTS_Survival.WarsawPocketYard")
    if cls is None:
        return fail("class AWarsawPocketYard is not in this editor")
    for yard, cfg in L.YARDS.items():
        name = cfg["bp"]
        if ONLY not in name:
            continue
        bp = yard_blueprint(name, cls)
        named = rb._named(bp)
        root = named.get("__root__") or named.get("YardRoot")
        if root is None:
            fail("%s: no root in %s" % (name, list(named)))
            continue
        wanted = wanted_components(cfg, k, sets[yard], yard)
        for comp_name, comp_cls, _spec in wanted:
            rb._add_component(bp, root[0], comp_cls, comp_name)
        named = rb._named(bp)
        for comp_name, _cls, spec in wanted:
            if comp_name not in named:
                fail("%s: no component %s" % (name, comp_name))
            elif "box" in spec:
                nav(named[comp_name][1], spec["box"])
            else:
                setup(named[comp_name][1], spec, k)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        defaults(unreal.get_default_object(bp.generated_class()), cfg)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
        log("YARD %s components %d, nav boxes %d, tags %s" % (name, len(wanted), sum("box" in s for _n, _c, s in wanted), sorted({t for _n, _c, s in wanted for t in s.get("tags", [])})))


def defaults(cdo, cfg):
    cdo.set_editor_property("PartsTag", cfg["tag"])
    cdo.set_editor_property("StartFoodStage", cfg["food"])
    burnt = unreal.Map(unreal.MaterialInterface, unreal.MaterialInterface)
    for a, b in ((MATS + "/MI_WAR_Pocket_Roof", MATS + "/MI_WAR_Pocket_Roof_Burnt"), (MATS + "/MI_WAR_Pocket_Prop", MATS + "/MI_WAR_Pocket_Prop_Burnt"),
                 (BREW + "MI_BerlinBrewery_Copper", MATS + "/MI_WAR_Pocket_Copper_Burnt")):
        burnt[need(a)] = need(b)
    cdo.set_editor_property("BurntMaterials", burnt)
    for prop, (effect, scale, sound, attenuation) in L.BURSTS.items():
        b = cdo.get_editor_property(prop)
        b.set_editor_property("Effect", need(effect) if effect else None)
        b.set_editor_property("EffectScale", scale)
        b.set_editor_property("Sound", need(sound) if sound else None)
        b.set_editor_property("SoundAttenuation", need(attenuation) if attenuation else None)
        cdo.set_editor_property(prop, b)


STEPS = [s for s in os.environ.get("POC_STEPS", "textures,materials,meshes,parts,yards").split(",") if s]          # empty: another script uses the helpers
for step in STEPS:
    try:
        log("STEP " + step)
        globals()[step]()
    except Exception:  # noqa: BLE001
        FAILS.append(step)
        for line in traceback.format_exc().splitlines():
            log("ERR " + line)
if STEPS:
    save_the_rest()
    log("RESULT " + ("OK" if not FAILS else "FAIL " + str(FAILS)))
