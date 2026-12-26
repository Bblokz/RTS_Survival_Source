"""Warsaw Citadel: textures, material instances, meshes with LODs, Blueprints. Commandlet, rerunnable, saves only below HOME.

    python Source/Tools/WarsawMap/run_locked.py ue citadel -- sh Source/Tools/WarsawMap/citadel/ue.sh <log> [CIT_STEPS=materials,meshes,blueprints] [CIT_ONLY=name,name]
Needs the C++ classes AWarsawCitadelWall and AWarsawCitadelOpening. The Berlin ruin and brewery materials are only read.
Last line: CITADEL RESULT OK | FAIL [...]
"""
import json
import os
import sys
import traceback

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
sys.path[:0] = [TOOLS + "BerlinMap/ruinkit", TOOLS + "WallChunks"]
import cover_build as cb  # noqa: E402
import make_wall_holes_material as WH  # noqa: E402
import ruin_blueprints_build as rb  # noqa: E402
import ruin_material_build as RM  # noqa: E402

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawCitadel/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Citadel"
MATS, TEXS, MESHES, BPS = HOME + "/Materials", HOME + "/Textures", HOME + "/Meshes", HOME + "/Blueprints"
GLAZE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/BreweryEnclave/Materials/M_BerlinBrewery_Glaze"
LAMP = "/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/MI_LandingField_Lamp_Amber"
FX = "/Game/RTS_Survival/ImpactSfxVfx/"
CLOUD, PUFF = FX + "4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge", FX + "5Artillery/Stone/NS_Artillery_StoneImpact"
RUBBLE_DECAL = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal"      # read only: atlas decal, fades on walls
# blast mark: atlas cell, centre x, half size along the way, half size across, cm
MARKS = {"MainGate": (0, -200.0, 1500.0, 1150.0), "SecondWay": (1, 0.0, 1500.0, 1250.0)}
BREAK_CUE = "/Game/RTS_Survival/Sounds/Explosions/Debris/CityLarge/Cue_RTSDebris_HugeExplosion"
BREAK_ATT = "/Game/RTS_Survival/Sounds/Settings/Explosions/Att_Explosion_Tank"
BREAK_CONC = "/Game/RTS_Survival/Sounds/Settings/Explosions/SC_Explosion_Tank"
EAL, MEL, SDL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.SubobjectDataBlueprintFunctionLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
ONLY = [n for n in os.environ.get("CIT_ONLY", "").split(",") if n]
KIT = json.load(open(SRC + "citadel_kit.json"))["meshes"]
PRE = "SM_WAR_CIT_"
SW = {"Ruin_IsRubble": False, "Ruin_CloseUpDetail": False}
RUIN = {"MI_WAR_CIT_Brick": ({"RuinWallTile": 0.6}, {"RuinBrickColor": (0.86, 0.50, 0.40), "RuinPlasterColor": (0.80, 0.72, 0.58)}, SW),
        "MI_WAR_CIT_Rubble": ({"RuinRubbleTile": 1.2}, {"RuinRubbleColor": (0.92, 0.80, 0.68)}, dict(SW, Ruin_IsRubble=True))}
OWN = {"MI_WAR_CIT_Harvest": ("T_WAR_CIT_Harvest", dict(SootAmount=1.0, DustAmount=0.8, Metallic=0.0, RoughnessMul=1.0), (0.235, 0.212, 0.180)),
       "MI_WAR_CIT_Earth": ("T_WAR_CIT_Grass", dict(SootAmount=1.0, DustAmount=0.5, Metallic=0.0, RoughnessMul=1.0), (0.20, 0.17, 0.13))}
SLOT = {"M_WAR_CIT_Brick": "MI_WAR_CIT_Brick", "M_WAR_CIT_Rubble": "MI_WAR_CIT_Rubble", "M_WAR_CIT_Harvest": "MI_WAR_CIT_Harvest",
        "M_WAR_CIT_Earth": "MI_WAR_CIT_Earth", "M_WAR_CIT_Lamp": "MI_WAR_CIT_Lamp"}
HOLED = {"M_WAR_CIT_Brick": "MI_WAR_CIT_Brick_WallHoles", "M_WAR_CIT_Harvest": "MI_WAR_CIT_Harvest_WallHoles"}
WALLS = {"Curtain_A": 30000, "Curtain_B": 30000, "Curtain_C": 30000, "Curtain_Half": 30000, "ReentrantL": 30000, "ReentrantR": 30000,
         "ShoulderL": 30000, "ShoulderR": 30000, "Salient": 30000, "Salient_Broken": 30000, "InnerWall_A": 15000, "InnerWall_B": 15000,
         "InnerGate": 15000, "BatteryPit": 12000}
# goes down and vanishes / stays as a lowered remnant: health, reduction, sink cm, seconds, remnant, effect scale, bursts, debris, aims
SINK = {"WatchPost": (900, 5, 1300, 3.2, False, 0.8, 2, 8, [(0, 0, 330), (0, 0, 120)]),
        "GuardBags": (450, 5, 130, 1.2, False, 0.5, 1, 4, [(30, 0, 60)]),
        "Barracks": (9000, 15, 330, 3.0, True, 1.6, 4, 50, [(440, 300, 300), (440, -700, 300), (-440, 300, 300), (-440, -700, 300), (0, 0, 800)])}
FAILS = []


def log(text):
    unreal.log_warning("CITADEL " + str(text))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing " + path)
    return asset


def save(asset):
    if not EAL.save_loaded_asset(asset, False):
        FAILS.append("save " + asset.get_name())


def instance(name, parent):
    path = MATS + "/" + name
    mi = load(path) if EAL.does_asset_exist(path) else AT.create_asset(name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, load(parent))
    return mi


def marks():
    """The two blast marks: our atlas in Berlin's decal material."""
    for name, srgb, comp in (("T_WAR_CIT_Scorch_BCO", True, unreal.TextureCompressionSettings.TC_DEFAULT), ("T_WAR_CIT_Scorch_NRS", False, unreal.TextureCompressionSettings.TC_MASKS)):
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = SRC + "Textures/" + name + ".png", TEXS, name
        task.automated, task.replace_existing, task.save = True, True, False
        AT.import_asset_tasks([task])
        tex = load(TEXS + "/" + name)
        for key, value in dict(srgb=srgb, compression_settings=comp, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD, address_x=unreal.TextureAddress.TA_CLAMP,
                               address_y=unreal.TextureAddress.TA_CLAMP, virtual_texture_streaming=False).items():
            tex.set_editor_property(key, value)
        save(tex)
    for short, (cell, _x, _a, _b) in MARKS.items():
        mi = instance("MI_WAR_CIT_Blast_" + short, RUBBLE_DECAL)
        MEL.set_material_instance_scalar_parameter_value(mi, "Cell", float(cell))
        for par, suf in (("RubbleBCO", "_BCO"), ("RubbleNRS", "_NRS")):
            MEL.set_material_instance_texture_parameter_value(mi, par, load(TEXS + "/T_WAR_CIT_Scorch" + suf))
        MEL.update_material_instance(mi)
        if MEL.get_material_instance_texture_parameter_value(mi, "RubbleBCO") != load(TEXS + "/T_WAR_CIT_Scorch_BCO"):
            FAILS.append("blast mark " + short)
        save(mi)


def materials():
    for name in ("T_WAR_CIT_Harvest_D", "T_WAR_CIT_Harvest_N", "T_WAR_CIT_Grass_D", "T_WAR_CIT_Grass_N"):
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = SRC + "Textures/" + name + ".png", TEXS, name
        task.automated, task.replace_existing, task.save = True, True, False
        AT.import_asset_tasks([task])
        tex, nrm = load(TEXS + "/" + name), name.endswith("_N")
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if nrm else unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("srgb", not nrm)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if nrm else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(tex)

    def own(mi, row):
        tex, scalars, dust = row
        for par, suf in (("BaseTex", "_D"), ("NormalTex", "_N")):
            MEL.set_material_instance_texture_parameter_value(mi, par, load(TEXS + "/" + tex + suf))
        for par, v in scalars.items():
            MEL.set_material_instance_scalar_parameter_value(mi, par, v)
        MEL.set_material_instance_vector_parameter_value(mi, "DustColor", unreal.LinearColor(*dust, 1.0))
        MEL.update_material_instance(mi)
    for name, row in RUIN.items():
        mi = instance(name, RM.FOLDER + "/M_BerlinRuin")
        RM._apply(mi, *row)
        save(mi)
    for name, row in OWN.items():
        mi = instance(name, GLAZE)
        own(mi, row)
        save(mi)
    marks()
    if not EAL.does_asset_exist(MATS + "/MI_WAR_CIT_Lamp"):
        save(EAL.duplicate_asset(LAMP, MATS + "/MI_WAR_CIT_Lamp"))
    for master in (RM.FOLDER + "/M_BerlinRuin", GLAZE):              # must exist: this script never builds into the Berlin folders
        load(master + WH.SUFFIX)
    place = load(RM.PLACEHOLDER_MESH)
    mi = WH.make_holes_instance(MATS + "/MI_WAR_CIT_Brick", MATS, place, grid_axis=None, two_sided=True, name="MI_WAR_CIT_Brick_WallHoles",
                                inner_tint=True, inner_darken=0.65, inner_color=(0.085, 0.055, 0.045))
    RM._apply(mi, *RUIN["MI_WAR_CIT_Brick"])
    save(mi)
    mi = WH.make_holes_instance(MATS + "/MI_WAR_CIT_Harvest", MATS, place, grid_axis=None, two_sided=True, name="MI_WAR_CIT_Harvest_WallHoles")
    own(mi, OWN["MI_WAR_CIT_Harvest"])
    save(mi)
    for name in sorted(set(SLOT.values()) | set(HOLED.values())):
        s = MEL.get_statistics(load(MATS + "/" + name))
        log("STATS %s ps=%d tex=%d parent %s" % (name, s.num_pixel_shader_instructions, s.num_pixel_texture_samples, load(MATS + "/" + name).get_editor_property("parent").get_name()))


def meshes():
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    names = [n for n in KIT if not ONLY or n[len(PRE):] in ONLY]
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for name in names:
        ui = unreal.FbxImportUI()
        for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                               mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
            ui.set_editor_property(key, value)
        opts = dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                    vertex_color_import_option=unreal.VertexColorImportOption.REPLACE)
        data = ui.get_editor_property("static_mesh_import_data")
        for key, value in dict(opts, combine_meshes=True, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
            data.set_editor_property(key, value)
        path = MESHES + "/" + name
        if EAL.does_asset_exist(path):
            aid = load(path).get_editor_property("asset_import_data")
            for key, value in opts.items():
                aid.set_editor_property(key, value)
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = SRC + "FBX/" + name + ".fbx", MESHES, name
        task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
        AT.import_asset_tasks([task])
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name in names:
        info, mesh = KIT[name], load(MESHES + "/" + name)
        slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
        for i, slot in enumerate(slots):
            mesh.set_material(i, load(MATS + "/" + SLOT[slot]))
        mesh.set_editor_property("light_map_coordinate_index", 1)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if info["tris"] > 2000:
            o = unreal.EditorScriptingMeshReductionOptions()
            o.set_editor_property("auto_compute_lod_screen_size", False)
            o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(1.0, 1.0), unreal.EditorScriptingMeshReductionSettings(0.5, 0.30),
                                                         unreal.EditorScriptingMeshReductionSettings(0.2, 0.12)])
            sms.set_lods(mesh, o)
        mesh.modify()
        save(mesh)
        b, (lo, hi) = mesh.get_bounding_box(), info["bounds_m_unreal"]
        err = max(abs(a - c * 100) for a, c in zip((b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z), lo + hi))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        log("MESH %-28s tris %s hulls %d/%d bounds err %.1f cm colours %s" % (name, tris, hulls, info["hulls"], err, sms.has_vertex_colors(mesh)))
        if err > 3 or hulls != info["hulls"] or not sms.has_vertex_colors(mesh):
            FAILS.append("mesh " + name)


# ------------------------------------------------------------------ Blueprints
def native(name):
    cls = unreal.load_class(None, "/Script/RTS_Survival." + name)
    if cls is None:
        raise RuntimeError("C++ class missing in this DLL: " + name)
    return cls


def blueprint(name, parent):
    path = BPS + "/" + name
    if EAL.does_asset_exist(path):
        return load(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    return AT.create_asset(name, BPS, unreal.Blueprint, factory)


def nav_box(comp, b):
    cx, cy, z0, z1, hx, hy, yaw = b
    rb.setup_nav_box(comp, (cx - hx, cy - hy, z0, cx + hx, cy + hy, z1))
    comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))


def parts(bp, boxes, holes):
    """Adds and removes our components; holes: component names. Returns name -> own template."""
    named = cb._named(bp)
    actor, root = named["__actor__"][0], next(named[n][0] for n in ("WallRoot", "OpeningRoot", "DefaultSceneRoot", "__root__") if n in named)
    nav = ["NavBlock_%02d" % i for i in range(len(boxes))]
    for extra in [n for n in named if n.startswith(("NavBlock_", "Holes_", "WallHoleDamage")) and n not in nav + holes]:
        cb.SDS.delete_subobject(actor, named[extra][0], bp)
    if "StaticMesh" not in named:
        cb._add_component(bp, root, unreal.StaticMeshComponent, "StaticMesh")
    for n in nav:
        if n not in named:
            cb._add_component(bp, root, unreal.BoxComponent, n)
    for n in holes:
        if n not in named:
            cb._add_component(bp, actor, unreal.WallHoleDamageComponent, n)
    named = cb._named(bp)
    own = {n: cb._own(bp, named, n) for n in named if not n.startswith("__")}
    for n, b in zip(nav, boxes):
        nav_box(own[n], b)
    return own


def set_mesh(comp, short):
    rb.setup_mesh_template(comp, load(MESHES + "/" + PRE + short) if short else None)


def set_holes(comp, short, mesh_component, collapse, max_radius=190.0):
    pieces = rb.debris_meshes()
    rb.setup_holes_template(comp, "core", False, pieces, True, "E2_Citadel")
    comp.set_editor_property("WallMeshComponentName", mesh_component)
    slots = [str(s.get_editor_property("material_slot_name")) for s in load(MESHES + "/" + PRE + short).get_editor_property("static_materials")]
    comp.set_editor_property("DamagedMaterials", [load(MATS + "/" + HOLED[s]) if s in HOLED else None for s in slots])
    hole = comp.get_editor_property("HoleSettings")
    hole.set_editor_property("max_hole_radius", max_radius)
    comp.set_editor_property("HoleSettings", hole)
    grid = comp.get_editor_property("GridSettings")
    grid.set_editor_property("max_collapse_pieces", collapse)
    comp.set_editor_property("GridSettings", grid)


def defaults(bp, health, reduction, aims):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", float(health))
    cdo.set_editor_property("damage_reduction", float(reduction))
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(*a) for a in aims])
    return cdo


def finish(bp, note):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log("BP %s %s" % (bp.get_name(), note))


def wall_aims(short):
    path = KIT[PRE + short].get("path")
    if short == "InnerGate":
        return [(0, 675, 300), (0, -675, 300)]
    if not path:
        return [(410, 0, 90), (0, 410, 90), (0, -410, 90)]
    out = []
    for a, b in zip(path, path[1:]):
        L = ((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2) ** 0.5
        t = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
        for f in (0.25, 0.75):
            p = [(a[i] + (b[i] - a[i]) * f) * 100 for i in (0, 1)]
            for w, z in (((120, 250), (-120, 250)) if short.startswith("Inner") else ((260, 300), (200, 650), (-530, 250))):
                out.append((p[0] + t[1] * w, p[1] - t[0] * w, z))
    return out


def ref(asset):
    return "\"%s'%s'\"" % (asset.get_class().get_path_name(), asset.get_path_name())


def filled(struct, text):
    """The fields are EditDefaultsOnly: Python may not set them one by one, a text import may."""
    if not struct.import_text(text):
        raise RuntimeError("struct text refused: " + text)
    return struct


def burst(effect, offset, scale, delay):
    b = filled(unreal.WarsawCitadelBurst(), "(Effect=%s,Offset=(X=%f,Y=%f,Z=%f),Scale=%f,DelaySeconds=%f)" % (ref(load(effect)), *offset, scale, delay))
    if b.get_editor_property("effect") is None:
        raise RuntimeError("burst lost its effect " + effect)
    return b


def way_block(comp, centre, extent):
    rb.setup_nav_box(comp, [centre[i] - extent[i] for i in range(3)] + [centre[i] + extent[i] for i in range(3)])


def blast_mark(own, short):
    """Soot and brick dust under the opened way. The meshes of the opening take no decals, or the mark would lie on the fallen door."""
    _cell, x, along, across = MARKS[short]
    mark = own["BlastMark"]
    mark.set_editor_property("decal_material", load(MATS + "/MI_WAR_CIT_Blast_" + short))
    mark.set_editor_property("relative_location", unreal.Vector(x, 0, 0))
    mark.set_editor_property("decal_size", unreal.Vector(120.0, across, along))         # looks down: its Z is the way
    for name in ("StaticMesh", "ClosedMesh", "LeafLeft", "LeafRight", "OpenMesh"):
        own[name].set_editor_property("receives_decals", False)


def sounds(cdo):
    s = filled(unreal.WarsawCitadelOpeningSound(), "(BreakSound=%s,BreakAttenuation=%s,BreakConcurrency=%s)" % tuple(ref(load(p)) for p in (BREAK_CUE, BREAK_ATT, BREAK_CONC)))
    if s.get_editor_property("break_sound") is None:
        raise RuntimeError("the break sound was not taken")
    cdo.set_editor_property("sounds", s)


def blueprints():
    wall, opening = native("WarsawCitadelWall"), native("WarsawCitadelOpening")
    for short, health in WALLS.items():
        if ONLY and short not in ONLY:
            continue
        bp = blueprint("BP_WAR_CIT_" + short, wall)
        boxes = KIT[PRE + short]["nav_boxes"]
        own = parts(bp, boxes, ["WallHoleDamage"])
        set_mesh(own["StaticMesh"], short)
        set_holes(own["WallHoleDamage"], short, "StaticMesh", 40, 130.0 if short.startswith(("Inner", "Battery")) else 190.0)
        defaults(bp, health, 20, wall_aims(short))
        finish(bp, "health %d nav %d" % (health, len(boxes)))

    if not ONLY or "MainGate" in ONLY:
        bp = blueprint("BP_WAR_CIT_MainGate", opening)
        own = parts(bp, KIT[PRE + "MainGate"]["nav_boxes"], ["WallHoleDamage", "Holes_LeafLeft", "Holes_LeafRight"])
        for comp, short in (("StaticMesh", "MainGate"), ("ClosedMesh", "MainGate_Closed"), ("LeafLeft", "MainGate_LeafL"), ("LeafRight", "MainGate_LeafR"), ("OpenMesh", "MainGate_Open")):
            set_mesh(own[comp], short)
        own["LeafLeft"].set_editor_property("relative_location", unreal.Vector(100, -700, 0))
        own["LeafRight"].set_editor_property("relative_location", unreal.Vector(100, 700, 0))
        set_holes(own["WallHoleDamage"], "MainGate", "StaticMesh", 40)
        for side in ("Left", "Right"):
            set_holes(own["Holes_Leaf" + side], "MainGate_Leaf" + side[0], "Leaf" + side, 10, 90.0)
            # no thrown pieces: they fall in one row under the leaves and read as a lumpy strip across the way; the bursts bring their own stones
            own["Holes_Leaf" + side].set_editor_property("DebrisMeshes", [])
        blast_mark(own, "MainGate")
        way_block(own["WayBlock"], (-65, 0, 0), (510, 760, 600))
        cdo = defaults(bp, 14000, 20, [(110, y, z) for y in (-500, -200, 200, 500) for z in (200, 480)])
        cdo.set_editor_property("damage_opens", True)
        cdo.set_editor_property("leaf_swing_degrees", 88.0)
        cdo.set_editor_property("collapse_depth", 0.0)
        cdo.set_editor_property("swap_delay_seconds", 0.35)
        # the first four stand before the leaves when they go; the late ones follow the door into the court and the falling beam
        cdo.set_editor_property("bursts", [burst(CLOUD, (150, 0, 150), 1.5, 0.0), burst(PUFF, (200, -400, 300), 2.0, 0.0), burst(PUFF, (200, 400, 300), 2.0, 0.05), burst(PUFF, (250, 0, 650), 1.8, 0.12),
                                           burst(PUFF, (450, -620, 420), 1.8, 0.0),                    # before the beam that hangs down after the change
                                           burst(PUFF, (-1000, 0, 60), 2.0, 0.55), burst(PUFF, (650, -620, 60), 1.5, 0.8)])
        sounds(cdo)
        finish(bp, "health 14000")

    if not ONLY or "SecondWay" in ONLY:
        bp = blueprint("BP_WAR_CIT_SecondWay", opening)
        own = parts(bp, KIT[PRE + "SecondWay"]["nav_boxes"], ["WallHoleDamage", "Holes_Closed"])
        for comp, short in (("StaticMesh", "SecondWay"), ("ClosedMesh", "SecondWay_Closed"), ("LeafLeft", None), ("LeafRight", None), ("OpenMesh", "SecondWay_Open")):
            set_mesh(own[comp], short)
        set_holes(own["WallHoleDamage"], "SecondWay", "StaticMesh", 40)
        set_holes(own["Holes_Closed"], "SecondWay_Closed", "ClosedMesh", 70)
        blast_mark(own, "SecondWay")
        way_block(own["WayBlock"], (-115, 0, 0), (430, 640, 600))
        cdo = defaults(bp, 30000, 20, wall_aims("SecondWay"))
        cdo.set_editor_property("damage_opens", False)
        cdo.set_editor_property("collapse_depth", 950.0)
        cdo.set_editor_property("collapse_seconds", 1.6)
        cdo.set_editor_property("swap_delay_seconds", 0.35)
        cdo.set_editor_property("bursts", [burst(CLOUD, (250, 0, 100), 1.7, 0.0), burst(PUFF, (380, -350, 250), 2.2, 0.0), burst(PUFF, (380, 350, 250), 2.2, 0.05), burst(PUFF, (300, 0, 750), 2.0, 0.12),
                                           burst(PUFF, (600, -900, 60), 1.8, 0.0), burst(PUFF, (600, 900, 60), 1.8, 0.0),      # over the brick fans
                                           burst(PUFF, (-650, 0, 100), 2.2, 0.5), burst(CLOUD, (0, 0, 60), 1.5, 1.0), burst(PUFF, (600, 0, 60), 2.0, 1.4)])
        sounds(cdo)
        finish(bp, "sealed until state 1")

    base = load(rb.ROOT + "Blueprints/" + rb.BASE_NAME)
    if not rb.base_death_ready(base):
        raise RuntimeError("the ruin base has no death graph")
    for short, (health, reduction, sink, seconds, remnant, fx, bursts, debris, aims) in SINK.items():
        if ONLY and short not in ONLY:
            continue
        bp = blueprint("BP_WAR_CIT_" + short, base.generated_class())
        boxes = KIT[PRE + short]["nav_boxes"]
        own = parts(bp, boxes, ["WallHoleDamage"])
        set_mesh(own["StaticMesh"], short)
        set_holes(own["WallHoleDamage"], short, "StaticMesh", debris, 150.0 if short == "Barracks" else 60.0)
        for i in range(len(boxes)):
            own["NavBlock_%02d" % i].set_editor_property("component_tags", [rb.REMNANT_NAV_TAG] if remnant else [])
        cdo = defaults(bp, health, reduction, aims)
        values, _info = rb.death_defaults("E2_Citadel", load(MESHES + "/" + PRE + short))
        values.update(SinkOnDeath=True, LeaveRemnant=remnant, SinkDeltaZ=float(sink), SinkTime=seconds, DeathHeapsSmall=[], DeathHeapsLarge=[], DeathDustVfx=load(PUFF),
                      DeathDustScale=unreal.Vector(fx, fx, fx), DeathDustSpeed=0.6, DustPulseInterval=round(seconds / max(bursts - 0.5, 0.5), 2), SinkMinTilt=1.0, SinkMaxTilt=2.5)
        for key, value in values.items():
            cdo.set_editor_property(key, value)
        finish(bp, "health %d sink %d remnant %s nav %d" % (health, sink, remnant, len(boxes)))
    gate = unreal.get_default_object(load("/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/BP_RusWallGateA").generated_class())
    log("REFERENCE Soviet wall gate health %s reduction %s" % (gate.get_editor_property("health"), gate.get_editor_property("damage_reduction")))


def held():
    """Files of this package that a game or editor has open: an import would leave a mix of old and new."""
    out, top = [], unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + HOME[len("/Game/"):]
    for folder, _dirs, files in os.walk(top):
        for name in files:
            try:
                open(os.path.join(folder, name), "r+b").close()                # writes nothing
            except OSError:
                out.append(name)
    return out


if held():
    log("RESULT HELD by another process: %s" % held()[:4])
    raise SystemExit
for step in os.environ.get("CIT_STEPS", "materials,meshes,blueprints").split(","):
    try:
        log("STEP " + step)
        globals()[step]()
    except Exception:  # noqa: BLE001
        FAILS.append(step)
        for line in traceback.format_exc().splitlines():
            log("ERR " + line)
log("RESULT " + ("OK" if not FAILS else "FAIL " + str(FAILS)))
