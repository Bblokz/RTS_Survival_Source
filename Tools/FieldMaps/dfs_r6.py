"""Field_DesertFelsentor rounds 6+ in the editor (owner goal 2026-12-08: ruined sand villages from the sanded German
houses, a scorched destroyed city in a corner, more POIs, cacti, hill areas; four improvement rounds).

Runs in a -nullrhi throwaway editor (dfs_editor_nullrhi.sh + dfs_editor_server.py, client dfs_cmd.py), never the
owner's editor. Under -nullrhi EditorActorSubsystem.spawn_actor_from_class crashes (viewport placement), so every actor
is spawned with MissionMapTestLibrary.map_test_spawn_actor (World->SpawnActor) and then set to its exact transform.

Offline data first: dfs_r6_terrain.py (terrain raws) and dfs_r6_dress.py (r6/DFS_r6.json). Then here:

    import dfs_r6 as r6
    r6.nav_baseline()     # once, before the first round: routes + per-agent paths -> r6/nav_pre.txt
    r6.apply("r1")        # clear own + sites, reimport terrain, reseat old actors by the height delta, place, decals
    r6.qa("r1")           # vertex-footprint float check of every DFS_R6_ actor -> r6/qa_r1.json
    r6.nav("r1")          # routes + per-agent paths -> r6/nav_r1.txt (compare with nav_pre)
    _defer = r6.save_after_nav()
"""
import array
import importlib
import json
import math
import os
import shutil

import unreal

import dfs_map_build as db

SAVED = db.SAVED
R6 = SAVED + "r6/"
PRE = SAVED + "pre_r6/"
PFX = "DFS_R6_"
FOLDER = db.FOLDER
REPORT = []
SKIP_LABELS = ("DFS_Landscape", "DFS_Convoy", "DFS_Site_Director", "DFS_Marker", "DFS_Strength", "DFS_Road",
               "DFS_Nav", "DFS_Horizon", "DFS_RockISM", "Boundary", "BP_MissionManager", "BP_FogOfWar", "RTS_",
               "RVT_", "PlayerStart", "PostProcess", "SkyLight", "Sun", "RecastNavMesh", "SkyAtmosphere")
SKIP_CLASSES = ("Landscape", "LandscapeStreamingProxy", "WorldSettings", "RecastNavMesh", "NavMeshBoundsVolume",
                "PostProcessVolume", "SkyLight", "DirectionalLight", "RuntimeVirtualTextureVolume", "PlayerStart",
                "AbstractNavData", "Brush", "LevelBounds", "WorldDataLayers", "SkyAtmosphere")


def log(t):
    REPORT.append(str(t))
    db.log("r6 " + str(t))


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def all_actors():
    return unreal.EditorLevelLibrary.get_all_level_actors()


def skip(a):
    lab = a.get_actor_label()
    if lab.startswith(SKIP_LABELS):
        return True
    cls = a.get_class().get_name()
    return cls in SKIP_CLASSES or cls.endswith("Volume")


class Raster:
    def __init__(self, path=None):
        path = path or db.L()["files"]["height"]
        with open(path, "rb") as h:
            self.a = array.array("H", h.read())
        self.v = 883

    def z(self, x, y):
        fx = min(max((x + 44100.0) / 100.0, 0.0), self.v - 1.001)
        fy = min(max((y + 44100.0) / 100.0, 0.0), self.v - 1.001)
        i, j = int(fx), int(fy)
        tx, ty = fx - i, fy - j
        h = lambda ii, jj: (self.a[jj * self.v + ii] - 32768.0) * 100.0 / 128.0
        return (h(i, j) * (1 - tx) * (1 - ty) + h(i + 1, j) * tx * (1 - ty) + h(i, j + 1) * (1 - tx) * ty +
                h(i + 1, j + 1) * tx * ty)


def _itf(c, i):
    t = c.get_instance_transform(i, True)
    return t[1] if isinstance(t, tuple) else t


_VERTS = {}


def mesh_verts(mesh):
    key = mesh.get_path_name()
    if key not in _VERTS:
        out = []
        try:
            for s in range(mesh.get_num_sections(0)):
                r = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)
                out += [(v.x, v.y, v.z) for v in r[0]]
        except Exception:
            out = []
        _VERTS[key] = out
    return _VERTS[key]


def _vis_mesh_comps(a):
    out = []
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if c.static_mesh is None or not c.is_visible():
            continue
        if isinstance(c, (unreal.InstancedStaticMeshComponent, unreal.SplineMeshComponent)):
            continue
        out.append(c)
    return out


def band_gaps(a, ground):
    """support points: per visible mesh component the vertices in its local bottom band (lowest 20 % of its height,
    at least 15 cm), in world space, minus the ground under each. Components whose band sits > 60 cm above the
    actor's lowest band (a car body over its wheels) are left out. Low-poly walls have only corner vertices, so a
    per-cell footprint would read their top corners as gaps; overhangs (cactus arms, pole cross-arms, branches) are
    never in the band. Returns sorted gaps."""
    per = []
    for c in _vis_mesh_comps(a):
        vs = mesh_verts(c.static_mesh)
        if not vs:
            continue
        zs = [v[2] for v in vs]
        z0, z1 = min(zs), max(zs)
        cut = z0 + min(45.0, max(15.0, 0.2 * (z1 - z0)))
        band = [v for v in vs if v[2] <= cut]
        band = band[::max(1, len(band) // 4000)]
        tf = c.get_world_transform()
        pts = [tf.transform_location(unreal.Vector(*v)) for v in band]
        if pts:
            per.append((min(p.z for p in pts), pts))
    if not per:
        return []
    low = min(m for m, _ in per)
    cells = {}
    for m, pts in per:
        if m > low + 60.0:
            continue
        for p in pts:
            k = (int(math.floor(p.x / 50.0)), int(math.floor(p.y / 50.0)))
            if k not in cells or p.z < cells[k][2]:
                cells[k] = (p.x, p.y, p.z)
    gaps = sorted(z - ground.z(x, y) for x, y, z in cells.values())
    return gaps


# ================================================================================================= spawning
_CLS = {}
_MATS = {}


def _class(e):
    p = e["path"]
    if p not in _CLS:
        if e["type"] in ("bp", "spline"):
            _CLS[p] = unreal.EditorAssetLibrary.load_blueprint_class(p) if unreal.EditorAssetLibrary.does_asset_exist(p) else None
        else:
            _CLS[p] = unreal.load_asset(p)
    return _CLS[p]


def spawn(cls, loc, rot):
    a = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, loc, rot)
    if a is not None:
        a.set_actor_location_and_rotation(loc, rot, False, True)
    return a


def surface_z(x, y, ground):
    """top of the landscape or of a sanded house's "Sand" skirt at x, y (plants, walls and other props are traced
    through)."""
    zg = ground.z(x, y)
    top = zg + 1500.0
    for _ in range(8):
        hit = unreal.SystemLibrary.line_trace_single_for_objects(
            world(), unreal.Vector(x, y, top), unreal.Vector(x, y, zg - 300.0),
            [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1], False, [], unreal.DrawDebugTrace.NONE, True)
        if not hit:
            return zg
        t = hit.to_tuple()
        z, actor, comp = t[4].z, t[9], t[10]
        if isinstance(actor, unreal.LandscapeProxy) or (comp is not None and comp.get_name() == "Sand"):
            return max(z, zg)
        top = z - 2.0
        if top < zg:
            return zg
    return zg


def set_spline_points(spline, pts):
    spline.clear_spline_points(False)
    for p in pts:
        spline.add_spline_point(p, unreal.SplineCoordinateSpace.LOCAL, False)
    for i in range(len(pts)):
        spline.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)
    spline.set_closed_loop(False, False)
    spline.update_spline()
    spline.set_editor_property("spline_has_been_edited", True)


def place_spline(e, ground, cls):
    """a crushable spline fence (BP_DestSpline_FarmFence) through e["pts"]: every point on the landscape or a sand
    skirt + dz; pieces with an end more than 110 cm up a sand skirt are left out (buried in the drift). One actor per
    remaining run of >= 2 pieces."""
    zs = []
    for x, y in e["pts"]:
        zl = ground.z(x, y)
        zs.append((surface_z(x, y, ground), zl))
    runs, cur = [], []
    for k in range(len(e["pts"]) - 1):
        if zs[k][0] - zs[k][1] > 110.0 or zs[k + 1][0] - zs[k + 1][1] > 110.0:
            if len(cur) >= 3:
                runs.append(cur)
            cur = []
            continue
        if not cur:
            cur = [k]
        cur.append(k + 1)
    if len(cur) >= 3:
        runs.append(cur)
    made = []
    for n, run in enumerate(runs):
        pts = [(e["pts"][k][0], e["pts"][k][1], zs[k][0] + e.get("dz", 0.0)) for k in run]
        origin = unreal.Vector(*pts[0])
        a = spawn(cls, origin, unreal.Rotator(0.0, 0.0, 0.0))
        if a is None:
            continue
        set_spline_points(a.get_editor_property("spline"),
                          [unreal.Vector(x - origin.x, y - origin.y, z - origin.z) for x, y, z in pts])
        a.set_editor_property("piece_health", a.get_editor_property("piece_health"))   # reruns construction
        a.set_actor_label(PFX + e["label"][3:] + ("" if n == 0 else "_%s" % "bcdefg"[n - 1]))
        a.set_folder_path(FOLDER + e["folder"])
        made.append(a)
    buried = len(e["pts"]) - 1 - sum(len(r) - 1 for r in runs)
    return (made[0] if made else None), ("fence runs %d buried %d" % (len(runs), buried) if made else "fence all buried")


def place_entry(e, ground):
    obj = _class(e)
    if obj is None:
        return None, "missing " + e["path"]
    if e["type"] == "spline":
        return place_spline(e, ground, obj)
    z = ground.z(e["x"], e["y"]) + e.get("dz", 0.0)
    rot = unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"])
    loc = unreal.Vector(e["x"], e["y"], z)
    if e["type"] == "bp":
        a = spawn(obj, loc, rot)
    else:
        a = spawn(unreal.StaticMeshActor, loc, rot)
        if a is not None:
            comp = a.static_mesh_component
            comp.set_static_mesh(obj)
            comp.set_mobility(unreal.ComponentMobility.STATIC)
            if e.get("material"):
                mat = _MATS.get(e["material"]) or unreal.load_asset(e["material"])
                _MATS[e["material"]] = mat
                if mat is not None:
                    comp.set_material(0, mat)
            for i, v in enumerate(e.get("cpd", [])):
                comp.set_default_custom_primitive_data_float(i, float(v))
    if a is None:
        return None, "spawn failed " + e["path"]
    s = e.get("scale", [1.0, 1.0, 1.0])
    if s != [1.0, 1.0, 1.0]:
        a.set_actor_scale3d(unreal.Vector(*s))
    if not e.get("collision", True):
        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_editor_property("can_ever_affect_navigation", False)
    if e.get("hide_decals"):
        for dc in a.get_components_by_class(unreal.DecalComponent):
            dc.set_visibility(False)
    if e.get("no_decals"):
        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            c.set_editor_property("receives_decals", False)
    a.set_actor_label(PFX + e["label"][3:])
    a.set_folder_path(FOLDER + e["folder"])
    note = ""
    if e.get("seat") == "vertex":
        gaps = band_gaps(a, ground)
        if len(gaps) >= 3:
            hi = gaps[int(len(gaps) * 0.9)]
            shift = max(-90.0, min(80.0, -hi - e.get("sink", 0.0)))
            loc = a.get_actor_location()
            a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + shift), False, True)
            note = "seat %.0f" % shift
    return a, note


# ================================================================================================= steps
def clear_own():
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    n = 0
    for a in all_actors():
        if a.get_actor_label().startswith(PFX):
            sub.destroy_actor(a)
            n += 1
    log("cleared own %d" % n)


def _in_city(x, y, rect, pad=1000.0):
    a = math.radians(rect["yaw"])
    dx, dy = x - rect["x"], y - rect["y"]
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    return abs(u) <= rect["hx"] + pad + 1500.0 and abs(v) <= rect["hy"] + pad


def clear_site(data, tag):
    """old dressing under the new footprints (discs from DFS_r6.json + the city rect): removed, recorded."""
    discs = data["clear"]
    rect = data["city_rect"]
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    rec = []
    for a in all_actors():
        lab = a.get_actor_label()
        if skip(a) or lab.startswith(PFX) or a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            continue
        loc = a.get_actor_location()
        hit = _in_city(loc.x, loc.y, rect) or any(math.hypot(loc.x - d["x"], loc.y - d["y"]) < d["r"] for d in discs)
        if hit:
            rec.append([lab, a.get_class().get_name(), [loc.x, loc.y, loc.z]])
            sub.destroy_actor(a)
    json.dump(rec, open(R6 + "removed_%s.json" % tag, "w"), indent=0)
    log("site cleared: %d old actors (%s)" % (len(rec), sorted(set(r[1] for r in rec))[:12]))


def terrain():
    """reimport heights + every layer from the terrain raws (dfs_r6_terrain.py wrote them)."""
    land = [a for a in all_actors() if isinstance(a, unreal.Landscape)][0]
    info = unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land).split()
    x0, y0, x1, y1 = [int(v) for v in info[:4]]
    names = list(db.L()["layers"])
    infos = [unreal.load_asset(db.W.LAYER_INFOS[n]) for n in names]
    files = [db.L()["files"]["layers"][n] for n in names]
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, x0, y0, x1, y1, db.L()["files"]["height"],
                                                                 infos, files)
    db.W.HEIGHTS = None
    log("terrain reimport grid %s ok=%s" % (info[:4], ok))
    return ok


def reseat():
    """every old actor / instance moves by (new raster - raster applied before) under its pivot."""
    prev = R6 + "applied_height.raw"
    old = Raster(prev if os.path.exists(prev) else PRE + "DF_height.raw")
    new = Raster()
    moved = inst = 0
    for a in all_actors():
        lab = a.get_actor_label()
        if skip(a) or lab.startswith(PFX):
            continue
        comps = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if comps:
            for c in comps:
                n = c.get_instance_count()
                for i in range(n):
                    t = _itf(c, i)
                    d = new.z(t.translation.x, t.translation.y) - old.z(t.translation.x, t.translation.y)
                    if abs(d) > 1.0:
                        t.translation = unreal.Vector(t.translation.x, t.translation.y, t.translation.z + d)
                        c.update_instance_transform(i, t, True, i == n - 1, True)
                        inst += 1
            continue
        loc = a.get_actor_location()
        d = new.z(loc.x, loc.y) - old.z(loc.x, loc.y)
        if abs(d) > 1.0:
            a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + d), False, True)
            moved += 1
    shutil.copy2(db.L()["files"]["height"], prev)
    log("reseat: actors %d, instances %d (old raster %s)" % (moved, inst, os.path.basename(prev) if os.path.exists(prev) else "pre_r6"))


def place(data):
    ground = Raster()
    placed, notes, missing = 0, [], set()
    for e in data["actors"]:
        a, note = place_entry(e, ground)
        if a is None:
            missing.add(note)
            continue
        placed += 1
        if note:
            notes.append((e["label"], note))
    json.dump(notes, open(R6 + "seat_notes.json", "w"))
    log("placed %d / %d, missing %s" % (placed, len(data["actors"]), sorted(missing)))


def decals(data):
    ground = Raster()
    mats, missing, n = {}, set(), 0
    for k, e in enumerate(data["decals"]):
        p = e["mat"]
        if p not in mats:
            mats[p] = unreal.load_asset(p)
        if mats[p] is None:
            missing.add(p)
            continue
        z = ground.z(e["x"], e["y"])
        a = spawn(unreal.DecalActor, unreal.Vector(e["x"], e["y"], z + 20.0), unreal.Rotator(e["yaw"], -90.0, 0.0))
        comp = a.decal
        comp.set_decal_material(mats[p])
        half = e["size"] / 2.0
        comp.set_editor_property("decal_size", unreal.Vector(220.0, half, half))
        comp.set_fade_screen_size(0.004)
        a.set_actor_label("%sDecal_%s_%03d" % (PFX, e["kind"], k))
        a.set_folder_path(FOLDER + "R6/Decals")
        n += 1
    log("decals placed %d, missing %s" % (n, sorted(missing)))


def foot_decals(data):
    """pass 8 footprint decals (dfs_r6_dress.city_footprint_decals): rotation (roll 0, pitch -90, yaw) puts the image
    right edge along bearing yaw and image down along yaw + 90, so DecalSize = (depth half, sv / 2, su / 2). The box
    is centred on the terrain under it and only as deep as its relief + 80 cm, so it stays off wreck tops and
    rubble heaps; DecalColor = (1, g, mirror ? 0 : 1, a) as M_RTS_FootprintDecal reads it."""
    ground = Raster()
    mats, missing, n = {}, set(), 0
    for k, e in enumerate(data.get("foot_decals", [])):
        p = e["mat"]
        if p not in mats:
            mats[p] = unreal.load_asset(p)
        if mats[p] is None:
            missing.add(p)
            continue
        a_ = math.radians(e["yaw"])
        ru, rv = math.cos(a_), math.sin(a_)
        du, dv = -rv, ru
        zs = [ground.z(e["x"] + ru * e["su"] * fu + du * e["sv"] * fv, e["y"] + rv * e["su"] * fu + dv * e["sv"] * fv)
              for fu in (-0.5, 0.0, 0.5) for fv in (-0.5, 0.0, 0.5)]
        zc = (max(zs) + min(zs)) / 2.0
        depth = (max(zs) - min(zs)) / 2.0 + 80.0
        a = spawn(unreal.DecalActor, unreal.Vector(e["x"], e["y"], zc), unreal.Rotator(0.0, -90.0, e["yaw"]))
        comp = a.decal
        comp.set_decal_material(mats[p])
        comp.set_editor_property("decal_size", unreal.Vector(depth, e["sv"] / 2.0, e["su"] / 2.0))
        comp.set_editor_property("sort_order", e["sort"])
        comp.set_editor_property("decal_color", unreal.LinearColor(1.0, e["g"], 0.0 if e["mirror"] else 1.0, e["a"]))
        comp.set_fade_screen_size(0.002)
        a.set_actor_label("%sFootDecal_%s_%03d" % (PFX, e["key"], k))
        a.set_folder_path(FOLDER + "R6/FootDecals/" + e["key"])
        n += 1
    log("foot decals placed %d, missing %s" % (n, sorted(missing)))


def reseat_rock_ism(old_path):
    """round 10: the base rock ISMs (DFS_RockISM*, skipped by reseat()) move by the height delta under each instance
    between old_path and the current raster (only instances whose ground changed by more than 1 cm)."""
    old, new = Raster(old_path), Raster()
    moved = 0
    for a in all_actors():
        if not a.get_actor_label().startswith("DFS_RockISM"):
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            n = c.get_instance_count()
            for i in range(n):
                t = _itf(c, i)
                d = new.z(t.translation.x, t.translation.y) - old.z(t.translation.x, t.translation.y)
                if abs(d) > 1.0:
                    t.translation = unreal.Vector(t.translation.x, t.translation.y, t.translation.z + d)
                    c.update_instance_transform(i, t, True, i == n - 1, True)
                    moved += 1
    log("rock ISM reseat: %d instances" % moved)


def ground_decals():
    """round 10 open-ground decals (dfs_r10_ground.decals -> r10/ground_decals.json): washes, banks, stone scatter,
    dirt, old craters, old tracks. Same orientation and depth rule as foot_decals (box = relief under it + 80 cm,
    so it stays off actors next to it); length su along yaw, width sv."""
    path = SAVED + "r10/ground_decals.json"
    if not os.path.exists(path):
        return
    ground = Raster()
    mats, missing, n = {}, set(), 0
    for k, e in enumerate(json.load(open(path))["decals"]):
        p = e["mat"]
        if p not in mats:
            mats[p] = unreal.load_asset(p)
        if mats[p] is None:
            missing.add(p)
            continue
        su, sv = e["size"], e["w"]
        a_ = math.radians(e["yaw"])
        ru, rv = math.cos(a_), math.sin(a_)
        du, dv = -rv, ru
        zs = [ground.z(e["x"] + ru * su * fu + du * sv * fv, e["y"] + rv * su * fu + dv * sv * fv)
              for fu in (-0.5, 0.0, 0.5) for fv in (-0.5, 0.0, 0.5)]
        zc = (max(zs) + min(zs)) / 2.0
        depth = (max(zs) - min(zs)) / 2.0 + 80.0
        a = spawn(unreal.DecalActor, unreal.Vector(e["x"], e["y"], zc), unreal.Rotator(0.0, -90.0, e["yaw"]))
        comp = a.decal
        comp.set_decal_material(mats[p])
        comp.set_editor_property("decal_size", unreal.Vector(depth, sv / 2.0, su / 2.0))
        comp.set_editor_property("sort_order", -2)
        comp.set_fade_screen_size(0.003)
        a.set_actor_label("%sGDecal_%s_%03d" % (PFX, e["kind"], k))
        a.set_folder_path(FOLDER + "R6/GroundDecals/" + e["kind"])
        n += 1
    log("ground decals placed %d, missing %s" % (n, sorted(missing)))


def apply(tag):
    del REPORT[:]
    data = json.load(open(R6 + "DFS_r6.json"))
    clear_own()
    clear_site(data, tag)
    terrain()
    reseat()
    place(data)
    decals(data)
    foot_decals(data)
    ground_decals()
    return "\n".join(REPORT)


# ================================================================================================= checks
def qa(tag):
    """bottom-band float check of every DFS_R6_ actor: lowest support gap > 8 cm = the whole piece floats,
    p75 > 25 cm = part of its base hangs in the air."""
    ground = Raster()
    rows = []
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(PFX) or isinstance(a, unreal.DecalActor):
            continue
        gaps = band_gaps(a, ground)
        if len(gaps) < 3:
            continue
        lowest, med, p75 = gaps[0], gaps[len(gaps) // 2], gaps[int(len(gaps) * 0.75)]
        if lowest > 8.0 or p75 > 25.0:
            loc = a.get_actor_location()
            rows.append([lab, round(loc.x), round(loc.y), round(lowest), round(med), round(p75), round(gaps[-1]), len(gaps)])
    rows.sort(key=lambda r: -r[5])
    json.dump(rows, open(R6 + "qa_%s.json" % tag, "w"), indent=0)
    log("qa %s: %d flagged %s" % (tag, len(rows), [r[0] for r in rows[:15]]))
    return rows


def qa_old(tag, fix=False):
    """bottom-band float check of the OLD (pre-r6) actors standing where the r6 terrain differs from pre_r6 by > 5 cm
    (reseat() only moves them by the delta under the pivot; on a new hill flank the base can hang). fix=True lowers a
    flagged actor by its median gap (clamped to 90 cm down / 30 cm up)."""
    ground = Raster()
    pre = Raster(PRE + "DF_height.raw")
    rows, checked = [], 0
    for a in all_actors():
        lab = a.get_actor_label()
        if skip(a) or lab.startswith(PFX) or isinstance(a, unreal.DecalActor):
            continue
        if a.get_parent_actor() or a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            continue        # child actors (BP_Scorch_building wall stacks) belong to their R6 parent
        loc = a.get_actor_location()
        if abs(ground.z(loc.x, loc.y) - pre.z(loc.x, loc.y)) < 5.0:
            continue
        gaps = band_gaps(a, ground)
        if len(gaps) < 3:
            continue
        checked += 1
        lowest, med, p75 = gaps[0], gaps[len(gaps) // 2], gaps[int(len(gaps) * 0.75)]
        if lowest > 8.0 or p75 > 25.0:
            row = [lab, round(loc.x), round(loc.y), round(lowest), round(med), round(p75), len(gaps)]
            if fix:
                dz = max(-90.0, min(30.0, -med))
                a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + dz), False, True)
                g2 = band_gaps(a, ground)
                row += ["fixed", round(dz), round(g2[0]), round(g2[int(len(g2) * 0.75)])]
            rows.append(row)
    json.dump(rows, open(R6 + "qa_old_%s.json" % tag, "w"), indent=0)
    log("qa_old %s: %d checked, %d flagged %s" % (tag, checked, len(rows), [r[0] for r in rows[:15]]))
    return rows


def _nav_lines():
    import dfs_nav_check
    importlib.reload(dfs_nav_check)
    problems = db.check_routes()
    lines = dfs_nav_check.run()
    return problems, lines


def nav_baseline():
    del REPORT[:]
    problems, lines = _nav_lines()
    open(R6 + "nav_pre.txt", "w").write("\n".join(db.REPORT[-1:] + lines))
    return "\n".join(db.REPORT[-1:] + lines)


def nav(tag):
    problems, lines = _nav_lines()
    drive = [l for l in db.REPORT if "drive path main" in l][-1:] + ["route problems %s" % problems]
    open(R6 + "nav_%s.txt" % tag, "w").write("\n".join(drive + lines))
    return "\n".join(drive + lines)


def save_after_nav():
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")

    def _wait():
        if not db.W.nav_ready():
            return False
        ok = unreal.EditorLoadingAndSavingUtils.save_packages([world().get_outermost()], False)
        size = os.path.getsize("D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/Campaign/EnemyMapObjects/"
                               "Field_DesertFelsentor.umap")
        print("saved %s, umap %.1f MB" % (ok, size / 1e6))
        return True
    return _wait
