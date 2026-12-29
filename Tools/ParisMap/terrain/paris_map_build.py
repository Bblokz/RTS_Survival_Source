"""In-editor build steps of Coop_Paris, round 1: map file, landscape, level actors, grey boxes, nav areas, light.

Run through run_editor.sh (requests r1_build.py etc.). Generated actors carry a prefix so every step can redo its part:
GREY_<package>_<key>  stand-ins, removed by paris_placement_import.py when that package arrives
PARIS_<what>          named points for the mission (starts, crowns, nests, garrisons, resources)
PNAV_<what>           navigation areas that belong to the terrain
"""
import importlib
import math
import sys

import unreal

import paris_common as pc
from paris_common import log

TEMPLATE_MAP = "/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap"
BERLIN_LAND = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/"
RVT_ROOT = "/Game/RTS_Survival/Meshes/RVTs/"
Z_LOW, Z_HIGH = -1400.0, 3600.0
AGENT_ORDER = ("Character", "LightTank", "MediumTank", "HeavyTank")
CUBE = "/Engine/BasicShapes/Cube"
KEEP = ("BP_FogOfWar_Manager_C", "RTS_PLayerStart_C", "PlayerStart", "NavMeshBoundsVolume", "RecastNavMesh", "WorldSettings",
        "BlockingVolume", "AbstractNavData", "WorldDataLayers", "DirectionalLight", "SkyLight", "PostProcessVolume",
        "Landscape", "LandscapeGizmoActiveActor", "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "Brush")
OWN = ("GREY_", "PARIS_", "PNAV_", "PAR_", "Paris_", "SKIRT_", "RVT_")


# ---- map file --------------------------------------------------------------------------------------------------------
def step_duplicate():
    if not unreal.EditorAssetLibrary.does_asset_exist(pc.MAP_PATH):
        if unreal.EditorAssetLibrary.duplicate_asset(TEMPLATE_MAP, pc.MAP_PATH) is None:
            raise RuntimeError("duplicate_asset failed")
        unreal.EditorAssetLibrary.save_asset(pc.MAP_PATH, False)
        log("duplicated the template")
    pc.open_map()


def step_strip():
    """The template's test units, solo mission actors, sky ball and height fog go; Coop_Berlin has none of them."""
    pc.require_map()
    removed = []
    for actor in pc.all_actors():
        if actor.get_class().get_name() not in KEEP and not actor.get_actor_label().startswith(OWN):
            removed.append(actor.get_actor_label())
            pc.actors_sub().destroy_actor(actor)
    log("removed %s" % removed)


# ---- materials -------------------------------------------------------------------------------------------------------
# Start values: the review of round 2 (the owner chose Berlin's darker ground), then adjusted by picture.
FILM = {"Film_Brightness": 0.55, "Film_Saturation": 0.85, "Film_Contrast": 1.08, "Film_SootCover": 0.22, "Film_SootAmount": 0.72, "Film_BrickCover": 0.12,
        "Film_BrickAmount": 0.35, "Film_LargeShapes": 0.45, "Film_Relief": 1.0, "Film_Cavity": 0.65, "Film_DampCover": 0.09, "Film_DampDarken": 0.55,
        "Film_PuddleRoughness": 0.3, "Film_CobbleKeep": 1.0, "Film_Debris": 0.9, "Film_CobbleBrightness": 0.40, "Film_CobbleSaturation": 0.55, "Film_CobbleContrast": 1.2}
FILM_VECTORS = {"Film_Tint": (1.03, 1.0, 0.94, 1.0), "Film_BrickColor": (0.085, 0.072, 0.058, 1.0), "Film_SootColor": (0.019, 0.018, 0.017, 1.0),
                "Film_CobbleTint": (1.06, 1.0, 0.92, 1.0)}
TRAILS = {"TankTrailStrength": 1.0, "TankTrail_RutLow": 0.12, "TankTrail_RutHigh": 0.6, "TankTrail_Roughness": 0.72, "TankTrail_NormalStrength": 0.7}


def step_materials():
    """M_RTS_Landscape_Paris (paris_ground_material.py): BerlinGlass is old asphalt, BerlinMud dried silt, BerlinAsh plaster dust."""
    land = dict(FILM, **TRAILS, BerlinGlass_TileSize=10.0, BerlinGlass_RoughnessMin=0.7, BerlinGlass_Specular=0.3, BerlinCobble_TileSize=8.0,
                BerlinMud_TileSize=8.0, BerlinMud_Wetness=0.35, BerlinMud_WetRoughness=0.55, BerlinMud_WetDarken=0.7)
    vectors = dict(FILM_VECTORS, TankTrail_Tint=(0.72, 0.64, 0.56, 1.0), BerlinScrub_Tint=(1.25, 1.02, 0.66, 1.0),
                   BerlinRubble_Tint=(1.0, 0.86, 0.72, 1.0), BerlinAsh_Tint=(0.86, 0.85, 0.82, 1.0))
    pc.make_instance("MI_RTS_Landscape_Paris", pc.ASSETS + "/M_RTS_Landscape_Paris", land, vectors, switches={"LS_TankTrails": True})
    pc.make_instance("MI_Paris_HorizonSkirt", BERLIN_LAND + "MI_Berlin_HorizonSkirt_Film",
                     dict(FILM, Film_LargeShapes=0.2, RimHalfSize=44100.0, FarBrightness=0.55, FadeLength=90000.0),
                     dict(FILM_VECTORS, Film_Tint=(1.03, 0.86, 0.68, 1.0)))     # Film_Tint x BerlinRubble_Tint: the skirt has no layers
    pc.make_instance("MI_Paris_Kerb", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.055, 0.053, 0.050, 1.0)})
    pc.make_instance("MI_Paris_GreyBox", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.115, 0.115, 0.12, 1.0)})


# ---- landscape -------------------------------------------------------------------------------------------------------
def step_landscape():
    pc.require_map()
    lay, files = pc.LAYOUT["landscape"], pc.LAYOUT["files"]
    body, phys = None, unreal.load_asset("/Game/RTS_Survival/PhysicalMaterials/PM_Sand")
    old = [a for a in pc.all_actors() if isinstance(a, unreal.Landscape)]
    for landscape in old:
        if body is None:
            # Units only drive on ground that blocks the Landscape trace channel: keep the template's profile.
            body = landscape.get_editor_property("body_instance")
            phys = landscape.get_editor_property("default_phys_material") or phys
    names = list(pc.LAYOUT["layers"])
    infos = [unreal.load_asset(BERLIN_LAND + "DATA/" + n + "_LayerInfo") for n in names]
    if None in infos or body is None:
        raise RuntimeError("missing layer infos or the template landscape")
    material = unreal.load_asset(pc.ASSETS + "/MI_RTS_Landscape_Paris")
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
    landscape.set_editor_property("runtime_virtual_textures", [unreal.load_asset(RVT_ROOT + "RVT_Environment"),
                                                               unreal.load_asset(RVT_ROOT + "RVT_Height")])
    landscape.set_editor_property("virtual_texture_render_pass_type", unreal.RuntimeVirtualTextureMainPassType.ALWAYS)
    landscape.set_actor_label(pc.LANDSCAPE_LABEL)
    landscape.set_folder_path(pc.FOLDER + "Terrain")
    log("landscape layers %s, removed %d old" % ([str(n) for n in landscape.get_target_layer_names()], len(old)))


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
    host, guest = pc.feature("hq_1")["points"][0], pc.feature("hq_2")["points"][0]
    z1, z2 = pc.ground_z(*host), pc.ground_z(*guest)
    blockers, starts = [], []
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
        elif name == "RTS_PLayerStart_C":
            actor.set_actor_location(unreal.Vector(host[0], host[1], z1 + 43.0), False, False)
            actor.set_actor_rotation(pc.rot(-90.0), False)
        elif name == "PlayerStart":
            starts.append(actor)
        elif name in ("DirectionalLight", "SkyLight", "PostProcessVolume"):
            actor.set_actor_location(unreal.Vector(0.0, 0.0, 3000.0), False, False)
    starts.sort(key=lambda a: a.get_actor_label())
    while len(starts) < 2:
        starts.append(pc.spawn(unreal.PlayerStart, 0.0, 0.0, 200.0, -90.0))
    # The co-op code finds the seats by PlayerStartTag "1" (host) and "2" (guest). Both look west, into the city.
    for actor, label, tag, at, z in ((starts[0], "PlayerStart", "1", host, z1), (starts[1], "PlayerStart_Coop2", "2", guest, z2)):
        actor.set_actor_location(unreal.Vector(at[0], at[1], z + 100.0), False, False)
        actor.set_actor_rotation(pc.rot(-90.0), False)
        actor.set_editor_property("player_start_tag", tag)
        actor.set_actor_label(label)
    thick = 600.0
    spots = [("BoundaryBottom", -(hx + thick), 0.0, thick, hy + 2.0 * thick), ("BoundaryLeft", 0.0, -(hy + thick), hx + 2.0 * thick, thick),
             ("BoundaryRight", 0.0, hy + thick, hx + 2.0 * thick, thick), ("BoundaryTop", hx + thick, 0.0, thick, hy + 2.0 * thick)]
    for actor, (label, x, y, ex, ey) in zip(sorted(blockers, key=lambda a: a.get_actor_label()), spots):
        _set_box(actor, x, y, 1500.0, ex, ey, 5000.0)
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
    log("fit: %d blockers, starts %s" % (len(blockers), [(a.get_actor_label(), str(a.get_editor_property("player_start_tag"))) for a in starts]))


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
        comp.set_material(0, unreal.load_asset(pc.ASSETS + "/MI_Paris_HorizonSkirt"))
        comp.set_collision_profile_name("NoCollision")
        for key, value in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("hidden_in_scene_capture", True),
                           ("affect_distance_field_lighting", False)):
            comp.set_editor_property(key, value)


def step_sky():
    """A dust-coloured dome instead of a black sky: low film cameras and the far edge end in haze."""
    pc.clear_prefix("SKIRT_Sky")
    material = unreal.load_asset(pc.ASSETS + "/M_Paris_SkyDust")
    if material is None:
        log("sky material missing")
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
    """Named points for the mission session: labels PARIS_<feature id>, plain TargetPoints on the ground."""
    pc.clear_prefix("PARIS_")
    count = 0
    for f in pc.LAYOUT["features"]:
        if f["raw"].get("paris") in ("label", "artery"):
            continue
        x, y = pc.LAYOUT["metro_at"] if f["id"] == "metro" else f["points"][0]
        deck = f["raw"].get("paris") in ("wreck", "bridge")
        pc.spawn(unreal.TargetPoint, x, y, 60.0 if deck else pc.ground_z(x, y) + 50.0, 0.0, "PARIS_" + f["id"], pc.FOLDER + "Points")
        count += 1
    log("markers %d" % count)


# ---- grey boxes ------------------------------------------------------------------------------------------------------
def _box(package, key, cx, cy, z0, sx, sy, sz, yaw=0.0):
    """Box standing on z0, local X = sx along yaw."""
    actor = pc.spawn(unreal.StaticMeshActor, cx, cy, z0 + sz / 2.0, yaw, "GREY_%s_%s" % (package, key), pc.FOLDER + "GreyBox/" + package,
                     [sx / 100.0, sy / 100.0, sz / 100.0])
    comp = actor.static_mesh_component
    comp.set_static_mesh(unreal.load_asset(CUBE))
    comp.set_material(0, unreal.load_asset(pc.ASSETS + "/MI_Paris_GreyBox"))
    return actor


def _slab(package, key, a, b, width, thick, body):
    """Driveable slab whose top runs from point a to point b (x, y, z)."""
    dx, dy, dz = (b[i] - a[i] for i in range(3))
    flat = math.hypot(dx, dy)
    length, yaw, pitch = math.hypot(flat, dz), math.atan2(dy, dx), math.atan2(dz, flat)
    up = (-math.sin(pitch) * math.cos(yaw), -math.sin(pitch) * math.sin(yaw), math.cos(pitch))
    mid = [(a[i] + b[i]) / 2.0 - up[i] * thick / 2.0 for i in range(3)]
    actor = _box(package, key, mid[0], mid[1], mid[2] - thick / 2.0, length, width, thick)
    actor.set_actor_rotation(pc.rot(math.degrees(yaw), math.degrees(pitch)), False)
    comp = actor.static_mesh_component
    comp.set_editor_property("body_instance", body)          # the landscape's channels: units may drive on it
    comp.set_editor_property("can_ever_affect_navigation", True)
    return actor


def _off(at, yaw, along, side=0.0):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return at[0] + along * c - side * s, at[1] + along * s + side * c


def _ring(package, key, cx, cy, lx, ly, height, gaps, thick=120.0):
    """Four walls of an open ruin; gaps = {side: opening width at the middle of that side}, sides N S E W."""
    for side, along_x, fx, fy in (("N", False, 1, 0), ("S", False, -1, 0), ("E", True, 0, 1), ("W", True, 0, -1)):
        run, gap = (lx if along_x else ly), gaps.get(side, 0.0)
        part = (run - gap) / 2.0
        for n, off in enumerate((-(gap + part) / 2.0, (gap + part) / 2.0)):
            x = cx + fx * (lx - thick) / 2.0 + (off if along_x else 0.0)
            y = cy + fy * (ly - thick) / 2.0 + (0.0 if along_x else off)
            _box(package, "%s_%s%d" % (key, side, n), x, y, pc.ground_z(x, y) - 40.0, part if along_x else thick, thick if along_x else part, height)


def _stairs():
    """{path id: (top behind the wall, foot on the bed, downhill yaw)} from the seine agent's line file."""
    folder = pc.ROOT + "Source/Tools/ParisMap/seine"
    if folder not in sys.path:
        sys.path.insert(0, folder)
    import seine_line
    importlib.reload(seine_line)
    out = {}
    for pid, st in seine_line.stairs().items():
        x, y = _off(st["top"], st["yaw"], -260.0)
        out[pid] = ((x, y, 4.0), (*st["foot"], -482.0), st["yaw"])
    return out


def step_grey(packages=None, force=False):
    """Grey stand-ins at the contract's sizes; packages already delivered are skipped."""
    import paris_placement_import as imp
    pc.require_map()
    body = pc.by_label()[pc.LANDSCAPE_LABEL].get_editor_property("body_instance")
    want = [p for p in (packages or ("tower", "arcinvalides", "landmarks", "seine", "catacombs", "streets")) if force or not imp.delivered(p)]
    for p in want:
        pc.clear_prefix("GREY_%s_" % p)
    if "tower" in want:
        for n, (x, y) in enumerate(((-5300, -2000), (-5300, -8000), (-11300, -2000), (-11300, -8000))):
            _box("tower", "leg%d" % n, x, y, -60.0, 1500, 1500, 3000)
        for key, x, y, sx, sy in (("deckN", -5550, -5000, 2000, 7500), ("deckS", -11050, -5000, 2000, 7500),
                                  ("deckE", -8300, -2250, 3500, 2000), ("deckW", -8300, -7750, 3500, 2000)):
            _box("tower", key, x, y, 2900.0, sx, sy, 550)
        a, m, b, e = pc.feature("wreck_deck")["raw"]["spine"]
        # level with the ground on both banks (quay roads cross it), a shallow hump over the bed
        at = lambda p, q, t: (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
        pts = [(*a, -8.0), (*at(a, m, 0.16), 6.0), (*m, 70.0), (*at(m, b, 0.93), 6.0), (*b, 6.0), (*e, pc.ground_z(*e) - 8.0)]
        for n in range(len(pts) - 1):
            _slab("tower", "wreck%d" % n, pts[n], pts[n + 1], 1400.0, 110.0, body)
        for n, side in enumerate((-790.0, 790.0)):             # the fallen girders beside the lane, over the bed only
            x, y = _off((600, -4400), 7.0, 0.0, side)
            _box("tower", "girder%d" % n, x, y, 20.0, 6400, 160, 420, 7.0)
    if "arcinvalides" in want:
        gz = pc.ground_z(14000, 2500)
        for key, x in (("pierN", 14000 + 825), ("pierS", 14000 - 825)):
            _box("arcinvalides", key, x, 2500, gz - 40, 1050, 1300, 1700)
        _box("arcinvalides", "attic", 14000, 2500, gz + 1500, 2700, 1300, 1300)
        _box("arcinvalides", "dome", -16200, 8000, -40, 2000, 2600, 3240)
        for key, y in (("wallW", 4500), ("wallE", 11500)):
            _box("arcinvalides", key, -12200, y, -40, 3000, 700, 840)
    if "landmarks" in want:
        _box("landmarks", "ecole", -20900, -2300, -40, 2000, 6000, 1440)
        _box("landmarks", "chaillot", 8600, -7600, -40, 1500, 4200, 1300, 18.0)
        _ring("landmarks", "orsay", -7300, 16500, 2600, 5600, 1200, {"N": 1200, "E": 1000, "W": 1000, "S": 1000})
        _ring("landmarks", "palais", 8800, 12500, 2600, 5000, 1200, {"N": 1000, "E": 1000, "W": 1000, "S": 1200})
    if "seine" in want:
        for fid, thick in (("bir_hakeim", 90.0), ("concorde", 80.0)):
            f = pc.feature(fid)
            at, yaw, w = f["points"][0], f["raw"]["bearing"], f["raw"]["width"]
            s0, s1, n0, n1 = (_off(at, yaw, d) for d in (-5300.0, -4650.0, 4650.0, 5300.0))
            _slab("seine", "decks_%s_s" % fid, (*s0, -10.0), (*s1, 10.0), w, thick, body)
            _slab("seine", "decks_%s_m" % fid, (*s1, 10.0), (*n0, 10.0), w, thick, body)
            _slab("seine", "decks_%s_n" % fid, (*n0, 10.0), (*n1, -10.0), w, thick, body)
            for n, side in enumerate((-w / 2.0 - 20.0, w / 2.0 + 20.0)):
                x, y = _off(at, yaw, 0.0, side)
                _box("seine", "decks_%s_rail%d" % (fid, n), x, y, -60.0, 7200, 40, 170, yaw)
            for n, along in enumerate((-1700.0, 0.0)):
                x, y = _off(at, yaw, along)
                _box("seine", "decks_%s_pier%d" % (fid, n), x, y, -500.0, 300, w - 100.0, 430, yaw)
        for pid, (top, foot, _) in _stairs().items():
            _slab("seine", "stairs_%s" % pid, foot, top, 500.0, 60.0, body)
    if "streets" in want:                                       # the last metro: open side north, against the south wall
        at, yaw = pc.LAYOUT["metro_at"], 3.6
        for key, along, side, sx, sy in (("back", -640, 0, 120, 1400), ("w", 0, -640, 1400, 120), ("e", 0, 640, 1400, 120)):
            x, y = _off(at, yaw, along, side)
            _box("streets", "metro_" + key, x, y, -480.0, sx, sy, 430, yaw)
        _box("streets", "metro_roof", at[0], at[1], -60.0, 1400, 1400, 60, yaw)
    if "catacombs" in want:
        for f in pc.LAYOUT["features"]:
            if f["raw"].get("paris") == "nest":
                for n in range(8):
                    x, y = _off(f["points"][0], n * 45.0, 600.0)
                    _box("catacombs", "%s_%d" % (f["id"], n), x, y, pc.LAYOUT["nest_z"][f["id"]] - 60.0, 90, 480, 150, n * 45.0)
    log("grey boxes for %s: %d actors" % (want, sum(1 for a in pc.all_actors() if a.get_actor_label().startswith("GREY_"))))


def grey_crossing(name):
    """A plain ramped deck in place of a delivered one that no unit can use: "wreck", "bir_hakeim" or "concorde"."""
    package, model, keep = {"wreck": ("tower", "PAR_TOWER_Wreck", ("GREY_tower_wreck", "GREY_tower_girder")),
                            "bir_hakeim": ("seine", "PAR_SEINE_BirHakeim", ("GREY_seine_decks_bir_hakeim",)),
                            "concorde": ("seine", "PAR_SEINE_Concorde", ("GREY_seine_decks_concorde",))}[name]
    pc.clear_prefix(model)
    before = {a.get_actor_label() for a in pc.all_actors() if a.get_actor_label().startswith("GREY_%s_" % package)}
    step_grey([package], force=True)
    for actor in pc.all_actors():
        label = actor.get_actor_label()
        if label.startswith("GREY_%s_" % package) and not label.startswith(keep) and label not in before:
            pc.actors_sub().destroy_actor(actor)
    log("grey deck for " + name)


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


def step_nav_areas():
    """Terrain's own rules: sludge is closed to all, strip and stairs are for infantry, Concorde has no heavy tanks,
    rubble heaps and catacomb shafts are closed."""
    import paris_placement_import as imp
    pc.require_map()
    pc.clear_prefix("PNAV_")
    nav = pc.LAYOUT["nav"]
    null = unreal.NavArea_Null.static_class()
    no_heavy = _meta_area("BP_NavArea_Paris_NoHeavy", ("MediumTank", "HeavyTank"))
    infantry = _meta_area("BP_NavArea_Paris_InfantryOnly", ("LightTank", "MediumTank", "HeavyTank"))
    low, top = -900.0, -170.0
    nav_boxes("PNAV_Sludge", null, [(*b, low, top) for b in nav["sludge"]])
    nav_boxes("PNAV_Strip", infantry, [(*b, low, top) for b in nav["firm"]])
    ramps = []
    for t, f, yaw in _stairs().values():                     # over the ramp only: from the wall to its foot
        x, y = _off(t, yaw, 640.0)
        ramps.append((x, y, 660.0, 330.0, -260.0, 40.0, yaw))
    nav_boxes("PNAV_Stairs", infantry, ramps)
    f = pc.feature("concorde")
    nav_boxes("PNAV_Concorde_LightOnly", no_heavy, [(*f["points"][0], 3300.0, 420.0, -60.0, 160.0, f["raw"]["bearing"])])
    nav_boxes("PNAV_Heaps", null, [(*b, -100.0, 1200.0) for b in nav["heaps"]])
    nav_boxes("PNAV_QuayEdge", null, [tuple(b) for b in nav.get("quay", [])])
    if not imp.delivered("catacombs"):
        nav_boxes("PNAV_Shafts", null, [(*f["points"][0], 640.0, 640.0, -800.0, 900.0) for f in pc.LAYOUT["features"] if f["raw"].get("paris") == "nest"])


def step_carousel():
    """After the living package: its carousel has no collision, so all classes walk round it (a circle of 3.5 m, as two crossed boxes)."""
    pc.clear_prefix("PNAV_Carousel")
    for actor in pc.all_actors():
        if actor.get_actor_label().startswith("PAR_LIVING_") and "Carousel" in actor.get_actor_label():
            at = actor.get_actor_location()
            nav_boxes("PNAV_Carousel", unreal.NavArea_Null.static_class(), [(at.x, at.y, 320.0, 320.0, at.z - 150.0, at.z + 400.0, yaw) for yaw in (0.0, 45.0)])
            log("carousel closed at %.0f, %.0f" % (at.x, at.y))
            return
    log("PROBLEM: no carousel found, no blocker made")


def step_metro_gap():
    """Closes two dead corners of the bed at the metro station, between its platform and the stair st_metro_s and behind its barricade.
    No navigation reaches them, so a soldier who lands there stays there.  The first two boxes fill the corners up to the street, the
    other two stand on them as a guard, so nobody steps onto the lid.  Street navigation ends 1.5 m before them."""
    pc.clear_prefix("PNAV_MetroGap")
    actor = nav_boxes("PNAV_MetroGap", unreal.NavArea_Null.static_class(), [(-2175.0, 13480.0, 615.0, 235.0, -500.0, -10.0),
                                                                             (-2590.0, 13085.0, 150.0, 185.0, -500.0, -10.0),
                                                                             (-2170.0, 13465.0, 605.0, 220.0, -10.0, 260.0),
                                                                             (-2590.0, 13085.0, 150.0, 185.0, -10.0, 260.0)])
    for comp in actor.get_components_by_class(unreal.BoxComponent):
        comp.set_collision_profile_name("InvisibleWall")              # weapon and sight traces ignore it by their own default
        for channel in (unreal.CollisionChannel.ECC_CAMERA, unreal.CollisionChannel.ECC_PHYSICS_BODY):
            comp.set_collision_response_to_channel(channel, unreal.CollisionResponseType.ECR_IGNORE)
        if comp.get_editor_property("relative_location").z > 0.0:
            comp.set_editor_property("can_ever_affect_navigation", False)


# ---- light -----------------------------------------------------------------------------------------------------------
SKY_LIGHT_R7 = ((0.93, 0.95, 1.0), 1.35)              # until round 7.  To put it back: SKY_LIGHT = SKY_LIGHT_R7
SKY_LIGHT = ((1.0, 0.84, 0.90), 1.46)                 # round 8: the cubemap gives upright walls 30 % less red than green, and yellow stone in shade turned green


def step_light():
    """Low cold sun through dust. No engine height fog (the owner's rule on the Berlin map)."""
    for actor in pc.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            comp = actor.light_component
            comp.set_intensity(5.4)
            comp.set_light_color(unreal.LinearColor(1.0, 0.95, 0.87, 1.0))
            comp.set_light_function_material(unreal.load_asset("/Game/RTS_Survival/Materials/Sky/M_Clouds_Default"))
            actor.set_actor_rotation(pc.rot(-120.0, -34.0), False)
        elif name == "SkyLight":
            comp = actor.light_component
            comp.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            colour, strength = SKY_LIGHT if pc.GEN.rstrip("/").rsplit("/", 1)[1] == "gen_r8" else SKY_LIGHT_R7
            comp.set_intensity(strength)
            comp.set_light_color(unreal.LinearColor(*colour, 1.0))
            comp.recapture_sky()
        elif name == "ExponentialHeightFog":
            pc.actors_sub().destroy_actor(actor)
        elif name == "PostProcessVolume":
            settings = actor.settings
            for key, value in (("color_saturation", unreal.Vector4(0.86, 0.86, 0.86, 1.0)), ("white_temp", 6700.0)):
                settings.set_editor_property("override_" + key, True)
                settings.set_editor_property(key, value)
            actor.set_editor_property("settings", settings)
    folder = pc.ROOT + "Source/Tools/ParisMap/light3"
    if folder not in sys.path:
        sys.path.insert(0, folder)
    import light_apply                                  # "Violet dusk", the owner's choice of 26 December: replaces the values above
    light_apply.apply()
    log("light set, differences to the plan: %s" % light_apply.faults())      # "fires" is normal while no fire stands on the map
