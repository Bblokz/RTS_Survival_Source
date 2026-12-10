"""In-editor build of SK_Domruine, the cathedral-ruin 1v1 skirmish map (round 2 design, 2026-12-09).

Design: MapDesigner/Skirmish/Domruine (Domruine_Design.md, sk_domruine.layout.json). Terrain and dressing:
Source/Tools/SkirmishMaps/dom_terrain_gen.py -> Saved/SkirmishMaps/Domruine/terrain. Runs inside a throwaway editor
driven by dom_editor_server.py / dom_cmd.py:

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import dom_map_build as D; importlib.reload(D)
    D.step_kit()           # once: import the Dom kit (Blender FBX) to /Game/.../Environment/Berlin/Dom
    D.step_base()          # template copy, strip, Berlin landscape, level actors, Ger_Berlin light
    D.step_rebuild(landscape=False)   # gameplay + the whole church + dressing + bakes
    _defer = D.W.rebuild_nav_and_save()

Generic steps come from wismut_map_build (retargeted globals); the skirmish and Berlin steps are copies of
spi_map_build's (copied, not imported: importing it retargets W at its own map). Every placed actor has the DOM_
label prefix and sits under the outliner folder Domruine/. The map is an exact north / south mirror: the north twin of
(x, y, yaw) is (-x, y, 180 - yaw).
"""
import importlib
import json
import math
import random
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
import wismut_map_build as W  # noqa: E402

importlib.reload(W)

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"
DATA = MAP_PATH + "/"                      # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "DOM_", "Domruine/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/"
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/DOM_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
W.LANDSCAPE_MATERIAL = LS + "MI_RTS_Landscape_Berlin"
W.LAYER_INFOS = {name: LS + "DATA/%s_LayerInfo" % name for name in
                 ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud")}
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -800.0, 3200.0
W.NAV_LOW, W.NAV_HIGH = -700.0, 1800.0
W.LAYOUT = {}
W.HEIGHTS = None
AI_PLAYER = 2
REPORT = []
DRESS_FILE = SAVED + "terrain/DOM_dress.json"

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
RUIN_KIT = ENV + "Berlin/RuinKit/"
KIT_HOME = ENV + "Berlin/Dom"
KIT_SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/"
LF = "/Game/RTS_Survival/Materials/Sky/M_LF_BerlinSmokePall"
WORN_STEEL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_Crane_WornSteel"
CAP = ENV + "CaptureObjects/"
# capture id stem -> (Blueprint, yaw of the south copy / the axis piece)
CAPTURES = {"supply_point": (ENV + "SupplyPoint/BP_SupplyPoint_TowerCrane", 0.0),
            "hochaltar": (CAP + "GerPits/BP_CaptureGerPit_TwinMG42", 270.0),       # looks west down the nave
            "altar_cap": (CAP + "Bunkers/BP_CaptureBunker_37MM", 220.0),           # covers the east transept road
            "tower_cap": (CAP + "GerPits/BP_CaptureGerPit_TwinMG42", 90.0),        # looks east into the transept
            "gunpit": (CAP + "GerPits/BP_CaptureGerPit_Flak88", 0.0)}             # looks at the church
RUBBLE_TINTS = ((0.74, 0.73, 0.72, 1.30, 0.45), (0.80, 0.77, 0.73, 1.10, 0.25),
                (0.66, 0.64, 0.62, 1.40, 0.60), (0.78, 0.75, 0.70, 1.00, 0.30))
WALL_CPD = (1.0, 0.9, 0.8, 0.7)

# resource fields: id stem -> [(dx, dy) cm from the node of the SOUTH copy, kind folder, Blueprint]. The north twin
# mirrors dx. Offsets are hand-set: every crystal stands clear of the walls and the track that reaches the node.
NODES = {
    "home_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((0, 1450), "Radixite", "Resource_Radixite_Crystal"),
                 ((0, -1450), "Radixite", "Resource_Radixite_Crystal")],
    "arm_w_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"),
                  ((-700, 700), "Radixite", "Resource_Radixite_Crystal_LargePoint")],
    "arm_e_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((-1200, 200), "Radixite", "Resource_Radixite_Crystal")],
    "fried_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((-1200, 800), "Radixite", "Resource_Radixite_Crystal")],
    "home_metal": [((0, 0), "Metal", "Resource_Metal_BrokenWaterTank"), ((0, 1200), "Metal", "Resource_Metal_Barrels")],
    "bells_metal": [((0, 0), "Metal", "Resource_Metal_Barrels"), ((1100, -100), "Metal", "Resource_Metal_Barrels")],
    "scaffold_metal": [((0, 0), "Metal", "Resource_MetalTower"), ((-800, 900), "Metal", "Resource_Metal_Rails")],
    # on the axis: one node each side of it
    "organ_metal": [((-700, 0), "Metal", "Resource_Metal_Barrels"), ((700, 0), "Metal", "Resource_Metal_Barrels")],
    # round 5: the ambulatory of the apse (choir screen bronze, organ lead); the second node lies away from the breach
    "apse_metal": [((0, 0), "Metal", "Resource_Metal_Rails"), ((-370, -600), "Metal", "Resource_Metal_Barrels")],
}


def log(text):
    REPORT.append(str(text))
    W.log("DOM " + str(text))


def L():
    if not W.LAYOUT:
        W.load_layout()
    feats = W.LAYOUT["features"]
    if not any(f["id"] == "hq" for f in feats):
        start = dict(next(f for f in feats if f["id"] == "hq_s"))
        start["id"] = "hq"                 # wismut's step_fit_level_actors puts the player start on feature "hq"
        feats.append(start)
    return W.LAYOUT


def xy(fid):
    L()
    return W.feature(fid)["points"][0]


def gz(x, y):
    return W.ground_z(x, y)


def actors_sub():
    return W.actors_sub()


def stem(fid):
    return fid.rsplit("_", 1)[0] if fid.endswith(("_s", "_n")) else fid


_ASSETS = {}


def spawn_asset(asset, location, rotation=None):
    """Spawn a Blueprint from its asset (UActorFactoryBlueprint): spawning by class falls back to the viewport
    placement transform when no factory takes the class (lb_map_build)."""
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
        except Exception:
            continue
    raise RuntimeError("no property %s on %s" % (names, obj.get_name()))


def set_cpd(comp, values):
    for index, value in enumerate(values):
        comp.set_default_custom_primitive_data_float(index, float(value))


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
    """none: no collision. wall: the project's ruin collision (FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision,
    on a static object): stops projectiles, weapon traces and clicks, blocks building placement; units and the camera
    are not blocked - the navmesh keeps units out (nav boxes). ground: walkable (SetupGroundEnvActorCollision)."""
    if mode == "none":
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
        return
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    comp.set_collision_object_type(CH.ECC_WORLD_STATIC)
    if mode == "ground":
        comp.set_collision_response_to_all_channels(CR.ECR_BLOCK)
        comp.set_collision_response_to_channel(BUILDING, CR.ECR_IGNORE)
        comp.set_editor_property("can_ever_affect_navigation", True)
        return
    comp.set_collision_response_to_all_channels(CR.ECR_IGNORE)
    for channel in (CH.ECC_VISIBILITY, CH.ECC_PHYSICS_BODY, PROJECTILE) + WEAPON_TRACES:
        comp.set_collision_response_to_channel(channel, CR.ECR_BLOCK)
    comp.set_collision_response_to_channel(BUILDING, CR.ECR_OVERLAP)
    comp.set_editor_property("can_ever_affect_navigation", False)


def instance_actor(label, folder, mesh, transforms, collision=False, materials=None, cpd=None):
    """One actor with one hierarchical instanced mesh component. materials: {slot: material}. collision: False, True
    (= "wall") or a set_collision mode."""
    actor = actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    comp, _ = _add_component(actor, unreal.HierarchicalInstancedStaticMeshComponent)
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    for slot, material in (materials or {}).items():
        if slot < comp.get_num_materials():
            comp.set_material(slot, material)
    set_collision(comp, "none" if not collision else ("wall" if collision is True else collision))
    comp.set_editor_property("receives_decals", False if collision else True)
    if cpd is not None:
        set_cpd(comp, cpd)
    comp.add_instances(transforms, False, True)
    return actor


def local_mi(name, parent, vectors=None, scalars=None, home=None):
    home = home or DATA.rstrip("/")
    path = home + "/" + name
    mel = unreal.MaterialEditingLibrary
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, home, unreal.MaterialInstanceConstant,
                                                                    unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, unreal.load_asset(parent))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    return mi


# ======================================================================================================== the kit
def kit_metal():
    """Tin / bronze for the organ pipes and the bells: the cranes' worn steel, dark and matte (it mirrors the sky white
    at its own metal values)."""
    return local_mi("MI_Dom_Metal", WORN_STEEL, vectors={"FlatColor": (0.11, 0.1, 0.085, 1.0)},
                    scalars={"Gain": 0.8, "Blend": 0.85, "MetalScale": 0.2, "MetalAdd": 0.12}, home=KIT_HOME)


def step_kit(only=None):
    """Import the Dom kit meshes (legacy FBX import keeps the UCX hulls) and give them the ruin kit's materials."""
    kit = json.load(open(KIT_SRC + "dom_kit.json"))
    names = [n for n in kit["meshes"] if not only or n in only]
    eal = unreal.EditorAssetLibrary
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
    mats = [unreal.load_asset(RUIN_KIT + "Materials/MI_BerlinRuin_Wall"),
            unreal.load_asset(RUIN_KIT + "Materials/MI_BerlinRuin_Rubble"), kit_metal()]
    bad = []
    for name in names:
        mesh = unreal.load_asset(KIT_HOME + "/" + name)
        if mesh is None:
            bad.append(name + " (not imported)")
            continue
        nslots = len(mesh.get_editor_property("static_materials"))
        for i in range(nslots):
            mesh.set_material(i, mats[min(i, 2)])
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 64)
        mesh.modify()
        eal.save_asset(mesh.get_path_name(), False)
        box = mesh.get_bounding_box()
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        lo, hi = kit["meshes"][name]["bounds_m_unreal"]
        err = max(abs(box.min.x - lo[0] * 100), abs(box.max.x - hi[0] * 100), abs(box.min.y - lo[1] * 100),
                  abs(box.max.y - hi[1] * 100), abs(box.min.z - lo[2] * 100), abs(box.max.z - hi[2] * 100))
        vc = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).has_vertex_colors(mesh)
        if err > 5.0 or hulls != kit["meshes"][name]["hulls"] or not vc or nslots != kit["meshes"][name]["slots"]:
            bad.append("%s (slots %d, hulls %d of %d, bounds err %.1f, vertex colours %s)" % (
                name, nslots, hulls, kit["meshes"][name]["hulls"], err, vc))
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
    """Ger_Berlin's ash-grey overcast daylight (spi_map_build.step_lighting)."""
    W.require_map()
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud"):
            actors_sub().destroy_actor(actor)
            report.append(name + " removed")
        elif name == "DirectionalLight" and not actor.get_actor_label().startswith(PREFIX + "Eve_"):
            comp = actor.light_component
            comp.set_intensity(3.4)
            comp.set_light_color(unreal.LinearColor(0.97, 0.976, 1.0, 1.0))
            comp.set_editor_property("atmosphere_sun_light", True)
            comp.set_editor_property("cast_shadows", True)
            comp.set_editor_property("use_temperature", True)
            comp.set_editor_property("temperature", 6500.0)
            mat = unreal.load_asset(LF)
            if mat is not None:
                comp.set_light_function_material(mat)
                comp.set_light_function_fade_distance(150000.0)
                comp.set_editor_property("disabled_brightness", 1.0)
            actor.set_actor_rotation(unreal.Rotator(0.0, -48.0, -120.0), False)
            report.append("sun")
        elif name == "SkyLight":
            comp = actor.light_component
            comp.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            comp.set_intensity(1.15)
            comp.set_light_color(unreal.LinearColor(0.88, 0.92, 1.0, 1.0))
            comp.recapture_sky()
            report.append("sky")
        elif name == "PostProcessVolume":
            s = actor.settings
            vals = {"auto_exposure_min_brightness": 0.7, "auto_exposure_max_brightness": 1.0,
                    "auto_exposure_speed_up": 3.0, "vignette_intensity": 0.5, "bloom_intensity": 1.0,
                    "ambient_occlusion_intensity": 0.5, "white_temp": 6900.0, "auto_exposure_bias": -0.08}
            for k, v in vals.items():
                s.set_editor_property("override_" + k, True)
                s.set_editor_property(k, v)
            s.set_editor_property("override_color_saturation", True)
            s.set_editor_property("color_saturation", unreal.Vector4(0.86, 0.86, 0.86, 1.0))
            s.set_editor_property("override_color_gain_shadows", False)          # the evening look sets this one
            actor.set_editor_property("settings", s)
            actor.set_editor_property("unbound", True)
            report.append("post")
    log("lighting %s" % report)


# ---- late evening (owner 2026-12-09: "a bit more scary like late evening but not too dark that you cannot see your
# unit's camos") --------------------------------------------------------------------------------------------------------
# The mood is carried by the key (a low ember sun from the south-west, long wall shadows running north-east), by local
# fire and radixite light and by the vignette. Brightness in shadow is carried by a cool, near-neutral sky and by a
# shadowless fill from the camera side (the camera looks north, so it lights the faces the player sees). Exposure is
# pinned (histogram, min = max), so the look does not drift with what is on screen. Three darkness steps of one look.
ATM = ENV + "Berlin/Atmosphere/"
LOOK = "evening"                         # the map's look: step_lighting() ends in it ("day" = Ger_Berlin overcast)
EVENING_STEP = "night"                   # round 3 (owner 2026-12-09): cold blue-black with warm light islands
# what "night" changes on top of EVENING: a cold moon in place of the ember sun (same bearing, so the long shadows stay)
NIGHT = {"sun_color": (0.50, 0.63, 1.0), "sky_color": (0.34, 0.50, 1.0), "fill_color": (0.48, 0.62, 1.0),
         "saturation": 0.88, "shadow_gain": (0.84, 0.92, 1.14), "vignette": 0.86, "bloom": 1.45}
SCARE_LIGHTS = {"candle": dict(intensity=9.0, radius=620.0, colour=(1.0, 0.64, 0.30), source_radius=8.0, lift=70.0),
                "halo": dict(intensity=17.0, radius=1900.0, colour=(1.0, 0.60, 0.26), source_radius=20.0, lift=330.0),
                "brazier": dict(intensity=24.0, radius=1500.0, colour=(1.0, 0.46, 0.14), source_radius=25.0, lift=170.0)}
SHAFT_POOL = dict(intensity=10.0, radius=820.0, source_radius=0.0)
EVENING = {
    "sun_color": (1.0, 0.50, 0.25), "sun_rotation": (0.0, -20.0, 58.0),
    "sky_color": (0.58, 0.74, 1.0),
    "fill_color": (0.70, 0.79, 1.0), "fill_rotation": (0.0, -60.0, 8.0),
    "exposure": 0.85, "bias": 0.0, "saturation": 0.92, "shadow_gain": (0.93, 0.96, 1.08), "white_temp": 6500.0,
    "vignette": 0.68, "bloom": 1.15,
    # The game camera looks down on mostly horizontal faces, which a low sun barely lights (first try 2026-12-09:
    # units at 22% of their day brightness, camouflage gone). So the sky and the top fill carry the units and the
    # sun only paints the walls and throws the long shadows.
    #        sun   sky   fill
    "steps": {"light": (3.6, 1.60, 1.30), "mid": (3.0, 1.30, 1.05), "dark": (2.4, 1.02, 0.82),
              "night": (1.6, 1.40, 1.15)},
}
FIRE_LIGHT = dict(intensity=27.0, radius=1250.0, colour=(1.0, 0.50, 0.17), source_radius=45.0)     # Ger_Berlin's fires
EMBER_LIGHT = dict(intensity=14.0, radius=950.0, colour=(1.0, 0.38, 0.10), source_radius=30.0)
RADIXITE_LIGHT = dict(intensity=7.0, radius=2400.0, colour=(0.42, 1.0, 0.30), source_radius=0.0)
EVENING_PREFIX = PREFIX + "Eve_"


def _post(settings, values):
    for key, value in values.items():
        settings.set_editor_property("override_" + key, True)
        settings.set_editor_property(key, value)
    return settings


def _local_light(label, x, y, z, spec, function, folder):
    light = actors_sub().spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, 0.0))
    light.set_actor_label(EVENING_PREFIX + label)
    light.set_folder_path(FOLDER + "Lighting/" + folder)
    light.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    comp = light.light_component
    comp.set_editor_property("intensity_units", unreal.LightUnits.UNITLESS)
    comp.set_intensity(spec["intensity"])
    comp.set_attenuation_radius(spec["radius"])
    comp.set_light_color(unreal.LinearColor(spec["colour"][0], spec["colour"][1], spec["colour"][2], 1.0))
    comp.set_cast_shadows(False)
    comp.set_editor_property("source_radius", spec.get("source_radius", 0.0))
    comp.set_editor_property("use_inverse_squared_falloff", False)
    comp.set_editor_property("light_falloff_exponent", 2.4)
    comp.set_editor_property("affect_translucent_lighting", False)
    comp.set_editor_property("indirect_lighting_intensity", 0.0)
    comp.set_editor_property("volumetric_scattering_intensity", 0.0)
    comp.set_editor_property("specular_scale", 0.3)
    if function is not None:
        comp.set_light_function_material(function)
        comp.set_editor_property("disabled_brightness", 0.5)
    comp.set_editor_property("can_ever_affect_navigation", False)
    return light


def _niagara(label, system, x, y, z, folder):
    actor = actors_sub().spawn_actor_from_object(system, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, 0.0))
    actor.set_actor_label(EVENING_PREFIX + label)
    actor.set_folder_path(FOLDER + "Lighting/" + folder)
    comp = actor.get_component_by_class(unreal.NiagaraComponent)
    if comp is not None:
        comp.set_collision_profile_name("NoCollision")
        comp.set_editor_property("can_ever_affect_navigation", False)
        comp.set_editor_property("cast_shadow", False)
    return actor


def evening_spots():
    """Where the local lights stand (all mirrored north / south by construction of the dress file): a fire on every
    tank wreck, an ember light on every third fallen-vault mass, a green glow on every radixite field."""
    d = dress()
    wrecks = [(e["label"], e["x"], e["y"], e["z"]) for e in d["actors"] if e["folder"] == "Wrecks"]
    heaps = []
    for e in d["inst"]:
        if "VaultHeap" in e["mesh"] and (int(round(abs(e["x"]) / 100.0)) * 7 + int(round(e["y"] / 100.0)) * 3) % 3 == 0:
            heaps.append((e["x"], e["y"], e["z"] + 260.0 * e["s"][2]))
    skip = set(L().get("skip_nodes", []))
    fields = [(f["id"], f["points"][0][0], f["points"][0][1]) for f in L()["features"]
              if f["kind"] == "resource" and "rdx" in f["id"] and f["id"] not in skip]
    return wrecks, heaps, fields


def step_evening(step=None):
    """The late-evening look on top of step_lighting's day. step: light / mid / dark (darkness only)."""
    W.require_map()
    step = step or EVENING_STEP
    e = dict(EVENING, **NIGHT) if step == "night" else EVENING
    sun_i, sky_i, fill_i = e["steps"][step]
    removed = W.clear_prefix(EVENING_PREFIX)
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":             # the only one left: the fill was removed above
            comp = actor.light_component
            comp.set_intensity(sun_i)
            comp.set_light_color(unreal.LinearColor(*e["sun_color"], 1.0))
            actor.set_actor_rotation(unreal.Rotator(*e["sun_rotation"]), False)
            report.append("sun")
        elif name == "SkyLight":
            comp = actor.light_component
            comp.set_intensity(sky_i)
            comp.set_light_color(unreal.LinearColor(*e["sky_color"], 1.0))
            comp.recapture_sky()
            report.append("sky")
        elif name == "PostProcessVolume":
            sat, sg = e["saturation"], e["shadow_gain"]
            actor.set_editor_property("settings", _post(actor.settings, {
                "auto_exposure_method": unreal.AutoExposureMethod.AEM_HISTOGRAM,
                "auto_exposure_min_brightness": e["exposure"], "auto_exposure_max_brightness": e["exposure"],
                "auto_exposure_bias": e["bias"], "color_saturation": unreal.Vector4(sat, sat, sat, 1.0),
                "color_gain_shadows": unreal.Vector4(sg[0], sg[1], sg[2], 1.0), "white_temp": e["white_temp"],
                "vignette_intensity": e["vignette"], "bloom_intensity": e["bloom"]}))
            report.append("post")
    fill = actors_sub().spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 4000.0),
                                               unreal.Rotator(*e["fill_rotation"]))
    comp = fill.light_component
    comp.set_intensity(fill_i)
    comp.set_light_color(unreal.LinearColor(*e["fill_color"], 1.0))
    comp.set_editor_property("cast_shadows", False)
    comp.set_editor_property("atmosphere_sun_light", False)
    comp.set_editor_property("forward_shading_priority", 1)
    fill.set_actor_label(EVENING_PREFIX + "Fill")
    fill.set_folder_path(FOLDER + "Lighting")
    wrecks, heaps, fields = evening_spots()
    # Fire_Wreck only: its smoke column has no map input. The Berlin smoulder systems take their colour from Berlin's
    # district mask by world position (this map's centre falls in Berlin's crater district: half-green smoke, and
    # not the same north and south), so the fallen vaults get an ember light and no smoke.
    fire = unreal.load_asset(ATM + "NS_BerlinAtmo_Fire_Wreck")
    flames = [unreal.load_asset(ATM + "MI_LF_BerlinAtmo_Flame_%d" % i) for i in range(6)]
    glow = unreal.load_asset(ATM + "M_LF_BerlinAtmo_Crater")
    for k, (label, x, y, z) in enumerate(wrecks):
        # not attached (Ger_Berlin's rule): the fire and its light stay when the wreck is destroyed or scavenged;
        # the tag lets a death graph find them
        made = [_local_light("FireLight_" + label, x, y, z + 260.0, FIRE_LIGHT, flames[k % 6], "Fires")]
        if fire is not None:
            made.append(_niagara("Fire_" + label, fire, x, y, z + 150.0, "Fires"))
        for actor in made:
            actor.set_editor_property("tags", ["DomEvening", "AtmHost_" + PREFIX + "Dress_" + label])
    for k, (x, y, z) in enumerate(heaps):
        _local_light("EmberLight_%02d" % k, x, y, z + 120.0, EMBER_LIGHT, flames[(k + 3) % 6], "Embers")
    for fid, x, y in fields:
        _local_light("Radixite_" + fid, x, y, gz(x, y) + 420.0, RADIXITE_LIGHT, glow, "Radixite")
    # round 3: the warm islands (candles on tombs, a halo at every capture point, braziers) and the coloured pools
    # under the stained-glass shafts, from the dress file
    d = dress()
    counts = {}
    for k, l in enumerate(d.get("lights", [])):
        kind = l["kind"]
        spec = dict(SCARE_LIGHTS[kind])
        if kind == "halo":
            spec["radius"] = l["r"] + 1000.0
        _local_light("%s_%02d" % (kind.capitalize(), k), l["x"], l["y"], l["z"] + spec.pop("lift"), spec,
                     flames[k % 6], "Warm")
        counts[kind] = counts.get(kind, 0) + 1
    for k, sh in enumerate(d.get("shafts", [])):       # round 4: a pool where each window's beam meets the floor
        if not sh.get("floor", True) or k % 2:
            continue                                   # every second beam: the pools overlap along a wall anyway
        spec = dict(SHAFT_POOL, colour=tuple(sh["col"]))
        _local_light("Pool_%02d" % k, sh["f"][0], sh["f"][1], sh["f"][2] + 230.0, spec, None, "Stained")
    log("evening warm islands %s, stained pools %d" % (counts, len(d.get("shafts", []))))
    log("evening %s: %s, removed %d, fires %d, ember lights %d, radixite glows %d (fire fx %s)" % (
        step, report, removed, len(wrecks), len(heaps), len(fields), fire is not None))


def step_look():
    """Day base, then the map's look. step_rebuild calls this, so a rebuild keeps the evening."""
    step_lighting()
    if LOOK == "evening":
        step_evening()
    else:
        W.clear_prefix(EVENING_PREFIX)


def step_player_start():
    x, y = xy("hq_s")
    for actor in W.all_actors():
        if isinstance(actor, unreal.PlayerStart) or actor.get_class().get_name().lower() == "rts_playerstart_c":
            actor.set_actor_location(unreal.Vector(x, y, gz(x, y) + 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)     # the south HQ looks north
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
    step_lighting()                 # the evening look needs the dress file: step_rebuild applies it (step_look)
    log("base done")


# ======================================================================================================== gameplay
AI_BP = DATA + "BP_DOM_SkirmishAI"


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
        if name in ("RTS_BP_EnemyController_C", "SkirmishEnemyController", "BP_DOM_SkirmishAI_C") or \
                actor.get_actor_label().startswith(PREFIX + "SkirmishAI"):
            removed.append(actor.get_actor_label())
            actors_sub().destroy_actor(actor)
    x, y = xy("hq_n")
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


def node_spots(f):
    """World spots + Blueprints of a resource feature's nodes (the north twin mirrors x)."""
    st = stem(f["id"])
    north = f["id"].endswith("_n")
    sx, sy = xy(st + "_s") if f["id"].endswith(("_s", "_n")) else xy(f["id"])
    rng = random.Random("res:" + st)
    out = []
    for (dx, dy), kind, bp in NODES[st]:
        px, py, yaw = sx + dx, sy + dy, rng.uniform(0, 360)
        if north:
            px, yaw = -px, 180.0 - yaw
        out.append((px, py, yaw % 360.0, kind, bp))
    return out


def step_resources():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Res_")
    skip = set(L().get("skip_nodes", []))
    placed = []
    for f in L()["features"]:
        if f["kind"] != "resource" or f["id"] in skip:
            continue
        for i, (x, y, yaw, kind, bp) in enumerate(node_spots(f)):
            a = spawn_bp(RES + kind + "/" + bp, "Res_%s_%d" % (f["id"], i), x, y, yaw, "Resources/" + kind)
            placed.append(a.get_actor_label())
    log("resources: removed %d, placed %d (left out: %s)" % (removed, len(placed), sorted(skip) or "none"))
    return placed


def step_captures():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Cap_")
    placed = []
    for f in L()["features"]:
        if f["kind"] != "capture":
            continue
        asset, yaw = CAPTURES[stem(f["id"])]
        if f["id"].endswith("_n"):
            yaw = 180.0 - yaw
        x, y = f["points"][0]
        actor = spawn_bp(asset, "Cap_" + f["id"], x, y, yaw, "Capture")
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


def dark_rubble_mi():
    """The kit rubble with its pale dust brought down to this map's ground tone (spi_map_build r5)."""
    return local_mi("MI_DOM_RuinRubbleDark", RUIN_KIT + "Materials/MI_BerlinRuin_Rubble",
                    vectors={"RuinRubbleColor": (0.68, 0.64, 0.6, 1.0), "RuinDustColor": (0.135, 0.122, 0.105, 1.0)},
                    scalars={"RuinDustOpacity": 0.6, "RuinDustStrength": 1.0})


_MESH = {}


def _mesh(path):
    if path not in _MESH:
        _MESH[path] = unreal.load_asset(path)
    return _MESH[path]


def step_instances():
    """The church and its litter: every wall module, pier, bank, vault mass, set piece, slab, gravestone and chunk of
    the dress file, one instanced component per mesh (and per collision / material choice)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Inst_")
    rubble = dark_rubble_mi()
    # round 4: stained glass that no evening light falls through (windows on the far side of the church)
    local_mi("MI_DOM_GlassDark", KIT_HOME + "/R4/M_DomR4_Glass", scalars={"Strength": 0.28})
    groups, missing = {}, set()
    for e in dress()["inst"]:
        s = e["s"]
        groups.setdefault((e["mesh"], bool(e["collision"]), e.get("mat")), []).append(unreal.Transform(
            unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"]),
            unreal.Vector(s[0], s[1], s[2])))
    count = 0
    for (path, collision, mat), items in sorted(groups.items(), key=lambda kv: kv[0][0]):
        mesh = _mesh(path)
        if mesh is None:
            missing.add(path)
            continue
        name = path.rsplit("/", 1)[1].replace("SM_", "")
        kit = "/Dom/SM_" in path                       # the wall kit; not the ritual props in Dom/Ritual
        ritual = "/Dom/Ritual/" in path
        r4 = "/Dom/R4/" in path                        # round 4: window walls, roof wreckage (own materials)
        r5 = "/Dom/R5/" in path                        # round 5: altars, candles, crypt furniture, fallen statues
        materials = {1: rubble} if kit else {}
        slots = [str(sm.get_editor_property("material_slot_name")) for sm in mesh.get_editor_property("static_materials")]
        if r5:                                         # the kit rubble in this map's ground tone, by slot name
            materials = {i: rubble for i, slot in enumerate(slots) if slot == "M_BerlinRuin_Rubble"}
        ruin_wall = r5 and ("StatueStone" in slots or "M_BerlinRuin_Wall" in slots)
        suffix = ""
        if mat and mat.startswith("slot:"):            # "slot:<slot name>=<material>": one named slot only
            slot, mpath = mat[5:].split("=", 1)
            m = unreal.load_asset(mpath)
            names = [str(sm.get_editor_property("material_slot_name")) for sm in mesh.get_editor_property("static_materials")]
            if m is not None and slot in names:
                materials = {names.index(slot): m}
            suffix = "_" + mpath.rsplit("_", 1)[1]
        elif mat:
            m = unreal.load_asset(mat)
            materials = {i: m for i in range(4)}
        folder = FOLDER + ("Church/Kit" if kit else "Ritual" if ritual else "Church/R4" if r4 else "Church/R5" if r5
                           else "Litter")
        instance_actor("%sInst_%s%s%s" % (PREFIX, name, suffix, "" if collision else "_NoCol"), folder, mesh, items,
                       collision=("ground" if name == "Dom_Stair" else collision), materials=materials,
                       cpd=WALL_CPD if (kit or (r4 and "Window" in name) or ruin_wall) else None)
        count += len(items)
    log("instances: removed %d actors, placed %d instances in %d components, missing %s" % (
        removed, count, len(groups), sorted(missing)))


def step_navboxes():
    """Null-area nav boxes on every wall run and mass: no navmesh through a wall and none on top of one."""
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
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            comp.set_editor_property("generate_overlap_events", False)
            comp.set_editor_property("can_ever_affect_navigation", True)
            comp.set_editor_property("dynamic_obstacle", True)
            comp.set_editor_property("area_class_override", unreal.NavArea_Null)
            comp.set_editor_property("use_system_default_obstacle_area_class", False)
            comp.set_editor_property("hidden_in_game", True)
    log("nav boxes: removed %d actors, placed %d boxes" % (removed, len(boxes)))


def step_backdrop():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Ruin_Backdrop")
    groups = {}
    for e in dress()["backdrop"]:
        groups.setdefault(e["piece"], []).append(unreal.Transform(
            unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]), unreal.Vector(1.0, 1.0, 1.0)))
    for piece, items in groups.items():
        mesh = unreal.load_asset(RUIN_KIT + "Meshes/SM_BerlinRuin_" + piece)
        if mesh is not None:
            instance_actor("%sRuin_Backdrop_%s" % (PREFIX, piece), FOLDER + "Ruins/Backdrop", mesh, items,
                           cpd=(0.9, 0.9, 0.88, 1.1))
    log("backdrop: removed %d, placed %d in %d components" % (removed, sum(len(v) for v in groups.values()), len(groups)))


def step_actors():
    """Destructible heaps, dead trees and wrecks from the dress file."""
    W.require_map()
    entries = dress()["actors"]
    removed = W.clear_prefix(PREFIX + "Dress_")
    missing, placed = set(), 0
    for e in entries:
        bp = e["bp"]
        if not unreal.EditorAssetLibrary.does_asset_exist(bp):
            missing.add(bp)
            continue
        actor = spawn_asset(bp, unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        s = e["scale"]
        if s != [1.0, 1.0, 1.0]:
            actor.set_actor_scale3d(unreal.Vector(s[0], s[1], s[2]))
        comps = actor.get_components_by_class(unreal.StaticMeshComponent)
        if "tint" in e and comps:
            set_cpd(comps[0], RUBBLE_TINTS[e["tint"]])
        actor.set_actor_label(PREFIX + "Dress_" + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        placed += 1
    log("actors: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing)))


def step_actors_r6_only(keep_out=()):
    """Adds only the round 6 cover pieces and blocks (dress labels R6_*) and touches no other actor: for a map that was
    edited by hand since the last full step_actors. keep_out: rectangles (x0, x1, y0, y1) in cm where no piece is placed."""
    W.require_map()
    entries = [e for e in dress()["actors"] if e["label"].startswith("R6_")]
    removed = W.clear_prefix(PREFIX + "Dress_R6_")
    missing, placed, skipped = set(), 0, []
    for e in entries:
        if any(x0 <= e["x"] <= x1 and y0 <= e["y"] <= y1 for x0, x1, y0, y1 in keep_out):
            skipped.append(e["label"])
            continue
        bp = e["bp"]
        if not unreal.EditorAssetLibrary.does_asset_exist(bp):
            missing.add(bp)
            continue
        actor = spawn_asset(bp, unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        actor.set_actor_label(PREFIX + "Dress_" + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        placed += 1
    log("round 6 actors only: removed %d, placed %d, kept out %d %s, missing %s"
        % (removed, placed, len(skipped), skipped, sorted(missing)))


def step_meshes():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Mesh_")
    placed = 0
    for e in dress()["meshes"]:
        mesh = _mesh(e["mesh"])
        if mesh is None:
            continue
        a = actors_sub().spawn_actor_from_object(mesh, unreal.Vector(e["x"], e["y"], e["z"]),
                                                 unreal.Rotator(0.0, 0.0, e["yaw"]))
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_mobility(unreal.ComponentMobility.STATIC)
        a.set_actor_scale3d(unreal.Vector(*e["scale"]))
        if not e.get("collision", True):
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_editor_property("can_ever_affect_navigation", False)
        a.set_actor_label(PREFIX + "Mesh_" + e["label"])
        a.set_folder_path(FOLDER + e["folder"])
        placed += 1
    log("meshes: removed %d, placed %d" % (removed, placed))


PACK_DECALS = "/Game/Crater_Decals/"
DECAL_MATTE = {"RoughnessLerpA": 0.9, "RoughnessLerpB": 1.0, "MetallicLerpA": 0.0, "MetallicLerpB": 0.0, "Specular": 0.1,
               "BaseColour_Brightness": 0.6, "OpacityLerpB": 0.8}


def decal_material(path):
    if not path.startswith(PACK_DECALS):
        return unreal.load_asset(path)
    if unreal.load_asset(path) is None:
        return None
    return local_mi("MI_DOM_" + path.rsplit("/", 1)[1].replace("MI_Decal_", "Decal_"), path, scalars=DECAL_MATTE)


def step_decals():
    W.require_map()
    decals = dress()["decals"]
    removed = W.clear_prefix(PREFIX + "Decal_")
    mats, missing = {}, set()
    placed = 0
    for i, e in enumerate(decals):
        if e["mat"] not in mats:
            mats[e["mat"]] = decal_material(e["mat"])
        m = mats[e["mat"]]
        if m is None:
            missing.add(e["mat"])
            continue
        a = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0),
                                                unreal.Rotator(0.0, -90.0, e["yaw"]))
        c = a.decal
        c.set_decal_material(m)
        half = e["size"] / 2.0
        c.set_editor_property("decal_size", unreal.Vector(float(e.get("depth", 160.0)), half, e.get("size2", e["size"]) / 2.0))
        c.set_editor_property("sort_order", e.get("sort", 1))
        c.set_fade_screen_size(0.003)
        if "color" in e:
            c.set_editor_property("decal_color", unreal.LinearColor(*e["color"]))
        a.set_actor_label("%sDecal_%s_%04d" % (PREFIX, e["kind"], i))
        a.set_folder_path(FOLDER + "Decals/" + e["kind"])
        placed += 1
    log("decals: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing)))


_GP = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/"
LANE_BP = {"sett": _GP + "BerlinLane/BP_GroundPathSpline_BerlinSett",
           "track": _GP + "BerlinLane/BP_GroundPathSpline_BerlinTrack",
           # round 3: trampled rubble paths and the nave's floor-tile strip (dom_lane_build.py, gen_dom_lanes.py)
           "rubble": _GP + "DomLane/BP_GroundPathSpline_DomRubble",
           "tile": _GP + "DomLane/BP_GroundPathSpline_DomTile"}


def step_lanes():
    """Road surfaces: Berlin sett / track lane splines (spi_map_build.step_lanes)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Lane_")
    out = []
    for ln in L()["lanes"]:
        p0 = ln["points"][0]
        a = spawn_asset(LANE_BP[ln["kind"]], unreal.Vector(p0[0], p0[1], gz(*p0) + 100.0))
        a.set_actor_label(PREFIX + "Lane_" + ln["name"])
        a.set_folder_path(FOLDER + "Lanes")
        a.tags = [unreal.Name("PCG_NoStonesPath")]
        spline = a.get_component_by_class(unreal.SplineComponent)
        spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + 120.0) for x, y in ln["points"]],
                                 unreal.SplineCoordinateSpace.WORLD, True)
        spline.set_editor_property("spline_has_been_edited", True)
        a.set_editor_property("GroundOffset", float(ln.get("offset", 20.0)))
        a.set_editor_property("PathWidth", ln["width"] + 1.0)
        a.set_editor_property("PathWidth", ln["width"])
        out.append(ln["name"])
    log("lanes: removed %d, placed %d" % (removed, len(out)))


def step_dress():
    for step in (step_lanes, step_instances, step_navboxes, step_backdrop, step_actors, step_meshes, step_decals):
        step()
    log("dress done")


# ---- round 3 (owner 2026-12-09): "pools of light in a dark nave", ground mist, stained-glass shafts ------------------
SCARE_PREFIX = PREFIX + "Scare_"
REBUILD_MATERIALS = False
CLOUD = "/Game/Brushify/Materials/Fog/Textures/T_Cloud_01"
SHAFT_COLOURS = ((1.0, 0.10, 0.10), (0.52, 0.16, 1.0), (1.0, 0.22, 0.55))      # red, violet, rose
MIST = dict(colour=(0.14, 0.185, 0.27), opacity=0.8, lift=75.0)
SHAFT = dict(strength=1.15)                       # geometry comes from the windows (dress "shafts", "beam")


def _custom(material, code, names, x, y):
    mel = unreal.MaterialEditingLibrary
    node = mel.create_material_expression(material, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    return node


def _new_material(name, blend, build):
    path = DATA + name
    mel = unreal.MaterialEditingLibrary
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        if not REBUILD_MATERIALS:
            return mat
        mel.delete_all_material_expressions(mat)       # D.REBUILD_MATERIALS = True: lay the graph again
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MAP_PATH, unreal.Material,
                                                                     unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    build(mat, mel)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path, False)
    return mat


def _build_mist(mat, mel):
    """Ground mist sheet: two cloud layers drifting over world position, an elliptical falloff to the sheet's edge."""
    E, C = mel.create_material_expression, mel.connect_material_expressions
    cloud = unreal.load_asset(CLOUD)
    wp = E(mat, unreal.MaterialExpressionWorldPosition, -1500, 0)
    xy = E(mat, unreal.MaterialExpressionComponentMask, -1300, 0)
    for k, v in (("r", True), ("g", True), ("b", False), ("a", False)):
        xy.set_editor_property(k, v)
    C(wp, "", xy, "")
    layers = []
    for k, (size, sx, sy) in enumerate(((5200.0, 0.004, 0.003), (1700.0, -0.007, 0.005))):
        mul = E(mat, unreal.MaterialExpressionMultiply, -1100, k * 260)
        mul.set_editor_property("const_b", 1.0 / size)
        C(xy, "", mul, "A")
        pan = E(mat, unreal.MaterialExpressionPanner, -900, k * 260)
        pan.set_editor_property("speed_x", sx)
        pan.set_editor_property("speed_y", sy)
        C(mul, "", pan, "Coordinate")
        tex = E(mat, unreal.MaterialExpressionTextureSample, -700, k * 260)
        tex.set_editor_property("texture", cloud)
        tex.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        C(pan, "", tex, "UVs")
        layers.append(tex)
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -700, 560)
    shape = _custom(mat, "float e = saturate(1.0 - length((UV - 0.5) * 2.0)); e = e * e * (3.0 - 2.0 * e); "
                         "return saturate((A + B) * 0.85 - 0.42) * e;", ("UV", "A", "B"), -400, 200)
    C(uv, "", shape, "UV")
    C(layers[0], "R", shape, "A")
    C(layers[1], "R", shape, "B")
    op = E(mat, unreal.MaterialExpressionScalarParameter, -400, 420)
    op.set_editor_property("parameter_name", "Opacity")
    op.set_editor_property("default_value", MIST["opacity"])
    fade = E(mat, unreal.MaterialExpressionDepthFade, -400, 560)
    fade.set_editor_property("fade_distance_default", 110.0)
    m1 = E(mat, unreal.MaterialExpressionMultiply, -150, 260)
    C(shape, "", m1, "A")
    C(op, "", m1, "B")
    m2 = E(mat, unreal.MaterialExpressionMultiply, 0, 320)
    C(m1, "", m2, "A")
    C(fade, "", m2, "B")
    col = E(mat, unreal.MaterialExpressionVectorParameter, -150, 0)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(*MIST["colour"], 1.0))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(m2, "", unreal.MaterialProperty.MP_OPACITY)


def _build_shaft(mat, mel):
    """Stained-glass light shaft on a card (additive): soft across, faded at both ends, drifting dust streaks."""
    E, C = mel.create_material_expression, mel.connect_material_expressions
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
    shape = _custom(mat, "float a = pow(saturate(sin(UV.y * 3.14159)), 1.6); "
                         "float b = saturate(UV.x * 3.5) * saturate((1.0 - UV.x) * 3.5); return a * b;", ("UV",), -700, 0)
    C(uv, "", shape, "UV")
    uv2 = E(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 260)
    uv2.set_editor_property("u_tiling", 0.35)
    uv2.set_editor_property("v_tiling", 1.6)
    pan = E(mat, unreal.MaterialExpressionPanner, -900, 260)
    pan.set_editor_property("speed_x", 0.012)
    pan.set_editor_property("speed_y", 0.004)
    C(uv2, "", pan, "Coordinate")
    tex = E(mat, unreal.MaterialExpressionTextureSample, -700, 260)
    tex.set_editor_property("texture", unreal.load_asset(CLOUD))
    C(pan, "", tex, "UVs")
    # dust motes: sparse bright specks drifting down the beam (hash on a slowly panning grid)
    uv3 = E(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 520)
    time = E(mat, unreal.MaterialExpressionTime, -1100, 640)
    dust = _custom(mat, "float2 p = UV * float2(46.0, 9.0) + float2(T * 0.11, T * 0.035); float2 c = floor(p); "
                        "float2 fr = frac(p) - 0.5; float h = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453); "
                        "float tw = 0.5 + 0.5 * sin(T * (1.0 + h * 3.0) + h * 40.0); "
                        "float mote = step(0.86, h) * saturate(1.0 - length(fr) * 5.5) * tw; "
                        "return 0.45 + 1.1 * N + mote * 5.0;", ("N", "UV", "T"), -450, 260)
    C(tex, "R", dust, "N")
    C(uv3, "", dust, "UV")
    C(time, "", dust, "T")
    col = E(mat, unreal.MaterialExpressionVectorParameter, -700, -260)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.1, 0.1, 1.0))
    gain = E(mat, unreal.MaterialExpressionScalarParameter, -700, -80)
    gain.set_editor_property("parameter_name", "Strength")
    gain.set_editor_property("default_value", SHAFT["strength"])
    fade = E(mat, unreal.MaterialExpressionDepthFade, -450, 460)
    fade.set_editor_property("fade_distance_default", 70.0)
    prev = col
    for k, node in enumerate((gain, shape, dust, fade)):
        mul = E(mat, unreal.MaterialExpressionMultiply, -200 + k * 140, -100 + k * 60)
        C(prev, "", mul, "A")
        C(node, "", mul, "B")
        prev = mul
    mel.connect_material_property(prev, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def _card(label, folder, material, centre, rotation, sx, sy, sort):
    # From the mesh, not by class: no factory takes a bare StaticMeshActor class, and the fallback asks the viewport
    # for a hit proxy, which divides by zero in a -nullrhi editor (2026-12-09).
    actor = actors_sub().spawn_actor_from_object(unreal.load_asset("/Engine/BasicShapes/Plane"), centre, rotation)
    comp = actor.static_mesh_component
    comp.set_material(0, material)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    # The profile, not only the flag: the plane comes with BlockAll, and a saved BlockAll profile puts the collision
    # back on load. Until 2026-12-09 every mist sheet and shaft card was an invisible wall to soldiers and hulls.
    comp.set_collision_profile_name("NoCollision")
    try:
        comp.set_editor_property("use_default_collision", False)
    except Exception:  # noqa: BLE001
        pass
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.set_editor_property("cast_shadow", False)
    comp.set_editor_property("receives_decals", False)
    comp.set_editor_property("translucency_sort_priority", sort)
    actor.set_actor_scale3d(unreal.Vector(sx, sy, 1.0))
    actor.set_actor_label(SCARE_PREFIX + label)
    actor.set_folder_path(FOLDER + folder)
    return actor


def step_scare():
    """Mist sheets and stained-glass shafts of the dress file. Their lights are placed by step_evening (they are
    part of the look); the cards carry no collision and never touch the navmesh."""
    W.require_map()
    removed = W.clear_prefix(SCARE_PREFIX)
    d = dress()
    mist = _new_material("M_DOM_Mist", unreal.BlendMode.BLEND_TRANSLUCENT, _build_mist)
    shaft = _new_material("M_DOM_Shaft", unreal.BlendMode.BLEND_ADDITIVE, _build_shaft)
    mist = local_mi("MI_DOM_Mist", DATA + "M_DOM_Mist", vectors={"Color": MIST["colour"] + (1.0,)},
                    scalars={"Opacity": MIST["opacity"]})
    for k, (x, y, hx, hy, yaw, z) in enumerate(d.get("mist", [])):
        _card("Mist_%02d" % k, "Atmosphere/Mist", mist, unreal.Vector(x, y, z + MIST["lift"]),
              unreal.Rotator(0.0, 0.0, yaw), hx / 50.0, hy / 50.0, -5)
    # round 4: every shaft runs from the middle of a stained-glass window to where its light lands, all parallel
    # along the evening light (dress "beam"; its yaw must be the sun's)
    beam_spec = d.get("beam", {})
    if abs(beam_spec.get("yaw", EVENING["sun_rotation"][2]) - EVENING["sun_rotation"][2]) > 0.5:
        log("WARNING: the shafts follow yaw %s, the sun %s" % (beam_spec.get("yaw"), EVENING["sun_rotation"][2]))
    colours = {}
    for k, sh in enumerate(d.get("shafts", [])):
        g, f = unreal.Vector(*sh["g"]), unreal.Vector(*sh["f"])
        length = (f - g).length()
        beam = (f - g) / length
        across = unreal.Vector(-beam.y, beam.x, 0.0).normal()
        rot = unreal.MathLibrary.make_rot_from_xy(beam, across)
        rot_b = unreal.MathLibrary.make_rot_from_xy(beam, beam.cross(across))
        key = tuple(sh["col"])
        if key not in colours:
            colours[key] = local_mi("MI_DOM_Shaft_%d" % len(colours), DATA + "M_DOM_Shaft", vectors={"Color": key + (1.0,)},
                                    scalars={"Strength": SHAFT["strength"]})
        centre = g + beam * (length * 0.5)
        # two crossed cards about the beam: one as wide as the glass, one as tall as the glass seen along the beam
        _card("Shaft_%02d_a" % k, "Atmosphere/Shafts", colours[key], centre, rot, length / 100.0, sh["w"] * 1.15 / 100.0, 5)
        _card("Shaft_%02d_b" % k, "Atmosphere/Shafts", colours[key], centre, rot_b, length / 100.0,
              sh["h"] * 0.62 / 100.0, 5)
    # crows circling over the graveyards, the nave and the west towers (ABirdFlock: one instanced mesh per flock)
    flocks = ((0.0, 24500.0, 9000.0, 5200.0, 11, 1300.0), (0.0, -4500.0, 14000.0, 7000.0, 9, 1700.0),
              (0.0, -26500.0, 7000.0, 3500.0, 7, 1500.0))
    for k, (x, y, ax, ay, n, h) in enumerate(flocks):
        actor = spawn_asset(ENV + "Animated/Birds/DesertFlocks/BP_BirdFlock_Crow", unreal.Vector(x, y, gz(x, y)))
        ell = actor.get_editor_property("ellipse")
        ell.set_editor_property("semi_axis_x", ax)
        ell.set_editor_property("semi_axis_y", ay)
        ell.set_editor_property("clockwise", k % 2 == 0)
        actor.set_editor_property("ellipse", ell)
        fs = actor.get_editor_property("flight_settings")
        for key, value in (("bird_count", n), ("flight_height", h), ("speed", 780.0), ("formation_width", 900.0),
                           ("formation_length", 0.22), ("seed", 4100 + k)):
            fs.set_editor_property(key, value)
        actor.set_editor_property("flight_settings", fs)
        actor.set_actor_label(SCARE_PREFIX + "CrowFlock_%d" % k)
        actor.set_folder_path(FOLDER + "Atmosphere/Crows")
    log("scare: removed %d, mist sheets %d, shafts %d, crow flocks %d" % (
        removed, len(d.get("mist", [])), len(d.get("shafts", [])), len(flocks)))


# ---- round 5 (owner 2026-12-09): fog in single rooms, crows that scatter ---------------------------------------------
FOG_PREFIX = PREFIX + "Fog_"
ROOST_PREFIX = PREFIX + "Roost_"
ROOST_BP = DATA + "BP_DOM_CrowRoost"
# Flat drifting sheets like Ger_Berlin's haze (M_BerlinAtmo_Sheet on the engine plane; that material reads Berlin's
# district mask by world position, so this map has its own): colour, opacity where the fog is thickest, and the two
# sheets of a room (height over its floor in cm, share of the opacity).
# "floor" = share of the fog that never clears: a crypt stays filled, a room gets drifting banks with clear gaps so
# units under it stay readable (first try, one even sheet at 0.5, whited out a 35 m chapel in the game view).
ROOM_FOG = {"cold": dict(colour=(0.185, 0.23, 0.31), opacity=0.56, floor=0.1),
            "crypt": dict(colour=(0.17, 0.30, 0.25), opacity=0.6, floor=0.45)}
FOG_LAYERS = ((95.0, 1.0), (235.0, 0.6))
FOG_CRYPT_LAYERS = ((0.0, 1.0), (105.0, 0.7))      # the dress file gives the lower sheet's height in a crypt
FOG_CODE = """
struct FDomFogNoise
{
    float Hash(float2 Cell) { return frac(sin(dot(Cell, float2(127.1, 311.7))) * 43758.5453); }
    float Value(float2 Q)
    {
        float2 Cell = floor(Q);
        float2 F = frac(Q);
        F = F * F * (3.0 - 2.0 * F);
        return lerp(lerp(Hash(Cell), Hash(Cell + float2(1.0, 0.0)), F.x),
                    lerp(Hash(Cell + float2(0.0, 1.0)), Hash(Cell + float2(1.0, 1.0)), F.x), F.y);
    }
    float Soft2(float2 Q) { return Value(Q) * 0.64 + Value(Q * 2.07 + 17.3) * 0.36; }
};
FDomFogNoise N;
// P world position, T seconds, UV the sheet's own 0..1, Edge the share of the sheet that thins out to its rim,
// Floor the share of the fog that never clears
float2 WindDir = normalize(float2(0.22, 1.0));
float2 Across = float2(-WindDir.y, WindDir.x);
float Lift = P.z * 0.004;                                   // every sheet height gets its own pattern
float2 G1 = P.xy - T * 16.0 * (1.0 + 0.2 * Lift) * WindDir;
float2 U1 = float2(dot(G1, WindDir), dot(G1, Across) * 1.4) / 1500.0 + Lift * 7.3;
float2 G2 = P.xy - T * 27.0 * WindDir;
float2 U2 = float2(dot(G2, WindDir), dot(G2, Across) * 1.8) / 520.0 + Lift * 3.1 + 31.7;
float Bank = N.Soft2(U1);
float Wisp = N.Soft2(U2);
float Body = Bank * 0.7 + Wisp * 0.3;
float Fog = lerp(Floor, 1.0, smoothstep(0.36, 0.66, Body)) * lerp(0.6, 1.0, Wisp);
float2 D = abs(UV - 0.5) * 2.0;                             // the room: the sheet ends inside its walls
float Rim = (1.0 - smoothstep(1.0 - Edge, 1.0, D.x)) * (1.0 - smoothstep(1.0 - Edge, 1.0, D.y));
return Fog * Rim;
"""


def _build_room_fog(mat, mel):
    """Fog sheet of one room: drifting procedural banks over world position, thinned out to the sheet's rim."""
    E, C = mel.create_material_expression, mel.connect_material_expressions
    mat.set_editor_property("use_translucency_vertex_fog", False)
    wp = E(mat, unreal.MaterialExpressionWorldPosition, -900, 0)
    time = E(mat, unreal.MaterialExpressionTime, -900, 140)
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -900, 280)
    edge = E(mat, unreal.MaterialExpressionScalarParameter, -900, 420)
    edge.set_editor_property("parameter_name", "Edge")
    edge.set_editor_property("default_value", 0.45)
    floor = E(mat, unreal.MaterialExpressionScalarParameter, -900, 560)
    floor.set_editor_property("parameter_name", "Floor")
    floor.set_editor_property("default_value", 0.0)
    shape = _custom(mat, FOG_CODE, ("P", "T", "UV", "Edge", "Floor"), -500, 120)
    for node, pin in ((wp, "P"), (time, "T"), (uv, "UV"), (edge, "Edge"), (floor, "Floor")):
        C(node, "", shape, pin)
    op = E(mat, unreal.MaterialExpressionScalarParameter, -500, 420)
    op.set_editor_property("parameter_name", "Opacity")
    op.set_editor_property("default_value", 0.5)
    fade = E(mat, unreal.MaterialExpressionDepthFade, -500, 560)       # a man standing in it is hazed less than the floor
    fade.set_editor_property("fade_distance_default", 240.0)
    m1 = E(mat, unreal.MaterialExpressionMultiply, -200, 260)
    C(shape, "", m1, "A")
    C(op, "", m1, "B")
    m2 = E(mat, unreal.MaterialExpressionMultiply, -50, 320)
    C(m1, "", m2, "A")
    C(fade, "", m2, "B")
    col = E(mat, unreal.MaterialExpressionVectorParameter, -200, 0)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(*ROOM_FOG["cold"]["colour"], 1.0))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(m2, "", unreal.MaterialProperty.MP_OPACITY)


def step_fog():
    """Room fog of the dress file ("fog": x, y, half x, half y, yaw, floor z, kind): two flat sheets per room. No
    collision (the profile, not only the flag: atmosphere_place.quiet), no navmesh, no shadow."""
    W.require_map()
    removed = W.clear_prefix(FOG_PREFIX)
    _new_material("M_DOM_RoomFog", unreal.BlendMode.BLEND_TRANSLUCENT, _build_room_fog)
    rooms = dress().get("fog", [])
    made = {}
    for k, (x, y, hx, hy, yaw, z, kind) in enumerate(rooms):
        spec = ROOM_FOG[kind]
        for level, (lift, share) in enumerate(FOG_CRYPT_LAYERS if kind == "crypt" else FOG_LAYERS):
            key = (kind, level)
            if key not in made:
                made[key] = local_mi("MI_DOM_RoomFog_%s_%d" % (kind, level), DATA + "M_DOM_RoomFog",
                                     vectors={"Color": spec["colour"] + (1.0,)},
                                     scalars={"Opacity": spec["opacity"] * share, "Edge": 0.45,
                                              "Floor": spec["floor"]})
            card = _card("x", "Atmosphere/RoomFog", made[key], unreal.Vector(x, y, z + lift), unreal.Rotator(0.0, 0.0, yaw),
                         hx / 50.0, hy / 50.0, -4 + level)
            card.set_actor_label("%s%02d_L%d" % (FOG_PREFIX, k, level))
            comp = card.static_mesh_component
            comp.set_collision_profile_name("NoCollision")
            try:
                comp.set_editor_property("use_default_collision", False)
            except Exception:  # noqa: BLE001
                pass
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            comp.set_editor_property("generate_overlap_events", False)
    log("room fog: removed %d, rooms %d, sheets %d" % (removed, len(rooms), sum(1 for a in W.all_actors()
                                                                               if a.get_actor_label().startswith(FOG_PREFIX))))


def roost_blueprint():
    """BP_DOM_CrowRoost (ACrowRoost): the round 3 crow meshes and the ambient flock's flying crow. None when the editor
    was built without the class."""
    parent = unreal.load_class(None, "/Script/RTS_Survival.CrowRoost")
    if parent is None:
        return None
    EAL = unreal.EditorAssetLibrary
    if EAL.does_asset_exist(ROOST_BP):
        bp = unreal.load_asset(ROOST_BP)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset("BP_DOM_CrowRoost", MAP_PATH, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(bp.generated_class())
    flock = unreal.get_default_object(unreal.load_asset(ENV + "Animated/Birds/DesertFlocks/BP_BirdFlock_Crow").generated_class())
    ritual = KIT_HOME + "/Ritual/SM_Dom_"
    visuals = cdo.get_editor_property("visuals")
    visuals.set_editor_property("perched_mesh", unreal.load_asset(ritual + "CrowPerched"))
    visuals.set_editor_property("dead_crow_mesh", unreal.load_asset(ritual + "CrowDead"))
    visuals.set_editor_property("flying_mesh", flock.get_editor_property("bird_mesh"))
    cdo.set_editor_property("visuals", visuals)
    # Direct hits only: with area damage on, the crow bodies are "destructible" objects that the cover finder and the
    # AI's sweeps would also see (CrowRoost.h bKilledByAreaDamage).
    cdo.set_editor_property("killed_by_area_damage", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return bp


def step_roosts():
    """Crow roosts of the dress file ("roosts": x, y, z, n crows, ground radius, seed, perch points on props)."""
    W.require_map()
    removed = W.clear_prefix(ROOST_PREFIX)
    bp = roost_blueprint()
    if bp is None:
        log("roosts: removed %d, placed NONE: this editor has no CrowRoost class (rebuild it first)" % removed)
        return 0
    roosts = dress().get("roosts", [])
    crows = 0
    for k, r in enumerate(roosts):
        actor = spawn_asset(ROOST_BP, unreal.Vector(r["x"], r["y"], r["z"]))
        n = min(16, max(r["n"], len(r["perches"])))
        actor.set_editor_property("crow_count", n)
        actor.set_editor_property("ground_radius", float(r["r"]))
        actor.set_editor_property("seed", int(r["seed"]) + k)
        spread = max([math.hypot(p[0] - r["x"], p[1] - r["y"]) for p in r["perches"]] or [0.0])
        trigger = actor.get_editor_property("trigger_settings")
        trigger.set_editor_property("trigger_radius", 900.0 + spread)
        actor.set_editor_property("trigger_settings", trigger)
        if r["perches"]:
            actor.set_perch_points_from_world_locations([unreal.Vector(*p) for p in r["perches"]])
        actor.set_actor_label("%s%02d" % (ROOST_PREFIX, k))
        actor.set_folder_path(FOLDER + "Atmosphere/Crows")
        crows += n
    log("roosts: removed %d, placed %d with %d crows" % (removed, len(roosts), crows))
    return len(roosts)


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
        o, ext = a.get_actor_bounds(False)
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        out.append(dict(label=lab, cls=cls, x=loc.x, y=loc.y, z=loc.z, yaw=rot.yaw, bx=o.x, by=o.y, ex=ext.x,
                        ey=ext.y, ez=ext.z))
    json.dump(out, open(SAVED + "asbuilt.json", "w"), indent=0)
    log("asbuilt: %d actors" % len(out))


def step_heights():
    """Re-import DOM_height.raw into the existing landscape (keeps its paint and its actor). Check one height."""
    W.require_map()
    W.LAYOUT = {}
    W.HEIGHTS = None
    lay = L()
    ok = W.step_reimport_heights()
    log("heights reimported: %s; choir z %.0f (want %.0f)" % (ok, gz(0.0, 19000.0), lay.get("choir_z", 240.0)))
    return ok


def step_rebuild(landscape=True):
    """One pass after regenerating terrain + dressing. Follow with _defer = D.W.rebuild_nav_and_save().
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
    step_look()
    step_gameplay()
    step_dress()
    step_scare()
    step_fog()
    step_roosts()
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
