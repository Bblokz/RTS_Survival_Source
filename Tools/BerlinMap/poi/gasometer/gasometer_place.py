"""Ger_Berlin gasometer POI, B "Halbes Geruest" (owner's pick 2026-12-01; doc Source/Docs/Environment/BerlinGasometer.md,
concept Docs/Concepts/BerlinGasometer/v01/BerlinGasometer_v01_B.png). Set pieces + garrison only, no mission logic.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/gasometer")
    import gasometer_place as gp; importlib.reload(gp)
    gp.place()        # every map edit; idempotent (deletes its own GSO_ actors first); saves NOTHING

What place() does, in order:
  1. deletes every GSO_ actor (own labels, folder Berlin/POI_Gasometer);
  2. clears the dress the basin, frame yard, roads, fallen columns and the retort yard replace (ruins, heaps, furniture,
     props, decals, rubble / skirt instances; NAVFIX_ partners) and APPENDS the record to
     Saved/BerlinPOI/gasometer/removed.json (class, label, transform, folder; instances by owner/component/mesh/transform);
     moves the smoulder fire ATM_Fire_3 + ATM_FireLight_3 off the exit road onto the basin rubble (recorded as "moved");
  3. landscape: levels the frame (r 33 m, blend to 39 m), raises the collapsed south half 1 m with 1:5 ramps out of the
     breach bays, paints rubble / ash / cobble roads. The originals are exported once to Saved/BerlinPOI/gasometer/land/
     (orig_*) and the new region is always computed from them (new_*), so a rerun gives the same ground;
  4. spawns the kit (frame, basin wall, bell, rubble, fallen columns, walkway) or, if the kit is not imported yet,
     engine-cube proxies of the nav-relevant parts (footings, wall, bell wall);
  5. yard: retort house (ruin kit), chimney, coal heap, T-34 wreck, existing steel-tower wrecks in the tangle;
  6. nav: BP_NavBlocker_VolumeBlockTanks along the fallen columns, across the WSW breach and across the cave mouth;
  7. garrison: AEnemyStrongpoint "Gasometer" (player 2): a Mosin squad and a Maxim team in the cave, MG nest dressing.
Nav itself is rebuilt by the caller (the main thread: one rebuild, then save).
"""
import datetime
import importlib
import json
import math
import os
import struct
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/gasometer"
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import gasometer_layout as G   # noqa: E402

importlib.reload(G)

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/gasometer/"
LAND = OUT + "land/"
CUBE = "/Engine/BasicShapes/Cube"
BLOCK_TANKS = "/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_VolumeBlockTanks"
RUIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/"
HEAP_L = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Collapse_L"
CHIMNEY_BP = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/PostApo/BP_Dest_PostApo_Chimney"
T34_BP = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/DestTanks/BP_Env_DestroyedT34"
MG_NEST = "/Game/RTS_Survival/Blueprints/Environment/RedLine/Meshes/SM_RL_MGNest"
SANDBAG_ARC = ("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/"
               "SM_Rus_Sandbag_LongArc")
STEEL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_Crane_WornSteel"
RUIN_WALL_MI = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Wall"
RUIN_RUBBLE_MI = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble"

KEEP_LABELS = ("BP_CaptureGerBunker_Flak88", "BER_Wreck_1", "BER_PileupWreck_18")
MOVE = {"ATM_Fire_3": (-1750.0, -1450.0, 18.0), "ATM_FireLight_3": (-1750.0, -1450.0, 278.0)}   # rel x, y, dz over fill
SKIP_CLS = ("Landscape", "Volume", "Strongpoint", "Spawner", "Route", "Mission", "Trigger", "Supply", "PlayerStart",
            "Recast", "Navigation", "WorldSettings", "Fog", "Sky", "PostProcess", "Brush", "Info", "Manager", "Spline",
            "Camera", "Reflection", "Directional", "Atmosphere", "Cloud", "Placement", "Train", "Rail")
# what the yard replaces (centres in rel cm): ring + frame yard, roads, fallen columns, retort yard
CLEAR_RING = 4000.0          # actors (ruin centres)
CLEAR_RING_SMALL = 4200.0    # instances, decals, small props
ROAD_CLEAR = 650.0
FALLEN_CLEAR = 750.0      # the fallen-column meshes reach 6.2 m from their axis (kit.json, torn ring pieces)

STATE = {}
ZONE_SPHERE = (unreal.Vector(G.C[0] - 2500.0, G.C[1] - 500.0, 0.0), 9500.0)   # covers every clear zone


# ------------------------------------------------------------------ helpers
def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def load(path):
    a = unreal.load_asset(path)
    if a is None:
        raise RuntimeError("missing asset " + path)
    return a


def exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path)


def land_actor():
    return [a for a in eas().get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)][0]


def ground(x, y):
    """Landscape height at world (x, y), ignoring every other hit."""
    ignore = []
    for _ in range(16):
        hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        if hit is None:
            return 0.0
        t = hit.to_tuple()
        if isinstance(t[9], unreal.LandscapeProxy):
            return t[4].z
        ignore.append(t[9])
    return 0.0


def W(p):
    return G.world(p)


def xf(actor):
    loc, rot, s = actor.get_actor_location(), actor.get_actor_rotation(), actor.get_actor_scale3d()
    return dict(loc=[round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)],
                rot=[round(rot.roll, 2), round(rot.pitch, 2), round(rot.yaw, 2)], scale=[s.x, s.y, s.z])


def tag(actor, label, folder=G.FOLDER):
    actor.set_actor_label(G.PFX + label)
    actor.set_folder_path(folder)
    return actor


def spawn(asset, label, loc, rot=(0.0, 0.0, 0.0), folder=G.FOLDER):
    """asset: StaticMesh or Blueprint (spawn_actor_from_object, proven under -nullrhi in the dry run). rot = (roll,
    pitch, yaw)."""
    actor = eas().spawn_actor_from_object(asset, unreal.Vector(*loc), unreal.Rotator(rot[0], rot[1], rot[2]))
    if actor is None:
        raise RuntimeError("spawn failed for %s" % label)
    return tag(actor, label, folder)


def mesh_actor(path_or_mesh, label, loc, yaw=0.0, pitch=0.0, roll=0.0, scale=None, nav=True, collision=True,
               materials=None, folder=G.FOLDER):
    mesh = load(path_or_mesh) if isinstance(path_or_mesh, str) else path_or_mesh
    a = spawn(mesh, label, loc, (roll, pitch, yaw), folder)
    if scale is not None:
        a.set_actor_scale3d(unreal.Vector(*scale))
    comp = a.static_mesh_component
    if materials:
        for i, m in enumerate(materials):
            if m is not None and i < comp.get_num_materials():
                comp.set_material(i, load(m))
    if not collision:
        comp.set_collision_profile_name("NoCollision")
    comp.set_editor_property("can_ever_affect_navigation", bool(nav and collision))
    return a


def set_owner(actor, player=G.SOVIET):
    ok = False
    for comp in actor.get_components_by_class(unreal.RTSComponent):
        comp.set_editor_property("owning_player", player)
        ok = True
    return ok


def kit(name):
    return G.HOME + "/" + name


def have_kit():
    return exists(kit("SM_GSO_FrameStanding"))


# ------------------------------------------------------------------ 1. own actors
def clear_own():
    n = 0
    for a in eas().get_all_level_actors():
        if a.get_actor_label().startswith(G.PFX):
            eas().destroy_actor(a)
            n += 1
    return n


# ------------------------------------------------------------------ 2. clearing
def _fallen_lines():
    out = []
    for i, base, bz, d, ln in G.fallen():
        tip = G.pol(d, ln + 300.0, base)
        out.append((base, tip))
    return out


def _retort_hit(p, pad):
    r = G.RETORT
    dx, dy = p[0] - r["c"][0], p[1] - r["c"][1]
    a = math.radians(r["yaw"])
    lx, ly = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)
    return abs(lx) <= r["L"] / 2 + pad and abs(ly) <= r["W"] / 2 + pad


# SM_GSO_Tower_* mesh boxes at scale 1 (x0, y0, x1, y1 cm; gasometer_import 2026-12-01): the wrecks lying in the tangle
TOWER_BOX = {"SM_GSO_Tower_003": (-698.0, -1761.0, 3189.0, 607.0), "SM_GSO_Tower_006": (-3142.0, -882.0, 410.0, 390.0),
             "SM_GSO_Tower_009": (-575.0, -500.0, 2278.0, 592.0)}
_TOWER_RECTS = []


def _tower_rects():
    """[(rel pivot, yaw, scale, box)] of the TOWER_DRESS wrecks, as yard() places them."""
    if not _TOWER_RECTS:
        for name, col, along, lateral, sc in TOWER_DRESS:
            i, base, bz, d, ln = next(f for f in G.fallen() if f[0] == col)
            p = G.pol(d + 90.0, lateral, G.pol(d, along if along > 0 else ln - along, base))
            _TOWER_RECTS.append((p, d, sc, TOWER_BOX[name]))
    return _TOWER_RECTS


def _tower_hit(p, rect, pad):
    (cx, cy), yaw, sc, (x0, y0, x1, y1) = rect
    a = math.radians(yaw)
    dx, dy = p[0] - cx, p[1] - cy
    lx, ly = (dx * math.cos(a) + dy * math.sin(a)) / sc, (-dx * math.sin(a) + dy * math.cos(a)) / sc
    return x0 - pad / sc <= lx <= x1 + pad / sc and y0 - pad / sc <= ly <= y1 + pad / sc


def in_zone(x, y, small=False, margin=0.0):
    """True if world (x, y) lies in what the gas works replaces."""
    p = G.rel(x, y)
    if math.hypot(*p) < (CLEAR_RING_SMALL if small else CLEAR_RING) + margin:
        return True
    if G.poly_dist(p, G.ROAD[:2]) < ROAD_CLEAR + margin or G.poly_dist(p, G.ROAD[3:]) < ROAD_CLEAR + margin:
        return True
    if any(G.seg_dist(p, a, b) < FALLEN_CLEAR + margin for a, b in _fallen_lines()):
        return True
    if _retort_hit(p, 400.0 + margin):
        return True
    if any(_tower_hit(p, rect, margin) for rect in _tower_rects()):
        return True
    for c, rr in ((G.CHIMNEY["c"], 600.0), (G.COAL, 1100.0), (G.T34[0], 550.0)):
        if math.hypot(p[0] - c[0], p[1] - c[1]) < rr + margin:
            return True
    return False


INST_TOL = 100.0     # an instance goes when its bounds reach at least 1 m into the zone
ACTOR_TOL = 150.0    # an actor goes when its bounds reach at least 1.5 m into the zone
PIVOT_ONLY = ("Niagara", "Light", "Decal", "Sound", "Emitter")   # effects: their bounds are not their footprint
_MESH_BOX = {}


def _mesh_box(mesh):
    key = mesh.get_path_name()
    if key not in _MESH_BOX:
        b = mesh.get_bounding_box()
        _MESH_BOX[key] = (b.min.x, b.min.y, b.max.x, b.max.y)
    return _MESH_BOX[key]


def _box_hits(points_of, x0, y0, x1, y1, small, tol, step=150.0):
    """True if a grid over the box (x0..x1, y0..y1; points_of maps a local (x, y) to world) has a point at least tol
    inside the zone."""
    nx = max(1, min(24, int(math.ceil((x1 - x0) / step))))
    ny = max(1, min(24, int(math.ceil((y1 - y0) / step))))
    for i in range(nx + 1):
        for j in range(ny + 1):
            wx, wy = points_of(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny)
            if in_zone(wx, wy, small=small, margin=-tol):
                return True
    return False


def instance_in_zone(mesh, t):
    """Instance bounds (mesh box under the instance transform) overlap the zone by INST_TOL or more."""
    x0, y0, x1, y1 = _mesh_box(mesh)
    p = t.translation
    rad = math.hypot(max(abs(x0), abs(x1)) * abs(t.scale3d.x), max(abs(y0), abs(y1)) * abs(t.scale3d.y))
    if not in_zone(p.x, p.y, small=True, margin=rad):
        return False
    if in_zone(p.x, p.y, small=True):
        return True

    def to_world(lx, ly):
        w = t.transform_location(unreal.Vector(lx, ly, 0.0))
        return w.x, w.y
    return _box_hits(to_world, x0, y0, x1, y1, True, INST_TOL)


def actor_in_zone(a, cls):
    loc = a.get_actor_location()
    if any(k in cls for k in PIVOT_ONLY) or isinstance(a, unreal.Light):
        return in_zone(loc.x, loc.y, small=True)
    origin, ext = a.get_actor_bounds(False)
    if ext.x > 3000 or ext.y > 3000:            # aggregates (instance owners, splines): pivot only
        return in_zone(loc.x, loc.y)
    if in_zone(loc.x, loc.y):
        return True
    if not in_zone(origin.x, origin.y, small=True, margin=math.hypot(ext.x, ext.y)):
        return False
    return _box_hits(lambda lx, ly: (lx, ly), origin.x - ext.x, origin.y - ext.y, origin.x + ext.x, origin.y + ext.y,
                     True, ACTOR_TOL)


def _own(a):
    """GSO_ actor, or a child / attached actor of one (BP child actors of the yard pieces)."""
    seen = 0
    while a is not None and seen < 8:
        if a.get_actor_label().startswith(G.PFX):
            return True
        nxt = None
        try:
            nxt = a.get_parent_actor()
        except Exception:
            pass
        if nxt is None:
            nxt = a.get_attach_parent_actor()
        a, seen = nxt, seen + 1
    return False


def foliage_in_zone():
    """[(foliage component, instance index)] inside the zone (reported only; foliage instances are not removed here)."""
    out = []
    for a in eas().get_all_level_actors():
        if not isinstance(a, unreal.InstancedFoliageActor):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or comp.get_instance_count() == 0:
                continue
            for i in comp.get_instances_overlapping_sphere(ZONE_SPHERE[0], ZONE_SPHERE[1], True):
                if instance_in_zone(mesh, comp.get_instance_transform(i, True)):
                    out.append((comp.get_name(), i))
    return out


def collect():
    """Everything the gas works replaces: (actors, instances, decals, moved) records; the live actor list is used,
    not the 2026-12-01 dump. Actors and instances go when their bounds reach into the zone (ACTOR_TOL / INST_TOL);
    effects, lights and decals by their pivot."""
    actors, instances, decals, moved = [], [], [], []
    labels_out = set()
    all_acts = eas().get_all_level_actors()
    for a in all_acts:
        label = a.get_actor_label()
        cls = a.get_class().get_name()
        if label.startswith(G.PFX) or _own(a):
            continue
        if isinstance(a, unreal.InstancedFoliageActor):
            continue
        is_light = isinstance(a, unreal.Light)
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or comp.get_instance_count() == 0:
                continue
            # only the instances near the site (a sphere round the whole works), then the exact zone test
            for i in sorted(comp.get_instances_overlapping_sphere(ZONE_SPHERE[0], ZONE_SPHERE[1], True)):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                if not instance_in_zone(mesh, t):
                    continue
                r = t.rotation.rotator()
                instances.append(dict(owner=label, comp=comp.get_name(), mesh=mesh.get_path_name(), i=i,
                                      loc=[p.x, p.y, p.z], rot=[r.roll, r.pitch, r.yaw],
                                      scale=[t.scale3d.x, t.scale3d.y, t.scale3d.z]))
        if label in KEEP_LABELS and not in_zone(*_xy(a), small=False, margin=-1500.0):
            continue
        loc = a.get_actor_location()
        if label in MOVE:
            moved.append(dict(label=label, cls=a.get_class().get_path_name(), **xf(a)))
            continue
        if isinstance(a, unreal.DecalActor):
            if in_zone(loc.x, loc.y, small=True):
                decals.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                                   **xf(a)))
            continue
        if any(k in cls for k in SKIP_CLS) or (is_light and not label.startswith("ATM_")):
            continue
        if label.startswith(("RY_", "AIRPAD_", "AirPatrol", "NAVFIX_", "BER_TankBlock_")):
            continue
        if a.get_components_by_class(unreal.InstancedStaticMeshComponent) and not a.get_components_by_class(
                unreal.SkeletalMeshComponent):
            if cls in ("Actor", "StaticMeshActor") or label.startswith(("BER_ISM", "FOOT_", "DET_I_", "RUBDECAL")):
                continue                   # instance owners: their instances are handled above
        if actor_in_zone(a, cls):
            actors.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                               **xf(a)))
            labels_out.add(label)
    for a in all_acts:
        label = a.get_actor_label()
        if label.startswith("NAVFIX_") and label[len("NAVFIX_"):] in labels_out:
            actors.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                               **xf(a)))
        elif label.startswith("BER_TankBlock_"):
            loc = a.get_actor_location()
            if math.hypot(*G.rel(loc.x, loc.y)) < CLEAR_RING:
                actors.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                                   **xf(a)))
    return actors, instances, decals, moved


def _xy(a):
    loc = a.get_actor_location()
    return loc.x, loc.y


def clear(report):
    actors, instances, decals, moved = collect()
    os.makedirs(OUT, exist_ok=True)
    path = OUT + "removed.json"
    rec = json.load(open(path)) if os.path.exists(path) else {"runs": []}
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    rec["runs"].append(dict(stamp=stamp, map=str(world().get_path_name()), actors=actors, instances=instances,
                            decals=decals, moved=moved))
    with open(path, "w") as f:
        json.dump(rec, f, indent=0)
    by_label = {a.get_actor_label(): a for a in eas().get_all_level_actors()}
    groups = {}
    for inst in instances:
        groups.setdefault((inst["owner"], inst["comp"]), []).append(inst["i"])
    n_inst = 0
    for (owner, comp_name), idx in groups.items():
        actor = by_label.get(owner)
        if actor is None:
            continue
        comp = next((c for c in actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
                     if c.get_name() == comp_name), None)
        if comp is None:
            continue
        actor.modify()
        comp.modify()
        for i in sorted(set(idx), reverse=True):        # descending: removal shifts the indices above
            if comp.remove_instance(i):
                n_inst += 1
    n_act = 0
    for e in actors + decals:
        a = by_label.get(e["label"])
        if a is not None and eas().destroy_actor(a):
            n_act += 1
    report["cleared"] = dict(actors=len(actors), decals=len(decals), instances=n_inst, record=path, run=stamp,
                             actor_labels=sorted(e["label"] for e in actors))
    return by_label


def move_fire(report, z_grade):
    rows = []
    for a in eas().get_all_level_actors():
        label = a.get_actor_label()
        if label in MOVE:
            x, y, dz = MOVE[label]
            wx, wy = W((x, y))
            a.modify()
            a.set_actor_location(unreal.Vector(wx, wy, z_grade + G.fill_cm(x, y) + dz), False, False)
            rows.append(label)
    report["moved"] = rows


# ------------------------------------------------------------------ 3. landscape
def _region(land):
    info = [int(v) for v in unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land).split()]
    gx0, gy0, gx1, gy1 = info[:4]
    inv = land.get_actor_transform().inverse()
    lo = inv.transform_location(unreal.Vector(G.C[0] - 7900.0, G.C[1] - 4300.0, 0))
    hi = inv.transform_location(unreal.Vector(G.C[0] + 4100.0, G.C[1] + 6800.0, 0))
    i0, i1 = max(gx0, int(math.floor(min(lo.x, hi.x)))), min(gx1, int(math.ceil(max(lo.x, hi.x))))
    j0, j1 = max(gy0, int(math.floor(min(lo.y, hi.y)))), min(gy1, int(math.ceil(max(lo.y, hi.y))))
    return i0, j0, i1, j1


def _layers(land):
    tl = land.get_editor_property("target_layers")
    keys = list(tl.keys())
    return [str(k) for k in keys], [tl[k].get_editor_property("layer_info_obj") for k in keys]


def _read(path, n, fmt):
    return list(struct.unpack("<%d%s" % (n, fmt), open(path, "rb").read()))


def _noise(x, y):
    """Cheap smooth value noise, about -1..1 (deterministic)."""
    s = math.sin(x * 0.0021 + 1.7) * math.cos(y * 0.0017 - 0.4) + 0.5 * math.sin((x + y) * 0.0053 + 2.1)
    return max(-1.0, min(1.0, s / 1.3))


def landscape(report):
    land = land_actor()
    names, infos = _layers(land)
    i0, j0, i1, j1 = _region(land)
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    os.makedirs(LAND, exist_ok=True)
    meta_path = LAND + "orig_meta.json"
    meta = dict(i0=i0, j0=j0, i1=i1, j1=j1, layers=names)
    lib = unreal.RTSShortsLandscapeLibrary
    cur_h, cur_l = LAND + "cur_height.r16", [LAND + "cur_%s.r8" % n for n in names]
    assert lib.export_landscape_region(land, i0, j0, i1, j1, cur_h, infos, cur_l), "export failed"
    orig_h, orig_l = LAND + "orig_height.r16", [LAND + "orig_%s.r8" % n for n in names]
    new_h, new_l = LAND + "new_height.r16", [LAND + "new_%s.r8" % n for n in names]
    if not os.path.exists(meta_path):
        for s, d in [(cur_h, orig_h)] + list(zip(cur_l, orig_l)):
            open(d, "wb").write(open(s, "rb").read())
        json.dump(meta, open(meta_path, "w"))
        report["land_orig"] = "exported now"
    else:
        old = json.load(open(meta_path))
        assert old == meta, ("region or layers changed since the originals were taken", old, meta)
        same_orig = open(cur_h, "rb").read() == open(orig_h, "rb").read()
        same_new = os.path.exists(new_h) and open(cur_h, "rb").read() == open(new_h, "rb").read()
        report["land_orig"] = "kept (current = %s)" % ("orig" if same_orig else "new" if same_new else "OTHER")
        if not same_orig and not same_new:
            stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
            for p in [orig_h] + orig_l:
                os.replace(p, p.replace("orig_", "orig_replaced_%s_" % stamp))
            for s, d in [(cur_h, orig_h)] + list(zip(cur_l, orig_l)):
                open(d, "wb").write(open(s, "rb").read())
            report["land_orig"] = "map region changed since the originals: re-taken (old kept as orig_replaced_*)"
    H = _read(orig_h, nx * ny, "H")
    Lw = {n: _read(p, nx * ny, "B") for n, p in zip(names, orig_l)}
    ltf = land.get_actor_transform()
    sz, tz = ltf.scale3d.z, ltf.translation.z

    def z_of(h):
        return (h - 32768) * sz / 128.0 + tz

    def h_of(z):
        return int(round((z - tz) * 128.0 / sz + 32768))

    pos = []
    ring = []
    for j in range(ny):
        for i in range(nx):
            wp = ltf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            p = G.rel(wp.x, wp.y)
            pos.append(p)
            if math.hypot(*p) < 3200.0:
                ring.append(z_of(H[j * nx + i]))
    ring.sort()
    z0 = ring[len(ring) // 2]
    STATE["z0"] = z0
    want = {  # target layer weights (0-255) by surface
        "fill": dict(BerlinRubble=185, BerlinAsh=70),
        "basin": dict(BerlinAsh=130, BerlinMud=75, BerlinRubble=50),
        "yard": dict(BerlinAsh=150, BerlinRubble=80, BerlinCobble=25),
        "road": dict(BerlinCobble=185, BerlinAsh=70),
    }
    newH = list(H)
    newL = {n: list(v) for n, v in Lw.items()}
    changed = 0
    for k, (x, y) in enumerate(pos):
        r = math.hypot(x, y)
        w = G.flat_weight(x, y)
        f = G.fill_cm(x, y)
        z = z_of(H[k])
        nz = z * (1 - w) + z0 * w + f
        hv = h_of(nz)
        if hv != H[k]:
            changed += 1
        newH[k] = hv
        # paint
        road_d = min(G.poly_dist((x, y), G.ROAD[:2]), G.poly_dist((x, y), G.ROAD[3:]))
        m_road = 0.0 if r < G.R_WALL else 1.0 - G.smooth((road_d - G.ROAD_HALF) / 220.0)
        if f > 5.0:
            tgt, m = want["fill"], 1.0
        elif r < G.R_WALL:
            tgt, m = want["basin"], 1.0
        else:
            tgt, m = want["yard"], w
        if m_road > 0:
            mix = {n: tgt.get(n, 0) * (1 - m_road) + want["road"].get(n, 0) * m_road for n in names}
            tgt, m = mix, max(m, m_road)
        if m <= 0:
            continue
        nn = _noise(x + G.C[0], y + G.C[1])
        tgt = dict(tgt)
        if "BerlinRubble" in tgt and "BerlinAsh" in tgt:
            d = 35.0 * nn
            tgt["BerlinRubble"] = max(0.0, tgt["BerlinRubble"] + d)
            tgt["BerlinAsh"] = max(0.0, tgt["BerlinAsh"] - d)
        total_orig = sum(Lw[n][k] for n in names) or 255
        vals = {n: Lw[n][k] * (1 - m) + tgt.get(n, 0) * m for n in names}
        s = sum(vals.values()) or 1.0
        ints = {n: int(round(v * total_orig / s)) for n, v in vals.items()}
        drift = total_orig - sum(ints.values())
        top = max(ints, key=ints.get)
        ints[top] = max(0, min(255, ints[top] + drift))
        for n in names:
            newL[n][k] = max(0, min(255, ints[n]))
    open(new_h, "wb").write(struct.pack("<%dH" % (nx * ny), *newH))
    for n, p in zip(names, new_l):
        open(p, "wb").write(struct.pack("<%dB" % (nx * ny), *newL[n]))
    if report.get("land_orig", "").endswith("= new)"):
        ok = True
    else:
        ok = lib.import_landscape_region(land, i0, j0, i1, j1, new_h, infos, new_l)
    report["landscape"] = dict(region=[i0, j0, i1, j1], z0=round(z0, 1), vertices_changed=changed, import_ok=ok,
                               layers=names)
    assert ok, "landscape import failed"
    return z0


# ------------------------------------------------------------------ 4. frame, basin, bell
def frame_kit(z0, report):
    steel = [STEEL]
    rows = []
    rows.append(mesh_actor(kit("SM_GSO_FrameStanding"), "Frame_Standing", (*G.C, z0), materials=steel))
    rows.append(mesh_actor(kit("SM_GSO_FrameBroken"), "Frame_Broken", (*G.C, z0), nav=False, collision=False,
                           materials=steel))
    rows.append(mesh_actor(kit("SM_GSO_Walkway"), "OP_Walkway", (*G.C, z0), nav=False, collision=False,
                           materials=steel))
    n = 0
    for k in range(G.N_COL):
        if k in G.BREACH_BAYS:
            continue
        v = "ABC"[k % 3]
        mesh_actor(kit("SM_GSO_BasinWall_" + v), "Basin_Wall_%02d" % k, (*G.C, z0), yaw=G.bay_centre(k),
                   materials=[RUIN_WALL_MI, RUIN_RUBBLE_MI])
        n += 1
    ends = 0
    for k in G.BREACH_BAYS:
        for side, i in ((-1, k), (1, (k + 1) % G.N_COL)):
            if side == 1 and ((k + 1) % G.N_COL) in [b for b in G.BREACH_BAYS]:
                continue                     # shared column of the two WSW bays: one pile
            a = G.col_angle(i)
            mesh_actor(kit("SM_GSO_BreachRubble"), "Basin_BreachRubble_%02d_%d" % (k, side + 1), (*G.C, z0),
                       yaw=a + side * 3.0, nav=False, collision=False, materials=[RUIN_WALL_MI, RUIN_RUBBLE_MI])
            ends += 1
    mesh_actor(kit("SM_GSO_BellHalf"), "Bell_Half", (*G.C, z0), materials=steel)
    mesh_actor(kit("SM_GSO_BellCrown"), "Bell_Crown", (*G.C, z0), nav=False, collision=False, materials=steel)
    mesh_actor(kit("SM_GSO_RubbleFill"), "Basin_RubbleFill", (*G.C, z0), nav=False, collision=False,
               materials=[RUIN_RUBBLE_MI, STEEL])
    fallen = []
    for i, base, bz, d, ln in G.fallen():
        bx, by = W(base)
        tx, ty = W(G.pol(d, ln, base))
        zb, zt = ground(bx, by), ground(tx, ty)
        z_start = (z0 if math.hypot(*base) < G.FLAT_R else zb) + bz
        pitch = math.degrees(math.atan2(zt - z_start, ln))
        mesh_actor(kit("SM_GSO_FallenColumn_%02d" % i), "Fallen_Column_%02d" % i, (bx, by, z_start), yaw=d,
                   pitch=pitch, nav=False, collision=False, materials=steel)
        fallen.append([i, round(pitch, 1), round(zt - z0)])
    report["kit"] = dict(wall_bays=n, breach_piles=ends, fallen=fallen)


def frame_proxies(z0, report):
    """Engine cubes for the nav-relevant parts only (footings, basin wall chords, bell wall chords)."""
    for i in range(G.N_COL):
        x, y = W(G.pol(G.col_angle(i), G.R_COL))
        mesh_actor(CUBE, "Proxy_Footing_%02d" % i, (x, y, z0 + G.FOOT_H / 2), yaw=G.col_angle(i),
                   scale=(G.FOOT / 100.0, G.FOOT / 100.0, G.FOOT_H / 100.0))
    half = 180.0 / G.N_COL
    for k in range(G.N_COL):
        if k in G.BREACH_BAYS:
            continue
        a = G.bay_centre(k)
        chord = 2 * G.R_WALL * math.sin(math.radians(half))
        x, y = W(G.pol(a, G.R_WALL * math.cos(math.radians(half))))
        mesh_actor(CUBE, "Proxy_Wall_%02d" % k, (x, y, z0 + G.WALL_H / 2 - 20.0), yaw=a + 90.0,
                   scale=(chord / 100.0 + 0.3, G.WALL_T / 100.0, (G.WALL_H + 40.0) / 100.0))
    a0, a1 = G.BELL_OPEN[1], G.BELL_OPEN[0] + 360.0
    n = 10
    step = (a1 - a0) / n
    for k in range(n):
        a = a0 + step * (k + 0.5)
        chord = 2 * G.BELL_R * math.sin(math.radians(step / 2))
        x, y = W(G.pol(a, G.BELL_R * math.cos(math.radians(step / 2))))
        mesh_actor(CUBE, "Proxy_Bell_%02d" % k, (x, y, z0 + G.BELL_WALL_H / 2), yaw=a + 90.0,
                   scale=(chord / 100.0 + 0.2, 0.3, G.BELL_WALL_H / 100.0))
    report["proxies"] = "footings 16, wall bays %d, bell chords %d" % (G.N_COL - len(G.BREACH_BAYS), n)


# ------------------------------------------------------------------ 5. yard (existing assets)
YARD_PIECES = [  # label, asset, rel x, rel y, yaw. Ruin kit sizes (gasometer_probe.py 2026-12-01): E5 shell 10.6 x 12.6 x
    # 4.9 m, B4 firewall 4.7 x 13 x 17 m. Retort house = 2 shells in a row along X (26 m with the gable), concept 30 x 14 m.
    ("Retort_Shell_S", RUIN + "BP_BerlinRuin_E5_Shell1St_A", -1080.0, -6300.0, 0.0),
    ("Retort_Shell_N", RUIN + "BP_BerlinRuin_E5_Shell1St_B", -10.0, -6300.0, 180.0),
    ("Retort_Gable", RUIN + "BP_BerlinRuin_B4_Firewall", 770.0, -6300.0, 0.0),
]
CHIMNEY_SCALE = (1.6, 1.6, 3.75)     # BP_Dest_PostApo_Chimney is 3.8 x 3.8 x 8 m: -> 6 m base, 30 m tall (concept 30 m)


def yard(z0, report):
    rows = []
    for label, path, x, y, yaw in YARD_PIECES:
        if not exists(path):
            rows.append(label + " MISSING")
            continue
        wx, wy = W((x, y))
        spawn(load(path), "Yard_" + label, (wx, wy, ground(wx, wy)), (0.0, 0.0, yaw))
        rows.append(label)
    cx, cy = W(G.CHIMNEY["c"])
    ch = spawn(load(CHIMNEY_BP), "Yard_Chimney", (cx, cy, ground(cx, cy)), (0.0, 0.0, 20.0))
    ch.set_actor_scale3d(unreal.Vector(*CHIMNEY_SCALE))
    hx, hy = W(G.COAL)
    spawn(load(HEAP_L), "Yard_CoalHeap", (hx, hy, ground(hx, hy)), (0.0, 0.0, 35.0))
    (tx, ty), tyaw = W(G.T34[0]), G.T34[1]
    spawn(load(T34_BP), "Yard_T34Wreck", (tx, ty, ground(tx, ty)), (0.0, 0.0, tyaw))
    # existing steel-tower wrecks (DestroyedSteelTowers FBX, imported into the Gasometer folder) lying in the tangle
    for name, col, along, lateral, s in TOWER_DRESS:
        path = kit(name)
        if not exists(path):
            rows.append(name + " MISSING")
            continue
        i, base, bz, d, ln = next(f for f in G.fallen() if f[0] == col)
        p = G.pol(d + 90.0, lateral, G.pol(d, along if along > 0 else ln - along, base))
        wx, wy = W(p)
        mesh_actor(path, "Tangle_" + name[3:], (wx, wy, ground(wx, wy) - 15.0), yaw=d, scale=(s, s, s), nav=False,
                   collision=False)
        rows.append(name)
    report["yard"] = rows


TOWER_DRESS = [  # existing DestroyedSteelTowers wreck, fallen column it lies along, distance along it from the column
    # foot (negative = past the tip), lateral offset (+ = 90 deg clockwise from the fall direction), scale. LOD0 extents
    # (towers.json): 006 35.5 x 12.7 x 15.8 m (stub at +X), 009 28.5 x 10.9 x 14.8 m (stub at the pivot), 003 38.9 x
    # 23.7 x 26.3 m. All lie inside the 10 m wide tangle blockers.
    ("SM_GSO_Tower_006", 10, -100.0, -170.0, 0.7),
    ("SM_GSO_Tower_009", 11, 800.0, 30.0, 0.7),
    ("SM_GSO_Tower_003", 8, 600.0, -290.0, 0.5),
]


# ------------------------------------------------------------------ 6. nav blockers
def blocker(label, rel_c, yaw, length, width, z):
    cls = load(BLOCK_TANKS)
    x, y = W(rel_c)
    a = spawn(cls, "Nav_" + label, (x, y, z + 100.0), (0.0, 0.0, yaw), folder=G.FOLDER + "/Nav")
    a.set_actor_scale3d(unreal.Vector(length / 64.0, width / 64.0, 8.0))
    refresh_modifier(a)
    return a


def refresh_modifier(actor):
    """Re-registers the blocker after scaling, so its NavModifierComponent (area RTS_NavArea_BlockAllTanks) takes the
    scaled Box. Proven in the 2026-12-01 resume dry run: spawned at scale 1 and then scaled with set_actor_scale3d, the
    modifier kept its spawn-time box (a ~2 m patch at the pivot) through RebuildNavigation, and tanks drove through (the
    18 FAILs of the 11:36 run; re-setting the root scale did not help either). Toggling the Box's
    bCanEverAffectNavigation with set_editor_property (PostEditChange) re-adds the Box to the nav octree, and the modifier
    attached to it is gathered again with the scaled box. Don't edit the Box's own nav
    properties here: every construction rerun resets the earlier instance edits on a BP component. A map loaded from
    disk registers the saved scale anyway."""
    for box in actor.get_components_by_class(unreal.BoxComponent):
        box.set_editor_property("can_ever_affect_navigation", False)
        box.set_editor_property("can_ever_affect_navigation", True)


TANGLE_W = 1000.0     # fallen column + torn ring pieces (+-3.5 m) + tower wrecks


def blockers(z0, report):
    rows = []
    for i, base, bz, d, ln in G.fallen():
        start = 200.0
        c = G.pol(d, start + (ln + 300.0 - start) / 2.0, base)
        wx, wy = W(c)
        blocker("Tangle_%02d" % i, c, d, ln + 300.0 - start, TANGLE_W, min(ground(wx, wy), z0))
        rows.append("Tangle_%02d" % i)
    half = 180.0 / G.N_COL
    for k in G.BAYS_WSW:
        a = G.bay_centre(k)
        chord = 2 * G.R_WALL * math.sin(math.radians(half))
        blocker("WSW_Breach_%02d" % k, G.pol(a, G.R_WALL * math.cos(math.radians(half)) - 60.0), a + 90.0,
                chord + 300.0, 320.0, z0 + G.FILL_H)
        rows.append("WSW_Breach_%02d" % k)
    span = 2 * math.sqrt(G.R_WALL ** 2 - 150.0 ** 2)
    blocker("CaveMouth", (150.0, 0.0), 90.0, span, 300.0, z0)
    rows.append("CaveMouth")
    report["blockers"] = rows


# ------------------------------------------------------------------ 7. garrison
def garrison(z0, report):
    sx, sy = W(G.STRONGPOINT_AT)
    # spawn_actor_from_class(EnemyStrongpoint) asks the viewport for a placement point and crashes under -nullrhi
    # (proven 2026-12-01): copy the map's rail-yard strongpoint and reset everything but the class.
    src = next(a for a in eas().get_all_level_actors() if isinstance(a, unreal.EnemyStrongpoint)
               and a.get_actor_label() == "RY_Strongpoint")
    sp = eas().duplicate_actor(src, world(), unreal.Vector(0, 0, 0))
    sp.set_actor_location(unreal.Vector(sx, sy, z0), False, False)
    for prop, val in (("reinforcements", unreal.EnemyStrongpointReinforcements()),
                      ("trenches", unreal.EnemyStrongpointTrenches()), ("release", unreal.EnemyStrongpointRelease()),
                      ("timing", unreal.EnemyStrongpointTiming()), ("minimap", unreal.EnemyStrongpointMinimap()),
                      ("units_set_by_mission", False)):
        sp.set_editor_property(prop, val)
    tag(sp, "Strongpoint")
    sp.set_editor_property("strongpoint_id", "Gasometer")
    posts = []
    for post_id, (x, y, yaw), kind, sub in (("CaveSquad", G.SQUAD_POST, "squad", "SQUAD_RUS_MOSIN"),
                                            ("CaveMG", G.MG_POST, "squad", "SQUAD_RUS_MAXIM")):
        unit = unreal.EnemyPlacementUnit()
        unit.set_editor_property("kind", unreal.EnemyPlacementUnitKind.SQUAD)
        unit.set_editor_property("squad_subtype", getattr(unreal.SquadSubtype, sub))
        post = unreal.EnemyStrongpointPost()
        post.set_editor_property("post_id", post_id)
        px, py = x - G.STRONGPOINT_AT[0], y - G.STRONGPOINT_AT[1]
        post.set_editor_property("post", unreal.Transform(unreal.Vector(px, py, 0.0), unreal.Rotator(0.0, 0.0, yaw),
                                                          unreal.Vector(1, 1, 1)))
        post.set_editor_property("unit_options", [unit])
        post.set_editor_property("dig_in", False)
        post.set_editor_property("take_nearby_cover", False)
        posts.append(post)
    sp.set_editor_property("posts", posts)
    mx, my = W(G.MG_POST[:2])
    yaw = G.MG_POST[2]
    mesh_actor(MG_NEST, "MGNest", (mx, my, z0), yaw=yaw, nav=False)
    fx, fy = W((G.MG_POST[0] + math.cos(math.radians(yaw)) * 180.0, G.MG_POST[1] + math.sin(math.radians(yaw)) * 180.0))
    mesh_actor(SANDBAG_ARC, "MGNest_Sandbags", (fx, fy, z0), yaw=yaw, nav=False)
    report["garrison"] = dict(strongpoint="GSO_Strongpoint", id="Gasometer", posts=["CaveSquad Mosin", "CaveMG Maxim"],
                              owner_player=G.SOVIET, at=[round(sx), round(sy)])


# ------------------------------------------------------------------ entry
def place():
    report = {"cleared_own": clear_own(), "kit": have_kit()}
    clear(report)
    z0 = landscape(report)
    move_fire(report, z0)
    if have_kit():
        frame_kit(z0, report)
    else:
        frame_proxies(z0, report)
    yard(z0, report)
    blockers(z0, report)
    garrison(z0, report)
    report["z0"] = z0
    print(json.dumps(report, indent=1, default=str))
    with open(OUT + "place_report.json", "w") as f:
        json.dump(report, f, indent=1, default=str)
    return report
