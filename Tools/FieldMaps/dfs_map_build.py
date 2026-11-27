"""In-editor build of Field_DesertFelsentor (convoy field map, Desert, owner pick C "Felsentor").

Design: MapDesigner/ConvoyMaps/Desert/MapC/MapC_Design.md and convoy_desert_C_final.layout.json. Terrain:
MapDesigner/ConvoyMaps/Desert/MapC/mapc_terrain_gen.py (Saved/FieldMaps/DesertFelsentor/terrain). Dressing list:
dfs_dress_gen.py (terrain/DFS_dress.json). Runs inside a throwaway full editor driven by dfs_editor_server.py / dfs_cmd.py:

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps")
    import dfs_map_build as db; importlib.reload(db)
    db.probe_firstmission()            # read Ger_FirstMission's light + road spline settings (json), before step_base
    db.step_base()                     # copy the template, strip it, DesertPaintable landscape, level actors, light
    db.step_dress()                    # road spline, tracks, rock instances, Blueprints, checkpoint, goat-slot blocker
    db.step_convoy()                   # definition data asset, route, director, strength slots, mission
    db.check_routes()                  # blocking nav build + the route's drive path
    _defer = db.W.rebuild_nav_and_save()

Reuses wismut_map_build (EnemyItemMaps) for the generic steps by retargeting its module globals, as ovk_/bku_map_build
do. Every placed actor has the DFS_ label prefix and sits under the outliner folder DesertFelsentor/.
"""
import importlib
import json
import math
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
import wismut_map_build as W  # noqa: E402

importlib.reload(W)

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/"
SPEC = "D:/UE5Projects/RTS_Survival/MapDesigner/ConvoyMaps/Desert/MapC/convoy_desert_C_final.layout.json"
MAP_PATH = "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_DesertFelsentor"
FIRST_MISSION = "/Game/RTS_Survival/Maps/GerMissions/Ger_FirstMission"
DATA = MAP_PATH + "/"                  # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "DFS_", "DesertFelsentor/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable/"
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/DF_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
W.LANDSCAPE_MATERIAL = LS + "MI_RTS_Landscape_DesertPaintable"       # Ger_FirstMission's landscape instance
W.LAYER_INFOS = {name: LS + "%s_LayerInfo" % name for name in
                 ("Sand", "DesertGravel", "DesertRockDark", "ScorchSandyStone", "Weedy", "ScorchConcrete")}
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -500.0, 3600.0
W.NAV_LOW, W.NAV_HIGH = -400.0, 2600.0
ENEMY = 2
W.load_layout()                         # reload(W) above emptied its LAYOUT

DRESS_FILE = SAVED + "terrain/DFS_dress.json"
PROBE_FILE = SAVED + "probe_firstmission.json"
REPORT = []

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
BX = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
RK = BX + "RusBunkers/"
TANK_BLOCKER = "/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_VolumeBlockTanks"
ROAD_SPLINE = ENV + "Splines/BP_RoadSpline"
SRC_DEFINITION = "/Game/RTS_Survival/Blueprints/Convoy/DA_Convoy_VehicleParts"
DEFINITION = DATA + "DA_Convoy_Field_DesertFelsentor"
FIRST_CONVOY_DELAY = 70.0
STOP_SECONDS = 40.0
TEST_TRUCKS = 6
ROAD_POINT_STEP = 3500.0               # owner rule: spline points even, about one mesh length apart
ROAD_LANE_OFFSET_CM = 450.0           # dual carriageway: two 10 m asphalt splines this far either side (~19 m road)
ROAD_LANE_OFFSET_OPEN_CM = 650.0      # polish r3: on the open flats a 3 m sand median (FirstMission look); 4.5 m in the canyon
ROCK_TINT_MI = DATA + "MI_DFS_DesertRock_Ridge"     # polish r3: per-map redder/darker tint for the ridge instances only


def log(text):
    REPORT.append(str(text))
    W.log("DFS " + str(text))


def L():
    if not W.LAYOUT:
        W.load_layout()
    return W.LAYOUT


def spec():
    if not hasattr(spec, "raw"):
        spec.raw = json.load(open(SPEC, encoding="utf-8"))
    return spec.raw


def feat(fid):
    L()
    return W.feature(fid)


def xy(fid):
    return feat(fid)["points"][0]


def gz(x, y):
    return W.ground_z(x, y)


def actors_sub():
    return W.actors_sub()


def polyline_s(pts):
    s = [0.0]
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        s.append(s[-1] + math.hypot(bx - ax, by - ay))
    return s


def project_s(pts, p):
    s = polyline_s(pts)
    best = (1e18, 0.0)
    for i, ((ax, ay), (bx, by)) in enumerate(zip(pts, pts[1:])):
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy or 1.0
        t = max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / l2))
        d = math.hypot(ax + t * dx - p[0], ay + t * dy - p[1])
        if d < best[0]:
            best = (d, s[i] + t * math.sqrt(l2))
    return best[1]


def point_at(pts, s_want):
    s = polyline_s(pts)
    s_want = max(0.0, min(s[-1], s_want))
    for i in range(len(pts) - 1):
        if s[i + 1] >= s_want:
            t = (s_want - s[i]) / max(1e-6, s[i + 1] - s[i])
            return (pts[i][0] + t * (pts[i + 1][0] - pts[i][0]), pts[i][1] + t * (pts[i + 1][1] - pts[i][1]))
    return tuple(pts[-1])


def sub_line(pts, s0, s1, step=200.0):
    n = max(2, int((s1 - s0) / step) + 1)
    return [point_at(pts, s0 + (s1 - s0) * k / (n - 1)) for k in range(n)]


def spawn_bp(asset, label, x, y, yaw, folder, dz=0.0, z=None, owner=None, scale=None):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(asset)
    if cls is None:
        raise RuntimeError("missing " + asset)
    zz = (gz(x, y) if z is None else z) + dz
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(x, y, zz), unreal.Rotator(0.0, 0.0, yaw))
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(FOLDER + folder)
    if scale is not None:
        actor.set_actor_scale3d(unreal.Vector(*scale))
    if owner is not None:
        for comp in actor.get_components_by_class(unreal.RTSComponent):
            comp.set_editor_property("owning_player", owner)
    return actor


def spawn_mesh(mesh, label, x, y, z, yaw, folder, collision=True, scale=None):
    mesh = unreal.load_asset(mesh) if isinstance(mesh, str) else mesh
    if mesh is None:
        raise RuntimeError("missing mesh for " + label)
    actor = actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z),
                                                unreal.Rotator(0.0, 0.0, yaw))
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    if scale is not None:
        actor.set_actor_scale3d(unreal.Vector(*scale))
    if not collision:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(FOLDER + folder)
    return actor


def instance_actor(label, folder, mesh, transforms):
    """Instanced rock-kit meshes, no collision, no nav effect (pure look: the terrain already blocks)."""
    actor = actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(
        parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
    comp = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.add_instances(transforms, False, True)
    return actor


# ======================================================================================================== probe
def probe_firstmission():
    """Read Ger_FirstMission's daylight and the main road spline's settings (the look this map copies) into a json."""
    unreal.EditorLoadingAndSavingUtils.load_map(FIRST_MISSION)
    out = {"roads": []}
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        try:
            if name == "DirectionalLight":
                c = actor.light_component
                r = actor.get_actor_rotation()
                col = c.get_editor_property("light_color")
                out["sun"] = {"intensity": c.get_editor_property("intensity"), "color": [col.r, col.g, col.b],
                              "rot": [r.roll, r.pitch, r.yaw], "temp": c.get_editor_property("temperature"),
                              "use_temp": c.get_editor_property("use_temperature")}
            elif name == "SkyLight":
                c = actor.light_component
                col = c.get_editor_property("light_color")
                cube = c.get_editor_property("cubemap")
                out["sky"] = {"intensity": c.get_editor_property("intensity"), "color": [col.r, col.g, col.b],
                              "cubemap": cube.get_path_name() if cube else None,
                              "source": str(c.get_editor_property("source_type"))}
            elif name == "ExponentialHeightFog":
                c = actor.component
                col = c.get_editor_property("fog_inscattering_luminance")
                out["fog"] = {"density": c.get_editor_property("fog_density"),
                              "falloff": c.get_editor_property("fog_height_falloff"),
                              "color": [col.r, col.g, col.b], "max_opacity": c.get_editor_property("fog_max_opacity"),
                              "start": c.get_editor_property("start_distance"), "z": actor.get_actor_location().z}
            elif name == "PostProcessVolume":
                st = actor.settings
                out.setdefault("post", []).append({k: str(st.get_editor_property(k)) for k in (
                    "override_color_saturation", "color_saturation", "override_white_temp", "white_temp",
                    "override_auto_exposure_bias", "auto_exposure_bias", "override_color_gain", "color_gain")})
            elif name == "BP_RoadSpline_C":
                entry = {"label": actor.get_actor_label()}
                for prop in ("RoadMesh", "RoadMaterial", "bUseCollision", "bAllowDecals", "ScaleY", "RoadWidth",
                             "Scale", "MeshScale"):
                    try:
                        v = actor.get_editor_property(prop)
                        entry[prop] = v.get_path_name() if hasattr(v, "get_path_name") else str(v)
                    except Exception:
                        pass
                spline = actor.get_component_by_class(unreal.SplineComponent)
                if spline:
                    entry["points"] = spline.get_number_of_spline_points()
                    entry["length"] = spline.get_spline_length()
                meshes = actor.get_components_by_class(unreal.SplineMeshComponent)
                if meshes:
                    m = meshes[0]
                    entry["mesh0"] = m.get_editor_property("static_mesh").get_path_name() if m.get_editor_property("static_mesh") else None
                    entry["n_meshes"] = len(meshes)
                    sc = m.get_start_scale()
                    entry["start_scale"] = [sc.x, sc.y]
                    entry["collision"] = str(m.get_collision_enabled())
                    entry["profile"] = str(m.get_collision_profile_name())
                    mat = m.get_material(0)
                    entry["mat0"] = mat.get_path_name() if mat else None
                out["roads"].append(entry)
        except Exception as exc:
            out.setdefault("errors", []).append("%s: %s" % (name, exc))
    json.dump(out, open(PROBE_FILE, "w"), indent=1)
    log("probe %s" % json.dumps(out)[:2500])
    return out


# ======================================================================================================== base
def step_lighting():
    """Ger_FirstMission's desert daylight (from probe_firstmission), or a warm desert sun if the probe is missing."""
    W.require_map()
    try:
        p = json.load(open(PROBE_FILE))
    except Exception:
        p = {}
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight" and "sun" in p:
            s = p["sun"]
            comp = actor.light_component
            comp.set_intensity(s["intensity"])
            k = 255.0 if max(s["color"]) > 1.5 else 1.0          # FColor bytes from the probe
            comp.set_light_color(unreal.LinearColor(s["color"][0] / k, s["color"][1] / k, s["color"][2] / k, 1.0))
            comp.set_editor_property("use_temperature", bool(s["use_temp"]))
            comp.set_editor_property("temperature", s["temp"])
            comp.set_editor_property("atmosphere_sun_light", True)
            actor.set_actor_rotation(unreal.Rotator(s["rot"][0], s["rot"][1], s["rot"][2]), False)
            report.append("sun")
        elif name == "SkyLight" and "sky" in p:
            s = p["sky"]
            comp = actor.light_component
            if s.get("cubemap"):
                comp.set_editor_property("cubemap", unreal.load_asset(s["cubemap"].split(".")[0]))
            comp.set_intensity(s["intensity"])
            k = 255.0 if max(s["color"]) > 1.5 else 1.0
            comp.set_light_color(unreal.LinearColor(s["color"][0] / k, s["color"][1] / k, s["color"][2] / k, 1.0))
            comp.recapture_sky()
            report.append("sky (FirstMission)")
        elif name == "ExponentialHeightFog" and "fog" not in p:
            actors_sub().destroy_actor(actor)        # Ger_FirstMission has no height fog
            report.append("fog removed")
        elif name == "ExponentialHeightFog" and "fog" in p:
            s = p["fog"]
            comp = actor.component
            comp.set_fog_density(s["density"])
            comp.set_fog_height_falloff(s["falloff"])
            comp.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(s["color"][0], s["color"][1], s["color"][2], 1.0))
            comp.set_fog_max_opacity(s["max_opacity"])
            comp.set_start_distance(s["start"])
            report.append("fog")
        elif name == "PostProcessVolume":
            st = actor.settings
            st.set_editor_property("override_color_saturation", True)
            st.set_editor_property("color_saturation", unreal.Vector4(1.0, 1.0, 1.0, 0.96))
            # Ger_FirstMission: histogram auto exposure with the default range (0.03..8) and bias -0.5. The template's
            # min 0.7 / max 1.0 override would hold this dim physical sun (6 lux) far below its look.
            st.set_editor_property("override_auto_exposure_min_brightness", False)
            st.set_editor_property("override_auto_exposure_max_brightness", False)
            st.set_editor_property("override_auto_exposure_bias", True)
            st.set_editor_property("auto_exposure_bias", -0.5)
            actor.set_editor_property("settings", st)
            report.append("post")
    if not [a for a in W.all_actors() if a.get_class().get_name() == "SkyAtmosphere"]:
        sky = actors_sub().spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0))
        sky.set_actor_label("SkyAtmosphere")
        report.append("sky atmosphere added")
    log("lighting %s" % report)


def step_base():
    L()
    W.step_duplicate()
    W.step_strip()
    W.step_landscape()
    W.step_fit_level_actors()
    step_lighting()
    log("base done")


# ======================================================================================================== roads
def _road_settings():
    try:
        roads = json.load(open(PROBE_FILE)).get("roads", [])
    except Exception:
        roads = []
    roads = [r for r in roads if r.get("RoadMesh") or r.get("mesh0")]
    return max(roads, key=lambda r: r.get("length", 0.0)) if roads else None


def _offset_line(pts, d):
    out = []
    for i, (x, y) in enumerate(pts):
        if callable(d):
            dd = d(x, y)
        else:
            dd = d
        ax, ay = pts[max(0, i - 1)]
        bx, by = pts[min(len(pts) - 1, i + 1)]
        n = math.hypot(bx - ax, by - ay) or 1.0
        out.append((x - (by - ay) / n * dd, y + (bx - ax) / n * dd))
    return out


ROAD_EXTEND_CM = 0.0      # final: 80 m tried, the edge dunes rise over it past the border (needs a terrain corridor) - off


def _extend_ends(pts, d):
    if d <= 0.0:
        return list(pts)
    (ax, ay), (bx, by) = pts[0], pts[1]
    n = math.hypot(bx - ax, by - ay) or 1.0
    head = (ax - (bx - ax) / n * d, ay - (by - ay) / n * d)
    (ax, ay), (bx, by) = pts[-2], pts[-1]
    n = math.hypot(bx - ax, by - ay) or 1.0
    tail = (bx + (bx - ax) / n * d, by + (by - ay) / n * d)
    return [head] + list(pts) + [tail]


def _road_spline(label, pts, fm, lift):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(ROAD_SPLINE)
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(pts[0][0], pts[0][1], gz(*pts[0])))
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(FOLDER + "Roads")
    spline = actor.get_component_by_class(unreal.SplineComponent)
    spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + lift) for x, y in pts], unreal.SplineCoordinateSpace.WORLD, True)
    try:
        spline.set_editor_property("spline_has_been_edited", True)
    except Exception:
        pass
    if fm:
        for prop in ("RoadMesh", "RoadMaterial"):
            if fm.get(prop) and fm[prop] not in ("None", ""):
                actor.set_editor_property(prop, unreal.load_asset(fm[prop].split(".")[0]))
    for prop, value in (("bAllowDecals", True), ("bUseCollision", False)):
        actor.set_editor_property(prop, value)
    tiles = actor.get_components_by_class(unreal.SplineMeshComponent)
    for comp in tiles:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
    log("%s: %d points, %d tiles" % (label, len(pts), len(tiles)))
    return actor


def step_roads():
    """Main road: BP_RoadSpline with Ger_FirstMission's asphalt road mesh (no collision: units drive on the landscape,
    which the terrain generator levelled 13 m either side), points every ~35 m (owner rule). Tracks: two-track paths."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Road_")
    main = [tuple(p) for p in W.path("main_road")["points"]]
    fm = _road_settings()
    step = ROAD_POINT_STEP
    mesh = unreal.load_asset(fm["RoadMesh"].split(".")[0]) if fm and fm.get("RoadMesh") else None
    if mesh is not None:                       # polish r3: points one mesh length apart (no stretched tiles)
        box = mesh.get_bounding_box()
        native = box.max.x - box.min.x
        step = max(1500.0, min(3600.0, native))
        log("road mesh native length %.0f cm -> point step %.0f cm" % (native, step))
    cf = next(f for f in spec()["features"] if f["id"] == "canyon")
    canyon = [tuple(p) for p in (cf.get("path") or cf.get("ends") or [])] or None

    main = _extend_ends(main, ROAD_EXTEND_CM)
    cs = [project_s(main, p) for p in canyon] if canyon else []

    def lane(x, y):
        if not cs:
            return ROAD_LANE_OFFSET_OPEN_CM
        s = project_s(main, (x, y))
        d = max(0.0, max(min(cs) - s, s - max(cs)))       # arc distance outside the canyon stretch
        t = max(0.0, min(1.0, (d - 1500.0) / 6000.0))       # eased over 60 m (3 points), no jog
        t = t * t * (3.0 - 2.0 * t)
        return ROAD_LANE_OFFSET_CM + (ROAD_LANE_OFFSET_OPEN_CM - ROAD_LANE_OFFSET_CM) * t

    for side, label in ((-1.0, "Road_Main_L"), (1.0, "Road_Main_R")):
        pts = _offset_line(W._resample(main, step), lambda x, y, sd=side: sd * lane(x, y))
        _road_spline(label, pts, fm, lift=10.0 + (0.0 if side < 0 else 1.5))
    for pid, width in (("track_pass", 520.0), ("track_lake", 480.0), ("track_goat", 380.0)):
        W._path_actor(PREFIX + "Road_" + pid, "BP_GroundPathSpline_TwoTrack", W._resample(W.path(pid)["points"], 1500.0), width)
    log("roads: removed %d" % removed)


# ======================================================================================================== dressing
def step_rocks_ism():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "RockISM_")
    groups = {}
    for e in json.load(open(DRESS_FILE))["ism"]:
        groups.setdefault(e["mesh"], []).append(unreal.Transform(
            unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]),
            unreal.Vector(e["scale"], e["scale"], e["scale"])))
    for mesh, items in sorted(groups.items()):
        m = unreal.load_asset(mesh)
        if m is None:
            log("missing rock mesh " + mesh)
            continue
        instance_actor("%sRockISM_%s" % (PREFIX, mesh.rsplit("_", 2)[-2] + "_" + mesh.rsplit("_", 1)[-1]),
                       FOLDER + "Ridge", m, items)
    log("rock instances: removed %d, %d meshes, %d instances" % (removed, len(groups), sum(len(v) for v in groups.values())))


def step_actors():
    W.require_map()
    data = json.load(open(DRESS_FILE))
    removed = W.clear_prefix(PREFIX + "Dress_")
    classes, missing, placed, hidden_decals = {}, set(), 0, 0
    for e in data["actors"]:
        bp = e["bp"]
        if bp not in classes:
            classes[bp] = unreal.EditorAssetLibrary.load_blueprint_class(bp) \
                if unreal.EditorAssetLibrary.does_asset_exist(bp) else None
        if classes[bp] is None:
            missing.add(bp)
            continue
        pitch, roll = e.get("tilt", (0.0, 0.0))
        actor = actors_sub().spawn_actor_from_class(classes[bp], unreal.Vector(e["x"], e["y"], e["z"]),
                                                    unreal.Rotator(roll, pitch, e["yaw"]))
        s = e["scale"]
        if s != [1.0, 1.0, 1.0]:
            actor.set_actor_scale3d(unreal.Vector(s[0], s[1], s[2]))
        if "owner" in e:
            for comp in actor.get_components_by_class(unreal.RTSComponent):
                comp.set_editor_property("owning_player", e["owner"])
        actor.set_actor_label(PREFIX + "Dress_" + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        if "boom_toward" in e:
            _lay_boom(actor, e)
        if "DestTanks/" in bp:
            for dc in actor.get_components_by_class(unreal.DecalComponent):
                dc.set_visibility(False)
                hidden_decals += 1
        placed += 1
    for chain in data.get("chains", []):
        placed += _lay_chain(chain)
    for e in data["meshes"]:
        actor = spawn_mesh(e["mesh"], "Dress_" + e["label"], e["x"], e["y"], e["z"], e["yaw"], e["folder"],
                           collision=e.get("collision", True))
        if e.get("centre"):
            origin, _ = actor.get_actor_bounds(False)
            loc = actor.get_actor_location()
            actor.set_actor_location(unreal.Vector(loc.x + e["x"] - origin.x, loc.y + e["y"] - origin.y, loc.z), False, False)
            log("centred %s: bounds centre now at (%.0f, %.0f), was (%.0f, %.0f)" % (
                e["label"], e["x"], e["y"], origin.x, origin.y))
    log("actors: removed %d, placed %d + %d meshes, missing %s, wreck decals hidden %d" % (
        removed, placed, len(data["meshes"]), sorted(missing), hidden_decals))


def _no_block(actor):
    for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)


def _lay_boom(actor, e):
    """Turn the boom so its arm (the far side of its bounds from the pivot) points at the median; no collision, no nav."""
    _no_block(actor)
    origin, ext = actor.get_actor_bounds(False)
    loc = actor.get_actor_location()
    arm_yaw = math.degrees(math.atan2(origin.y - loc.y, origin.x - loc.x))
    want = math.degrees(math.atan2(e["boom_toward"][1] - loc.y, e["boom_toward"][0] - loc.x))
    rot = actor.get_actor_rotation()
    actor.set_actor_rotation(unreal.Rotator(rot.roll, rot.pitch, rot.yaw + (want - arm_yaw)), False)
    origin, ext = actor.get_actor_bounds(False)
    reach = math.hypot(origin.x - loc.x, origin.y - loc.y) + max(ext.x, ext.y)
    log("boom: arm reach ~%.0f cm toward the median (pivot %.0f cm from the route line)" % (
        reach, math.hypot(e["boom_toward"][0] - loc.x, e["boom_toward"][1] - loc.y)))


def _lay_chain(chain):
    """Pieces laid end to end along a line by their measured length (continuous pipeline), one break with a bent piece."""
    line = chain["line"]
    segs = list(zip(line, line[1:]))
    total = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in segs)
    s, k, length = 0.0, 0, chain.get("length")
    broke = False
    while s < total:
        acc = 0.0
        for (ax, ay), (bx, by) in segs:
            seg = math.hypot(bx - ax, by - ay)
            if acc + seg >= s:
                t = (s - acc) / seg
                x, y, yaw = ax + t * (bx - ax), ay + t * (by - ay), math.degrees(math.atan2(by - ay, bx - ax))
                break
            acc += seg
        yaw += chain.get("yaw_offset", 0.0)
        bp = chain["bps"][k % len(chain["bps"])]
        if not broke and s >= chain.get("break_at", 2.0) * total:
            broke = True
            s += (length or 600.0) * 0.8                       # the gap
            bp = chain.get("bent", bp)
            yaw += 28.0
        actor = spawn_bp(bp, "Dress_%s_%02d" % (chain["label"], k), x, y, yaw, chain["folder"])
        if length is None:
            origin, ext = actor.get_actor_bounds(False)
            length = max(300.0, 2.0 * max(ext.x, ext.y))
            log("chain %s: piece length %.0f cm" % (chain["label"], length))
            actors_sub().destroy_actor(actor)
            continue                                              # re-place the first piece centred on its length
        s += length * 0.97
        k += 1
    return k


def step_rock_tint():
    """Per-map MI on the ridge rock instances only: the kit MI's colour parameters pulled redder and darker (r2 critique:
    toffee rocks against red ground). Cover-rock Blueprints and the kit itself stay untouched."""
    W.require_map()
    comps = []
    for actor in W.all_actors():
        if actor.get_actor_label().startswith(PREFIX + "RockISM_"):
            comps += actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
    if not comps:
        log("rock tint: no instances")
        return
    base = comps[0].get_material(0)
    log("rock tint: kit material %s (%s)" % (base.get_path_name(), base.get_class().get_name()))
    mel = unreal.MaterialEditingLibrary
    try:
        names = [str(n) for n in mel.get_vector_parameter_names(base)]
        scalars = [str(n) for n in mel.get_scalar_parameter_names(base)]
    except Exception as exc:
        log("rock tint: cannot read parameters (%s) - skipped" % exc)
        return
    log("rock tint: vector params %s; scalar params %s" % (names, scalars))
    tint = [n for n in names if any(k in n.lower() for k in ("tint", "albedo", "basecolor", "base color", "colour", "color"))]
    if not tint:
        log("rock tint: no colour parameter on the kit material - skipped")
        return
    mi = unreal.load_asset(ROCK_TINT_MI)
    if mi is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mi = tools.create_asset(ROCK_TINT_MI.rsplit("/", 1)[1], ROCK_TINT_MI.rsplit("/", 1)[0],
                                unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, base)
    for n in tint:
        v = mel.get_material_instance_vector_parameter_value(base, n) if isinstance(base, unreal.MaterialInstance) else None
        if v is None or (v.r, v.g, v.b) == (0.0, 0.0, 0.0):
            v = unreal.LinearColor(1.0, 1.0, 1.0, 1.0)
        new = unreal.LinearColor(v.r * 0.82, v.g * 0.6, v.b * 0.5, v.a)
        mel.set_material_instance_vector_parameter_value(mi, n, new)
        log("rock tint: %s (%.2f %.2f %.2f) -> (%.2f %.2f %.2f)" % (n, v.r, v.g, v.b, new.r, new.g, new.b))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    for comp in comps:
        comp.set_material(0, mi)
    log("rock tint: %d instance components use %s" % (len(comps), ROCK_TINT_MI))


def step_decals():
    """Project decals (crater / debris / crack MIs of the project), projecting straight down."""
    W.require_map()
    decals = json.load(open(DRESS_FILE)).get("decals", [])
    removed = W.clear_prefix(PREFIX + "Decal_")
    materials, missing = {}, set()
    for index, e in enumerate(decals):
        path = e["mat"]
        if path not in materials:
            materials[path] = unreal.load_asset(path)
        if materials[path] is None:
            missing.add(path)
            continue
        # pointing down (pitch -90), spun about the down axis by roll (yaw would not turn a downward decal)
        actor = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0),
                                                    unreal.Rotator(e["yaw"], -90.0, 0.0))
        comp = actor.decal
        comp.set_decal_material(materials[path])
        half = e["size"] / 2.0
        comp.set_editor_property("decal_size", unreal.Vector(160.0, half, half))
        comp.set_fade_screen_size(0.004)
        actor.set_actor_label("%sDecal_%s_%03d" % (PREFIX, e["kind"], index))
        actor.set_folder_path(FOLDER + "Decals")
    log("decals: removed %d, placed %d, missing %s" % (removed, len(decals) - len(missing), sorted(missing)))


def step_horizon():
    """Ger_FirstMission's Brushify distance mountains in a ring past the camera margin (no collision, no nav)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Horizon_")
    placed = 0
    for e in json.load(open(DRESS_FILE)).get("horizon", []):
        mesh = unreal.load_asset(e["mesh"])
        if mesh is None:
            log("missing horizon mesh " + e["mesh"])
            continue
        box = mesh.get_bounding_box()
        k = e["height_cm"] / max(1.0, box.max.z - box.min.z)
        actor = spawn_mesh(mesh, e["label"], e["x"], e["y"], -box.min.z * k - 300.0, e["yaw"], "Horizon",
                           collision=False, scale=(k, k, k))
        actor.static_mesh_component.set_editor_property("cast_shadow", False)
        placed += 1
    log("horizon: removed %d, placed %d" % (removed, placed))


def step_goat_blocker():
    """The goat slot is 7 m on the landscape: BP_NavBlocker_VolumeBlockTanks makes it infantry only (project nav filters)."""
    W.require_map()
    W.clear_prefix(PREFIX + "Nav_GoatTankBlocker")
    f = next(x for x in spec()["features"] if x["id"] == "slot_goat")
    (ax, ay), (bx, by) = f["ends"]
    cx, cy = (ax + bx) / 2.0, (ay + by) / 2.0
    yaw = math.degrees(math.atan2(by - ay, bx - ax))
    length = math.hypot(bx - ax, by - ay)
    cls = unreal.EditorAssetLibrary.load_blueprint_class(TANK_BLOCKER)
    actor = actors_sub().spawn_actor_from_class(cls, unreal.Vector(cx, cy, gz(cx, cy) + 100.0), unreal.Rotator(0.0, 0.0, yaw))
    actor.set_actor_scale3d(unreal.Vector(length / 64.0, (f["width"] + 400.0) / 64.0, 8.0))
    actor.set_actor_label(PREFIX + "Nav_GoatTankBlocker")
    actor.set_folder_path(FOLDER + "Nav")
    log("goat slot tank blocker %.0f x %.0f cm at (%.0f, %.0f) yaw %.0f" % (length, f["width"] + 400.0, cx, cy, yaw))


def step_markers():
    W.require_map()
    W.clear_prefix(PREFIX + "Marker_")
    hq = xy("hq")
    hm = actors_sub().spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(hq[0], hq[1], gz(*hq) + 100.0))
    hm.set_actor_label(PREFIX + "Marker_HQ")
    hm.set_folder_path(FOLDER + "Convoy")


def step_dress():
    for step in (step_roads, step_rocks_ism, step_rock_tint, step_actors, step_decals, step_horizon, step_goat_blocker,
                 step_markers):
        step()


# ======================================================================================================== convoy
def step_definition():
    """DA_Convoy_Field_DesertFelsentor in the map's data folder: DA_Convoy_VehicleParts unchanged (Zil ammo trucks,
    calibrated 1372 cm/s -> 686 cm/s pace), as Field_BerlinKanal minus its branch cargo."""
    if not unreal.EditorAssetLibrary.does_asset_exist(DEFINITION):
        unreal.EditorAssetLibrary.make_directory(DATA)
        if unreal.EditorAssetLibrary.duplicate_asset(SRC_DEFINITION, DEFINITION) is None:
            raise RuntimeError("duplicate_asset failed for the definition")
    da = unreal.load_asset(DEFINITION)
    trucks = list(da.get_editor_property("trucks"))
    log("definition %s: trucks %s, calibrated %s" % (
        DEFINITION, [str(t.get_editor_property("training_option")) for t in trucks],
        [t.get_editor_property("calibrated_cruise_speed_cms") for t in trucks]))
    return da


def _vec(p, lift=50.0):
    return unreal.Vector(p[0], p[1], gz(p[0], p[1]) + lift)


def _rel(origin, p, lift=50.0):
    v = _vec(p, lift)
    return unreal.Vector(v.x - origin.x, v.y - origin.y, v.z - origin.z)


def route_points():
    """Every 25 m along the main road from the entry to the exit; the canyon's two mouths and centre are forced."""
    main = [tuple(p) for p in W.path("main_road")["points"]]
    # start 15 m inside the N edge (the heavy-tank navmesh stops ~5 m short of the edge blockers; rear escorts spawn
    # on the route start); end 2 m inside the S edge
    s0, s1 = project_s(main, xy("conv_entry")) + 1300.0, project_s(main, xy("conv_exit"))
    pts = sub_line(main, s0, s1, 2500.0)
    sc = project_s(main, xy("amb_zone_canyon"))
    out = [p for p in pts if not (sc - 4000.0 < project_s(main, p) < sc + 4000.0)]
    out += [point_at(main, sc - 3500.0), point_at(main, sc), point_at(main, sc + 3500.0)]
    out.sort(key=lambda p: project_s(main, p))
    return out


def step_route():
    """AEnemyConvoyRoute: entry 15 m inside the N edge, exit 2 m inside the S edge; 40 s stop at the checkpoint
    weighbridge, three ambush zones with the Adlerhorst radio hut, hunters 75 m before the canyon (one Mosin squad per
    truck, attack-move through the canyon to the player start). No branch (concept C)."""
    W.require_map()
    da = unreal.load_asset(DEFINITION)
    removed = W.clear_prefix(PREFIX + "Convoy_Route")
    pts = route_points()
    origin = _vec(pts[0])
    route = actors_sub().spawn_actor_from_class(unreal.EnemyConvoyRoute, origin, unreal.Rotator(0.0, 0.0, 0.0))
    route.set_actor_label(PREFIX + "Convoy_Route")
    route.set_folder_path(FOLDER + "Convoy")
    route.set_editor_property("route_id", "DFS_Convoy")
    route.set_editor_property("definition", da)
    route.set_editor_property("route_points", [_rel(origin, p) for p in pts])
    route.set_editor_property("enemy_player", ENEMY)
    timing = route.get_editor_property("timing")
    timing.set_editor_property("start_on_begin_play", False)
    timing.set_editor_property("first_convoy_delay", FIRST_CONVOY_DELAY)
    timing.set_editor_property("repeat", unreal.EnemyWaveSpawnerRepeat.ONCE)
    route.set_editor_property("timing", timing)
    own = route.get_editor_property("ownership")
    own.set_editor_property("has_owning_building", False)
    route.set_editor_property("ownership", own)
    labels = W.by_label()
    stop = route.get_editor_property("stop")
    stop.set_editor_property("enabled", True)
    stop.set_editor_property("stop_seconds", STOP_SECONDS)
    route.set_editor_property("stop", stop)
    route.set_editor_property("stop_point", _rel(origin, xy("stop")))
    branch = route.get_editor_property("branch")
    branch.set_editor_property("enabled", False)
    route.set_editor_property("branch", branch)
    ambush = route.get_editor_property("ambush")
    ambush.set_editor_property("radio_post_actor", labels[PREFIX + "Dress_Radio_Funkbude"])
    route.set_editor_property("ambush", ambush)
    route.set_editor_property("ambush_zone_points",
                              [_rel(origin, xy(z)) for z in ("amb_zone_pass", "amb_zone_canyon", "amb_zone_check")])
    hunters = route.get_editor_property("hunters")
    hunters.set_editor_property("enabled", True)
    hunters.set_editor_property("squads_per_truck", [unreal.EnemyPlacementUnit(kind=unreal.EnemyPlacementUnitKind.SQUAD,
                                                                                squad_subtype=unreal.SquadSubtype.SQUAD_RUS_MOSIN)])
    hunters.set_editor_property("attack_target", labels[PREFIX + "Marker_HQ"])
    route.set_editor_property("hunters", hunters)
    route.set_editor_property("dismount_point", _rel(origin, xy("dismount")))
    hp = [tuple(p) for p in W.path("hunter_path")["points"]][1:-1]       # the last point is the HQ = attack target
    route.set_editor_property("hunter_waypoints", [_rel(origin, p) for p in hp])
    log("route: removed %d, %d route points, delay %.0f s, stop %.0f s, %d hunter waypoints" % (
        removed, len(pts), FIRST_CONVOY_DELAY, STOP_SECONDS, len(hp)))
    return route


STRENGTH = {
    # feature id: (slot id, defence Blueprint, fortification, min total strength %)
    "str_canyon_n": ("Bunker_CanyonNorth", RK + "Rus_BXP_MGBunker", "BUNKERS", 0),
    "str_horst": ("AA_Adlerhorst", RK + "Rus_BXP_Bofors", "AA_BATTERY", 0),
    "str_check": ("Garrison_Checkpoint", RK + "Rus_BXP_DomeBunkerGarrison", "NONE", 50),
    "str_mines": ("Mines_CanyonSouth", "/Game/RTS_Survival/Blueprints/Squads/FieldConstructions/Mines/Rus_AnitTank_LightMineField",
                  "MINEFIELDS", 0),
    "str_exit": ("ATGun_Exit", RK + "Rus_BXP_Bunker02_ZIS", "NONE", 25),
}


def _yaw_to(a, b):
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def step_director():
    """AEnemyItemSiteDirector at the enemy start next to the entry (convoy battle on SovietSupplyConvoy; TestContext lets
    the owner press Play on the map), five strength slots, UDestroyEnemyItemSiteMission."""
    W.require_map()
    removed = sum(W.clear_prefix(PREFIX + p) for p in ("Site_", "Strength_"))
    labels = W.by_label()
    route = labels[PREFIX + "Convoy_Route"]
    dx, dy = xy("director")
    director = actors_sub().spawn_actor_from_class(
        unreal.EnemyItemSiteDirector, unreal.Vector(dx, dy, gz(dx, dy) + 50.0),
        unreal.Rotator(0.0, 0.0, _yaw_to((dx, dy), xy("amb_zone_canyon"))))
    director.set_actor_label(PREFIX + "Site_Director")
    director.set_folder_path(FOLDER + "Convoy")
    director.set_editor_property("base_radius", 3000.0)
    army = director.get_editor_property("army_settings")
    army.set_editor_property("convoy_route", route)
    director.set_editor_property("army_settings", army)
    ctx = director.get_editor_property("test_context")
    ctx.set_editor_property("is_division_operation", True)
    enemy_army = ctx.get_editor_property("army")
    enemy_army.set_editor_property("division_type", unreal.WorldFieldDivisions.SOVIET_SUPPLY_CONVOY)
    enemy_army.set_editor_property("convoy_truck_count", TEST_TRUCKS)
    ctx.set_editor_property("army", enemy_army)
    director.set_editor_property("test_context", ctx)
    placed = []
    for fid, (slot_id, asset, fort, minimum) in STRENGTH.items():
        x, y = xy(fid)
        slot = actors_sub().spawn_actor_from_class(unreal.EnemyItemStrengthSlot, unreal.Vector(x, y, gz(x, y) + 10.0),
                                                   unreal.Rotator(0.0, 0.0, _yaw_to((x, y), xy("hq"))))
        slot.set_actor_label(PREFIX + "Strength_" + slot_id)
        slot.set_folder_path(FOLDER + "StrengthSlots")
        slot.set_editor_property("slot_id", slot_id)
        cls = unreal.EditorAssetLibrary.load_blueprint_class(asset)
        if cls is None:
            raise RuntimeError("missing " + asset)
        slot.set_editor_property("defence_class", cls)
        cond = slot.get_editor_property("condition")
        cond.set_editor_property("required_fortification", W._enum(unreal.WorldFortificationStrength, fort))
        cond.set_editor_property("minimum_total_strength_percentage", minimum)
        slot.set_editor_property("condition", cond)
        placed.append(slot_id)
    W.step_mission()
    log("director: removed %d, slots %s" % (removed, placed))
    return director


def step_convoy():
    step_definition()
    step_route()
    step_director()


# ======================================================================================================== checks
def check_routes():
    """Blocking nav build, then UConvoyRouteLibrary's drive path for the main route (must pass the canyon)."""
    W.require_map()
    unreal.SystemLibrary.execute_console_command(W.world(), "RebuildNavigation")
    route = W.by_label()[PREFIX + "Convoy_Route"]
    origin = route.get_actor_location()
    pts = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in route.get_editor_property("route_points")]
    built, reached = unreal.ConvoyRouteLibrary.build_navigable_route(route, pts, 800.0, "DFS_main")
    bpts = built.get_editor_property("points")
    length = unreal.ConvoyRouteLibrary.get_route_length(built) if len(bpts) > 1 else 0.0
    straight = sum(math.hypot(b.x - a.x, b.y - a.y) for a, b in zip(pts, pts[1:]))
    cx, cy = xy("amb_zone_canyon")
    in_canyon = sum(1 for p in bpts if math.hypot(p.x - cx, p.y - cy) < 3500.0)
    problems = []
    if not reached or len(bpts) < 2:
        problems.append("main does not reach its end")
    elif length > straight * 1.2 + 3000.0:
        problems.append("main detours: %.0f m for %.0f m" % (length / 100.0, straight / 100.0))
    if in_canyon == 0:
        problems.append("drive path never passes the canyon")
    log("drive path main: reached=%s points=%d length=%.0f m (control %.0f m), points in the canyon %d; problems %s"
        % (reached, len(bpts), length / 100.0, straight / 100.0, in_canyon, problems or "none"))
    return problems
