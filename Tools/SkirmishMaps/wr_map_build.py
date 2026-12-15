"""In-editor build of SK_Wrack, the battleship-on-a-dry-sea-floor 1v1 skirmish map (round 4 design, built 2026-12-12).

Design: MapDesigner/Skirmish/Wrack (Wrack_Design.md, gen_wrack.py). Terrain and dressing:
Source/Tools/SkirmishMaps/wr_terrain_gen.py -> Saved/SkirmishMaps/Wrack/terrain. Kit: D:/Blender/.../Environment/Wrack/
Model/gen_wrack_kit.py (FBX/, wrk_kit.json). Runs inside a throwaway editor (wr_editor_nullrhi.sh) driven by
wr_editor_server.py / wr_cmd.py:

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import wr_map_build as G; importlib.reload(G)
    G.step_kit()                       # once: import the ship kit and build its materials
    import wr_breach_build as B; B.run()   # once: the hangar plating breach Blueprints
    G.step_base()                      # template copy, strip, desert landscape, level actors, light
    G.step_rebuild(landscape=False)    # gameplay + walls + nav boxes + dressing + bakes
    _defer = G.W.rebuild_nav_and_save()

Generic steps come from wismut_map_build (retargeted globals); the skirmish steps are copies of gh_map_build's (desert
landscape and FirstMission light from lb_map_build). Every placed actor has the WR_ label prefix and sits under the
outliner folder Wrack/. Mirrored north / south: HQ 1 south (the human's default start), HQ 2 north (the AI's).
"""
import importlib
import json
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import wismut_map_build as W  # noqa: E402

importlib.reload(W)

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Wrack/"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack"
DATA = MAP_PATH + "/"                      # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "WR_", "Wrack/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable/"
LANDSCAPE_MI = DATA + "MI_WR_Landscape_DesertPaintable"
PROBE_FILE = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/probe_firstmission.json"
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/WR_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
W.LANDSCAPE_MATERIAL = LANDSCAPE_MI
W.LAYER_INFOS = {name: LS + "%s_LayerInfo" % name for name in
                 ("Sand", "DesertGravel", "DesertRockDark", "ScorchSandyStone", "Weedy", "ScorchConcrete")}
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -1000.0, 3200.0
W.NAV_LOW, W.NAV_HIGH = -800.0, 2000.0      # floors from -1.6 m (craters) to +8 m (salvage tower deck 2)
W.LAYOUT = {}
W.HEIGHTS = None
AI_PLAYER = 2
REPORT = []
DRESS_FILE = SAVED + "terrain/WR_dress.json"

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT_HOME = ENV + "Wrack/Kit"
KIT_SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Wrack/Model/"
# Leitungsbruch's grade (art round 3): desert peach with a darker ground
LOOK = {"sat": 0.82, "gain": (0.95, 0.95, 0.90), "contrast": 1.12,
        "landscape": {"Brightness": 0.5, "ScorchConcreteTillingMlt": 0.18}}
DECAL_MESHES = ("DeckPlate", "Teak", "Debris", "ChainSeg")     # floor pieces: decals (selection, impacts) still show


def log(text):
    REPORT.append(str(text))
    W.log("WR " + str(text))


def L():
    if not W.LAYOUT:
        W.load_layout()
    return W.LAYOUT


def xy(fid):
    L()
    return W.feature(fid)["points"][0]


def gz(x, y):
    L()
    return W.ground_z(x, y)


def actors_sub():
    return W.actors_sub()


_ASSETS = {}


def spawn_asset(asset, location, rotation=None):
    """Spawn from the asset: spawning by class divides by zero in a -nullrhi editor (no viewport placement)."""
    if asset not in _ASSETS:
        _ASSETS[asset] = unreal.load_asset(asset)
    obj = _ASSETS[asset]
    if obj is None:
        raise RuntimeError("missing " + asset)
    actor = actors_sub().spawn_actor_from_object(obj, location, rotation or unreal.Rotator(0.0, 0.0, 0.0))
    if actor is None:
        raise RuntimeError("spawn failed for " + asset)
    return actor


def spawn_bp(asset, label, x, y, yaw, folder, dz=0.0, z=None):
    zz = (gz(x, y) if z is None else z) + dz
    actor = spawn_asset(asset, unreal.Vector(x, y, zz), unreal.Rotator(0.0, 0.0, yaw))
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(FOLDER + folder)
    return actor


def set_prop(obj, names, value):
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return name
        except Exception:  # noqa: BLE001
            continue
    raise RuntimeError("no property %s on %s" % (names, obj.get_name()))


def _add_component(actor, cls, parent=None):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent or root, new_class=cls))
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    return lib.get_object(lib.get_data(handle)), handle


CH = unreal.CollisionChannel
CR = unreal.CollisionResponseType
PROJECTILE, WEAPON_TRACES, BUILDING = CH.ECC_PROJECTILE, (CH.ECC_ENEMY, CH.ECC_PLAYER), CH.ECC_BUILDING_PLACEMENT


def set_collision(comp, mode):
    """none: no collision at all. wall: the project's ruin collision: stops projectiles, weapon traces and clicks,
    blocks building placement; units and the camera are not blocked - the navmesh keeps units out."""
    if mode == "none":
        comp.set_collision_profile_name("NoCollision")
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
        return
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    comp.set_collision_object_type(CH.ECC_WORLD_STATIC)
    comp.set_collision_response_to_all_channels(CR.ECR_IGNORE)
    for channel in (CH.ECC_VISIBILITY, CH.ECC_PHYSICS_BODY, PROJECTILE) + WEAPON_TRACES:
        comp.set_collision_response_to_channel(channel, CR.ECR_BLOCK)
    comp.set_collision_response_to_channel(BUILDING, CR.ECR_OVERLAP)
    comp.set_editor_property("can_ever_affect_navigation", False)


def instance_actor(label, folder, mesh, transforms, collision=False, shadows=True, decals=False):
    actor = actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    comp, _ = _add_component(actor, unreal.HierarchicalInstancedStaticMeshComponent)
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    set_collision(comp, "wall" if collision else "none")
    comp.set_editor_property("receives_decals", decals)
    comp.set_editor_property("cast_shadow", shadows)
    comp.add_instances(transforms, False, True)
    return actor


# ======================================================================================================== the kit
MEL = unreal.MaterialEditingLibrary


def _master(name, build, blend=unreal.BlendMode.BLEND_OPAQUE, two_sided=False, rebuild=False):
    path = KIT_HOME + "/Materials/" + name
    eal = unreal.EditorAssetLibrary
    mat = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if mat is not None and not rebuild:
        return mat
    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, KIT_HOME + "/Materials", unreal.Material,
                                                                    unreal.MaterialFactoryNew())
    else:
        MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("two_sided", two_sided)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    build(mat)
    MEL.recompile_material(mat)
    eal.save_loaded_asset(mat, False)
    return mat


def kit_materials(rebuild=False):
    """Slot name -> material (wr_pbr surfaces). The steel master is also the source of the breach pieces' hole field."""
    import wr_pbr
    return {
        "M_WRK_Steel": _master("M_WRK_SteelSolid", wr_pbr.steel(), rebuild=rebuild),
        "M_WRK_Wood": _master("M_WRK_Wood", wr_pbr.wood(), two_sided=True, rebuild=rebuild),
        "M_WRK_Canvas": _master("M_WRK_Canvas", wr_pbr.canvas(), two_sided=True, rebuild=rebuild),
        "M_WRK_Water": _master("M_WRK_Water", wr_pbr.water(), rebuild=rebuild),
        WALL_SLOT: _master("M_WRK_SteelScorch", wr_pbr.steel_scorch(), rebuild=rebuild),
    }


# (2026-12-12) the large ship walls wear the fire-scorched steel (owner's pick of five pitches, wr_pbr_pitch.py);
# decks, tower, turrets and small parts keep M_WRK_SteelSolid. The breach pieces' hole-field copy follows it.
WALL_SLOT = "M_WRK_SteelWall"
WALL_MESHES = ("SM_WRK_Hull_A", "SM_WRK_Hull_B", "SM_WRK_Plating_A", "SM_WRK_Plating_B", "SM_WRK_Bulk_A",
               "SM_WRK_Bulk_B", "SM_WRK_Bulk_C", "SM_WRK_Break_A", "SM_WRK_Break_B", "SM_WRK_BulkTall_A",
               "SM_WRK_BulkTall_B", "SM_WRK_HullTall", "SM_WRK_SuperWall", "SM_WRK_FrameTall_A", "SM_WRK_FrameTall_B",
               "SM_WRK_Rib", "SM_WRK_Peeled")


def slot_material(mats, mesh_name, slot):
    if slot == "M_WRK_Steel" and mesh_name in WALL_MESHES:
        return mats[WALL_SLOT]
    return mats[slot]


def bind_wall_material(rebuild=False):
    """Put the scorched wall steel on the wall meshes without a re-import (saves the meshes)."""
    mats = kit_materials(rebuild)
    done = []
    for name in WALL_MESHES:
        mesh = unreal.load_asset(KIT_HOME + "/" + name)
        slots = [str(sm.get_editor_property("material_slot_name")) for sm in mesh.get_editor_property("static_materials")]
        for i, slot in enumerate(slots):
            if slot == "M_WRK_Steel":
                mesh.set_material(i, slot_material(mats, name, slot))
        mesh.modify()
        unreal.EditorAssetLibrary.save_asset(mesh.get_path_name(), False)
        done.append(name)
    return done


def step_kit(only=None, rebuild_materials=False):
    """Import the ship kit (legacy FBX import keeps the UCX hulls) and bind materials by slot name."""
    kit = json.load(open(KIT_SRC + "wrk_kit.json"))
    names = [n for n in kit["meshes"] if not only or n in only]
    eal = unreal.EditorAssetLibrary
    mats = kit_materials(rebuild_materials)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in names:
            ui = unreal.FbxImportUI()
            ui.set_editor_property("import_mesh", True)
            ui.set_editor_property("import_as_skeletal", False)
            ui.set_editor_property("import_materials", False)
            ui.set_editor_property("import_textures", False)
            ui.set_editor_property("import_animations", False)
            ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
            data = ui.get_editor_property("static_mesh_import_data")
            data.set_editor_property("combine_meshes", True)
            data.set_editor_property("auto_generate_collision", False)
            data.set_editor_property("one_convex_hull_per_ucx", True)
            data.set_editor_property("generate_lightmap_u_vs", False)
            data.set_editor_property("build_nanite", False)
            data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
            task = unreal.AssetImportTask()
            task.filename = KIT_SRC + "FBX/" + name + ".fbx"
            task.destination_path = KIT_HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = True
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    bad = []
    for name in names:
        mesh = unreal.load_asset(KIT_HOME + "/" + name)
        if mesh is None:
            bad.append(name + " (not imported)")
            continue
        slots = [str(sm.get_editor_property("material_slot_name")) for sm in mesh.get_editor_property("static_materials")]
        unknown = [s for s in slots if s not in mats]
        for i, slot in enumerate(slots):
            if slot in mats:
                mesh.set_material(i, slot_material(mats, name, slot))
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 64)
        mesh.modify()
        eal.save_asset(mesh.get_path_name(), False)
        box = mesh.get_bounding_box()
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        info = kit["meshes"][name]
        lo, hi = info["bounds_m_unreal"]
        err = max(abs(box.min.x - lo[0] * 100), abs(box.max.x - hi[0] * 100), abs(box.min.y - lo[1] * 100),
                  abs(box.max.y - hi[1] * 100), abs(box.min.z - lo[2] * 100), abs(box.max.z - hi[2] * 100))
        if err > 8.0 or hulls != info["hulls"] or unknown or len(slots) != info["slots"]:
            bad.append("%s (slots %s, unknown %s, hulls %d of %d, bounds err %.1f)" % (name, slots, unknown, hulls, info["hulls"], err))
    log("kit: %d meshes imported, problems: %s" % (len(names), bad or "none"))
    return bad


# ======================================================================================================== base
def no_baked_collision():
    """bBakeMaterialPositionOffsetIntoCollision renders grass maps on every save (GPU): off, so -nullrhi saves work."""
    count = 0
    for actor in W.all_actors():
        if isinstance(actor, unreal.LandscapeProxy):
            actor.set_editor_property("bake_material_position_offset_into_collision", False)
            count += 1
    return count


def landscape_mi():
    """The map-local landscape MI (parent MI_RTS_Landscape_DesertPaintable) with this map's look."""
    mi = unreal.load_asset(LANDSCAPE_MI) if unreal.EditorAssetLibrary.does_asset_exist(LANDSCAPE_MI) else None
    if mi is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mi = tools.create_asset(LANDSCAPE_MI.rsplit("/", 1)[1], DATA.rstrip("/"), unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", unreal.load_asset(LS + "MI_RTS_Landscape_DesertPaintable"))
    MEL.clear_all_material_instance_parameters(mi)
    for k, v in LOOK["landscape"].items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
    MEL.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    log("landscape MI %s %s" % (LANDSCAPE_MI, LOOK["landscape"]))
    return mi


def step_duplicate():
    """Open the template, switch off baked collision in memory, save it AS the new map (lb_map_build)."""
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        no_baked_collision()
    else:
        unreal.EditorLoadingAndSavingUtils.load_map(W.TEMPLATE_MAP)
        n = no_baked_collision()
        assert W.MAP_PATH == MAP_PATH
        ok = unreal.EditorLoadingAndSavingUtils.save_map(W.world(), MAP_PATH)
        log("template saved as %s: %s (%d landscapes unbaked)" % (MAP_PATH, ok, n))
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        no_baked_collision()
    W.require_map()


def step_lighting():
    """Ger_FirstMission's desert daylight (probe json from dfs_map_build.probe_firstmission), Leitungsbruch's grade."""
    W.require_map()
    p = json.load(open(PROBE_FILE))
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            s = p["sun"]
            comp = actor.light_component
            comp.set_intensity(s["intensity"])
            k = 255.0 if max(s["color"]) > 1.5 else 1.0
            comp.set_light_color(unreal.LinearColor(s["color"][0] / k, s["color"][1] / k, s["color"][2] / k, 1.0))
            comp.set_editor_property("use_temperature", bool(s["use_temp"]))
            comp.set_editor_property("temperature", s["temp"])
            comp.set_editor_property("atmosphere_sun_light", True)
            comp.set_editor_property("cast_shadows", True)
            actor.set_actor_rotation(unreal.Rotator(s["rot"][0], s["rot"][1], s["rot"][2]), False)
            report.append("sun")
        elif name == "SkyLight":
            s = p["sky"]
            comp = actor.light_component
            if s.get("cubemap"):
                comp.set_editor_property("cubemap", unreal.load_asset(s["cubemap"].split(".")[0]))
            comp.set_intensity(s["intensity"])
            k = 255.0 if max(s["color"]) > 1.5 else 1.0
            comp.set_light_color(unreal.LinearColor(s["color"][0] / k, s["color"][1] / k, s["color"][2] / k, 1.0))
            comp.recapture_sky()
            report.append("sky")
        elif name == "ExponentialHeightFog" and "fog" not in p:
            actors_sub().destroy_actor(actor)
            report.append("fog removed")
        elif name == "PostProcessVolume":
            st = actor.settings
            st.set_editor_property("override_color_saturation", True)
            st.set_editor_property("color_saturation", unreal.Vector4(1.0, 1.0, 1.0, LOOK["sat"]))
            st.set_editor_property("override_color_gain", True)
            st.set_editor_property("color_gain", unreal.Vector4(*LOOK["gain"], 1.0))
            st.set_editor_property("override_color_contrast", True)
            st.set_editor_property("color_contrast", unreal.Vector4(1.0, 1.0, 1.0, LOOK["contrast"]))
            # the template clamps auto exposure to 0.7..1.0 (a near-black desert): off, as on Leitungsbruch
            st.set_editor_property("override_auto_exposure_min_brightness", False)
            st.set_editor_property("override_auto_exposure_max_brightness", False)
            st.set_editor_property("override_auto_exposure_bias", True)
            st.set_editor_property("auto_exposure_bias", -0.4)
            actor.set_editor_property("settings", st)
            actor.set_editor_property("unbound", True)
            report.append("post")
    if not [a for a in W.all_actors() if a.get_class().get_name() == "SkyAtmosphere"]:
        sky = actors_sub().spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0))
        sky.set_actor_label("SkyAtmosphere")
        report.append("sky atmosphere added")
    log("lighting %s" % report)


def step_player_start():
    x, y = L()["starts"]["south"]
    for actor in W.all_actors():
        if isinstance(actor, unreal.PlayerStart) or actor.get_class().get_name().lower() == "rts_playerstart_c":
            actor.set_actor_location(unreal.Vector(x, y, gz(x, y) + 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)     # HQ 1 looks north, at the ship
    log("player start at (%d, %d)" % (x, y))


def step_base():
    L()
    landscape_mi()
    step_duplicate()
    L()
    W.step_strip()
    W.step_landscape()
    no_baked_collision()
    W.step_fit_level_actors()
    step_player_start()
    step_lighting()
    log("base done")


# ======================================================================================================== gameplay
AI_BP = DATA + "BP_WR_SkirmishAI"


def skirmish_ai_class():
    if not unreal.EditorAssetLibrary.does_asset_exist(AI_BP):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.SkirmishEnemyController)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(AI_BP.rsplit("/", 1)[1], DATA.rstrip("/"), None,
                                                                     factory)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
        log("created " + AI_BP)
    return unreal.EditorAssetLibrary.load_blueprint_class(AI_BP)


def step_controller():
    """The template's mission enemy controller out, a skirmish AI on the north HQ (player 2) in."""
    W.require_map()
    removed = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("RTS_BP_EnemyController_C", "SkirmishEnemyController", "BP_WR_SkirmishAI_C") or \
                actor.get_actor_label().startswith(PREFIX + "SkirmishAI"):
            removed.append(actor.get_actor_label())
            actors_sub().destroy_actor(actor)
    x, y = L()["starts"]["north"]
    skirmish_ai_class()
    ai = spawn_asset(AI_BP, unreal.Vector(x, y, gz(x, y) + 50.0), unreal.Rotator(0.0, 0.0, 180.0))
    ai.set_actor_label(PREFIX + "SkirmishAI_North")
    ai.set_folder_path(FOLDER + "Players")
    ai.set_editor_property("controlled_player", AI_PLAYER)
    set_prop(ai, ("strike_division", "b_strike_division", "bStrikeDivision"), False)
    ai.set_editor_property("personality", unreal.SkirmishPersonality.BALANCED)
    ai.set_editor_property("build_focus", unreal.SkirmishBuildFocus.NORMAL)
    log("controller: removed %s, skirmish AI player %d at (%.0f, %.0f)" % (removed, AI_PLAYER, x, y))
    return ai


def step_resources():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Res_")
    placed, missing = [], set()
    for n in L()["nodes"]:
        if not unreal.EditorAssetLibrary.does_asset_exist(n["bp"]):
            missing.add(n["bp"])
            continue
        a = spawn_bp(n["bp"], "Res_" + n["label"], n["x"], n["y"], n["yaw"], "Resources/" + n["kind"])
        placed.append(a.get_actor_label())
    log("resources: removed %d, placed %d, missing %s" % (removed, len(placed), sorted(missing) or "none"))
    return placed


def step_captures():
    """Capture points, and the two weapon pickups on the salvage tower's top deck (+8 m)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Cap_") + W.clear_prefix(PREFIX + "Pickup_")
    placed = []
    for c in L()["captures"]:
        actor = spawn_bp(c["bp"], "Cap_" + c["label"], c["x"], c["y"], c["yaw"], "Capture")
        placed.append(actor.get_actor_label())
    for pk in L()["pickups"]:
        actor = spawn_bp(pk["bp"], "Pickup_" + pk["label"], pk["x"], pk["y"], pk["yaw"], "SalvageTower", dz=10.0)
        placed.append(actor.get_actor_label())
    log("captures + pickups: removed %d, placed %s" % (removed, placed))
    return placed


def step_gameplay():
    step_player_start()
    step_controller()
    step_resources()
    step_captures()
    log("gameplay done")


# ======================================================================================================== dressing
def dress():
    return json.load(open(DRESS_FILE))


_MESH = {}


def _mesh(path):
    if path not in _MESH:
        _MESH[path] = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    return _MESH[path]


def step_instances():
    """Every kit piece of the dress file: one instanced component per mesh and collision choice."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Inst_")
    groups, missing = {}, set()
    for e in dress()["inst"]:
        s = e["s"]
        groups.setdefault((e["mesh"], bool(e["collision"])), []).append(unreal.Transform(
            unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"]),
            unreal.Vector(s[0], s[1], s[2])))
    count = 0
    for (path, collision), items in sorted(groups.items(), key=lambda kv: kv[0][0]):
        mesh = _mesh(path)
        if mesh is None:
            missing.add(path.rsplit("/", 1)[1])
            continue
        name = path.rsplit("/", 1)[1].replace("SM_WRK_", "")
        floor = name.startswith(DECAL_MESHES)
        folder = FOLDER + ("Floor" if floor else "Structure")
        instance_actor("%sInst_%s%s" % (PREFIX, name, "" if collision else "_NoCol"), folder, mesh, items,
                       collision=collision, shadows=name not in ("WaterSheet", "DeckPlate_A", "DeckPlate_B", "Teak"),
                       decals=floor)
        count += len(items)
    log("instances: removed %d actors, placed %d instances in %d components, missing %s" % (
        removed, count, len(groups), sorted(missing) or "none"))
    return sorted(missing)


def step_navboxes():
    """Null-area nav boxes on every wall run, deck edge, ramp side, wreck piece, the dune bank and the pools."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "NavBlock_")
    boxes = dress()["navboxes"]
    per = 60
    for start in range(0, len(boxes), per):
        actor = actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
        actor.set_actor_label("%sNavBlock_%02d" % (PREFIX, start // per))
        actor.set_folder_path(FOLDER + "Nav")
        root, root_handle = _add_component(actor, unreal.SceneComponent)
        root.set_mobility(unreal.ComponentMobility.STATIC)
        for cx, cy, hx, hy, yaw, z0, z1 in boxes[start:start + per]:
            comp, _ = _add_component(actor, unreal.BoxComponent, root_handle)
            comp.set_mobility(unreal.ComponentMobility.STATIC)
            comp.set_editor_property("relative_location", unreal.Vector(cx, cy, (z0 + z1) * 0.5))
            comp.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, yaw))
            comp.set_editor_property("box_extent", unreal.Vector(max(hx, 5.0), max(hy, 5.0), (z1 - z0) * 0.5))
            comp.set_collision_profile_name("NoCollision")
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            comp.set_editor_property("generate_overlap_events", False)
            comp.set_editor_property("can_ever_affect_navigation", True)
            comp.set_editor_property("dynamic_obstacle", True)
            comp.set_editor_property("area_class_override", unreal.NavArea_Null)
            comp.set_editor_property("use_system_default_obstacle_area_class", False)
            comp.set_editor_property("hidden_in_game", True)
    log("nav boxes: removed %d actors, placed %d boxes" % (removed, len(boxes)))


def step_breach():
    """The hangar plating breach pieces (wr_breach_build.py): heavy tanks of every player break them. Always respawned,
    so none keeps component values from an earlier authoring pass. Unscaled: their wall line is baked per Blueprint."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Breach_")
    placed, missing = 0, set()
    for e in dress().get("actors", []):
        if not unreal.EditorAssetLibrary.does_asset_exist(e["bp"]):
            missing.add(e["bp"].rsplit("/", 1)[1])
            continue
        actor = spawn_asset(e["bp"], unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        actor.set_actor_label(PREFIX + "Breach_" + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        placed += 1
    log("breach pieces: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing) or "none"))


# ---- outside the hull (wr_outside.py, 2026-12-12): hills' POIs, radixite pools, two-track paths, decals -----------
PATH_ROOT = ENV + "Splines/GroundPath/"


def path_actor(label, bp, points, width, material=None):
    """lb_map_build.path_actor: spawned from the asset; points 1.5 m above the ground (the Blueprint snaps its tiles by
    tracing down); spline_has_been_edited, or the rebuild reverts to the default spline; PathWidth nudged so the
    construction script reruns."""
    first = points[0]
    actor = spawn_asset(PATH_ROOT + bp, unreal.Vector(first[0], first[1], gz(first[0], first[1]) + 150.0))
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER + "Outside/Paths")
    spline = actor.get_component_by_class(unreal.SplineComponent)
    spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + 150.0) for x, y in points],
                             unreal.SplineCoordinateSpace.WORLD, True)
    spline.set_editor_property("spline_has_been_edited", True)
    if material is not None:
        actor.set_editor_property("PathMaterial", material)
    actor.set_editor_property("PathWidth", width + 1.0)
    actor.set_editor_property("PathWidth", width)
    return actor


FOOT_MI = DATA + "MI_WR_GroundPath_Footpath_Desert"


def footpath_mi():
    """the footpath ribbon read as a bright yellow dash on this sand: a map-local child of MI_GroundPath_Footpath with
    the scalar / vector / switch values of MI_GroundPath_TwoTrack_Desert (the desert fix of the two-track)."""
    name = FOOT_MI.rsplit("/", 1)[1]
    if unreal.EditorAssetLibrary.does_asset_exist(FOOT_MI):
        mi = unreal.load_asset(FOOT_MI)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DATA[:-1], unreal.MaterialInstanceConstant,
                                                                      unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(PATH_ROOT + "MI_GroundPath_Footpath"))
    src = unreal.load_asset(PATH_ROOT + "MI_GroundPath_TwoTrack_Desert")
    copied = []
    for p in src.get_editor_property("scalar_parameter_values"):
        n = p.get_editor_property("parameter_info").get_editor_property("name")
        MEL.set_material_instance_scalar_parameter_value(mi, n, p.get_editor_property("parameter_value"))
        copied.append(str(n))
    for p in src.get_editor_property("vector_parameter_values"):
        n = p.get_editor_property("parameter_info").get_editor_property("name")
        MEL.set_material_instance_vector_parameter_value(mi, n, p.get_editor_property("parameter_value"))
        copied.append(str(n))
    for n in MEL.get_static_switch_parameter_names(src):
        v = MEL.get_material_instance_static_switch_parameter_value(src, n)
        MEL.set_material_instance_static_switch_parameter_value(mi, n, v)
        copied.append("%s=%s" % (n, v))
    MEL.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_asset(FOOT_MI, only_if_is_dirty=False)
    log("footpath MI: %s" % copied)
    return copied


ROCK_MI = DATA + "MI_WR_DesertRock_Dusty"


def rock_mi():
    """the desert rocks read as flat saturated orange blocks on this sand: a map-local child of MI_DesertRock, darker
    and greyer, with more macro breakup and less dust (placed rocks get it as a per-instance override)."""
    if unreal.EditorAssetLibrary.does_asset_exist(ROCK_MI):
        mi = unreal.load_asset(ROCK_MI)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(ROCK_MI.rsplit("/", 1)[1], DATA[:-1],
                                                                      unreal.MaterialInstanceConstant,
                                                                      unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(
        "/Game/RTS_Survival/Blueprints/Environment/Desert/DesertRocks/Materials/MI_DesertRock"))
    for n, v in (("ValueJitter", 0.32), ("MacroAmount", 0.38), ("DustAmount", 0.45), ("CavityStrength", 1.0),
                 ("ContactStrength", 0.95)):
        MEL.set_material_instance_scalar_parameter_value(mi, n, v)
    MEL.set_material_instance_vector_parameter_value(mi, "RockTint", unreal.LinearColor(0.30, 0.18, 0.115, 1.0))
    MEL.set_material_instance_vector_parameter_value(mi, "DustColor", unreal.LinearColor(0.42, 0.20, 0.09, 1.0))
    MEL.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_asset(ROCK_MI, only_if_is_dirty=False)
    log("rock MI saved")


def step_outside():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Out_")
    d = dress()
    placed, missing = 0, set()
    for e in d.get("props", []):
        if not unreal.EditorAssetLibrary.does_asset_exist(e["bp"]):
            missing.add(e["bp"].rsplit("/", 1)[1])
            continue
        actor = spawn_asset(e["bp"], unreal.Vector(e["x"], e["y"], e["z"]),
                            unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"]))
        actor.set_actor_label(PREFIX + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        s3 = e.get("scale", [1.0, 1.0, 1.0])
        if s3 != [1.0, 1.0, 1.0]:
            actor.set_actor_scale3d(unreal.Vector(*s3))
        if e.get("mat"):                       # per-instance material override (the map-local dusty rock)
            mi = unreal.load_asset(e["mat"])
            for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
                n = comp.get_num_materials()
                if n:
                    comp.set_editor_property("override_materials", [mi] * n)
        placed += 1
    paths = 0
    for sp in d.get("splines", []):
        mi = (unreal.load_asset(sp["mi"] if sp["mi"].startswith("/Game") else PATH_ROOT + sp["mi"])
              if sp.get("mi") else None)
        path_actor(PREFIX + "Out_Path_" + sp["id"], sp["bp"], sp["pts"], sp["width"], mi)
        paths += 1
    decals, mats = 0, {}
    for e in d.get("decals", []):
        if e["mat"] not in mats:
            mats[e["mat"]] = unreal.load_asset(e["mat"]) if unreal.EditorAssetLibrary.does_asset_exist(e["mat"]) else None
        mat = mats[e["mat"]]
        if mat is None:
            missing.add(e["mat"].rsplit("/", 1)[1])
            continue
        actor = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0),
                                                    unreal.Rotator(0.0, -90.0, e["yaw"]))
        comp = actor.get_component_by_class(unreal.DecalComponent)
        comp.set_decal_material(mat)
        comp.set_editor_property("decal_size", unreal.Vector(e["depth"], e["half"], e["half"]))
        comp.set_editor_property("fade_screen_size", 0.0)
        actor.set_actor_label("%sOut_Decal_%03d" % (PREFIX, decals))
        actor.set_folder_path(FOLDER + "Outside/Decals")
        decals += 1
    log("outside: removed %d, props %d, paths %d, decals %d, missing %s" % (removed, placed, paths, decals,
                                                                            sorted(missing) or "none"))
    return sorted(missing)


def step_dress():
    step_navboxes()
    step_instances()
    step_breach()
    step_outside()
    log("dress done")


# ======================================================================================================== rebuild
def step_bakes():
    world = W.world()
    for cmd in ("RTS.GroundSurface.BakeSurfaceMap", "RTS.AmbientFx.BakeSandMask"):
        unreal.SystemLibrary.execute_console_command(world, cmd)
        log("bake: %s" % cmd)


def export_asbuilt():
    out = []
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        lab = a.get_actor_label()
        cls = a.get_class().get_name()
        keep = lab.startswith((PREFIX + "Res_", PREFIX + "Cap_", PREFIX + "Pickup_", PREFIX + "SkirmishAI", PREFIX + "Breach_"))
        if not (keep or "playerstart" in cls.lower()):
            continue
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        out.append(dict(label=lab, cls=cls, x=loc.x, y=loc.y, z=loc.z, yaw=rot.yaw))
    json.dump(out, open(SAVED + "asbuilt.json", "w"), indent=0)
    log("asbuilt: %d actors" % len(out))


def step_heights():
    W.require_map()
    W.LAYOUT = {}
    W.HEIGHTS = None
    L()
    ok = W.step_reimport_heights()
    log("heights reimported: %s; tower deck 2 z %.0f (want 800)" % (ok, gz(0.0, -29600.0)))
    return ok


def step_rebuild(landscape=True, gameplay=True):
    """One pass after regenerating terrain + dressing. Follow with _defer = G.W.rebuild_nav_and_save().
    landscape: True = build the landscape anew (heights and paint), "heights" = re-import the heights only, False = leave."""
    W.require_map()
    W.LAYOUT = {}
    W.HEIGHTS = None
    L()
    if landscape == "heights":
        step_heights()
    elif landscape:
        W.step_landscape()
        no_baked_collision()
    step_lighting()
    if gameplay:
        step_gameplay()
    step_dress()
    step_bakes()
    export_asbuilt()
    log("rebuild done")


def readback():
    out = {}
    counts = {}
    for actor in W.all_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX + "SkirmishAI"):
            out[label] = {"player": actor.get_editor_property("controlled_player"),
                          "personality": str(actor.get_editor_property("personality")),
                          "loc": str(actor.get_actor_location())}
        if label.startswith(PREFIX):
            k = label[len(PREFIX):].split("_")[0]
            counts[k] = counts.get(k, 0) + 1
    out["counts"] = counts
    out["tower_deck2_z"] = gz(0.0, -29600.0)
    log("readback %s" % json.dumps(out, indent=0))
    return out
