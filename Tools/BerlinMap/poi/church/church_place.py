"""Ger_Berlin church POI, A "Hallenkirche - Gruftweg" (owner's pick 2026-12-01; doc Source/Docs/Environment/BerlinChurch.md,
concept Docs/Concepts/BerlinChurch/v01/BerlinChurch_v01_A.png). Set pieces + garrison only, no mission logic (the spotter
does not shell anything yet).

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church")
    import church_place as cp; importlib.reload(cp)
    cp.place()        # every map edit; idempotent (deletes its own CHU_ actors first); saves NOTHING

What place() does, in order:
  1. deletes every CHU_ actor (own labels, folder Berlin/POI_Church);
  2. clears the block (church_lib.BLOCK, the inner street edges): every actor whose bounds overlap it (ruins, heaps,
     covers, furniture, props, NAVFIX_ partners) and every ISM / HISM instance whose mesh box overlaps it; decals whose
     centre lies in it. Ambient birds (AMB_ owners) stay. The record is APPENDED to Saved/BerlinPOI/church/removed.json
     (class, label, folder, transform; instances by owner / component / mesh / index / transform);
  3. landscape (church_land): the Gruftweg trench, 230 cm deep, crypt -> under the graveyard and the nave -> tower cellar,
     and the ground paint (graveyard, nave floor, spire cone). Computed from land/orig_* every time;
  4. the church: BP_Church_Nave + BP_Church_Tower (destructible, ruin-kit children with nav boxes), the tunnel roof
     (SM_Church_FloorSlab x 19), crypt frame + stairs, spotter post on the stump, stone piers (3 fallen), spire rubble
     cone (B8 debris beds), nave cover;
  5. graveyard: 2.2 m wall (4 sides), 3 gates 3.2 m between the post centres (305 cm clear), gravestones,
     dead trees, cellar lips at the crypt;
  6. garrison: AEnemyStrongpoint "Church" (player 2): Maxim at the tower door (west portal) with MG nest + sandbags,
     spotter squad in the tower, sentries in the nave and the graveyard.
Nav is rebuilt by the caller (the main thread: one rebuild, then save).
"""
import datetime
import importlib
import json
import math
import os
import random
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church"
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import church_lib as L  # noqa: E402
import church_land as LD  # noqa: E402

importlib.reload(L)
importlib.reload(LD)

H = L.HOME + "/"
RUIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
B8 = RUIN + "Blueprints/BP_BerlinRuin_B8_DebrisBed"
CELLAR_LIP = RUIN + "Cover/BP_BerlinCover_09_CellarLip"
MASONRY = RUIN + "Cover/BP_BerlinCover_10_MasonryBlock"
HEAP_CHUNK = RUIN + "Cover/BP_BerlinCover_03_HeapChunk"
DEAD_TREE = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/BP_Scorch_Dest_DeadTree"
COLUMNS = ("/Game/Modular_MedievalTown_WI/Meshes/Buildings/SM_Column_Stone_1",
           "/Game/Modular_MedievalTown_WI/Meshes/Buildings/SM_Column_Stone_2")
MG_NEST = "/Game/RTS_Survival/Blueprints/Environment/RedLine/Meshes/SM_RL_MGNest"
SANDBAG_ARC = ("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/"
               "SM_Rus_Sandbag_LongArc")

# ------------------------------------------------------------------ layout (world cm, +X north, +Y east)
NAVE_AT = (-18400.0, -25700.0)          # pivot of SM_Church_Nave (nave centre), yaw 0
TOWER_AT = (-18400.0, -28700.0)         # pivot of SM_Church_Tower (tower centre), door north (lane side)
CRYPT_AT = (-21800.0, -24350.0)         # SM_Church_CryptFrame pivot: pit x -22150..-21450, front (tunnel mouth) +X
CRYPT_STAIR = (-22050.0, -24350.0)      # stair head; the stair runs +X 6 m down to the trench floor
TOWER_STAIR = (-18450.0, -28850.0)      # stair head inside the tower; runs +Y 5 m down to the trench floor
LIP_OFF = 520.0
SPOTTER_Z = 2100.0                      # spotter platform over the tower floor
S1_ROOF = (-21400.0, -18200.0, -24350.0)        # x0, x1 at y: 8 slabs of 4 m
S2_ROOF = (-24120.0, -28200.0, -18450.0)        # y0, y1 at x: 11 slabs (scaled to 3.71 m)
# graveyard wall rectangle (concept bch_blender.build_A): x -22600 (south) .. -19700 (north), y -28700 .. -23000;
# the concept left the north side open; it is walled here (no gate) because an open side lets Medium / Heavy in from
# the pocket between the tower and the graveyard. Sides: (p0, p1, gate share along or None)
GX0, GX1, GY0, GY1 = -22600.0, -19700.0, -28700.0, -23000.0
GATE = 320.0            # clear width between the gate-post centres minus one post (hull 95 cm: 305 cm clear)
POST = 80.0
SIDES = {"W": ((GX1, GY0), (GX0, GY0), 0.55), "S": ((GX0, GY0), (GX0, GY1), 0.5), "E": ((GX0, GY1), (GX1, GY1), 0.45),
         "N": ((GX1, GY1), (GX1, GY0), None)}
DEAD_TREES = ((-21900.0, -27200.0), (-20500.0, -26000.0), (-21650.0, -25450.0), (-20300.0, -26900.0))
PIER_U = (-18.75, -12.5, -6.25, 0.0, 6.25, 12.5, 18.75)       # metres along the nave from its centre
PIER_X = (-18730.0, -18070.0)                                   # the two pier rows
FALLEN = (3, 6, 10)
# B8 is ~12 x 14 m at scale 1 (bounds 619 x 692 half): at 0.6 the cones stay clear of the 2 m tower door (front x > -17900,
# y -28950..-28450) and of the graveyard's NW corner (dry run 12:10: a full-size bed at (-17750, -29350) shut the door)
SPIRE_BEDS = (((-19250.0, -29500.0), 110.0, 0.6), ((-17300.0, -29650.0), 250.0, 0.6))
NAVE_BEDS = (((-18800.0, -26400.0), 100.0, 0.8), ((-17900.0, -23400.0), 190.0, 0.8))
NAVE_COVER = ((MASONRY, (-17800.0, -27300.0), 0.0), (HEAP_CHUNK, (-19000.0, -25200.0), 50.0),
              (MASONRY, (-17750.0, -24600.0), 100.0))
STRONGPOINT_AT = (-18400.0, -26500.0)
POSTS = (  # post id, (x, y, yaw), squad subtype
    ("PortalMG", (-17150.0, -28700.0, 0.0), "SQUAD_RUS_MAXIM"),
    ("Spotter", (-18150.0, -29000.0, 0.0), "SQUAD_RUS_MOSIN"),
    ("SentryNave", (-18400.0, -25390.0, 0.0), "SQUAD_RUS_MOSIN"),
    ("SentryGraveyard", (-22400.0, -25500.0, 180.0), "SQUAD_RUS_MOSIN"),
)

SKIP_CLS = ("Landscape", "Volume", "Strongpoint", "Spawner", "Route", "Mission", "Trigger", "Supply", "PlayerStart",
            "Recast", "Navigation", "WorldSettings", "Fog", "Sky", "PostProcess", "Brush", "Info", "Manager", "Spline",
            "Camera", "Reflection", "Directional", "Atmosphere", "Cloud", "Placement", "Train", "Rail",
            "InstancedFoliageActor", "AbstractNavData", "NavigationData")
INSTANCE_OWNER_PREFIX = ("BER_ISM", "FOOT_", "DET_I_", "RUBDECAL", "AMB_")
LARGE = 4000.0          # half extent (cm) above which an actor is a map-wide system actor, never cleared
SEARCH_R = 9000.0       # instance pre-filter sphere round the block centre
BLOCK_C = (sum(p[0] for p in L.BLOCK) / 4.0, sum(p[1] for p in L.BLOCK) / 4.0)


# ------------------------------------------------------------------ 1. own actors
def clear_own():
    n = 0
    for a in L.all_actors():
        if a.get_actor_label().startswith((L.PFX, "CHURIG_")):
            L.EAS.destroy_actor(a)
            n += 1
    return n


# ------------------------------------------------------------------ 2. clearing
def _hull(pts):
    pts = sorted(set(pts))
    if len(pts) < 3:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, hi = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(hi) >= 2 and cross(hi[-2], hi[-1], p) <= 0:
            hi.pop()
        hi.append(p)
    return lo[:-1] + hi[:-1]


def instance_footprint(t, box):
    """2D convex hull of the instance's mesh box (world)."""
    pts = []
    for x in (box.min.x, box.max.x):
        for y in (box.min.y, box.max.y):
            p = t.transform_location(unreal.Vector(x, y, 0.0))
            pts.append((round(p.x, 1), round(p.y, 1)))
    return _hull(pts)


def actor_footprint(a):
    o, e = a.get_actor_bounds(False)
    return L.rect(o.x - e.x, o.x + e.x, o.y - e.y, o.y + e.y), e


def _xf(actor):
    loc, rot, s = actor.get_actor_location(), actor.get_actor_rotation(), actor.get_actor_scale3d()
    return dict(loc=[round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)],
                rot=[round(rot.roll, 2), round(rot.pitch, 2), round(rot.yaw, 2)], scale=[s.x, s.y, s.z])


def is_instance_owner(a):
    label = a.get_actor_label()
    if isinstance(a, unreal.InstancedFoliageActor):
        return True
    if not a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        return False
    return a.get_class().get_name() in ("Actor", "StaticMeshActor") or label.startswith(INSTANCE_OWNER_PREFIX)


def collect(footprint=None):
    """What the church replaces: (actors, instances, decals, exempt). Uses the live actor list."""
    poly = footprint or L.BLOCK
    actors, instances, decals, exempt = [], [], [], []
    labels_out = set()
    centre = unreal.Vector(BLOCK_C[0], BLOCK_C[1], 0.0)
    acts = L.all_actors()
    for a in acts:
        label = a.get_actor_label()
        if label.startswith((L.PFX,) + L.OTHER_POI):
            continue
        if a.get_parent_actor() is not None:
            continue                                   # child actor: it goes (and comes back) with its parent
        cls = a.get_class().get_name()
        # instances (rubble, litter, footprints, props, foliage) of every ISM / HISM component
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or comp.get_instance_count() == 0:
                continue
            box = mesh.get_bounding_box()
            for i in sorted(comp.get_instances_overlapping_sphere(centre, SEARCH_R, True)):
                t = comp.get_instance_transform(i, True)
                if not L.convex_overlap(instance_footprint(t, box), poly):
                    continue
                p, r = t.translation, t.rotation.rotator()
                row = dict(owner=label, comp=comp.get_name(), mesh=mesh.get_path_name(), i=i,
                           foliage=isinstance(a, unreal.InstancedFoliageActor),
                           loc=[round(p.x, 1), round(p.y, 1), round(p.z, 1)],
                           rot=[round(r.roll, 2), round(r.pitch, 2), round(r.yaw, 2)],
                           scale=[t.scale3d.x, t.scale3d.y, t.scale3d.z])
                (exempt if label.startswith("AMB_") else instances).append(row)
        if is_instance_owner(a):
            continue
        if isinstance(a, unreal.DecalActor):
            loc = a.get_actor_location()
            if L.in_poly(loc.x, loc.y, poly):
                decals.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                                   **_xf(a)))
            continue
        if label.startswith("NAVFIX_"):
            continue                                   # handled with its partner below
        if any(k in cls for k in SKIP_CLS) or label.startswith(("AMB_", "RY_", "AIRPAD_", "AirPatrol", "LTR_")):
            continue
        fp, ext = actor_footprint(a)
        if ext.x > LARGE or ext.y > LARGE:
            continue
        if L.convex_overlap(fp, poly):
            actors.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                               **_xf(a)))
            labels_out.add(label)
    for a in acts:
        label = a.get_actor_label()
        if not label.startswith("NAVFIX_"):
            continue
        loc = a.get_actor_location()
        if label[len("NAVFIX_"):] in labels_out or L.in_poly(loc.x, loc.y, poly):
            actors.append(dict(label=label, cls=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                               **_xf(a)))
    return actors, instances, decals, exempt


def clear(report):
    actors, instances, decals, exempt = collect()
    L.ensure_dir(L.OUT)
    path = L.OUT + "removed.json"
    rec = json.load(open(path)) if os.path.exists(path) else {"runs": []}
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    rec["runs"].append(dict(stamp=stamp, map=str(L.world().get_path_name()), footprint=L.BLOCK, actors=actors,
                            instances=instances, decals=decals, exempt_ambient=exempt))
    with open(path, "w") as f:
        json.dump(rec, f, indent=0)
    lab = L.by_label()
    groups = {}
    for inst in instances:
        groups.setdefault((inst["owner"], inst["comp"]), []).append(inst["i"])
    n_inst = 0
    for (owner, comp_name), idx in groups.items():
        actor = lab.get(owner)
        if actor is None:
            continue
        comp = next((c for c in actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
                     if c.get_name() == comp_name), None)
        if comp is None:
            continue
        actor.modify()
        comp.modify()
        for i in sorted(set(idx), reverse=True):        # descending: a removal shifts the indices above it
            if comp.remove_instance(i):
                n_inst += 1
    n_act = 0
    for e in actors + decals:
        a = lab.get(e["label"])
        if a is not None and L.EAS.destroy_actor(a):
            n_act += 1
    report["cleared"] = dict(actors=len(actors), decals=len(decals), instances=n_inst, instances_found=len(instances),
                             destroyed=n_act, exempt_ambient_instances=len(exempt), record=path, run=stamp,
                             actor_labels=sorted(e["label"] for e in actors))


# ------------------------------------------------------------------ 3. landscape
def land(report):
    graveyard = L.rect(GX0 + 30, GX1 - 30, GY0 + 30, GY1 - 30)
    nave = L.rect(-19300.0, -17500.0, -28150.0, -22300.0)
    cone = [(TOWER_AT[0] - 300 + 950 * math.cos(a), TOWER_AT[1] - 400 + 950 * math.sin(a))
            for a in [k * math.pi / 8 for k in range(16)]]
    LD.PAINT[:] = [
        (graveyard, {"BerlinMud": 0.45, "BerlinScrub": 0.35, "BerlinAsh": 0.2}, 0.8),
        (nave, {"BerlinRubble": 0.6, "BerlinAsh": 0.4}, 0.85),
        (cone, {"BerlinRubble": 0.8, "BerlinAsh": 0.2}, 0.9),
    ]
    report["land_trench_vertices"] = LD.apply(paint=True)


# ------------------------------------------------------------------ 4. church
def kit(name):
    return L.load(H + name)


def church(report):
    g = L.ground0
    nx, ny = NAVE_AT
    tx, ty = TOWER_AT
    L.spawn(kit("BP_Church_Nave"), "Nave", (nx, ny, g(nx, ny)))
    tower = L.spawn(kit("BP_Church_Tower"), "Tower", (tx, ty, g(tx, ty)))
    post = L.mesh_actor(kit("SM_Church_SpotterPost"), "SpotterPost", (tx, ty, g(tx, ty) + SPOTTER_Z), nav=False)
    attach_rider(post, tower)
    # tunnel roof: top = ground + 8 cm, 30 cm thick; z from the ORIGINAL ground (the trench is under it now)
    slab = kit("SM_Church_FloorSlab")
    x0, x1, y = S1_ROOF
    n1 = int(round((x1 - x0) / 400.0))
    for k in range(n1):
        x = x0 + (k + 0.5) * (x1 - x0) / n1
        L.mesh_actor(slab, "Roof_S1_%02d" % k, (x, y, g(x, y)), folder=L.FOLDER + "/Tunnel")
    y0, y1, x = S2_ROOF
    n2 = 11
    step = abs(y1 - y0) / n2
    for k in range(n2):
        yy = y0 - (k + 0.5) * step
        L.mesh_actor(slab, "Roof_S2_%02d" % k, (x, yy, g(x, yy)), yaw=90.0, scale=(step / 400.0, 1.0, 1.0),
                     folder=L.FOLDER + "/Tunnel")
    depth = -LD.FLOOR
    cx, cy = CRYPT_AT
    L.mesh_actor(kit("SM_Church_CryptFrame"), "Crypt_Frame", (cx, cy, g(cx, cy)), folder=L.FOLDER + "/Tunnel")
    sx, sy = CRYPT_STAIR
    ramp = LD.CRYPT_RAMP[1] - LD.CRYPT_RAMP[0]
    L.mesh_actor(kit("SM_Church_Stair"), "Crypt_Stair", (sx, sy, g(sx, sy)), scale=(ramp / 500.0, 1.0, depth / 190.0),
                 nav=False, collision=False, folder=L.FOLDER + "/Tunnel")
    sx, sy = TOWER_STAIR
    ramp = LD.TOWER_RAMP[0] - LD.TOWER_RAMP[1]
    L.mesh_actor(kit("SM_Church_Stair"), "Tower_Stair", (sx, sy, g(sx, sy)), yaw=90.0,
                 scale=(ramp / 500.0, 1.0, depth / 190.0), nav=False, collision=False, folder=L.FOLDER + "/Tunnel")
    for side in (-1, 1):   # the lip is ~6.6 x 6.1 m: at +-520 its inner edge stays ~2.1 m off the stair axis
        L.spawn(L.load(CELLAR_LIP), "Crypt_Lip_%d" % (side + 1), (cx - 150.0, cy + side * LIP_OFF, g(cx, cy + side * LIP_OFF)),
                yaw=0.0 if side > 0 else 180.0, folder=L.FOLDER + "/Tunnel")
    piers(report)
    for k, ((x, y), yaw, s) in enumerate(SPIRE_BEDS):
        L.spawn(L.load(B8), "SpireCone_%d" % k, (x, y, g(x, y)), yaw=yaw, scale=(s, s, s))
    for k, ((x, y), yaw, s) in enumerate(NAVE_BEDS):
        L.spawn(L.load(B8), "NaveRubble_%d" % k, (x, y, g(x, y)), yaw=yaw, scale=(s, s, s))
    for k, (path, (x, y), yaw) in enumerate(NAVE_COVER):
        L.spawn(L.load(path), "NaveCover_%d" % k, (x, y, g(x, y)), yaw=yaw)
    report["church"] = dict(roof_slabs=n1 + n2, depth_cm=depth)


def attach_rider(rider, parent):
    """The tower's death sinks it 350 cm (church_assets.SINK_DEATH): the spotter post must be Movable and attached."""
    for c in rider.get_components_by_class(unreal.SceneComponent):
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
    rider.attach_to_actor(parent, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                          unreal.AttachmentRule.KEEP_WORLD, False)


def piers(report):
    rnd = random.Random(15)
    meshes = [L.load(p) for p in COLUMNS]
    sizes = []
    for m in meshes:
        b = m.get_bounding_box()
        sizes.append((max(b.max.x - b.min.x, b.max.y - b.min.y), b.max.z - b.min.z, b.min.z))
    k = 0
    rows = []
    for u in PIER_U:
        y = NAVE_AT[1] + u * 100.0
        for x in PIER_X:
            which = k % 2
            dia, hgt, zmin = sizes[which]
            s_xy = 120.0 / dia
            z0 = L.ground0(x, y)
            if k in FALLEN:
                ln = 1100.0 * rnd.uniform(0.5, 0.8)
                a = rnd.uniform(0, 360)
                s_z = ln / hgt
                ax, ay = math.cos(math.radians(a)), math.sin(math.radians(a))
                # lying along a; pivot at the base, so the drum runs from (x, y) outward
                L.mesh_actor(meshes[which], "Pier_Fallen_%02d" % k, (x, y, z0 + 60.0), yaw=a, pitch=-90.0,
                             scale=(s_xy, s_xy, s_z), nav=False, collision=False, folder=L.FOLDER + "/Piers")
                rows.append([k, "fallen", round(ln)])
            else:
                h = 1100.0 * rnd.uniform(0.55, 1.0)
                L.mesh_actor(meshes[which], "Pier_%02d" % k, (x, y, z0 - zmin * h / hgt), yaw=rnd.uniform(0, 360),
                             scale=(s_xy, s_xy, h / hgt), folder=L.FOLDER + "/Piers")
                rows.append([k, "standing", round(h)])
            k += 1
    report["piers"] = dict(count=k, column_sizes=[[round(v) for v in s] for s in sizes], rows=rows)


# ------------------------------------------------------------------ 5. graveyard
def gate_cut(p0, p1, share):
    ln = math.dist(p0, p1)
    c = share * ln
    return ln, (c - GATE / 2.0 - POST / 2.0, c + GATE / 2.0 + POST / 2.0)      # post centres


def _along(p0, p1, s):
    ln = math.dist(p0, p1)
    return p0[0] + (p1[0] - p0[0]) * s / ln, p0[1] + (p1[1] - p0[1]) * s / ln


def graveyard(report):
    rnd = random.Random(41)
    wall = (kit("SM_Church_GraveWall_A"), kit("SM_Church_GraveWall_B"))
    post = kit("SM_Church_GatePost")
    g = L.ground0
    pieces = posts = 0
    gates = {}
    for key, (p0, p1, share) in SIDES.items():
        yaw = math.degrees(math.atan2(p1[1] - p0[1], p1[0] - p0[0]))
        if share is None:
            ln = math.dist(p0, p1)
            runs = ((0.0, ln),)
        else:
            ln, (a, b) = gate_cut(p0, p1, share)
            runs = ((0.0, a), (b, ln))
        for s0, s1 in runs:
            n = max(1, int(round((s1 - s0) / 400.0)))
            seg = (s1 - s0) / n
            for k in range(n):
                x, y = _along(p0, p1, s0 + (k + 0.5) * seg)
                broken = rnd.random() < 0.22
                L.mesh_actor(wall[1 if broken else 0], "GY_Wall_%s_%02d" % (key, pieces), (x, y, g(x, y)), yaw=yaw,
                             scale=(seg / 400.0, 1.0, 1.0), folder=L.FOLDER + "/Graveyard")
                pieces += 1
        if share is None:
            continue
        for s in (a, b):
            x, y = _along(p0, p1, s)
            L.mesh_actor(post, "GY_GatePost_%s_%d" % (key, posts), (x, y, g(x, y)), yaw=yaw,
                         folder=L.FOLDER + "/Graveyard")
            posts += 1
        gates[key] = [round(v) for v in _along(p0, p1, (a + b) / 2.0)]
    for k, (x, y) in enumerate(((GX1, GY0), (GX0, GY0), (GX0, GY1), (GX1, GY1))):
        L.mesh_actor(post, "GY_CornerPost_%d" % k, (x, y, g(x, y)), folder=L.FOLDER + "/Graveyard")
    for k, (x, y) in enumerate(DEAD_TREES):
        L.spawn(L.load(DEAD_TREE), "GY_DeadTree_%d" % k, (x, y, g(x, y)), yaw=rnd.uniform(0, 360),
                folder=L.FOLDER + "/Graveyard")
    report["graveyard"] = dict(wall_pieces=pieces, gate_posts=posts, gates=gates,
                               gravestones=gravestones(rnd, gates))


def _keep_free(x, y, gates):
    if math.hypot(x - CRYPT_AT[0], y - CRYPT_AT[1]) < 600:
        return True
    if x > LD.CRYPT_RAMP[0] - 150 and abs(y - S1_ROOF[2]) < 350:          # the tunnel roof strip
        return True
    if any(math.hypot(x - tx, y - ty) < 260 for tx, ty in DEAD_TREES):
        return True
    gw, gs, ge = gates["W"], gates["S"], gates["E"]
    if abs(x - gw[0]) < 260 and y < gw[1] + 600:
        return True
    if abs(y - gs[1]) < 260 and x < gs[0] + 600:
        return True
    if abs(x - ge[0]) < 260 and y > ge[1] - 600:
        return True
    return any(math.hypot(x - p[1][0], y - p[1][1]) < 300 for p in POSTS)


def gravestones(rnd, gates):
    stones = [kit("SM_Church_Gravestone_%s" % k) for k in "ABCD"]
    n = 0
    x = GX0 + 200.0
    while x < GX1 - 250.0:
        y = GY0 + 200.0
        while y < GY1 - 150.0:
            px, py = x + rnd.uniform(-30, 30), y + rnd.uniform(-30, 30)
            take = rnd.random() < 0.5
            r = rnd.random()
            if take and not _keep_free(px, py, gates):
                kind = 0 if r < 0.45 else 1 if r < 0.7 else 2 if r < 0.85 else 3
                flat = kind == 0 and rnd.random() < 0.12
                L.mesh_actor(stones[kind], "GY_Stone_%03d" % n, (px, py, L.ground0(px, py)),
                             yaw=rnd.uniform(-6, 6), pitch=-80.0 if flat else 0.0,
                             roll=0.0 if flat else rnd.uniform(-8, 8), nav=False, collision=False,
                             folder=L.FOLDER + "/Graveyard/Stones")
                n += 1
            y += 160.0
        x += 260.0
    return n


# ------------------------------------------------------------------ 6. garrison
def garrison(report):
    sx, sy = STRONGPOINT_AT
    z0 = L.ground0(sx, sy)
    strongpoints = [a for a in L.all_actors() if isinstance(a, unreal.EnemyStrongpoint)]
    src = next((a for a in strongpoints if a.get_actor_label() == "RY_Strongpoint"), strongpoints[0])
    sp = L.EAS.duplicate_actor(src, L.world(), unreal.Vector(0, 0, 0))
    sp.set_actor_location(unreal.Vector(sx, sy, z0), False, False)
    sp.set_actor_rotation(unreal.Rotator(0, 0, 0), False)
    for prop, val in (("reinforcements", unreal.EnemyStrongpointReinforcements()),
                      ("trenches", unreal.EnemyStrongpointTrenches()), ("release", unreal.EnemyStrongpointRelease()),
                      ("timing", unreal.EnemyStrongpointTiming()), ("minimap", unreal.EnemyStrongpointMinimap()),
                      ("units_set_by_mission", False)):
        sp.set_editor_property(prop, val)
    L.tag(sp, "Strongpoint")
    sp.set_editor_property("strongpoint_id", "Church")
    posts = []
    for post_id, (x, y, yaw), sub in POSTS:
        unit = unreal.EnemyPlacementUnit()
        unit.set_editor_property("kind", unreal.EnemyPlacementUnitKind.SQUAD)
        unit.set_editor_property("squad_subtype", getattr(unreal.SquadSubtype, sub))
        post = unreal.EnemyStrongpointPost()
        post.set_editor_property("post_id", post_id)
        post.set_editor_property("post", unreal.Transform(unreal.Vector(x - sx, y - sy, L.ground0(x, y) - z0),
                                                          unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(1, 1, 1)))
        post.set_editor_property("unit_options", [unit])
        post.set_editor_property("dig_in", False)
        post.set_editor_property("take_nearby_cover", False)
        posts.append(post)
    sp.set_editor_property("posts", posts)
    mx, my, myaw = POSTS[0][1]
    L.mesh_actor(MG_NEST, "PortalMG_Nest", (mx, my, L.ground0(mx, my)), yaw=myaw, nav=False)
    fx, fy = mx + math.cos(math.radians(myaw)) * 180.0, my + math.sin(math.radians(myaw)) * 180.0
    L.mesh_actor(SANDBAG_ARC, "PortalMG_Sandbags", (fx, fy, L.ground0(fx, fy)), yaw=myaw, nav=False)
    report["garrison"] = dict(strongpoint=L.PFX + "Strongpoint", id="Church", copied_from=src.get_actor_label(),
                              posts=[p[0] + " " + p[2] for p in POSTS], at=[round(sx), round(sy)])


# ------------------------------------------------------------------ entry
def place():
    report = {"cleared_own": clear_own()}
    clear(report)
    land(report)
    church(report)
    graveyard(report)
    garrison(report)
    report["own_actors"] = sum(1 for a in L.all_actors() if a.get_actor_label().startswith(L.PFX))
    print(json.dumps(report, indent=1, default=str))
    L.ensure_dir(L.OUT)
    with open(L.OUT + "place_report.json", "w") as f:
        json.dump(report, f, indent=1, default=str)
    return report
