"""In-editor build of SK_Greenhouse, the shattered-glasshouse 1v1 skirmish map (round 2 design, 2026-12-10).

Design: MapDesigner/Skirmish/Greenhouse (Greenhouse_Design.md, gen_greenhouse.py). Terrain and dressing:
Source/Tools/SkirmishMaps/gh_terrain_gen.py -> Saved/SkirmishMaps/Greenhouse/terrain. Runs inside a throwaway editor
(gh_editor_nullrhi.sh) driven by gh_editor_server.py / gh_cmd.py:

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import gh_map_build as G; importlib.reload(G)
    G.step_kit()                       # once: import the greenhouse kit (Blender FBX) and build its materials
    G.step_base()                      # template copy, strip, Berlin landscape, level actors, light
    G.step_rebuild(landscape=False)    # gameplay + walls + nav boxes + plants + bakes
    _defer = G.W.rebuild_nav_and_save()

Generic steps come from wismut_map_build (retargeted globals); the skirmish steps are copies of dom_map_build's
(copied, not imported: importing it retargets W at its own map). Every placed actor has the GH_ label prefix and sits
under the outliner folder Greenhouse/. The map is NOT mirrored: Potting hall (west, the human's default start) and
Shipping hall (east, the AI's default start).
"""
import importlib
import json
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
import wismut_map_build as W  # noqa: E402

importlib.reload(W)

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Greenhouse"
DATA = MAP_PATH + "/"                      # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "GH_", "Greenhouse/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/"
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/GH_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
# landscape pass 2026-12-13: the greenhouse's own master (Docs/Landscape/ls_greenhouse_build.py), the six Berlin layers
# plus four greenhouse ones; the shared MI_RTS_Landscape_Berlin is not used here any more
LS_GH = "/Game/RTS_Survival/Materials/ground/Landscape/Greenhouse/"
W.LANDSCAPE_MATERIAL = LS_GH + "MI_RTS_Landscape_Greenhouse"
W.LAYER_INFOS = {name: LS + "DATA/%s_LayerInfo" % name for name in
                 ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud")}
W.LAYER_INFOS.update({name: LS_GH + "DATA/%s_LayerInfo" % name for name in ("GHMoss", "GHLeaf", "GHGravel", "GHPeat")})
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -1500.0, 3600.0
W.NAV_LOW, W.NAV_HIGH = -1300.0, 2400.0     # floors from -7 m (orchid court) to +9 m (nursery plateau)
W.LAYOUT = {}
W.HEIGHTS = None
AI_PLAYER = 2
REPORT = []
DRESS_FILE = SAVED + "terrain/GH_dress.json"

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT_HOME = ENV + "Greenhouse/Kit"
KIT_SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/"
LF = "/Game/RTS_Survival/Materials/Sky/M_LF_BerlinSmokePall"


def log(text):
    REPORT.append(str(text))
    W.log("GH " + str(text))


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
    """Spawn from the asset (a Blueprint, a skeletal mesh): spawning by class falls back to the viewport placement
    transform when no factory takes the class, which divides by zero in a -nullrhi editor."""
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
    """none: no collision at all (plants, water, stair treads, anything overhead). wall: the project's ruin collision
    (FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision on a static object): stops projectiles, weapon traces
    and clicks, blocks building placement; units and the camera are not blocked - the navmesh keeps units out."""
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


def instance_actor(label, folder, mesh, transforms, collision=False, materials=None, shadows=True):
    """One actor with one hierarchical instanced mesh component. materials: {slot: material}."""
    actor = actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    comp, _ = _add_component(actor, unreal.HierarchicalInstancedStaticMeshComponent)
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    for slot, material in (materials or {}).items():
        if slot < comp.get_num_materials():
            comp.set_material(slot, material)
    set_collision(comp, "wall" if collision else "none")
    comp.set_editor_property("receives_decals", False)
    comp.set_editor_property("cast_shadow", shadows)
    comp.add_instances(transforms, False, True)
    return actor


# ======================================================================================================== the kit
MEL = unreal.MaterialEditingLibrary


def _texture(path):
    return unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None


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


def _E(mat, cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def _const3(mat, rgb, x, y):
    node = _E(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return node


def _const(mat, value, x, y):
    node = _E(mat, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property("r", float(value))
    return node


def _water(mat):
    """Stagnant pool: opaque, dark and glossy (no translucency: lily leaves float on it and nothing shows below)."""
    MEL.connect_material_property(_const3(mat, (0.012, 0.030, 0.022), -400, 0), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(_const(mat, 0.07, -400, 150), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(_const(mat, 0.0, -400, 230), "", unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(_const(mat, 0.6, -400, 310), "", unreal.MaterialProperty.MP_SPECULAR)


def kit_materials(rebuild=False):
    """Slot name -> material. Since 2026-12-10 the surfaces are gh_pbr's (own texture sets, layers blended by the
    vertex colour masks of the Blender kit). Steel: an instance of M_GH_SteelSolid, the same surface the breakable
    pieces use; little metal in it (steel mirrors the sky white at its own metal values: sk-spreeinsel)."""
    import gh_pbr
    eal = unreal.EditorAssetLibrary
    steel_master = _master("M_GH_SteelSolid", gh_pbr.steel(), rebuild=rebuild)
    steel_path = KIT_HOME + "/Materials/MI_GH_Steel"
    steel = unreal.load_asset(steel_path) if eal.does_asset_exist(steel_path) else None
    if steel is None or rebuild:
        if steel is None:
            steel = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                "MI_GH_Steel", KIT_HOME + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.clear_all_material_instance_parameters(steel)        # the worn-steel parameters of round 1
        MEL.set_material_instance_parent(steel, steel_master)
        MEL.update_material_instance(steel)
        eal.save_loaded_asset(steel, False)
    return {
        "M_GH_Concrete": _master("M_GH_Concrete", gh_pbr.concrete(), rebuild=rebuild),
        "M_GH_Steel": steel,
        "M_GH_Glass": _master("M_GH_Glass", gh_pbr.glass(), unreal.BlendMode.BLEND_TRANSLUCENT, True, rebuild=rebuild),
        "M_GH_Root": _master("M_GH_Root", gh_pbr.root(), rebuild=rebuild),
        "M_GH_Soil": _master("M_GH_Soil", gh_pbr.soil(), rebuild=rebuild),
        "M_GH_Water": _master("M_GH_Water", _water, rebuild=rebuild),
    }


def step_kit(only=None, rebuild_materials=False):
    """Import the greenhouse kit meshes (legacy FBX import keeps the UCX hulls) and bind materials by slot name."""
    kit = json.load(open(KIT_SRC + "gh_kit.json"))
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
                mesh.set_material(i, mats[slot])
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
    count = 0
    for actor in W.all_actors():
        if isinstance(actor, unreal.LandscapeProxy):
            actor.set_editor_property("bake_material_position_offset_into_collision", False)
            count += 1
    return count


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
    """Crimson evening (owner 2026-12-12: "adjust the lighting so it looks a bit like crimson evening"; was filtered
    daylight): a low red sun, 28 degrees up on the same bearing (lower lays the 20 m walls' shadows over whole rooms),
    a cool violet sky fill so the shade reads as dusk, warmer white balance and a touch more saturation. The yaw is
    unchanged, so walls still throw their shadows away from the camera."""
    W.require_map()
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud"):
            actors_sub().destroy_actor(actor)
            report.append(name + " removed")
        elif name == "DirectionalLight":
            comp = actor.light_component
            comp.set_intensity(4.2)
            comp.set_light_color(unreal.LinearColor(1.0, 0.68, 0.55, 1.0))
            comp.set_editor_property("atmosphere_sun_light", True)
            comp.set_editor_property("cast_shadows", True)
            comp.set_editor_property("use_temperature", True)
            comp.set_editor_property("temperature", 4300.0)
            mat = unreal.load_asset(LF)
            if mat is not None:
                comp.set_light_function_material(mat)
                comp.set_light_function_fade_distance(150000.0)
                comp.set_editor_property("disabled_brightness", 1.0)
            actor.set_actor_rotation(unreal.Rotator(0.0, -28.0, 40.0), False)
            report.append("sun")
        elif name == "SkyLight":
            comp = actor.light_component
            comp.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            comp.set_intensity(1.1)
            comp.set_light_color(unreal.LinearColor(0.84, 0.76, 0.92, 1.0))
            comp.recapture_sky()
            report.append("sky")
        elif name == "PostProcessVolume":
            s = actor.settings
            vals = {"auto_exposure_min_brightness": 0.75, "auto_exposure_max_brightness": 1.0,
                    "auto_exposure_speed_up": 3.0, "vignette_intensity": 0.42, "bloom_intensity": 0.9,
                    "ambient_occlusion_intensity": 0.55, "white_temp": 6100.0, "auto_exposure_bias": 0.0}
            for k, v in vals.items():
                s.set_editor_property("override_" + k, True)
                s.set_editor_property(k, v)
            s.set_editor_property("override_color_saturation", True)
            s.set_editor_property("color_saturation", unreal.Vector4(1.05, 0.98, 0.98, 1.0))
            s.set_editor_property("override_color_gain", True)
            s.set_editor_property("color_gain", unreal.Vector4(1.04, 0.97, 0.98, 1.0))
            actor.set_editor_property("settings", s)
            actor.set_editor_property("unbound", True)
            report.append("post")
    log("lighting %s" % report)


def step_player_start():
    x, y = L()["starts"]["potting"]
    for actor in W.all_actors():
        if isinstance(actor, unreal.PlayerStart) or actor.get_class().get_name().lower() == "rts_playerstart_c":
            actor.set_actor_location(unreal.Vector(x, y, gz(x, y) + 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 90.0), False)     # the Potting HQ looks east, at the dome
    log("player start at (%d, %d)" % (x, y))


def step_base():
    L()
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
AI_BP = DATA + "BP_GH_SkirmishAI"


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
    """The template's mission enemy controller out, a skirmish AI on the Shipping HQ (player 2) in."""
    W.require_map()
    removed = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("RTS_BP_EnemyController_C", "SkirmishEnemyController", "BP_GH_SkirmishAI_C") or \
                actor.get_actor_label().startswith(PREFIX + "SkirmishAI"):
            removed.append(actor.get_actor_label())
            actors_sub().destroy_actor(actor)
    x, y = L()["starts"]["shipping"]
    skirmish_ai_class()
    ai = spawn_asset(AI_BP, unreal.Vector(x, y, gz(x, y) + 50.0), unreal.Rotator(0.0, 0.0, 270.0))
    ai.set_actor_label(PREFIX + "SkirmishAI_Shipping")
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
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Cap_")
    placed = []
    for c in L()["captures"]:
        actor = spawn_bp(c["bp"], "Cap_" + c["label"], c["x"], c["y"], c["yaw"], "Capture")
        placed.append(actor.get_actor_label())
    log("captures: removed %d, placed %s" % (removed, placed))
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
    """Walls, copings, roots, beds, the specimen and every plant of the dress file: one instanced component per mesh
    and collision choice. Plants, water and stair treads never collide."""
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
        name = path.rsplit("/", 1)[1].replace("SM_", "")
        plant = "/Vegetation/" in path
        folder = FOLDER + ("Plants" if plant else "Structure")
        instance_actor("%sInst_%s%s" % (PREFIX, name, "" if collision else "_NoCol"), folder, mesh, items,
                       collision=collision and not plant, shadows="PoolWater" not in name)
        count += len(items)
    log("instances: removed %d actors, placed %d instances in %d components, missing %s" % (
        removed, count, len(groups), sorted(missing) or "none"))
    return sorted(missing)


def step_skeletal():
    """The four reactive plants as still skeletal meshes (no reaction Blueprint exists yet)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "React_")
    placed, missing = 0, set()
    for e in dress()["skeletal"]:
        if not unreal.EditorAssetLibrary.does_asset_exist(e["mesh"]):
            missing.add(e["mesh"].rsplit("/", 1)[1])
            continue
        actor = spawn_asset(e["mesh"], unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        actor.set_actor_scale3d(unreal.Vector(e["scale"], e["scale"], e["scale"]))
        comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
        if comp is not None:
            comp.set_collision_profile_name("NoCollision")
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            comp.set_editor_property("can_ever_affect_navigation", False)
        actor.set_actor_label(PREFIX + e["label"])
        actor.set_folder_path(FOLDER + "Plants/Reactive")
        placed += 1
    log("reactive plants: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing) or "none"))


def step_navboxes():
    """Null-area nav boxes on every wall run, coping, ramp side, bed and the pool: no navmesh through or on them."""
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


def step_cover():
    """Round 2 Blueprints from the dress file: BP_GH_Cover_* (walls medium and heavy tanks break) and BP_GH_RoofFall_*
    (roof glazing any vehicle crushes), gh_r2_build.py. Each brings its own nav area and breach component. Placed
    pieces are always respawned, so none keeps component values from an earlier authoring pass."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Cover_")
    placed, missing, counts = 0, set(), {}
    for e in dress().get("actors", []):
        if not unreal.EditorAssetLibrary.does_asset_exist(e["bp"]):
            missing.add(e["bp"].rsplit("/", 1)[1])
            continue
        actor = spawn_asset(e["bp"], unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        actor.set_actor_label(PREFIX + "Cover_" + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        counts[e["folder"]] = counts.get(e["folder"], 0) + 1
        placed += 1
    log("cover: removed %d, placed %d %s, missing %s" % (removed, placed, counts, sorted(missing) or "none"))


def step_decals():
    """Round 2d: broken-glass ground decals of the dress file (gh_decal_build.py makes the materials). A decal
    projects straight down; the decal colour carries brightness (G), mirror (B) and opacity (A) for the master."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Decal_")
    mats, missing, counts = {}, set(), {}
    for i, e in enumerate(dress().get("decals", [])):
        if e["mat"] not in mats:
            mats[e["mat"]] = unreal.load_asset(e["mat"]) if unreal.EditorAssetLibrary.does_asset_exist(e["mat"]) else None
        if mats[e["mat"]] is None:
            missing.add(e["mat"].rsplit("/", 1)[1])
            continue
        actor = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + e.get("lift", 20.0)),
                                                    unreal.Rotator(0.0, -90.0, e["yaw"]))
        comp = actor.decal
        comp.set_decal_material(mats[e["mat"]])
        along, across = e.get("size_xy", (e["size"], e["size"]))        # round 3 strips: length along the yaw, width
        comp.set_editor_property("decal_size", unreal.Vector(float(e.get("depth", 140.0)), across / 2.0, along / 2.0))
        comp.set_editor_property("sort_order", e.get("sort", 1))
        comp.set_fade_screen_size(0.003)
        if "color" in e:
            comp.set_editor_property("decal_color", unreal.LinearColor(*e["color"]))
        actor.set_actor_label("%sDecal_%s_%04d" % (PREFIX, e["kind"], i))
        actor.set_folder_path(FOLDER + "Decals/" + e["kind"])
        counts[e["kind"]] = counts.get(e["kind"], 0) + 1
    log("decals: removed %d, placed %s, missing %s" % (removed, counts, sorted(missing) or "none"))


def step_dress():
    step_navboxes()
    step_instances()
    step_skeletal()
    step_cover()
    step_decals()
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
        keep = lab.startswith((PREFIX + "Res_", PREFIX + "Cap_", PREFIX + "SkirmishAI"))
        if not (keep or "playerstart" in cls.lower()):
            continue
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        out.append(dict(label=lab, cls=cls, x=loc.x, y=loc.y, z=loc.z, yaw=rot.yaw))
    json.dump(out, open(SAVED + "asbuilt.json", "w"), indent=0)
    log("asbuilt: %d actors" % len(out))


def step_heights():
    """Re-import GH_height.raw into the existing landscape (keeps its paint and its actor)."""
    W.require_map()
    W.LAYOUT = {}
    W.HEIGHTS = None
    L()
    ok = W.step_reimport_heights()
    log("heights reimported: %s; nursery plateau z %.0f (want 900)" % (ok, gz(15400.0, -13500.0)))
    return ok


def step_rebuild(landscape=True, gameplay=True):
    """One pass after regenerating terrain + dressing. Follow with _defer = G.W.rebuild_nav_and_save().
    landscape: True = build the landscape anew (heights and paint), "heights" = re-import the heights only,
    False = leave it."""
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
    log("readback %s" % json.dumps(out, indent=0))
    return out
