"""Ger_Berlin cemetery POI ("Friedhof", owner's pick 2026-12-01) on the site of the removed gasometer.
Doc: Source/Docs/Environment/BerlinCemetery.md. Layout: cmt_layout.py. Set pieces + garrison only, no mission logic.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/cemetery")
    import cmt_place as cp; importlib.reload(cp)
    cp.place()        # every map edit; idempotent (deletes its own CMT_ actors first); saves NOTHING

What place() does, in order:
  1. deletes every CMT_ actor (folder Berlin/POI_Cemetery);
  2. clears the dress inside the wall rectangle + 3 m (actors, ISM/HISM instances, decals) and APPENDS the record to
     Saved/BerlinPOI/cemetery/removed.json; moves the smoulder fire ATM_Fire_3 / ATM_FireLight_3 into a shell crater
     (recorded as "moved");
  3. landscape: the gasometer's region (gasometer/land/orig_*, the ground before the gasometer was built) is the base:
     outside the wall it is restored as it was before the gasometer, inside it gets five shallow shell craters and the
     cemetery paint (grass/mud, gravel avenues, rubble in the craters and the chapel). Refuses to write when the
     region was edited by anything else since (current ground is neither gasometer-new, gasometer-orig nor
     cemetery-new);
  4. wall (church kit SM_Church_GraveWall_A/B + SM_Church_GatePost as the breach-wall Blueprints BP_CMT_11..13) with
     gates, breaches and infantry gaps;
  5. set pieces (chapel, obelisk, mausoleums, walled plots, family steles) and the headstone fields (BP_CMT_* natural
     cover: sockets, crushable stones, nav boxes);
  6. garrison: AEnemyStrongpoint "Cemetery" (player 2): Mosin squad in the chapel, Maxim on the main avenue behind the
     north gate, Mosin sentry in the NE walled plot (separate function: drop garrison() to place the set piece only).
Nav is rebuilt by the caller (one RebuildNavigation, then save).
"""
import datetime
import importlib
import json
import math
import os
import random
import struct
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/cemetery"
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import cmt_layout as Lay   # noqa: E402

importlib.reload(Lay)

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/cemetery/"
LAND = OUT + "land/"
GSO_LAND = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/gasometer/land/"
WALL_A = Lay.CHURCH + "/SM_Church_GraveWall_A"
WALL_B = Lay.CHURCH + "/SM_Church_GraveWall_B"
POST = Lay.CHURCH + "/SM_Church_GatePost"
SANDBAG_ARC = ("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/"
               "SM_Rus_Sandbag_LongArc")
CLEAR_PAD = 300.0
FIRE_LABELS = {"ATM_Fire_3": 18.0, "ATM_FireLight_3": 278.0}    # dz over the crater floor
SKIP_CLS = ("Landscape", "Volume", "Strongpoint", "Spawner", "Route", "Mission", "Trigger", "Supply", "PlayerStart",
            "Recast", "Navigation", "WorldSettings", "Fog", "Sky", "PostProcess", "Brush", "Info", "Manager", "Spline",
            "Camera", "Reflection", "Directional", "Atmosphere", "Cloud", "Placement", "Train", "Rail", "AirPatrol")
PIVOT_ONLY = ("Niagara", "Light", "Decal", "Sound", "Emitter")
INST_TOL = 100.0
ACTOR_TOL = 150.0
STATE = {}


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


def land_actor():
    return [a for a in eas().get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)][0]


def W(p):
    return Lay.world(p)


def xf(actor):
    loc, rot, s = actor.get_actor_location(), actor.get_actor_rotation(), actor.get_actor_scale3d()
    return dict(loc=[round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)],
                rot=[round(rot.roll, 2), round(rot.pitch, 2), round(rot.yaw, 2)], scale=[s.x, s.y, s.z])


def tag(actor, label, folder):
    actor.set_actor_label(Lay.PFX + label)
    actor.set_folder_path(folder)
    return actor


def spawn(asset, label, rel_xy, yaw=0.0, folder=Lay.FOLDER, dz=0.0, scale=None):
    x, y = W(rel_xy)
    z = gz(rel_xy) + dz
    actor = eas().spawn_actor_from_object(asset, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
    if actor is None:
        raise RuntimeError("spawn failed for " + label)
    if scale is not None:
        actor.set_actor_scale3d(unreal.Vector(*scale))
    return tag(actor, label, folder)


def mesh_actor(path, label, rel_xy, yaw=0.0, folder=Lay.FOLDER, scale=None, nav=True, dz=0.0):
    a = spawn(load(path), label, rel_xy, yaw, folder, dz, scale)
    a.static_mesh_component.set_editor_property("can_ever_affect_navigation", bool(nav))
    return a


def bp(piece):
    return load(Lay.HOME + "/BP_CMT_" + piece)


# ------------------------------------------------------------------ 1. own actors
def clear_own():
    n = 0
    for a in eas().get_all_level_actors():
        if a.get_actor_label().startswith(Lay.PFX):
            eas().destroy_actor(a)
            n += 1
    return n


# ------------------------------------------------------------------ 2. clearing
def in_zone(x, y, margin=0.0):
    """world (x, y) inside the wall rectangle + CLEAR_PAD (+ margin)."""
    p = Lay.rel(x, y)
    pad = CLEAR_PAD + margin
    return Lay.X0 - pad <= p[0] <= Lay.X1 + pad and Lay.Y0 - pad <= p[1] <= Lay.Y1 + pad


_MESH_BOX = {}


def _mesh_box(mesh):
    key = mesh.get_path_name()
    if key not in _MESH_BOX:
        b = mesh.get_bounding_box()
        _MESH_BOX[key] = (b.min.x, b.min.y, b.max.x, b.max.y)
    return _MESH_BOX[key]


def _box_hits(points_of, x0, y0, x1, y1, tol, step=150.0):
    nx = max(1, min(24, int(math.ceil((x1 - x0) / step))))
    ny = max(1, min(24, int(math.ceil((y1 - y0) / step))))
    for i in range(nx + 1):
        for j in range(ny + 1):
            wx, wy = points_of(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny)
            if in_zone(wx, wy, margin=-tol):
                return True
    return False


def instance_in_zone(mesh, t):
    x0, y0, x1, y1 = _mesh_box(mesh)
    p = t.translation
    rad = math.hypot(max(abs(x0), abs(x1)) * abs(t.scale3d.x), max(abs(y0), abs(y1)) * abs(t.scale3d.y))
    if not in_zone(p.x, p.y, margin=rad):
        return False
    if in_zone(p.x, p.y, margin=-INST_TOL):
        return True

    def to_world(lx, ly):
        w = t.transform_location(unreal.Vector(lx, ly, 0.0))
        return w.x, w.y
    return _box_hits(to_world, x0, y0, x1, y1, INST_TOL)


def actor_in_zone(a, cls):
    loc = a.get_actor_location()
    if any(k in cls for k in PIVOT_ONLY) or isinstance(a, unreal.Light):
        return in_zone(loc.x, loc.y)
    origin, ext = a.get_actor_bounds(False)
    if ext.x > 3000 or ext.y > 3000:            # aggregates (instance owners, pole lines): pivot only
        return in_zone(loc.x, loc.y)
    if in_zone(loc.x, loc.y, margin=-ACTOR_TOL):
        return True
    if not in_zone(origin.x, origin.y, margin=math.hypot(ext.x, ext.y)):
        return False
    return _box_hits(lambda lx, ly: (lx, ly), origin.x - ext.x, origin.y - ext.y, origin.x + ext.x, origin.y + ext.y,
                     ACTOR_TOL)


def _own(a):
    seen = 0
    while a is not None and seen < 8:
        if a.get_actor_label().startswith(Lay.PFX):
            return True
        nxt = None
        try:
            nxt = a.get_parent_actor()
        except Exception:  # noqa: BLE001
            pass
        if nxt is None:
            nxt = a.get_attach_parent_actor()
        a, seen = nxt, seen + 1
    return False


def collect():
    actors, instances, decals = [], [], []
    cx, cy = W(((Lay.X0 + Lay.X1) / 2, (Lay.Y0 + Lay.Y1) / 2))
    sphere = (unreal.Vector(cx, cy, 0.0), math.hypot(Lay.X1 - Lay.X0, Lay.Y1 - Lay.Y0) / 2 + CLEAR_PAD + 2000.0)
    for a in eas().get_all_level_actors():
        label = a.get_actor_label()
        cls = a.get_class().get_name()
        if label.startswith(Lay.PFX) or _own(a) or isinstance(a, unreal.InstancedFoliageActor):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or comp.get_instance_count() == 0:
                continue
            for i in sorted(comp.get_instances_overlapping_sphere(sphere[0], sphere[1], True)):
                t = comp.get_instance_transform(i, True)
                if not instance_in_zone(mesh, t):
                    continue
                p, r = t.translation, t.rotation.rotator()
                instances.append(dict(owner=label, comp=comp.get_name(), mesh=mesh.get_path_name(), i=i,
                                      loc=[p.x, p.y, p.z], rot=[r.roll, r.pitch, r.yaw],
                                      scale=[t.scale3d.x, t.scale3d.y, t.scale3d.z]))
        if label in FIRE_LABELS:
            continue
        loc = a.get_actor_location()
        if isinstance(a, unreal.DecalActor):
            if in_zone(loc.x, loc.y):
                decals.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                                   **xf(a)))
            continue
        if any(k in cls for k in SKIP_CLS) or (isinstance(a, unreal.Light) and not label.startswith("ATM_")):
            continue
        if label.startswith(("RY_", "AIRPAD_", "AirPatrol", "BerlinPatrol")):
            continue
        if a.get_components_by_class(unreal.InstancedStaticMeshComponent) and not a.get_components_by_class(
                unreal.SkeletalMeshComponent):
            if cls in ("Actor", "StaticMeshActor") or label.startswith(("BER_ISM", "FOOT_", "DET_I_", "RUBDECAL")):
                continue
        if actor_in_zone(a, cls):
            actors.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                               **xf(a)))
    return actors, instances, decals


def clear(report):
    actors, instances, decals = collect()
    os.makedirs(OUT, exist_ok=True)
    path = OUT + "removed.json"
    rec = json.load(open(path)) if os.path.exists(path) else {"runs": []}
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    moved = [dict(label=a.get_actor_label(), cls=a.get_class().get_path_name(), **xf(a))
             for a in eas().get_all_level_actors() if a.get_actor_label() in FIRE_LABELS]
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
        for i in sorted(set(idx), reverse=True):
            if comp.remove_instance(i):
                n_inst += 1
    n_act = 0
    for e in actors + decals:
        a = by_label.get(e["label"])
        if a is not None and eas().destroy_actor(a):
            n_act += 1
    report["cleared"] = dict(actors=len(actors), decals=len(decals), instances=n_inst, destroyed=n_act, record=path,
                             run=stamp, actor_labels=sorted(e["label"] for e in actors))


def move_fire(report):
    c, rad, depth = Lay.CRATERS[Lay.FIRE_CRATER]
    rows = []
    for a in eas().get_all_level_actors():
        label = a.get_actor_label()
        if label in FIRE_LABELS:
            x, y = W(c)
            a.modify()
            a.set_actor_location(unreal.Vector(x, y, gz(c) + FIRE_LABELS[label]), False, False)
            rows.append(label)
    report["moved_fire"] = rows


# ------------------------------------------------------------------ 3. landscape
def _layers(land):
    tl = land.get_editor_property("target_layers")
    keys = list(tl.keys())
    return [str(k) for k in keys], [tl[k].get_editor_property("layer_info_obj") for k in keys]


def _read(path, n, fmt):
    return list(struct.unpack("<%d%s" % (n, fmt), open(path, "rb").read()))


def _noise(x, y):
    s = math.sin(x * 0.0021 + 1.7) * math.cos(y * 0.0017 - 0.4) + 0.5 * math.sin((x + y) * 0.0053 + 2.1)
    return max(-1.0, min(1.0, s / 1.3))


def _smooth(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def _surface(p):
    """(target weights, mix 0..1) of the cemetery paint at rel p; mix 0 = keep the pre-gasometer ground."""
    edge = min(p[0] - Lay.X0, Lay.X1 - p[0], p[1] - Lay.Y0, Lay.Y1 - p[1])      # > 0 inside the wall line
    if edge < -250.0:
        return None, 0.0
    m = _smooth((edge + 250.0) / 400.0)
    tgt = dict(BerlinScrub=115.0, BerlinMud=85.0, BerlinAsh=55.0)
    ave = Lay.avenue_dist(p)
    if Lay.inside_wall(p):
        a = 1.0 - _smooth((ave + 40.0) / 140.0)
        if a > 0:
            tgt = {k: tgt.get(k, 0) * (1 - a) + v * a for k, v in
                   dict(BerlinCobble=140.0, BerlinAsh=80.0, BerlinMud=35.0, BerlinScrub=0.0).items()}
        for c, rad, _ in Lay.CRATERS:
            r = math.hypot(p[0] - c[0], p[1] - c[1]) / rad
            if r < 1.35:
                k = 1.0 - _smooth((r - 0.9) / 0.45)
                tgt = {n: tgt.get(n, 0) * (1 - k) + v * k for n, v in
                       dict(BerlinRubble=105.0, BerlinAsh=100.0, BerlinMud=50.0, BerlinScrub=0.0,
                            BerlinCobble=0.0).items()}
        (cx, cy), _ = Lay.CHAPEL
        if abs(p[0] - cx) < 720 and abs(p[1] - cy) < 380:
            tgt = dict(BerlinRubble=125.0, BerlinAsh=130.0)
    return tgt, m


def landscape(report):
    land = land_actor()
    names, infos = _layers(land)
    meta = json.load(open(GSO_LAND + "orig_meta.json"))
    assert meta["layers"] == names, ("layer order changed", meta["layers"], names)
    i0, j0, i1, j1 = meta["i0"], meta["j0"], meta["i1"], meta["j1"]
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    os.makedirs(LAND, exist_ok=True)
    lib = unreal.RTSShortsLandscapeLibrary
    cur_h, cur_l = LAND + "cur_height.r16", [LAND + "cur_%s.r8" % n for n in names]
    assert lib.export_landscape_region(land, i0, j0, i1, j1, cur_h, infos, cur_l), "export failed"
    new_h, new_l = LAND + "new_height.r16", [LAND + "new_%s.r8" % n for n in names]
    cur = open(cur_h, "rb").read()
    state = ("gasometer-new" if cur == open(GSO_LAND + "new_height.r16", "rb").read() else
             "gasometer-orig" if cur == open(GSO_LAND + "orig_height.r16", "rb").read() else
             "cemetery-new" if os.path.exists(new_h) and cur == open(new_h, "rb").read() else "OTHER")
    report["land_before"] = state
    if state == "OTHER":
        raise RuntimeError("landscape region edited by something else since the gasometer / cemetery: not overwritten "
                           "(compare Saved/BerlinPOI/cemetery/land/cur_* with gasometer/land/orig_*)")
    H = _read(GSO_LAND + "orig_height.r16", nx * ny, "H")
    Lw = {n: _read(GSO_LAND + "orig_%s.r8" % n, nx * ny, "B") for n in names}
    ltf = land.get_actor_transform()
    sz, tz = ltf.scale3d.z, ltf.translation.z
    newH = list(H)
    newL = {n: list(v) for n, v in Lw.items()}
    changed = 0
    for j in range(ny):
        for i in range(nx):
            k = j * nx + i
            wp = ltf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            p = Lay.rel(wp.x, wp.y)
            if Lay.inside_wall(p, inset=100.0):
                dz = Lay.crater_delta(p)
                if dz:
                    newH[k] = max(0, min(65535, int(round(H[k] + dz * 128.0 / sz))))
                    changed += 1
            tgt, m = _surface(p)
            if m <= 0:
                continue
            nn = _noise(wp.x, wp.y)
            tgt = dict(tgt)
            if "BerlinScrub" in tgt and "BerlinMud" in tgt:
                d = 30.0 * nn
                tgt["BerlinScrub"] = max(0.0, tgt["BerlinScrub"] + d)
                tgt["BerlinMud"] = max(0.0, tgt["BerlinMud"] - d)
            total = sum(Lw[n][k] for n in names) or 255
            vals = {n: Lw[n][k] * (1 - m) + tgt.get(n, 0) * m for n in names}
            s = sum(vals.values()) or 1.0
            ints = {n: int(round(v * total / s)) for n, v in vals.items()}
            top = max(ints, key=ints.get)
            ints[top] = max(0, min(255, ints[top] + total - sum(ints.values())))
            for n in names:
                newL[n][k] = max(0, min(255, ints[n]))
    open(new_h, "wb").write(struct.pack("<%dH" % (nx * ny), *newH))
    for n, p in zip(names, new_l):
        open(p, "wb").write(struct.pack("<%dB" % (nx * ny), *newL[n]))
    STATE.update(H=newH, i0=i0, j0=j0, nx=nx, ny=ny, inv=ltf.inverse(), sz=sz, tz=tz)
    ok = True if state == "cemetery-new" else lib.import_landscape_region(land, i0, j0, i1, j1, new_h, infos, new_l)
    report["landscape"] = dict(region=[i0, j0, i1, j1], crater_vertices=changed, import_ok=bool(ok), layers=names)
    assert ok, "landscape import failed"


def gz(p):
    """New ground height (cm) at rel p, bilinear on the computed region (traces outside it)."""
    g = STATE
    if "H" not in g:
        load_new_heights()
    x, y = W(p)
    lp = g["inv"].transform_location(unreal.Vector(x, y, 0))
    fi, fj = lp.x - g["i0"], lp.y - g["j0"]
    i, j = int(math.floor(fi)), int(math.floor(fj))
    if i < 0 or j < 0 or i + 1 >= g["nx"] or j + 1 >= g["ny"]:
        return trace_ground(x, y)
    ti, tj = fi - i, fj - j

    def z(ii, jj):
        return (g["H"][jj * g["nx"] + ii] - 32768) * g["sz"] / 128.0 + g["tz"]
    return (z(i, j) * (1 - ti) + z(i + 1, j) * ti) * (1 - tj) + (z(i, j + 1) * (1 - ti) + z(i + 1, j + 1) * ti) * tj


def trace_ground(x, y):
    """Landscape height at world (x, y), ignoring every other hit (outside the stored region)."""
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


def load_new_heights():
    land = land_actor()
    meta = json.load(open(GSO_LAND + "orig_meta.json"))
    i0, j0, i1, j1 = meta["i0"], meta["j0"], meta["i1"], meta["j1"]
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    ltf = land.get_actor_transform()
    STATE.update(H=_read(LAND + "new_height.r16", nx * ny, "H"), i0=i0, j0=j0, nx=nx, ny=ny, inv=ltf.inverse(),
                 sz=ltf.scale3d.z, tz=ltf.translation.z)


def footprint_z(piece, c, yaw):
    """Lowest ground under the piece's footprint corners and centre, so no edge floats."""
    hx, hy = Lay.HALF[piece]
    a = math.radians(yaw)
    zs = [gz(c)]
    for sx, sy in ((1, 1), (1, -1), (-1, -1), (-1, 1)):
        lx, ly = sx * hx * 0.8, sy * hy * 0.8
        zs.append(gz((c[0] + lx * math.cos(a) - ly * math.sin(a), c[1] + lx * math.sin(a) + ly * math.cos(a))))
    return min(zs)


# ------------------------------------------------------------------ 4. wall
def wall(report):
    rnd = random.Random(1871)
    folder = Lay.FOLDER + "/Wall"
    # Breach-wall Blueprints (cmt_wall_breach.py, 2026-12-02): every tank class drives through, infantry are kept out.
    wa, wb, post = bp("11_GraveWall_A"), bp("12_GraveWall_B"), bp("13_GatePost")
    pieces = posts = 0
    for side, (p0, p1) in Lay.SIDES.items():
        ln = math.dist(p0, p1)
        yaw = math.degrees(math.atan2(p1[1] - p0[1], p1[0] - p0[0]))
        ops = sorted(Lay.OPENINGS.get(side, []))
        runs, cur = [], 0.0
        for s0, s1, kind in ops:
            runs.append((cur, s0, kind))
            cur = s1
        runs.append((cur, ln, None))
        for s0, s1, end_kind in runs:
            if s1 - s0 < 50.0:
                continue
            n = max(1, int(round((s1 - s0) / 400.0)))
            seg = (s1 - s0) / n
            for k in range(n):
                s = s0 + (k + 0.5) * seg
                at_breach = (k == n - 1 and end_kind == "breach") or (k == 0 and any(
                    abs(o[1] - s0) < 1 and o[2] == "breach" for o in ops))
                broken = at_breach or rnd.random() < 0.18
                x, y = p0[0] + (p1[0] - p0[0]) * s / ln, p0[1] + (p1[1] - p0[1]) * s / ln
                a = spawn(wb if broken else wa, "Wall_%s_%02d" % (side, pieces), (x, y), yaw, folder,
                          dz=-3.0, scale=(seg / 400.0, 1.0, 1.0))
                pieces += 1
        for s0, s1, kind in ops:
            if kind != "gate":
                continue
            for s in (s0, s1):
                x, y = p0[0] + (p1[0] - p0[0]) * s / ln, p0[1] + (p1[1] - p0[1]) * s / ln
                spawn(post, "GatePost_%s_%d" % (side, posts), (x, y), yaw, folder, dz=-3.0)
                posts += 1
    for k, (x, y) in enumerate(((Lay.X1, Lay.Y0), (Lay.X1, Lay.Y1), (Lay.X0, Lay.Y1), (Lay.X0, Lay.Y0))):
        spawn(post, "CornerPost_%d" % k, (x, y), 0.0, folder, dz=-3.0)
    report["wall"] = dict(pieces=pieces, gate_posts=posts, openings=[(s, k, [round(v) for v in c], round(w))
                                                                      for s, k, c, w in Lay.openings_world()])


# ------------------------------------------------------------------ 5. set pieces + fields
def set_pieces(report):
    rows = {}

    def put(piece, label, c, yaw, folder):
        a = spawn(bp(piece), label, c, yaw, folder, dz=footprint_z(piece, c, yaw) - gz(c) - 3.0)
        rows[piece] = rows.get(piece, 0) + 1
        return a
    put("10_Chapel", "Chapel", Lay.CHAPEL[0], Lay.CHAPEL[1], Lay.FOLDER + "/Chapel")
    put("06_Obelisk", "Obelisk", Lay.OBELISK[0], Lay.OBELISK[1], Lay.FOLDER)
    for k, (piece, c, yaw) in enumerate(Lay.MAUSOLEUMS):
        put(piece, "Mausoleum_%d" % k, c, yaw, Lay.FOLDER + "/Mausoleums")
    for k, (piece, c, yaw) in enumerate(Lay.PLOTS):
        put(piece, "WalledPlot_%d" % k, c, yaw, Lay.FOLDER + "/Graves")
    for k, (c, yaw) in enumerate(Lay.STELES):
        put("03_FamilyStele", "Stele_%02d" % k, c, yaw, Lay.FOLDER + "/Graves")
    for k, (piece, c, yaw) in enumerate(Lay.toppled()):
        put(piece, "Toppled_%d" % k, c, yaw, Lay.FOLDER + "/Craters")
    for k, (piece, c, yaw) in enumerate(Lay.fields()):
        put(piece, "Row_%03d" % k, c, yaw, Lay.FOLDER + "/Graves/Rows")
    report["pieces"] = rows
    report["pieces_total"] = sum(rows.values())


# ------------------------------------------------------------------ 6. garrison
def garrison(report):
    sx, sy = W(Lay.STRONGPOINT_AT)
    src = next(a for a in eas().get_all_level_actors() if a.get_actor_label() == "RY_Strongpoint")
    sp = eas().duplicate_actor(src, world(), unreal.Vector(0, 0, 0))
    sp.set_actor_location(unreal.Vector(sx, sy, gz(Lay.STRONGPOINT_AT)), False, False)
    for prop, val in (("reinforcements", unreal.EnemyStrongpointReinforcements()),
                      ("trenches", unreal.EnemyStrongpointTrenches()), ("release", unreal.EnemyStrongpointRelease()),
                      ("timing", unreal.EnemyStrongpointTiming()), ("minimap", unreal.EnemyStrongpointMinimap()),
                      ("units_set_by_mission", False)):
        sp.set_editor_property(prop, val)
    tag(sp, "Strongpoint", Lay.FOLDER)
    sp.set_editor_property("strongpoint_id", "Cemetery")
    posts = []
    for post_id, (x, y, yaw), sub in Lay.POSTS:
        unit = unreal.EnemyPlacementUnit()
        unit.set_editor_property("kind", unreal.EnemyPlacementUnitKind.SQUAD)
        unit.set_editor_property("squad_subtype", getattr(unreal.SquadSubtype, sub))
        post = unreal.EnemyStrongpointPost()
        post.set_editor_property("post_id", post_id)
        px, py = x - Lay.STRONGPOINT_AT[0], y - Lay.STRONGPOINT_AT[1]
        post.set_editor_property("post", unreal.Transform(unreal.Vector(px, py, 0.0), unreal.Rotator(0.0, 0.0, yaw),
                                                          unreal.Vector(1, 1, 1)))
        post.set_editor_property("unit_options", [unit])
        post.set_editor_property("dig_in", False)
        post.set_editor_property("take_nearby_cover", True)
        posts.append(post)
    sp.set_editor_property("posts", posts)
    gx, gy, gyaw = next(p[1] for p in Lay.POSTS if p[0] == "GateMG")
    fx, fy = gx + math.cos(math.radians(gyaw)) * 180.0, gy + math.sin(math.radians(gyaw)) * 180.0
    mesh_actor(SANDBAG_ARC, "GateMG_Sandbags", (fx, fy), yaw=gyaw, nav=False, dz=-3.0)
    report["garrison"] = dict(strongpoint="CMT_Strongpoint", id="Cemetery", posts=[p[0] for p in Lay.POSTS],
                              owner_player=Lay.SOVIET, at=[round(sx), round(sy)])


# ------------------------------------------------------------------ entry
def place(with_garrison=True):
    report = {"cleared_own": clear_own()}
    clear(report)
    landscape(report)
    move_fire(report)
    wall(report)
    set_pieces(report)
    if with_garrison:
        garrison(report)
    os.makedirs(OUT, exist_ok=True)
    with open(OUT + "place_report.json", "w") as f:
        json.dump(report, f, indent=1, default=str)
    short = {k: v for k, v in report.items() if k != "cleared"}
    short["cleared"] = {k: v for k, v in report["cleared"].items() if k != "actor_labels"}
    print(json.dumps(short, default=str))
    return report
