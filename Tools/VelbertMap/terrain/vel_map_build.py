"""In-editor build steps of Ger_Velbert: map file, landscape, level actors, stand-ins, navigation areas, light.

Run through run_editor.sh (request build.py). Generated actors carry a prefix so every step can redo its part:
STAND_<package>_<key>  stand-ins, removed by vel_placement_import.py when that package arrives
MARK_<feature id>      named points of the layout for the mission (start, resources, goals, garrisons, guns)
WNAV_<what>            navigation areas that belong to the terrain
"""
import json
import math
import os

import unreal

import vel_common as pc
from vel_common import log

TEMPLATE_FILE = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap.umap"
TEMPLATE_MAP = "/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap"
RVT_ROOT = "/Game/RTS_Survival/Meshes/RVTs/"
Z_LOW, Z_HIGH = -1200.0, 3600.0          # ravine beds lie at -800, the brooks a little deeper
AGENT_ORDER = ("Character", "LightTank", "MediumTank", "HeavyTank")
CUBE = "/Engine/BasicShapes/Cube"
CAMERA_Y = 34600.0
KEEP = ("RTS_BP_EnemyController_C", "BP_FogOfWar_Manager_C", "RTS_PLayerStart_C", "PlayerStart", "NavMeshBoundsVolume", "RecastNavMesh",
        "BP_MissionManager_C", "WorldSettings", "BlockingVolume", "AbstractNavData", "WorldDataLayers", "DirectionalLight", "SkyLight", "PostProcessVolume",
        "Landscape", "LandscapeGizmoActiveActor", "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "Brush")
OWN = ("STAND_", "MARK_", "WNAV_", "VEL_", "Velbert_", "SKIRT_", "RVT_")


# ---- map file --------------------------------------------------------------------------------------------------------
TEMPLATE_BODY = {}


def step_duplicate():
    """The template without its landscape becomes the new map (its landscape bakes material offset into collision, which cannot be saved without a graphics card).
    Only the copy in memory is changed: the template's own file is never saved."""
    if not unreal.EditorAssetLibrary.does_asset_exist(pc.MAP_PATH):
        stamp = os.path.getmtime(TEMPLATE_FILE)
        if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(TEMPLATE_MAP):
            raise RuntimeError("the template did not open")
        for actor in pc.all_actors():
            if isinstance(actor, unreal.LandscapeProxy):
                if isinstance(actor, unreal.Landscape):          # units only drive on ground that blocks the Landscape trace channel: step_landscape uses this profile
                    TEMPLATE_BODY["body"], TEMPLATE_BODY["phys"] = actor.get_editor_property("body_instance").copy(), actor.get_editor_property("default_phys_material")
                pc.actors_sub().destroy_actor(actor)
        if not unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), pc.MAP_PATH):
            raise RuntimeError("the new map was not saved")
        log("new map from the template, template file untouched: %s" % (os.path.getmtime(TEMPLATE_FILE) == stamp))
    pc.open_map()


def step_strip():
    """The template's test units, sky ball and height fog go."""
    pc.require_map()
    removed = []
    for actor in pc.all_actors():
        if actor.get_class().get_name() not in KEEP and not actor.get_actor_label().startswith(OWN):
            removed.append(actor.get_actor_label())
            pc.actors_sub().destroy_actor(actor)
    log("removed %s" % removed)


# ---- landscape -------------------------------------------------------------------------------------------------------
def step_landscape():
    pc.require_map()
    lay, files = pc.LAYOUT["landscape"], pc.LAYOUT["files"]
    body, phys = TEMPLATE_BODY.get("body"), TEMPLATE_BODY.get("phys") or unreal.load_asset("/Game/RTS_Survival/PhysicalMaterials/PM_Sand")
    old = [a for a in pc.all_actors() if isinstance(a, unreal.Landscape)]
    for landscape in old:
        if body is None:                                     # units only drive on ground that blocks the Landscape trace channel: the template's profile
            body = landscape.get_editor_property("body_instance")
            phys = landscape.get_editor_property("default_phys_material") or phys
    names = list(pc.LAYOUT["layers"])
    infos = [unreal.load_asset(pc.ASSETS + "/Data/" + n + "_LayerInfo") for n in names]
    if None in infos or body is None:
        raise RuntimeError("missing layer infos, or no landscape to take the collision profile from")
    material = unreal.load_asset(pc.ASSETS + "/MI_VEL_Landscape")
    corner = lay["corner"]
    landscape = unreal.RTSShortsLandscapeLibrary.create_painted_landscape(
        pc.world(), unreal.Vector(corner[0], corner[1], 0.0), unreal.Vector(lay["quad_cm"], lay["quad_cm"], 100.0),
        lay["components_x"], lay["components_y"], lay["quads_per_component"], material, files["height"], infos,
        [files["layers"][n] for n in names], pc.LANDSCAPE_LABEL + "_new")
    if landscape is None:
        raise RuntimeError("create_painted_landscape failed (see LogRTSShortsLandscape)")
    landscape.set_editor_property("body_instance", body)
    landscape.set_editor_property("default_phys_material", phys)
    for landscape_old in old:
        pc.actors_sub().destroy_actor(landscape_old)
    landscape.set_editor_property("runtime_virtual_textures", [unreal.load_asset(RVT_ROOT + "RVT_Environment"), unreal.load_asset(RVT_ROOT + "RVT_Height")])
    landscape.set_editor_property("virtual_texture_render_pass_type", unreal.RuntimeVirtualTextureMainPassType.ALWAYS)
    landscape.set_actor_label(pc.LANDSCAPE_LABEL)
    landscape.set_folder_path(pc.FOLDER + "Terrain")
    log("landscape layers %s, removed %d old, nanite %s" % ([str(n) for n in landscape.get_target_layer_names()], len(old), landscape.get_editor_property("enable_nanite")))


def _set_box(actor, cx, cy, cz, ex, ey, ez):
    actor.set_actor_rotation(pc.rot(), False)
    origin, extent = actor.get_actor_bounds(False)
    s = actor.get_actor_scale3d()
    actor.set_actor_scale3d(unreal.Vector(s.x * ex / max(extent.x, 1.0), s.y * ey / max(extent.y, 1.0), s.z * ez / max(extent.z, 1.0)))
    actor.set_actor_location(unreal.Vector(cx, cy, cz), False, False)


def _camera_only(actor):
    """The walls round the play area stop the camera (it sweeps against them at ground height), but neither units nor navigation: units are held by the end of the navmesh."""
    comp = actor.brush_component
    comp.set_editor_property("can_ever_affect_navigation", False)
    before = str(comp.get_collision_profile_name())
    done = []
    for name in dir(unreal.CollisionChannel):
        key = name.upper().replace("ECC_", "").replace("_", "")
        if key in ("VEHICLE", "PLAYEROBJ", "ENEMYOBJ", "ENEMYHULL", "GAMETRACECHANNEL6", "GAMETRACECHANNEL9", "GAMETRACECHANNEL10"):
            comp.set_collision_response_to_channel(getattr(unreal.CollisionChannel, name), unreal.CollisionResponseType.ECR_IGNORE)
            done.append(name)
    log("%s: camera only, was %s, object type %s, ignores %s" % (actor.get_actor_label(), before, comp.get_collision_object_type(), done))
    if len(done) < 4:
        raise RuntimeError("the unit channels were not found: %s" % [n for n in dir(unreal.CollisionChannel) if n.startswith("ECC")])


def step_fit_level_actors():
    pc.require_map()
    lay, b = pc.LAYOUT["landscape"], pc.LAYOUT["bounds"]
    hx, hy = b["xmax"], b["ymax"]
    hq = pc.feature("hq")["points"][0]
    z = pc.ground_z(*hq)
    blockers = []
    for actor in pc.all_actors():
        name = actor.get_class().get_name()
        if name == "BP_FogOfWar_Manager_C":
            actor.set_actor_location(unreal.Vector(0.0, 0.0, 100.0), False, False)
            actor.set_editor_property("map_extent", max(hx, hy))      # a square round the manager
        elif name == "NavMeshBoundsVolume":
            if actor.get_actor_label().startswith("NavCorridor"):
                pc.actors_sub().destroy_actor(actor)
                continue
            _set_box(actor, 0.0, 0.0, (Z_HIGH + Z_LOW) / 2.0, hx, hy, (Z_HIGH - Z_LOW) / 2.0)
            actor.set_actor_label("NavBounds")
            nav_bounds = actor
        elif name == "BlockingVolume":
            blockers.append(actor)
        elif name == "RTS_PLayerStart_C":                             # looks north, to the three lies
            actor.set_actor_location(unreal.Vector(hq[0], hq[1], z + 43.0), False, False)
            actor.set_actor_rotation(pc.rot(0.0), False)
        elif name == "PlayerStart":
            actor.set_actor_location(unreal.Vector(hq[0], hq[1], z + 100.0), False, False)
            actor.set_actor_rotation(pc.rot(0.0), False)
        elif name in ("RTS_BP_EnemyController_C", "BP_MissionManager_C"):
            actor.set_actor_location(unreal.Vector(hq[0] + 2500.0, hq[1], 1500.0), False, False)
        elif name in ("DirectionalLight", "SkyLight", "PostProcessVolume"):
            actor.set_actor_location(unreal.Vector(0.0, 0.0, 4000.0), False, False)
    thick = 600.0
    spots = [("BoundaryBottom", -(hx + thick), 0.0, thick, hy + 2.0 * thick), ("BoundaryLeft", 0.0, -(hy + thick), hx + 2.0 * thick, thick),
             ("BoundaryRight", 0.0, hy + thick, hx + 2.0 * thick, thick), ("BoundaryTop", hx + thick, 0.0, thick, hy + 2.0 * thick)]
    for actor, (label, x, y, ex, ey) in zip(sorted(blockers, key=lambda a: a.get_actor_label()), spots):
        _set_box(actor, x, y, 1500.0, ex, ey, 6000.0)
        actor.set_actor_label(label)
        actor.set_folder_path("MapBoundaries")
        _camera_only(actor)
    # the column comes in and leaves over the border: a strip of navigation past it, nowhere else
    system = unreal.NavigationSystemV1.get_navigation_system(pc.world())
    for name, (x0, x1, y0, y1) in pc.LAYOUT["corridors"].items():
        twin = pc.actors_sub().duplicate_actor(nav_bounds, pc.world())
        twin.set_actor_label("NavCorridor_" + name)
        _set_box(twin, (x0 + x1) / 2.0, (y0 + y1) / 2.0, 300.0, (x1 - x0) / 2.0, (y1 - y0) / 2.0, 1200.0)
        system.on_navigation_bounds_updated(twin)
    system.on_navigation_bounds_updated(nav_bounds)
    pc.clear_prefix("RVT_Env")
    landscape = pc.by_label()[pc.LANDSCAPE_LABEL]
    for label, texture in (("RVT_Env", "RVT_Environment"), ("RVT_Env2", "RVT_Height")):
        volume = pc.spawn(unreal.RuntimeVirtualTextureVolume, lay["corner"][0], lay["corner"][1], Z_LOW, 0.0, label,
                          pc.FOLDER + "Terrain", [lay["size_x"], lay["size_y"], Z_HIGH - Z_LOW])
        comp = volume.get_component_by_class(unreal.RuntimeVirtualTextureComponent)
        comp.set_editor_property("virtual_texture", unreal.load_asset(RVT_ROOT + texture))
        comp.set_editor_property("bounds_align_actor", landscape)
    log("fit: %d blockers, start %s" % (len(blockers), hq))


def step_camera_bounds():
    """VEL_CameraBounds: the box the mission hands to UMissionBase::RegisterCameraBoundary. It holds the camera's pawn (the point it looks at), not the view. North and south: the
    play border; the view then ends 23 m past it, on dressed ground. East and west the fog of war's square ends at the play border itself (37,500), so the box is 29 m smaller:
    every film looks at a point inside it (furthest 34,584); a move to a point outside is refused by the game, not shortened."""
    pc.require_map()
    pc.clear_prefix("VEL_CameraBounds")
    b = pc.LAYOUT["bounds"]
    actor = pc.actors_sub().spawn_actor_from_class(unreal.TriggerBox, unreal.Vector(0.0, 0.0, 1500.0))
    actor.set_actor_label("VEL_CameraBounds")
    actor.set_folder_path("MapBoundaries")
    actor.set_editor_property("tags", ["VEL_CameraBounds"])
    comp = actor.get_component_by_class(unreal.BoxComponent)
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.set_collision_profile_name("NoCollision")
    comp.set_editor_property("generate_overlap_events", False)
    comp.set_box_extent(unreal.Vector(b["xmax"], CAMERA_Y, 6000.0), False)
    origin, extent = actor.get_actor_bounds(False)
    log("camera bounds: centre %s half size %s" % (origin, extent))
    if abs(extent.x - b["xmax"]) > 1.0 or abs(extent.y - CAMERA_Y) > 1.0:
        raise RuntimeError("the camera box has the wrong size")


def step_skirt():
    """Flat ground out to 1.5 km past the landscape: no hole at the horizon."""
    pc.clear_prefix("SKIRT_Plane_")
    half, reach, z = pc.LAYOUT["landscape"]["size_x"] / 2.0, 150000.0, pc.LAYOUT["rim_z"] - 3.0
    inner = half - 300.0
    out, mid = reach - inner, (inner + reach) / 2.0
    for label, cx, cy, sx, sy in (("PX", mid, 0.0, out, 2.0 * reach), ("NX", -mid, 0.0, out, 2.0 * reach),
                                  ("PY", 0.0, mid, 2.0 * inner, out), ("NY", 0.0, -mid, 2.0 * inner, out)):
        actor = pc.spawn(unreal.StaticMeshActor, cx, cy, z, 0.0, "SKIRT_Plane_" + label, "MapSkirt", [sx / 100.0, sy / 100.0, 1.0])
        comp = actor.static_mesh_component
        comp.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
        comp.set_material(0, unreal.load_asset(pc.ASSETS + "/MI_VEL_Skirt"))
        comp.set_collision_profile_name("NoCollision")
        for key, value in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("hidden_in_scene_capture", True),
                           ("affect_distance_field_lighting", False)):
            comp.set_editor_property(key, value)


def step_sky():
    """A night dome instead of a black hole: low film cameras and the far edge end in blue-grey haze."""
    pc.clear_prefix("SKIRT_Sky")
    actor = pc.spawn(unreal.StaticMeshActor, 0.0, 0.0, -2000.0, 0.0, "SKIRT_Sky", "MapSkirt", [2900.0, 2900.0, 1500.0])
    comp = actor.static_mesh_component
    comp.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Sphere"))
    comp.set_material(0, unreal.load_asset(pc.ASSETS + "/M_VEL_NightSky"))
    comp.set_collision_profile_name("NoCollision")
    for key, value in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("hidden_in_scene_capture", True),
                       ("affect_distance_field_lighting", False), ("affect_dynamic_indirect_lighting", False)):
        comp.set_editor_property(key, value)


def step_haze():
    """Low haze: flat cards that lie in the ravines and over the wet foot of the massif, more of them past the play border where films look out."""
    pc.clear_prefix("ATM_VEL_")
    material, plane = unreal.load_asset(pc.ASSETS + "/M_VEL_LowHaze"), unreal.load_asset("/Engine/BasicShapes/Plane")
    cards = []
    for rid in ("ravine1", "ravine2"):
        line = next(r for r in pc.LAYOUT["regions"] if r["id"] == rid)["raw"]["line"]
        run, spots, target = 0.0, [], 4000.0                     # patches: 50 to 75 m of haze, then 55 to 95 m of clear bed
        for (x0, y0), (x1, y1) in zip(line, line[1:]):
            length = math.hypot(x1 - x0, y1 - y0)
            while length and target <= run + length:
                t = (target - run) / length
                spots.append((x0 + t * (x1 - x0), y0 + t * (y1 - y0), math.degrees(math.atan2(y1 - y0, x1 - x0))))
                target += (2300.0, 9800.0, 2600.0, 2100.0, 12400.0, 2500.0, 8800.0)[len(spots) % 7]
            run += length
        for k, (x, y, along) in enumerate(spots):
            cards.append(pc.transform(x, y, -500.0 + 70.0 * (k % 3), along + (17.0, -21.0, 8.0)[k % 3], scale=[34.0 + 6.0 * (k % 3), 21.0 + 3.0 * (k % 2), 1.0]))
        log("haze in %s: %d cards on %.0f m of bed" % (rid, len(spots), run / 100.0))
    for k in range(18):                                          # the moor round the play area
        a = 2.0 * math.pi * (k + 0.3) / 18.0
        x, y = 37500.0 * math.cos(a), 44500.0 * math.sin(a)
        x, y = max(-37000.0, min(37000.0, 1.35 * x)), max(-44500.0, min(44500.0, 1.35 * y))
        cards.append(pc.transform(x, y, pc.ground_z(x, y) + 420.0, 31.0 * k, scale=[125.0, 95.0, 1.0]))
    if os.path.exists(pc.GEN + "dress.json"):                    # behind the places where films look past the border
        with open(pc.GEN + "dress.json") as handle:
            for k, (x, y, z) in enumerate(json.load(handle).get("haze", [])):
                cards.append(pc.transform(x, y, z, 47.0 * k, scale=[105.0, 80.0, 1.0]))
    actor = pc.instance_actor("ATM_VEL_Haze", pc.FOLDER + "Atmosphere", plane, cards, collision=False, material=material)
    comp = actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
    for key, value in (("cast_shadow", False), ("hidden_in_scene_capture", True), ("affect_distance_field_lighting", False), ("affect_dynamic_indirect_lighting", False)):
        comp.set_editor_property(key, value)
    log("haze cards %d" % len(cards))


def step_markers():
    """Named points for the mission and the packages: labels MARK_<feature id>, plain TargetPoints on the ground."""
    pc.clear_prefix("MARK_")
    count = 0
    for f in pc.LAYOUT["features"]:
        if f["kind"] == "label" or not f["points"]:
            continue
        x, y = f["points"][0]
        pc.spawn(unreal.TargetPoint, x, y, pc.ground_z(x, y) + 50.0, 0.0, "MARK_" + f["id"], pc.FOLDER + "Points")
        count += 1
    log("markers %d" % count)


# ---- stand-ins -------------------------------------------------------------------------------------------------------
def _box(package, key, cx, cy, z0, sx, sy, sz, yaw=0.0, material="MI_VEL_StandIn"):
    """Box standing on z0, local X = sx along yaw."""
    actor = pc.spawn(unreal.StaticMeshActor, cx, cy, z0 + sz / 2.0, yaw, "STAND_%s_%s" % (package, key), pc.FOLDER + "StandIns/" + package,
                     [sx / 100.0, sy / 100.0, sz / 100.0])
    comp = actor.static_mesh_component
    comp.set_static_mesh(unreal.load_asset(CUBE))
    comp.set_material(0, unreal.load_asset(pc.ASSETS + "/" + material))
    return actor


def _centre(polygon):
    return sum(p[0] for p in polygon) / len(polygon), sum(p[1] for p in polygon) / len(polygon)


def step_stand_ins():
    """Boxes with the footprint of the layout for every package that has not arrived (vel_placement_import.py takes them away)."""
    import vel_placement_import as imp
    pc.require_map()
    pc.clear_prefix("STAND_")
    missing = lambda package: not imp.delivered(package)
    counts = {}
    owner = lambda rid: "workshop" if rid in ("hall_10", "hall_11", "hall_12", "chimney_10") else "decoy" if rid.startswith(("hall", "drum", "chimney")) else "guns" if rid in ("bunker", "tower") \
        else "village" if rid.startswith("ruin") else "heath" if rid.startswith("boulder") else None
    for r in pc.LAYOUT["regions"]:
        package = owner(r["id"])
        if r["kind"] != "rock" or package is None or not missing(package):
            continue
        raw = r["raw"]
        x, y = _centre(raw["polygon"])
        sx, sy = 100.0 * raw["len_m"], 100.0 * raw["wid_m"]
        yaw = 110.0 if r["id"] == "bunker" else raw["yaw_m"]                              # turned by `main` on 29 December
        height = {"decoy": 750.0, "workshop": 1050.0, "guns": 380.0, "village": 420.0, "heath": 260.0}[package]
        height = 100.0 * raw["h"] if raw.get("h") else height
        z = pc.ground_z(x, y)
        actor = _box(package, r["id"], x, y, z - 60.0, sx, sy, height + 60.0, yaw, {"decoy": "MI_VEL_StandInPlank", "heath": "MI_VEL_StandInRock", "guns": "MI_VEL_StandInRock"}.get(package, "MI_VEL_StandIn"))
        if r["id"].startswith(("drum", "chimney")):
            actor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cylinder"))
        counts[package] = counts.get(package, 0) + 1
    if missing("bridges"):
        import sys
        sys.path.insert(0, pc.ROOT + "Source/Tools/VelbertMap/bridges")
        import brg_plan as brg
        for i in brg.CROSSINGS:
            c = brg.crossing(i)
            s0, s1 = c["deck_from_to_m"]
            wide = 100.0 * c["clear_width_m"]
            x, y = brg.at(i, (s0 + s1) / 2.0)                                              # hb2 whole and open for all: the running game shuts it (package Bridges)
            _box("bridges", i, x, y, -60.0, 100.0 * (s1 - s0), wide, 60.0, c["yaw"], "MI_VEL_StandInPlank" if i[0] == "f" else "MI_VEL_StandInRock")
            counts["bridges"] = counts.get("bridges", 0) + 1
        for i in brg.STAIRS:                                                             # sloped boxes: soldiers walk on the ground 30 cm below the steps' line
            _, yaw, length = brg.frame(i)
            for k in range(brg.FLIGHTS):
                run = (length - (brg.FLIGHTS - 1) * brg.LANDING) / brg.FLIGHTS
                a = k * (run + brg.LANDING)
                x, y = brg.at(i, -length / 2.0 + a + run / 2.0)
                z = brg.RISE * (k + 0.5) / brg.FLIGHTS
                actor = _box("bridges", "%s_%d" % (i, k), x, y, z - 30.0, 100.0 * math.hypot(run, 1.8), 500.0, 30.0, yaw, "MI_VEL_StandInRock")
                actor.set_actor_rotation(pc.rot(yaw, math.degrees(math.atan2(1.8, run))), False)
                x, y = brg.at(i, -length / 2.0 + a + run + brg.LANDING / 2.0)
                _box("bridges", "%s_L%d" % (i, k), x, y, brg.RISE * (k + 1.0) / brg.FLIGHTS - 30.0, 100.0 * brg.LANDING + 20.0, 500.0, 28.0, yaw, "MI_VEL_StandInRock")
                counts["bridges"] += 2
    log("stand-ins %s" % counts)


# ---- navigation areas ------------------------------------------------------------------------------------------------
def _meta_area(name, blocked):
    """Blueprint child of NavAreaMeta_SwitchByAgent: Null for the blocked agents, Default for the rest."""
    path = pc.ASSETS + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_blueprint_class(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.NavAreaMeta_SwitchByAgent)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, pc.ASSETS, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(bp.generated_class())
    for i, agent in enumerate(AGENT_ORDER):
        area = unreal.NavArea_Null if agent in blocked else unreal.NavArea_Default
        cdo.set_editor_property("agent%d_area" % i, area.static_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log("nav area %s -> %s" % (name, [str(cdo.get_editor_property("agent%d_area" % i).get_name()) for i in range(4)]))
    unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    return bp.generated_class()


def nav_boxes(label, area, boxes):
    """One actor of nav-only boxes (no collision, hidden in game). boxes: (x, y, half x, half y, z0, z1[, yaw])."""
    if not boxes:
        return None
    actor = pc.spawn(unreal.Actor, 0.0, 0.0, 0.0, label=label, folder=pc.FOLDER + "Nav")
    for entry in boxes:
        x, y, ex, ey, z0, z1 = entry[:6]
        comp = pc.add_component(actor, unreal.BoxComponent)
        comp.set_box_extent(unreal.Vector(ex, ey, (z1 - z0) / 2.0), False)
        comp.set_editor_property("relative_location", unreal.Vector(x, y, (z0 + z1) / 2.0))
        if len(entry) > 6:
            comp.set_editor_property("relative_rotation", pc.rot(entry[6]))
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        for key, value in (("generate_overlap_events", False), ("hidden_in_game", True), ("can_ever_affect_navigation", True),
                           ("dynamic_obstacle", True), ("use_system_default_obstacle_area_class", False), ("area_class_override", area)):
            comp.set_editor_property(key, value)
    log("nav boxes %s: %d" % (label, len(boxes)))
    return actor


def areas():
    return (unreal.NavArea_Null.static_class(), _meta_area("BP_NavArea_VEL_InfantryOnly", ("LightTank", "MediumTank", "HeavyTank")),
            _meta_area("BP_NavArea_VEL_NoHeavy", ("MediumTank", "HeavyTank")))


def step_nav_areas():
    """Terrain closes the ravine beds and the level tops of the stump hill and both spurs. Decks, stairs and ramps belong to the package Bridges; until it is there
    footbridges and stairs are for infantry, the broken bridge stays open for all (empty navigation is not saved and could never open in play; the running game shuts it). The rock walls end the mesh by their steepness."""
    import vel_placement_import as imp
    pc.require_map()
    pc.clear_prefix("WNAV_")
    nav = pc.LAYOUT["nav"]
    null, infantry, light = areas()
    nav_boxes("WNAV_Closed", null, [tuple(b) for b in nav["null"]])
    if not imp.delivered("bridges"):
        nav_boxes("WNAV_StandInInfantry", infantry, [tuple(b) for b in nav["standin_infantry"]])
        nav_boxes("WNAV_StandInLight", light, [tuple(b) for b in nav["standin_light"]])


def step_light():
    import vel_light
    vel_light.apply()
    log("light rig version %s, differs in %s" % (vel_light.PLAN["version"], vel_light.faults()))
