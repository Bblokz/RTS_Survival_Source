"""Paris landmarks Arc de Triomphe + Les Invalides: textures, limestone material, meshes, LODs, Blueprints.

    python Source/Tools/ParisMap/run_locked.py ue paris-arcinvalides --debuggame -- sh Source/Tools/ParisMap/arcinvalides/pai_ue.sh <log> [PAI_STEPS=materials,meshes,blueprints]

Headless commandlet, never the shared editor. Writes only below /Game/RTS_Survival/Blueprints/Environment/Paris/ArcInvalides.
Reuses the graph of the Berlin ruin material and the shared hole library; the Berlin assets are only read.
"""
import json
import os
import sys
import traceback

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
sys.path[:0] = [TOOLS + "BerlinMap/ruinkit", TOOLS + "WallChunks"]
import make_wall_holes_material as WH  # noqa: E402
import ruin_blueprints_build as rb  # noqa: E402
import ruin_material_build as RM  # noqa: E402

KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisArcInvalides/"
PNG = "D:/UE5Projects/RTS_Survival/Saved/Paris/arcinvalides/textures/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/ArcInvalides"
MATS, TEXS, MESHES = HOME + "/Materials", HOME + "/Textures", HOME + "/Meshes"
BRONZE = "/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/M_BG_BronzePatina"
EAL, MEL, PROP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
TOOLS_H = unreal.AssetToolsHelpers.get_asset_tools()

COMMON = {"RuinWallTile": 0.5, "RuinRubbleTile": 0.75}
DUST = {"RuinDustColor": (0.255, 0.230, 0.190)}
LEAD = dict(DUST, RuinPlasterColor=(0.30, 0.36, 0.42))
SW = {"Ruin_IsRubble": False, "Ruin_CloseUpDetail": False}
INSTANCES = {
    "MI_ParisStone_Wall": (COMMON, DUST, SW),
    "MI_ParisStone_Lead": (COMMON, LEAD, SW),
    "MI_ParisStone_Rubble": (COMMON, DUST, dict(SW, Ruin_IsRubble=True)),
}
METAL = {
    "MI_Paris_GoldLeaf": ({"BronzeDark": (0.20, 0.125, 0.032), "BronzeLight": (0.52, 0.345, 0.105),     # dull leaf, brown tarnish
                           "VerdDark": (0.040, 0.031, 0.018), "VerdLight": (0.135, 0.095, 0.042)}, {"PatinaAmount": 1.0}),
    "MI_Paris_CannonBronze": ({"BronzeDark": (0.075, 0.050, 0.028), "BronzeLight": (0.16, 0.105, 0.055),
                               "VerdDark": (0.055, 0.095, 0.075), "VerdLight": (0.11, 0.17, 0.135)}, {"PatinaAmount": 0.85}),
}
SLOT = {"M_Paris_Stone": "MI_ParisStone_Wall", "M_Paris_Rubble": "MI_ParisStone_Rubble", "M_Paris_Lead": "MI_ParisStone_Lead",
        "M_Paris_Gold": "MI_Paris_GoldLeaf", "M_Paris_Bronze": "MI_Paris_CannonBronze"}
HOLED = {"M_Paris_Stone": "MI_ParisStone_Wall_Holes", "M_Paris_Lead": "MI_ParisStone_Lead_Holes"}
# mesh -> (Blueprint, health, reduction, largest hole radius, share of the face that may be shot away, aim points in metres)
LANDMARKS = {
    "SM_Paris_ArcDeTriomphe": ("BP_Paris_ArcDeTriomphe", 40000, 20, 200, [(8.5, 4.6, 5), (-8.5, 4.6, 5), (8.5, -4.6, 5), (-8.5, -4.6, 5), (8, 0, 18), (-8, -2, 18)]),
    "SM_Paris_InvalidesDome": ("BP_Paris_InvalidesDome", 40000, 20, 200, [(-7.8, -8, 4), (-7.8, 6, 4), (7.8, -8, 4), (7.8, 8, 4), (0, 11.6, 5), (0, -11.6, 5)]),
    "SM_Paris_InvalidesWing_W": ("BP_Paris_InvalidesWing_W", 18000, 20, 150, None),
    "SM_Paris_InvalidesWing_E": ("BP_Paris_InvalidesWing_E", 18000, 20, 150, None),
}
PROPS = ["ColumnDrums_A", "ColumnDrums_B", "Statue_A", "Statue_B", "CannonRow", "CannonFallen"]
FAILS = []


def log(text):
    unreal.log("PAI " + str(text))


def save(asset):
    if not EAL.save_loaded_asset(asset, False):
        FAILS.append("save " + asset.get_name())
        log("SAVE FAILED " + asset.get_path_name())


def kit():
    return json.load(open(KIT + "paris_arcinvalides_kit.json"))["meshes"]


# ------------------------------------------------------------------ materials
def textures():
    out = {}
    for key, name in (("T_BerlinRuin_Plaster_D", "T_ParisStone_Face_D"), ("T_BerlinRuin_Brick_D", "T_ParisStone_Core_D"),
                      ("T_BerlinRuin_Rubble_D", "T_ParisStone_Rubble_D")):
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = PNG + name + ".png", TEXS, name
        task.automated, task.replace_existing, task.save = True, True, False
        TOOLS_H.import_asset_tasks([task])
        tex = unreal.load_asset(TEXS + "/" + name)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(tex)
        out[key] = tex
    out["T_BerlinRuin_N"] = unreal.load_asset(RM.FOLDER + "/T_BerlinRuin_N")       # only behind the unused close-up switch
    return out


def instance(name, parent):
    path = MATS + "/" + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS_H.create_asset(
        name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(parent))
    return mi


def metals():
    for name, (vectors, scalars) in METAL.items():
        mi = instance(name, BRONZE)
        RM._apply(mi, scalars, vectors, {})
        save(mi)


def materials():
    tex = textures()
    path = MATS + "/M_ParisStone"
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        RM.clear_graph(m)
    else:
        m = TOOLS_H.create_asset("M_ParisStone", MATS, unreal.Material, unreal.MaterialFactoryNew())
    for key, value in RM.MASTER_FLAGS.items():
        m.set_editor_property(key, value)
    g = RM.Graph(m)
    base, rough, normal = RM.build_graph(g, tex)
    for node, prop in ((base, PROP.MP_BASE_COLOR), (rough, PROP.MP_ROUGHNESS), (normal, PROP.MP_NORMAL)):
        if node is not None and not MEL.connect_material_property(node, "", prop):
            g.failed += 1
    MEL.layout_material_expressions(m)
    MEL.recompile_material(m)
    save(m)
    log("M_ParisStone built, failed links %d" % g.failed)
    if g.failed:
        FAILS.append("material links")
    for name, (scalars, vectors, switches) in INSTANCES.items():
        mi = instance(name, path)
        RM._apply(mi, scalars, vectors, switches)
        save(mi)
    metals()
    if EAL.does_asset_exist(path + WH.SUFFIX):                                # own copy: rebuilt with the master
        EAL.delete_asset(path + WH.SUFFIX)
    for slot, name in HOLED.items():
        source = SLOT[slot]
        mi = WH.make_holes_instance(MATS + "/" + source, MATS, unreal.load_asset(RM.PLACEHOLDER_MESH), grid_axis=None, two_sided=True,
                                    name=name, inner_tint=True, inner_darken=0.62, inner_color=(0.085, 0.076, 0.064))
        RM._apply(mi, *INSTANCES[source])
        save(mi)
    masked, opaque = WH.check_mask_live(unreal.load_asset(path + WH.SUFFIX))
    log("mask live: holes master %d ps instructions, opaque %d" % (masked, opaque))
    for name in list(INSTANCES) + list(HOLED.values()) + list(METAL):
        s = MEL.get_statistics(unreal.load_asset(MATS + "/" + name))
        log("STATS %s ps=%d vs=%d tex=%d" % (name, s.num_pixel_shader_instructions, s.num_vertex_shader_instructions, s.num_pixel_texture_samples))


# ------------------------------------------------------------------ meshes
def meshes():
    only = os.environ.get("PAI_ONLY", "").split(",")                          # e.g. PAI_ONLY=ArcDeTriomphe,Inv_Statue
    k = {n: i for n, i in kit().items() if any(o in n for o in only)}
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for name in k:
        ui = unreal.FbxImportUI()
        for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                               mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
            ui.set_editor_property(key, value)
        data = ui.get_editor_property("static_mesh_import_data")
        opts = dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                    vertex_color_import_option=unreal.VertexColorImportOption.REPLACE)
        for key, value in dict(opts, combine_meshes=True, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
            data.set_editor_property(key, value)
        path = MESHES + "/" + name
        if EAL.does_asset_exist(path):
            aid = unreal.load_asset(path).get_editor_property("asset_import_data")
            for key, value in opts.items():
                aid.set_editor_property(key, value)
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = KIT + "FBX/" + name + ".fbx", MESHES, name
        task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
        TOOLS_H.import_asset_tasks([task])
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name, info in k.items():
        mesh = unreal.load_asset(MESHES + "/" + name)
        if mesh is None:
            FAILS.append("import " + name)
            continue
        slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
        for i, slot in enumerate(slots):
            mat = "MI_ParisStone_Wall_Holes" if "Debris" in name else SLOT.get(slot)     # debris flies as Niagara meshes
            if mat is None:
                FAILS.append("slot %s %s" % (name, slot))
                continue
            mesh.set_material(i, unreal.load_asset(MATS + "/" + mat))
        mesh.set_editor_property("light_map_coordinate_index", 1)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if info["tris"] > 2000:
            o = unreal.EditorScriptingMeshReductionOptions()
            o.set_editor_property("auto_compute_lod_screen_size", False)
            o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(1.0, 1.0),
                                                         unreal.EditorScriptingMeshReductionSettings(0.45, 0.42),
                                                         unreal.EditorScriptingMeshReductionSettings(0.18, 0.16)])
            sms.set_lods(mesh, o)
        mesh.modify()
        save(mesh)
        box = mesh.get_bounding_box()
        lo, hi = info["bounds_m_unreal"]
        err = max(abs(a - b * 100) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), lo + hi))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        vc = sms.has_vertex_colors(mesh)
        log("MESH %-28s tris %s hulls %d/%d bounds err %.1f cm colours %s slots %s" % (name, tris, hulls, info["hulls"], err, vc, slots))
        if err > 5 or hulls != info["hulls"] or not vc:
            FAILS.append("mesh " + name)


# ------------------------------------------------------------------ Blueprints
def nav_box(comp, b):
    cx, cy, z0, z1, hx, hy, yaw = b
    rb.setup_nav_box(comp, (cx - hx, cy - hy, z0, cx + hx, cy + hy, z1))
    comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))


def blueprints():
    k = kit()
    rb.BLUEPRINTS = HOME
    base = unreal.load_asset(rb.ROOT + "Blueprints/" + rb.BASE_NAME)
    pieces = [unreal.load_asset(MESHES + "/SM_Paris_StoneDebris_%d" % i) for i in range(6)]
    for mesh_name, (bp_name, health, reduction, max_hole, aims) in LANDMARKS.items():
        mesh = unreal.load_asset(MESHES + "/" + mesh_name)
        bp, _created = rb.get_or_create_blueprint(bp_name, base)
        boxes = k[mesh_name]["nav_boxes"]
        named = rb.ensure_components(bp, len(boxes))
        rb.setup_mesh_template(named["StaticMesh"][1], mesh)
        holes = named["WallHoleDamage"][1]
        rb.setup_holes_template(holes, "hero", False, pieces, True, "E2_Paris")
        # one entry per slot; a slot without a hole material (rubble, gold) stays whole
        slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
        holes.set_editor_property("DamagedMaterials", [unreal.load_asset(MATS + "/" + HOLED[s]) if s in HOLED else None for s in slots])
        hole = holes.get_editor_property("HoleSettings")
        hole.set_editor_property("max_hole_radius", float(max_hole))
        holes.set_editor_property("HoleSettings", hole)
        for i, b in enumerate(boxes):
            nav_box(named["NavBlock_%02d" % i][1], b)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        cdo.set_editor_property("damage_reduction", float(reduction))
        if aims is None:                                                     # the front wall of the standing bays
            sign = 1 if mesh_name.endswith("_W") else -1
            aims = [(x * sign, 2.8 * sign, 2.9) for x in (-10.5, -4.5, 0.0, 12.0)] + [(-7.5 * sign, -2.9 * sign, 3.2)]
        cdo.set_editor_property("aim_offset_points", [unreal.Vector(x * 100, y * 100, z * 100) for x, y, z in aims])
        # Mission places: the shared death graph does nothing without SinkOnDeath, so at zero health the landmark stays.
        cdo.set_editor_property("SinkOnDeath", False)
        cdo.set_editor_property("LeaveRemnant", True)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
        log("BP %s nav %d health %d holes on %s" % (bp_name, len(boxes), health, [s for s in slots if s in HOLED]))
    for short in PROPS:
        mesh_name, bp_name = "SM_Paris_Inv_" + short, "BP_Paris_Inv_" + short
        path = HOME + "/" + bp_name
        if EAL.does_asset_exist(path):
            bp = unreal.load_asset(path)
        else:
            factory = unreal.BlueprintFactory()
            factory.set_editor_property("parent_class", unreal.Actor)
            bp = TOOLS_H.create_asset(bp_name, HOME, unreal.Blueprint, factory)
        named = rb._named(bp)
        if "__root__" not in named:
            rb._add_component(bp, named["__actor__"][0], unreal.SceneComponent, "DefaultSceneRoot")
            named = rb._named(bp)
        named["__root__"][1].set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        boxes = k[mesh_name]["nav_boxes"]
        if "StaticMesh" not in named:
            rb._add_component(bp, named["__root__"][0], unreal.StaticMeshComponent, "StaticMesh")
        for i in range(len(boxes)):
            if "NavBlock_%02d" % i not in named:
                rb._add_component(bp, named["__root__"][0], unreal.BoxComponent, "NavBlock_%02d" % i)
        named = rb._named(bp)
        comp = named["StaticMesh"][1]
        rb.setup_mesh_template(comp, unreal.load_asset(MESHES + "/" + mesh_name))
        comp.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
        for channel in (unreal.CollisionChannel.ECC_ENEMY, unreal.CollisionChannel.ECC_PLAYER):       # no attack target
            comp.set_collision_response_to_channel(channel, unreal.CollisionResponseType.ECR_IGNORE)
        for i, b in enumerate(boxes):
            nav_box(named["NavBlock_%02d" % i][1], b)
        cdo = unreal.get_default_object(bp.generated_class())
        tick = cdo.get_editor_property("primary_actor_tick")
        tick.set_editor_property("start_with_tick_enabled", False)
        cdo.set_editor_property("primary_actor_tick", tick)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(bp)
        log("BP %s nav %d components %s" % (bp_name, len(boxes), [n for n in rb._named(bp) if not n.startswith("__")]))


for step in os.environ.get("PAI_STEPS", "materials,meshes,blueprints").split(","):
    try:
        log("STEP " + step)
        globals()[step]()
    except Exception:  # noqa: BLE001
        FAILS.append(step)
        for line in traceback.format_exc().splitlines():
            log("ERR " + line)
log("RESULT " + ("OK" if not FAILS else "FAIL " + str(FAILS)))
