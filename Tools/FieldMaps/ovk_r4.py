"""Field_OreViadukt round 4 in the build editor (ovk_editor.sh + field_cmd.py): expansion sites, Radixite craters,
Ore metal on IronOxide/Ochre, POI props and paths. Data: ovk_r4_data.py; terrain: ovk_terrain_gen.py (R4 on).

    import ovk_r4 as r4; r4.apply()        # reimport + re-seat + clear sites + place (idempotent: OVK_R4_ cleared first)
    r4.nav_sites()                          # after RebuildNavigation: HQ / director -> every new resource per agent
    _defer = r4.ob.W.rebuild_nav_and_save()

Re-seat is absolute: every actor and instance goes to its pre-round z (r4/dump_pre.json, written before the reimport)
plus (new raster - pre-round raster) at its x, y, so a rerun never moves anything twice. Removed dressing is listed in
r4/removed.json (one record per run).
"""
import array
import importlib
import json
import math
import os
import random

import unreal

import ovk_map_build as ob
import ovk_polish as op
import ovk_r4_data as R

importlib.reload(R)
R4DIR = ob.SAVED + "r4/"
PFX = "R4_"                      # spawn helpers prepend OVK_
FULL = ob.PREFIX + PFX
FOLDER = "R4/"
REPORT = []

RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
ORE = "/Game/RTS_Survival/Blueprints/Environment/OreMountains/"
POI_ASSETS = {
    "lookout": ("bp", ORE + "LookoutTowers/BP_OreLookoutTower"),
    "erzrolle": ("bp", ORE + "HeapStations/BP_OreHeapStation_Erzrolle"),
    "nissen": ("bp", ORE + "Sites/BaseA/BP_OreBaseA_NissenShed"),
    "heapstation": ("bp", ORE + "HeapStations/BP_OreHeapStation"),
}
DRESSING = ("Trees", "Rocks", "RockClusters", "Decals", "MineralFlora", "Stones", "Tufts", "WoodLogs", "Polish/Crag")
SKIP_LABELS = ("OVK_Landscape", "OVK_Road_", "OVK_P_F_DepotTrack", "OVK_P_F_StartPath", "OVK_P_Track_", "OVK_Convoy",
               "OVK_Site_Director", "OVK_Marker", "OVK_Strength", "OVK_Cliff_", "OVK_Water", "OVK_Crossing", "OVK_Gorge")


def log(t):
    REPORT.append(str(t))
    ob.log("r4 " + str(t))


class Raster:
    """Generator height file (uint16, x fastest) -> world z, bilinear."""

    def __init__(self, path):
        with open(path, "rb") as h:
            self.a = array.array("H", h.read())
        self.v = 820

    def z(self, x, y):
        fx = min(max((x + 40950.0) / 100.0, 0.0), self.v - 1.001)
        fy = min(max((y + 40950.0) / 100.0, 0.0), self.v - 1.001)
        i, j = int(fx), int(fy)
        tx, ty = fx - i, fy - j
        h = lambda ii, jj: (self.a[jj * self.v + ii] - 32768.0) * 100.0 / 128.0
        return (h(i, j) * (1 - tx) * (1 - ty) + h(i + 1, j) * tx * (1 - ty) + h(i, j + 1) * (1 - tx) * ty +
                h(i + 1, j + 1) * tx * ty)


def pre_raster():
    return Raster(R4DIR + "terrain_pre_r4/OVK_height.raw")


def new_raster():
    return Raster(ob.L()["files"]["height"])


def _itf(c, i):
    t = c.get_instance_transform(i, True)
    return t[1] if isinstance(t, tuple) else t



# ================================================================================================ -nullrhi safe spawns
class _SafeActors(object):
    """EditorActorSubsystem.spawn_actor_from_class crashes a -nullrhi editor (viewport placement hit proxy). Spawn with
    World->SpawnActor (MissionMapTestLibrary.map_test_spawn_actor) and set the exact transform after; every other call
    goes to the real subsystem. Works in a rendering editor too."""

    def __init__(self, real):
        self._real = real

    def spawn_actor_from_class(self, cls, location, rotation=None, *args, **kwargs):
        rot = rotation if rotation is not None else unreal.Rotator(0.0, 0.0, 0.0)
        a = unreal.MissionMapTestLibrary.map_test_spawn_actor(ob.W.world(), cls, location, rot)
        if a is not None:
            a.set_actor_location_and_rotation(location, rot, False, True)
        return a

    def __getattr__(self, name):
        return getattr(self._real, name)


def safe_spawns():
    """Patch again after every reload of the world module (a reload restores its own actors_sub)."""
    if getattr(ob.W.actors_sub, "_ovk_safe", False):
        return
    safe = _SafeActors(unreal.get_editor_subsystem(unreal.EditorActorSubsystem))

    def actors_sub():
        return safe
    actors_sub._ovk_safe = True
    ob.W.actors_sub = actors_sub

# ================================================================================================ terrain + re-seat
def terrain():
    ob.W.HEIGHTS = None
    land = [a for a in ob.W.all_actors() if isinstance(a, unreal.Landscape)][0]
    x0, y0, x1, y1 = [int(v) for v in unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land).split()[:4]]
    names = list(ob.L()["layers"])
    infos = [unreal.load_asset(ob.W.LAYER_INFOS[n]) for n in names]
    files = [ob.L()["files"]["layers"][n] for n in names]
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, x0, y0, x1, y1, ob.L()["files"]["height"],
                                                                  infos, files)
    log("terrain reimport (heights + %d layers) ok=%s" % (len(names), ok))
    return ok


def reseat():
    pre, new = pre_raster(), new_raster()
    dump = {}
    for e in json.load(open(R4DIR + "dump_pre.json")):
        dump.setdefault(e["label"], []).append(e)      # labels repeat (child actors of some Blueprints)
    moved = inst = 0
    for a in ob.W.all_actors():
        lab = a.get_actor_label()
        if lab.startswith(SKIP_LABELS) or lab.startswith(FULL) or isinstance(a, unreal.Landscape):
            continue
        if a.get_attach_parent_actor() is not None:
            continue                                    # moves with its parent
        cands = dump.get(lab)
        if not cands:
            continue
        here = a.get_actor_location()
        e = min(cands, key=lambda c: (abs(c["loc"][0] - here.x) + abs(c["loc"][1] - here.y),
                                      min(abs(c["loc"][2] - here.z),
                                          abs(c["loc"][2] + new.z(c["loc"][0], c["loc"][1]) - pre.z(c["loc"][0], c["loc"][1]) - here.z))))
        if "inst" in e:
            comps = {c.get_name(): c for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent)}
            by_comp = {}
            for cname, i, x, y, z0 in e["inst"]:
                by_comp.setdefault(cname, []).append((i, x, y, z0))
            for cname, rows in by_comp.items():
                c = comps.get(cname)
                if c is None:
                    continue
                # match by position, not by dump index: clear_sites removes instances, which shifts the indices
                here_xy = {}
                for i in range(c.get_instance_count()):
                    t = _itf(c, i)
                    here_xy.setdefault((round(t.translation.x / 4.0), round(t.translation.y / 4.0)), []).append((i, t))
                todo = []
                for _i, x, y, z0 in rows:
                    hits = here_xy.get((round(x / 4.0), round(y / 4.0)))
                    if not hits:
                        continue
                    i, t = hits.pop(0)
                    d = new.z(x, y) - pre.z(x, y)
                    z = z0 + d
                    if abs(t.translation.z - z) > 1.0:
                        t.translation = unreal.Vector(t.translation.x, t.translation.y, z)
                        todo.append((i, t))
                for k, (i, t) in enumerate(todo):
                    c.update_instance_transform(i, t, True, k == len(todo) - 1, True)
                    inst += 1
            continue
        x, y, z0 = e["loc"]
        loc = a.get_actor_location()
        if abs(loc.x - x) > 5 or abs(loc.y - y) > 5 or abs(x) > 40900 or abs(y) > 40900:
            continue
        z = z0 + new.z(x, y) - pre.z(x, y)
        if abs(z - loc.z) > 1.0:
            a.set_actor_location(unreal.Vector(loc.x, loc.y, z), False, True)
            moved += 1
    log("re-seat: actors %d, instances %d" % (moved, inst))


# ================================================================================================ site footprints
def _site_local(site, x, y):
    cx, cy = R.SITES[site]["c"]
    dx, dy = x - cx, y - cy
    return dx, dy, math.hypot(dx, dy), math.degrees(math.atan2(dy, dx)) % 360.0


def _ang(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def in_core(x, y):
    """Ground the round reshaped: dressing placed for the old flat ground goes."""
    _, _, r, _ = _site_local("A", x, y)
    if r < R.A_RIDGE_R + 1300.0:
        return "A"
    _, _, r, _ = _site_local("B", x, y)
    kx, ky = R.polar("B", 112.0, 3800.0)
    if r < 3300.0 or math.hypot(x - kx, y - ky) < 2600.0:
        return "B"
    dx, dy, r, _ = _site_local("C", x, y)
    if r < 3300.0 or (abs(dx + 400.0) < 5500.0 and 2300.0 < dy < 7600.0):
        return "C"
    dx, dy, r, brg = _site_local("D", x, y)
    if r < 3000.0 or (r < 6200.0 and _ang(brg, 278.0) < 88.0):
        return "D"
    _, _, r, _ = _site_local("E", x, y)
    if r < 1700.0:
        return "E"
    return None


def in_floor(x, y):
    """Flat floors and craters: loose stones and tufts go too."""
    for s, rad in (("A", R.A_FLOOR_R + 100.0), ("B", 2100.0), ("C", 2300.0), ("D", 2300.0), ("E", 500.0)):
        if _site_local(s, x, y)[2] < rad:
            return True
    return False


def _paths():
    return R.resolve_paths({p["id"]: p["points"] for p in ob.L()["paths"]})


def _keepouts():
    """(x, y, radius) round everything this round places."""
    out = [(p[0], p[1], 520.0 if kind != "Crater0" else 750.0) for kind, _, p, _ in R.resource_points()]
    for _, key, site, b, r, _, _ in R.POIS:
        p = R.polar(site, b, r)
        out.append((p[0], p[1], 1300.0 if key == "lookout" else 900.0))
    for site, _, b, r, _ in R.ROCKWORKS:
        p = R.polar(site, b, r)
        out.append((p[0], p[1], 450.0))
    return out


def clear_sites():
    paths = _paths()
    keep = _keepouts()
    rec = {"actors": [], "instances": []}

    def near_new(x, y, pad):
        if any(math.hypot(x - kx, y - ky) < kr + pad for kx, ky, kr in keep):
            return True
        return any(ob.W.dist_polyline(x, y, pts) < w * 0.5 + pad for _, _, w, pts in paths)

    for a in ob.W.all_actors():
        lab = a.get_actor_label()
        folder = str(a.get_folder_path())
        if lab.startswith(FULL) or not any(k in folder for k in DRESSING):
            continue
        comps = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if comps:
            for c in comps:
                drop = []
                for i in range(c.get_instance_count()):
                    t = _itf(c, i).translation
                    if in_floor(t.x, t.y) or near_new(t.x, t.y, 60.0):
                        drop.append(i)
                        rec["instances"].append([lab, c.get_name(), i, [t.x, t.y, t.z]])
                if drop:
                    c.remove_instances(drop)
            continue
        loc = a.get_actor_location()
        if in_core(loc.x, loc.y) or near_new(loc.x, loc.y, 250.0):
            rec["actors"].append([lab, a.get_class().get_name(), [loc.x, loc.y, loc.z]])
            ob.actors_sub().destroy_actor(a)
    old = json.load(open(R4DIR + "removed.json")) if os.path.exists(R4DIR + "removed.json") else []
    old.append(rec)
    json.dump(old, open(R4DIR + "removed.json", "w"), indent=1)
    log("sites cleared: actors %d, instances %d" % (len(rec["actors"]), len(rec["instances"])))


# ================================================================================================ placing
def _res_asset(kind):
    if kind == "Crater0" or kind.startswith("Crystal"):
        return RES + "Radixite/Resource_Radixite_" + kind
    return RES + "Metal/OreMountains/Resource_Metal_Ore_" + kind


def _ring_min(x, y, r, n=12):
    return min(ob.gz(x + math.cos(2 * math.pi * k / n) * r, y + math.sin(2 * math.pi * k / n) * r) for k in range(n))


def place_resources():
    totals = {}
    for k, (kind, site, (x, y), yaw) in enumerate(R.resource_points()):
        label = "%sRes_%s_%02d_%s" % (PFX, site, k, kind)
        if kind == "Crater0":
            z = ob.gz(x, y) + 95.0            # the mesh's own dish reaches 1.55 m under its pivot: sit it in the bowl
        else:
            z = _ring_min(x, y, 150.0) - 8.0  # never float on the low side of a slope
        a = ob.spawn_bp(_res_asset(kind), label, x, y, yaw, FOLDER + "Resources/" + R.SITES[site]["name"], z=z)
        if kind == "Crater0":
            # its rim mesh renders as a beige donut over the dug bowl (MM_Crater tints yellow); the landscape bowl is
            # the crater here, as on Ger_Berlin's start crater
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                if c.get_name() == "MainMesh":
                    c.set_visibility(False)
                    c.set_hidden_in_game(True)
                    # collision stays: resource meshes are query-only (selection, building-placement overlap)
        amount = None
        for prop in ("total_amount", "TotalAmount"):
            try:
                amount = a.get_editor_property(prop)
                break
            except Exception:
                pass
        if amount is None:
            comps = a.get_components_by_class(unreal.ResourceComponent) if hasattr(unreal, "ResourceComponent") else []
            for c in comps:
                try:
                    amount = c.get_editor_property("total_amount")
                except Exception:
                    pass
        totals.setdefault(site, []).append((kind, amount))
    log("resources placed: %s" % {s: [(k, a) for k, a in v] for s, v in totals.items()})
    return totals


def place_pois():
    placed = []
    for label, key, site, b, r, yaw, dz in R.POIS:
        x, y = R.polar(site, b, r)
        kind, asset = POI_ASSETS[key]
        z = _ring_min(x, y, 350.0) + dz
        if kind == "bp":
            ob.spawn_bp(asset, PFX + "POI_" + label, x, y, yaw, FOLDER + "POI", z=z)
        else:
            ob.spawn_mesh(asset, PFX + "POI_" + label, x, y, z, yaw, FOLDER + "POI")
        placed.append(label)
    for k, (site, kind, b, r, yaw) in enumerate(R.ROCKWORKS):
        x, y = R.polar(site, b, r)
        z = _ring_min(x, y, 220.0) - 30.0
        ob.spawn_bp(ORE + "Rockworks/Blueprints/BP_OreRockwork_" + kind, "%sRockwork_%s_%02d" % (PFX, site, k), x, y,
                    yaw, FOLDER + "Rockworks", z=z)
        placed.append("rockwork " + kind)
    log("pois placed %d: %s" % (len(placed), placed))


def place_paths():
    for pid, kind, width, pts in _paths():
        # footpaths as narrow two-tracks: the Footpath tile reads as a flat pale strip on this ground (r4a shots)
        a = ob.W._path_actor(FULL + "Path_" + pid, "BP_GroundPathSpline_TwoTrack",
                             ob.W._resample(pts, 1200.0 if kind == "track" else 900.0), width if kind == "track" else 300.0)
        a.set_folder_path(ob.FOLDER + FOLDER + "Paths")


def place_dressing():
    """Muted ochre tussocks + rust heath round the ore, crushable rocks along the rib feet and the quarry face."""
    rng = random.Random(2026_12_08)
    n_flora = n_rock = 0
    for k, (kind, site, (x, y), _) in enumerate(R.resource_points()):
        col = R.colour(kind)
        if col == "radixite":
            continue
        bush = "OchreTussock"                       # round 3: only the muted tussock (RustHeath reads as orange balls)
        for m in range(1):
            a = rng.uniform(0, 2 * math.pi)
            d = rng.uniform(650.0, 950.0)
            px, py = x + math.cos(a) * d, y + math.sin(a) * d
            if any(math.hypot(px - q[0], py - q[1]) < 450.0 for _, _, q, _ in R.resource_points()):
                continue
            ob.spawn_bp(op.FLORA + "Bushes/BP_OreFlora_" + bush, "%sFlora_%02d_%d" % (PFX, k, m), px, py,
                        rng.uniform(0, 360), FOLDER + "Flora", z=_ring_min(px, py, 120.0) - 5.0, scale=(0.8, 0.8, 0.8))
            n_flora += 1
    rocks = []
    for b in range(30, 100, 9):                       # Rotkessel NE rib foot (outside)
        rocks.append(R.polar("A", b, R.A_RIDGE_R + 1050.0 + rng.uniform(-150, 250)))
    for b in range(268, 310, 9):                      # Rotkessel W rib foot (outside)
        rocks.append(R.polar("A", b, R.A_RIDGE_R + 950.0 + rng.uniform(-150, 250)))
    for b in range(232, 330, 10):                     # quarry face foot (inside the bench)
        rocks.append(R.polar("D", b, 2150.0 + rng.uniform(-100, 120)))
    keep = _keepouts()
    paths = _paths()
    for k, (x, y) in enumerate(rocks):
        if any(math.hypot(x - kx, y - ky) < kr for kx, ky, kr in keep):
            continue
        if any(ob.W.dist_polyline(x, y, pts) < w * 0.5 + 250.0 for _, _, w, pts in paths):
            continue
        kind = rng.choice(ob.ROCK_KINDS_M if k % 3 == 0 else ob.ROCK_KINDS_S)
        ob.spawn_bp(ob.ROCKS + kind, "%sRock_%02d" % (PFX, k), x, y, rng.uniform(0, 360), FOLDER + "Rocks",
                    z=_ring_min(x, y, 120.0) - 15.0)
        n_rock += 1
    log("dressing: flora %d, crush rocks %d" % (n_flora, n_rock))


# ================================================================================================ steps
def clear_own():
    n = ob.W.clear_prefix(FULL)
    log("cleared own %d" % n)



# ================================================================================================ joins (round 4b)
def _bezier(p0, p1, p2, p3, n=24):
    return [tuple(((1 - t) ** 3) * a + 3 * ((1 - t) ** 2) * t * b + 3 * (1 - t) * t * t * c + (t ** 3) * d
                  for a, b, c, d in zip(p0, p1, p2, p3)) for t in [k / (n - 1.0) for k in range(n)]]


def fix_joins():
    """Owner 2026-12-09: the road turned ~93 deg within 25 m of the viaduct's NE deck end, so the 16 m road tiles
    pinched into a square patch and the branch track only touched its outer gravel edge. Main_E now leaves the deck
    along its axis and bends on a wide Bezier inside the flat road bed; the branch track starts on that centreline."""
    main = [tuple(p) for p in ob.W.path("main_road")["points"]]
    via_sw, via_ne = ob.crossing_ends("viaduct")
    ux, uy = via_ne[0] - via_sw[0], via_ne[1] - via_sw[1]
    n = math.hypot(ux, uy)
    ux, uy = ux / n, uy / n
    corner = (-2553.0, 13938.0)                       # the layout's turn (and the branch track's start)
    vx, vy = 1407.0, -1313.0
    n = math.hypot(vx, vy)
    vx, vy = vx / n, vy / n
    p0 = (via_ne[0] + ux * 100.0, via_ne[1] + uy * 100.0)
    p3 = (corner[0] + vx * 2200.0, corner[1] + vy * 2200.0)
    bend = _bezier(p0, (p0[0] + ux * 1300.0, p0[1] + uy * 1300.0), (corner[0] + vx * 300.0, corner[1] + vy * 300.0), p3)
    k = min(range(len(main)), key=lambda i: math.hypot(main[i][0] - p3[0], main[i][1] - p3[1]))
    rest = [q for q in main[k:] if (q[0] - p3[0]) * vx + (q[1] - p3[1]) * vy > 100.0]
    east = ob.W._resample(bend + rest, 1200.0)
    worn = unreal.load_asset(ob.W.PATH_ROOT + "Road/MI_GroundPath_Road_WarTorn")
    ob.W.clear_prefix(ob.PREFIX + "Road_Main_E")
    ob.W._path_actor(ob.PREFIX + "Road_Main_E", "Road/BP_GroundPathSpline_Road", east, 1600.0, worn)
    # branch track: first point on the new road centreline (under the asphalt), then the layout line
    br = [tuple(p) for p in ob.W.path("branch_track")["points"]]
    dense = _bezier(p0, (p0[0] + ux * 1300.0, p0[1] + uy * 1300.0), (corner[0] + vx * 300.0, corner[1] + vy * 300.0), p3, 80)
    on_road = min(dense, key=lambda q: math.hypot(q[0] - br[0][0], q[1] - br[0][1]))
    ob.W.clear_prefix(ob.PREFIX + "Road_branch_track")
    ob.W._path_actor(ob.PREFIX + "Road_branch_track", "BP_GroundPathSpline_TwoTrack",
                     ob.W._resample([on_road] + br, 1500.0), 700.0)
    log("joins: Main_E %d points (bend from the deck end), branch track from %s" % (len(east), [round(c) for c in on_road]))


def place_trees():
    """Small groups of crushable red/yellow mineral trees on their oxide patches (R.TREE_GROUPS)."""
    rng = random.Random(2026_12_09)
    path_pts = [pts for _, _, _, pts in _paths()]
    def near_path(x, y, d):
        for pts in path_pts:
            if ob.W.dist_polyline(x, y, pts) < d:
                return True
        return False
    placed = 0
    for gid, gx, gy, col, big in R.TREE_GROUPS:
        kit = R.TREE_KITS[col]
        kinds = ([rng.choice(kit["big"])] if big else []) + rng.sample(kit["small"], 3 if big else 4)
        spots = []
        for kind in kinds:
            for _try in range(60):
                if not spots:
                    a, d = rng.uniform(0, 2 * math.pi), rng.uniform(0.0, 250.0)
                else:
                    a, d = rng.uniform(0, 2 * math.pi), rng.uniform(300.0, 950.0)
                x, y = gx + math.cos(a) * d, gy + math.sin(a) * d
                if any(math.hypot(x - q[0], y - q[1]) < (520.0 if "15m" in kind or "16m" in kind else 380.0) for q in spots):
                    continue
                if near_path(x, y, 700.0):
                    continue
                break
            else:
                continue
            spots.append((x, y))
            ob.spawn_bp(op.ORE + kind, "%sTree_%s_%d_%s" % (PFX, gid, len(spots), kind.split("_")[-2] + kind.split("_")[-1]),
                        x, y, rng.uniform(0, 360), FOLDER + "Trees/" + gid, z=_ring_min(x, y, 120.0) - 10.0)
            placed += 1
    log("trees: %d in %d groups" % (placed, len(R.TREE_GROUPS)))


def apply(reimport=True):
    del REPORT[:]
    importlib.reload(op)
    safe_spawns()
    clear_own()
    if reimport:
        terrain()
    reseat()
    clear_sites()
    place_resources()
    place_pois()
    place_paths()
    place_dressing()
    place_trees()
    fix_joins()
    return "\n".join(REPORT)


def nav_sites():
    """Every agent from the HQ (and the enemy director) to every new resource, after RebuildNavigation."""
    import ovk_nav_check as nc
    importlib.reload(nc)
    navs = nc._nav_datas()
    lines = []
    for kind, site, (x, y), _ in R.resource_points():
        if kind.startswith("Crystal"):
            continue
        # a harvest spot 6 m out on the side facing the site centre (or the floor for the crater)
        cx, cy = R.SITES[site]["c"]
        d = math.hypot(cx - x, cy - y) or 1.0
        tx, ty = (x + (cx - x) / d * 600.0, y + (cy - y) / d * 600.0) if d > 700.0 else (x + 700.0, y)
        row = []
        for start_name in ("hq", "director"):
            for agent in ("Character", "MediumTank", "HeavyTank"):
                nav = navs.get(agent)
                length, ok = nc._path(nav, nc._v(ob.xy(start_name)), nc._v((tx, ty)))
                row.append("%s>%s %s%s" % (start_name[:3], agent[:5], "-" if length is None else "%.0f" % length,
                                           "" if ok else " PARTIAL"))
        lines.append("%s %-20s %s" % (site, kind, " | ".join(row)))
    for line in lines:
        log("nav " + line)
    return lines
