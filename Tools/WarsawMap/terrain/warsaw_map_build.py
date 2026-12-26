"""In-editor build steps of Ger_Warschau: map file, landscape, level actors, stand-ins, navigation areas, light.

Run through run_editor.sh (requests r1_build.py, r2_build.py). Generated actors carry a prefix so every step can redo its part:
STAND_<package>_<key>  stand-ins, removed by warsaw_placement_import.py when that package arrives
MARK_<feature id>      named points of the layout for the mission (start, resources, crossings, ambushes, pockets, gates)
WNAV_<what>            navigation areas that belong to the terrain
"""
import math
import os

import unreal

import warsaw_common as pc
from warsaw_common import log

TEMPLATE_FILE = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap.umap"
TEMPLATE_MAP = "/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap"
BERLIN_LAND = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/"
RVT_ROOT = "/Game/RTS_Survival/Meshes/RVTs/"
Z_LOW, Z_HIGH = -900.0, 4300.0
AGENT_ORDER = ("Character", "LightTank", "MediumTank", "HeavyTank")
CUBE = "/Engine/BasicShapes/Cube"
KEEP = ("RTS_BP_EnemyController_C", "BP_FogOfWar_Manager_C", "RTS_PLayerStart_C", "PlayerStart", "NavMeshBoundsVolume", "RecastNavMesh",
        "BP_MissionManager_C", "WorldSettings", "BlockingVolume", "AbstractNavData", "WorldDataLayers", "DirectionalLight", "SkyLight", "PostProcessVolume",
        "Landscape", "LandscapeGizmoActiveActor", "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "Brush")
OWN = ("STAND_", "MARK_", "WNAV_", "WAR_", "Warsaw_", "SKIRT_", "RVT_")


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


# ---- materials -------------------------------------------------------------------------------------------------------
# round 3: large blotches halved, no random damp patches (they were 29 % of the ground), soot only where the paint puts it: at walls and burnt lots
FILM = {"Film_Brightness": 0.42, "Film_Saturation": 1.0, "Film_Contrast": 1.12, "Film_SootCover": 0.08, "Film_SootAmount": 0.45, "Film_BrickCover": 0.16,
        "Film_BrickAmount": 0.40, "Film_LargeShapes": 0.15, "Film_Relief": 1.0, "Film_Cavity": 0.65, "Film_DampCover": 0.0, "Film_DampDarken": 0.55,
        "Film_PuddleRoughness": 0.45, "Film_CobbleKeep": 1.0, "Film_Debris": 0.9, "Film_CobbleBrightness": 0.32, "Film_CobbleSaturation": 0.5, "Film_CobbleContrast": 1.2}
FILM_VECTORS = {"Film_Tint": (1.07, 1.0, 0.88, 1.0), "Film_BrickColor": (0.105, 0.062, 0.045, 1.0), "Film_SootColor": (0.018, 0.018, 0.019, 1.0),
                "Film_CobbleTint": (1.09, 0.99, 0.84, 1.0)}
TRAILS = {"TankTrailStrength": 1.0, "TankTrail_RutLow": 0.12, "TankTrail_RutHigh": 0.6, "TankTrail_Roughness": 0.78, "TankTrail_NormalStrength": 0.7}


def step_materials():
    """M_WAR_Landscape (warsaw_ground_material.py): BerlinGlass is old asphalt, BerlinMud the cracked river bed, BerlinAsh river sand."""
    land = dict(FILM, **TRAILS, BerlinGlass_TileSize=10.0, BerlinGlass_RoughnessMin=0.75, BerlinGlass_Specular=0.25, BerlinCobble_TileSize=8.0,
                BerlinMud_TileSize=8.0, BerlinMud_Wetness=0.0, BerlinMud_WetRoughness=0.7, BerlinMud_WetDarken=0.8, BerlinAsh_TileSize=9.0)
    vectors = dict(FILM_VECTORS, TankTrail_Tint=(0.72, 0.66, 0.58, 1.0), BerlinScrub_Tint=(1.30, 1.10, 0.72, 1.0),
                   BerlinRubble_Tint=(0.98, 0.88, 0.78, 1.0), BerlinAsh_Tint=(0.92, 0.76, 0.57, 1.0))
    pc.make_instance("MI_WAR_Landscape", pc.ASSETS + "/M_WAR_Landscape_B", land, vectors, switches={"LS_TankTrails": True})
    pc.make_instance("MI_WAR_HorizonSkirt", BERLIN_LAND + "MI_Berlin_HorizonSkirt_Film",
                     dict(FILM, Film_LargeShapes=0.2, RimHalfSize=50400.0, FarBrightness=0.60, FadeLength=90000.0),
                     dict(FILM_VECTORS, Film_Tint=(0.98, 0.88, 0.76, 1.0)))
    pc.make_instance("MI_WAR_StandIn", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.10, 0.060, 0.045, 1.0)})      # dull brick
    pc.make_instance("MI_WAR_StandInPlank", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.085, 0.075, 0.062, 1.0)})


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
    infos = [unreal.load_asset(BERLIN_LAND + "DATA/" + n + "_LayerInfo") for n in names]
    if None in infos or body is None:
        raise RuntimeError("missing layer infos, or no landscape to take the collision profile from")
    material = unreal.load_asset(pc.ASSETS + "/MI_WAR_Landscape")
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
            _set_box(actor, 0.0, 0.0, (Z_HIGH + Z_LOW) / 2.0, hx + 200.0, hy + 200.0, (Z_HIGH - Z_LOW) / 2.0)
            unreal.NavigationSystemV1.get_navigation_system(pc.world()).on_navigation_bounds_updated(actor)
        elif name == "BlockingVolume":
            blockers.append(actor)
        elif name == "RTS_PLayerStart_C":                             # looks west, over the river to the city
            actor.set_actor_location(unreal.Vector(hq[0], hq[1], z + 43.0), False, False)
            actor.set_actor_rotation(pc.rot(-90.0), False)
        elif name == "PlayerStart":
            actor.set_actor_location(unreal.Vector(hq[0], hq[1], z + 100.0), False, False)
            actor.set_actor_rotation(pc.rot(-90.0), False)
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
    pc.clear_prefix("RVT_Env")
    landscape = pc.by_label()[pc.LANDSCAPE_LABEL]
    for label, texture in (("RVT_Env", "RVT_Environment"), ("RVT_Env2", "RVT_Height")):
        volume = pc.spawn(unreal.RuntimeVirtualTextureVolume, lay["corner"][0], lay["corner"][1], Z_LOW, 0.0, label,
                          pc.FOLDER + "Terrain", [lay["size_x"], lay["size_y"], Z_HIGH - Z_LOW])
        comp = volume.get_component_by_class(unreal.RuntimeVirtualTextureComponent)
        comp.set_editor_property("virtual_texture", unreal.load_asset(RVT_ROOT + texture))
        comp.set_editor_property("bounds_align_actor", landscape)
    log("fit: %d blockers, start %s" % (len(blockers), hq))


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
        comp.set_material(0, unreal.load_asset(pc.ASSETS + "/MI_WAR_HorizonSkirt"))
        comp.set_collision_profile_name("NoCollision")
        for key, value in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("hidden_in_scene_capture", True),
                           ("affect_distance_field_lighting", False)):
            comp.set_editor_property(key, value)


def step_sky():
    """A dust-coloured dome instead of a black sky: low film cameras and the far edge end in haze."""
    pc.clear_prefix("SKIRT_Sky")
    material = unreal.load_asset(pc.ASSETS + "/M_WAR_SkyDust")
    if material is None:
        log("PROBLEM: sky material missing")
        return
    actor = pc.spawn(unreal.StaticMeshActor, 0.0, 0.0, -2000.0, 0.0, "SKIRT_Sky", "MapSkirt", [2900.0, 2900.0, 1500.0])
    comp = actor.static_mesh_component
    comp.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Sphere"))
    comp.set_material(0, material)
    comp.set_collision_profile_name("NoCollision")
    for key, value in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("hidden_in_scene_capture", True),
                       ("affect_distance_field_lighting", False), ("affect_dynamic_indirect_lighting", False)):
        comp.set_editor_property(key, value)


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
def _box(package, key, cx, cy, z0, sx, sy, sz, yaw=0.0, material="MI_WAR_StandIn"):
    """Box standing on z0, local X = sx along yaw."""
    actor = pc.spawn(unreal.StaticMeshActor, cx, cy, z0 + sz / 2.0, yaw, "STAND_%s_%s" % (package, key), pc.FOLDER + "StandIns/" + package,
                     [sx / 100.0, sy / 100.0, sz / 100.0])
    comp = actor.static_mesh_component
    comp.set_static_mesh(unreal.load_asset(CUBE))
    comp.set_material(0, unreal.load_asset(pc.ASSETS + "/" + material))
    return actor


def _wall(package, key, pts, thick, height, gaps, piece=1200.0):
    """Boxes along a line; gaps = [(x, y, half width)] stay open. Returns the number of boxes."""
    n = 0
    for a, b in zip(pts[:-1], pts[1:]):
        length = math.hypot(b[0] - a[0], b[1] - a[1])
        if length < 1.0:
            continue
        u, yaw = ((b[0] - a[0]) / length, (b[1] - a[1]) / length), math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        spans, start = [(-thick * 0.35, length + thick * 0.35)], None
        for gx, gy, half in gaps:
            s, off = (gx - a[0]) * u[0] + (gy - a[1]) * u[1], abs(-(gx - a[0]) * u[1] + (gy - a[1]) * u[0])
            if off > 700.0:
                continue
            cut = []
            for s0, s1 in spans:
                cut += [q for q in ((s0, min(s1, s - half)), (max(s0, s + half), s1)) if q[1] - q[0] > 40.0]
            spans = cut
        for s0, s1 in spans:
            parts = max(1, int(math.ceil((s1 - s0) / piece)))
            step = (s1 - s0) / parts
            for i in range(parts):
                m = s0 + step * (i + 0.5)
                x, y = a[0] + u[0] * m, a[1] + u[1] * m
                _box(package, "%s%d" % (key, n), x, y, pc.ground_z(x, y) - 120.0, step + 4.0, thick, height + 120.0, yaw)
                n += 1
    return n


def step_stand_ins():
    """What the layout needs before the packages come: the Citadel's walls with both gates shut, the vault, the seed of each pocket's walls.
    Ruins and halls are stand-ins of the dressing (warsaw_dress_place.py)."""
    import warsaw_placement_import as imp
    pc.require_map()
    want = [p for p in ("citadel", "vault") if not imp.delivered(p)]
    for p in ("citadel", "vault"):
        pc.clear_prefix("STAND_%s_" % p)
    if "citadel" in want:
        gates = [(*pc.feature(g)["points"][0], pc.feature(g)["raw"]["width"] / 2.0) for g in ("west_gate", "south_postern")]
        n = _wall("citadel", "Wall", pc.path("fort_wall")["points"], 500.0, 650.0, gates)
        for g, (x, y, half) in zip(("west_gate", "south_postern"), gates):
            yaw = pc.feature(g)["raw"]["bearing"]
            _box("citadel", "Gate_" + g, x, y, pc.ground_z(x, y) - 60.0, 240.0, 2.0 * half + 60.0, 560.0, yaw, "MI_WAR_StandInPlank")
        inner = pc.feature("inner_gate")
        n += _wall("citadel", "Inner", pc.path("inner_wall")["points"], 400.0, 520.0, [(*inner["points"][0], inner["raw"]["width"] / 2.0)])
        log("citadel stand-in: %d wall pieces" % n)
    if "vault" in want:
        for rid, height in (("silo_block", 1400.0),):
            r = next(q for q in pc.LAYOUT["regions"] if q["id"] == rid)["raw"]["rect"]
            _box("vault", rid, *r["at"], pc.ground_z(*r["at"]) - 60.0, *r["size"], height, r.get("yaw", 0.0))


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
    return (unreal.NavArea_Null.static_class(), _meta_area("BP_NavArea_WAR_InfantryOnly", ("LightTank", "MediumTank", "HeavyTank")),
            _meta_area("BP_NavArea_WAR_NoHeavy", ("MediumTank", "HeavyTank")))


def step_nav_areas():
    """Sludge and the quay's brink are closed to all, fallen quay pieces are for infantry, raft chain and pontoon wreck have no medium and heavy tanks.
    The slope is closed by the Escarpment package (WAR_ESC_NavLine); until it is there by WNAV_Slope*."""
    import warsaw_placement_import as imp
    pc.require_map()
    pc.clear_prefix("WNAV_")
    nav = pc.LAYOUT["nav"]
    null, infantry, light = areas()
    nav_boxes("WNAV_River", null, [tuple(b) for b in nav["null"]])
    nav_boxes("WNAV_QuayBreaches", infantry, [tuple(b) for b in nav["infantry"]])
    nav_boxes("WNAV_SmallCrossings", light, [tuple(b) for b in nav["light"]])
    if not imp.delivered("escarpment"):
        nav_boxes("WNAV_Slope", null, [tuple(b) for b in nav["slope_null"]])
        nav_boxes("WNAV_SlopeSteps", infantry, [tuple(b) for b in nav["slope_infantry"]])
    # closed lots, and lanes that are too narrow for a class; a delivered package brings the navigation of its own buildings
    nav_boxes("WNAV_Blocks", null, [tuple(b[:7]) for b in nav.get("blocks", []) if not (b[7] and imp.delivered(b[7]))])
    nav_boxes("WNAV_LanesInfantry", infantry, [tuple(b) for b in nav.get("blocks_infantry", [])])
    nav_boxes("WNAV_LanesLight", light, [tuple(b) for b in nav.get("blocks_light", [])])
    nav_boxes("WNAV_LanesNoHeavy", _meta_area("BP_NavArea_WAR_NoHeavyTank", ("HeavyTank",)), [tuple(b) for b in nav.get("blocks_noheavy", [])])


# ---- light -----------------------------------------------------------------------------------------------------------
def step_light():
    """A pale sun in the south-west behind high dust, cold sky fill: dusty and sober, unlike Berlin's smoke and Paris's evening. No engine height fog."""
    for actor in pc.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            comp = actor.light_component
            comp.set_intensity(5.0)
            comp.set_light_color(unreal.LinearColor(1.0, 0.955, 0.875, 1.0))
            comp.set_light_function_material(unreal.load_asset("/Game/RTS_Survival/Materials/Sky/M_Clouds_Default"))
            actor.set_actor_rotation(pc.rot(38.0, -40.0), False)
        elif name == "SkyLight":
            comp = actor.light_component
            comp.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            comp.set_intensity(2.0)                                      # the cubemap itself is strongly cyan: this tint brings the shade to a grey blue
            comp.set_light_color(unreal.LinearColor(1.0, 0.80, 0.78, 1.0))
            comp.recapture_sky()
        elif name == "ExponentialHeightFog":
            pc.actors_sub().destroy_actor(actor)
        elif name == "PostProcessVolume":
            settings = actor.settings
            for key, value in (("color_saturation", unreal.Vector4(0.94, 0.94, 0.94, 1.0)), ("white_temp", 6500.0)):
                settings.set_editor_property("override_" + key, True)
                settings.set_editor_property(key, value)
            actor.set_editor_property("settings", settings)
    log("light set")
