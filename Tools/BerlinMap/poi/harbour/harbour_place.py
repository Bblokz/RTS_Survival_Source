"""Ger_Berlin harbour basin on the Spree, owner pick B "Hafenbecken mit Mole" (2026-12-01).

Set pieces + garrison only (no mission logic). Run in an editor that has Ger_Berlin loaded:

    import sys, importlib; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/harbour")
    import harbour_place as hp; importlib.reload(hp); hp.place()

place() is idempotent: it deletes its own HBR_ actors first, then
  1. clears the dress in the footprint (every removed actor / instance / decal recorded in
     Saved/BerlinPOI/harbour/removed.json; restore_removed() puts them back),
  2. cuts the basin + the two gaps into the landscape (absolute targets; heights + 6 paint layers; the first export is
     kept as Saved/BerlinPOI/harbour/land/orig_*, the cut as new_*; restore_land() re-imports the originals),
  3. spawns the basin water, quay faces, cranes (2 standing BPs + the fallen static pose), the infantry walkway, barges
     (3 x BP_Berlin_BargeSalvage), silos, warehouse shell, rails + wagons, containers, rowboats, tank blockers and the
     Soviet salvage crew (AEnemyStrongpoint "Harbour", player 2).
It never saves. Frame: Unreal cm, +X north, +Y east; the map edge is Y -50000.
"""
import json
import math
import os
import struct

import unreal

PFX = "HBR_"
FOLDER = "Berlin/POI_Harbour"
SAVED = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/harbour/"
LAND_DIR = SAVED + "land/"
REMOVED_FILE = SAVED + "removed.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Harbour"
SOVIET = 2

# ------------------------------------------------------------------ assets
CRANE_BP = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Industrial/Crane/BP_Dest_4LeggedIndustrial_Crane"
CRANE_FALLEN = HOME + "/SM_4LeggedCrane_Fallen"
WALK_MESH = HOME + "/SM_Berlin_CraneBridgeWalk"
BARGE_BP = HOME + "/BP_Berlin_BargeSalvage"
BARGE_MESH = HOME + "/SM_Berlin_Barge"
WALL_MESH = "/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Meshes/SM_Wall_14"   # resolved at run time
WALL_BP = "/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Rus_Wall_Concrete_Long"
SILO = "/Game/MillitaryBase/Meshes/SM_Silos"
CONTAINER = "/Game/MillitaryBase/Meshes/SM_ContainerRusted"
CONTAINER2 = "/Game/IndustrialArea/Meshes/SM_Container"
BOAT = "/Game/Greek_island/Assets/Boat/SM_Boat_0%d"
PILAR = "/Game/NordicHarbour/Props/StreetFurniture/SM_Pilar"
WAGON_GOODS = "/Game/RTS_Survival/Blueprints/GroundVehicles/Trains/Soviet/Meshes/SM_SovietTrain_CargoCar"
WAGON_FUEL = "/Game/RTS_Survival/Blueprints/GroundVehicles/Trains/Soviet/Meshes/SM_SovietTrain_FuelCar"
ROAD_SPLINE = "/Game/RTS_Survival/Blueprints/Environment/Splines/BP_RoadSpline"
RAIL_MESH = "/Game/RTS_Survival/Meshes/Buildings/Industrial/RailRoad/SM_RustedRefinery_RailRoad"
TANK_BLOCKER = "/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_VolumeBlockTanks"
WATER_SOURCE_LABEL = "BERW_Spree_Water"

# ------------------------------------------------------------------ design (concept B, bh_versions.B, with the deviations
# in Source/Docs/Environment/BerlinHarbour.md "Built")
BED_Z = -470.0                 # Spree bed is -480 (+-25 noise); basin bed a little higher, flat
WATER_Z = -190.0
X_QUAY = 9400.0                # south quay face (basin south edge); all edges sit half-way between landscape vertices
X_MOLE_S = 11800.0             # mole south face
X_MOLE_N = 12800.0             # mole north face (cut vertical; the Spree trench is lower beyond it)
Y_W = -48500.0                 # basin west end
Y_E = -41500.0                 # basin head (east end)
Y_MOLE_W = -46600.0            # mole west end (open mouth beyond)
Y_MOLE_E = -42600.0            # mole east end (blown root beyond)
GAP_X1 = 13450.0               # gaps run north into the Spree trench
LANE_A = (11000.0, -40500.0)   # flank_lane leg (layout) that passes the basin head
LANE_B = (2000.0, -46000.0)
LANE_CLEAR = 1000.0            # the basin head is chamfered parallel to the lane, 10 m from its centre line
SPREE = [(15500.0, -33000.0), (14500.0, -42000.0), (14000.0, -50500.0)]
RIVER_EDGE = 1530.0            # river half (1250) + quay run (280): the trench top edge from the centre line
KEEP_OUT = dict(x_max=8500.0, y_min=-41000.0)    # boulevard builder: nothing at X < 8500 and Y > -41000

CRANES = [  # x, y, yaw (deg, boom heading: 0 = north, +90 = east), state
    (8500.0, -42900.0, 5.0, "stand"),          # moved 4.5 m south of the sheet: the flank lane passed its pads
    (8500.0, -44750.0, 0.0, "fallen"),
    (8500.0, -47250.0, -8.0, "stand"),
]
CRANE_FRONT = 737.5            # standing centre -> front pad edge (the fallen mesh origin sits on that edge)
WALK_OFFSET_Y = -320.0         # walkway centre beside the boom (Blender +3.2 m, mirrored by the FBX import)
BARGES = [  # label, x, y, yaw, sink (m below the floating draft), roll, pitch
    # scav sockets sit on the mesh's -Y side (Unreal), 2.3 m outside the hull: yaw 90 puts them north (+X), -90 south
    ("HBR_Barge_Mole", 11455.0, -44700.0, 90.0, 0.6, -6.0, 2.0),     # half sunk against the mole (salvage, infantry)
    ("HBR_Barge_Moored", 9720.0, -46900.0, -88.0, 0.3, 3.0, 0.0),    # moored at the south quay (salvage, all classes)
    ("HBR_Barge_Spree", 13200.0, -44500.0, -87.0, 1.0, 8.0, -3.0),   # sunk outside the mole in the Spree (infantry)
]
SILOS = [(6750.0, -48600.0), (6750.0, -47200.0), (6750.0, -45800.0), (6750.0, -44400.0)]
WAREHOUSE = dict(c=(5300.0, -47000.0), L=1300.0, W=4000.0)
RAIL = [(8500.0, -49200.0), (8500.0, -41700.0)]     # 3 even segments of 25 m (owner's spacing rule)
RAIL_SINK = 85.0
WAGONS = [(WAGON_FUEL, 8500.0, -44000.0, 90.0), (WAGON_GOODS, 8500.0, -48300.0, 90.0)]
# SM_ContainerRusted is 7.9 x 2.6 m along its local X. The 11:25 spots stood on the open quay and the head quay
# (the check() control points); moved to the head-quay edge and the back of the yard (2026-12-01 12:20).
CONTAINERS = [(CONTAINER, 12650.0, -40600.0, 90.0), (CONTAINER2, 7700.0, -48950.0, 0.0),
              (CONTAINER, 7500.0, -46150.0, 94.0)]
BOATS = [(1, 9800.0, -42900.0, 10.0), (3, 12250.0, -46900.0, 85.0)]
# Moved 6-8 m to the basin side of the flank-lane centre line (the 11:25 values sat 1-3 m from it): the lane still
# passes the crew, but parked units no longer stand on it. lane_side >= 6.5 m is a check() line.
STRONGPOINT_AT = (6300.0, -44200.0)
POSTS = [  # id, x, y, yaw, kind, subtype attr
    ("SalvageSquad", 5900.0, -44600.0, 60.0, "squad", "SQUAD_RUS_MOSIN"),
    ("SalvageTruck", 7200.0, -43600.0, 30.0, "vehicle", "TANK_ZIL_AMMO"),     # (6900,-43800) sat on a rubble hummock
]
POST_LANE_CLEAR = 600.0

LAND_REGION = (7200.0, 13800.0, -49300.0, -41100.0)    # world x0, x1, y0, y1 (stays out of the keep-out corner)
PAVE = [(7300.0, X_QUAY, -49200.0, -41100.0), (X_MOLE_S, X_MOLE_N, Y_MOLE_W, Y_MOLE_E),
        (X_QUAY, 13400.0, -41500.0, -41100.0)]
PAVE_W = {"BerlinCobble": 175, "BerlinRubble": 80}
BED_W = {"BerlinMud": 255}
PAVE_FEATHER = 200.0

# ------------------------------------------------------------------ geometry
def lane_side(x, y):
    """Signed distance (cm) from the flank-lane leg; positive on the basin side."""
    ax, ay = LANE_A
    bx, by = LANE_B
    L = math.hypot(bx - ax, by - ay)
    nx, ny = -(by - ay) / L, (bx - ax) / L          # (0.5215, -0.8533)
    return (x - ax) * nx + (y - ay) * ny


def spree_edge_x(y):
    """X of the Spree trench top edge (south bank) at y."""
    pts = SPREE
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        if min(y0, y1) <= y <= max(y0, y1):
            t = (y - y0) / (y1 - y0)
            return x0 + (x1 - x0) * t - RIVER_EDGE
    return pts[-1][0] - RIVER_EDGE


def in_basin(x, y):
    return X_QUAY < x < X_MOLE_S and Y_W < y < Y_E and lane_side(x, y) > LANE_CLEAR


def in_gap(x, y):
    return (X_MOLE_S - 100.0 < x < GAP_X1 and Y_W < y < Y_MOLE_W) or \
           (X_MOLE_S - 100.0 < x < GAP_X1 and Y_MOLE_E < y < Y_E)


def in_mole_cut(x, y):
    """The strip between the mole north face and the trench: cut too, so the mole has a vertical face."""
    return X_MOLE_N < x < GAP_X1 and Y_MOLE_W <= y <= Y_MOLE_E


def is_water(x, y):
    return in_basin(x, y) or in_gap(x, y) or in_mole_cut(x, y)


def in_mole(x, y):
    return X_MOLE_S < x < X_MOLE_N and Y_MOLE_W < y < Y_MOLE_E


def chamfer_points():
    """Where the chamfered head meets the south quay face and the head face."""
    # lane_side(X_QUAY, y) = LANE_CLEAR and lane_side(x, Y_E) = LANE_CLEAR
    ax, ay = LANE_A
    L = math.hypot(LANE_B[0] - ax, LANE_B[1] - ay)
    nx, ny = -(LANE_B[1] - ay) / L, (LANE_B[0] - ax) / L
    y_q = ay + (LANE_CLEAR - (X_QUAY - ax) * nx) / ny
    x_h = ax + (LANE_CLEAR - (Y_E - ay) * ny) / nx
    return (X_QUAY, y_q), (x_h, Y_E)


def fallen_origin():
    x, y, yaw, _ = CRANES[1]
    return x + CRANE_FRONT, y


# ------------------------------------------------------------------ editor helpers
def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def all_actors():
    return eas().get_all_level_actors()


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing asset " + path)
    return asset


def landscape():
    return [a for a in all_actors() if isinstance(a, unreal.LandscapeProxy)][0]


def ground(x, y):
    """Landscape height (cm), ignoring every non-landscape hit."""
    ignore = []
    for _ in range(16):
        hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        if hit is None:
            return None
        t = hit.to_tuple()
        if isinstance(t[9], unreal.LandscapeProxy):
            return t[4].z
        ignore.append(t[9])
    return None


def gz(x, y, default=0.0):
    z = ground(x, y)
    return default if z is None else z


def _finish(actor, label):
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER)
    return actor


def spawn_mesh(label, path, x, y, z, yaw=0.0, pitch=0.0, roll=0.0, scale=(1.0, 1.0, 1.0), nav=True, collision=True):
    mesh = load(path) if isinstance(path, str) else path
    rot = unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)
    actor = eas().spawn_actor_from_object(mesh, unreal.Vector(x, y, z), rot)
    if actor is None:
        raise RuntimeError("spawn failed " + label)
    actor.set_actor_scale3d(unreal.Vector(*scale))
    comp = actor.static_mesh_component
    if not collision:
        comp.set_collision_profile_name("NoCollision")
    comp.set_editor_property("can_ever_affect_navigation", bool(nav and collision))
    return _finish(actor, label)


def spawn_bp(label, bp_path, x, y, z, yaw=0.0, pitch=0.0, roll=0.0):
    """Spawns a Blueprint ASSET with spawn_actor_from_object (the actor-factory path). Never spawn_actor_from_class:
    under -nullrhi it asks the viewport for a placement point and crashes (EXCEPTION_INT_DIVIDE_BY_ZERO in
    FActorPositioning::GetCurrentViewportPlacementTransform, 2026-12-01)."""
    bp = load(bp_path)
    actor = eas().spawn_actor_from_object(bp, unreal.Vector(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
    if actor is None:
        raise RuntimeError("spawn failed " + label)
    return _finish(actor, label)


def duplicate_native(src, label, x, y, z, yaw=0.0):
    """Native classes (EnemyStrongpoint, DecalActor, NiagaraActor) are copied from an existing level actor."""
    actor = eas().duplicate_actor(src, world(), unreal.Vector(0, 0, 0))
    if actor is None:
        raise RuntimeError("duplicate failed " + label)
    actor.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw), False, True)
    return _finish(actor, label)


def set_owner(actor, player=SOVIET):
    ok = False
    for comp in actor.get_components_by_class(unreal.RTSComponent):
        comp.set_editor_property("owning_player", player)
        ok = True
    return ok


def delete_own():
    n = 0
    for a in all_actors():
        if a.get_actor_label().startswith(PFX):
            eas().destroy_actor(a)
            n += 1
    return n


# ------------------------------------------------------------------ 1. dress clearing (recorded)
# The owner's ask (BRIEF_RESUME rule 2): the site must really be clear. Every dress actor, decal and every ISM/HISM
# instance (rubble, ruin footprints, litter, foliage) whose XY bounds overlap the footprint goes, recorded in
# removed.json so restore_removed() can put it back. Nothing outside the footprint is touched; other POIs' labels,
# nav fixes of kept ruins, mission and nav actors are never removed.
DRESS_LABELS = ("RUIN_", "FOOT_", "DET_", "BER_", "AMB_", "FURN_", "DECAL_", "RUBDECAL_", "RUB_", "HEAP", "COVER_",
                "SM_", "StaticMeshActor", "BP_Berlin", "Cube")
KEEP_LABELS = ("NAVFIX_", "RY_", "BLV_", "CHU_", "GSO_", "BERW_", "AIRPAD_", "AirPatrol_", "AF_", "GZC_", "LTR_",
               "RES_", "FORGE_", "RT_", "POI_", "Mission", "ATM_")
CLEAR_SKIP_CLS = ("Landscape", "Volume", "Strongpoint", "Spawner", "Route", "Mission", "Trigger", "Supply",
                  "PlayerStart", "Recast", "Navigation", "WorldSettings", "Light", "Fog", "Sky", "PostProcess", "Brush",
                  "Info", "Manager", "Note", "Camera", "Audio", "Sound", "Patrol", "TargetPoint", "Placement", "Wave",
                  "Convoy", "Blocker", "NavLink", "NavModifier", "Spline", "Foliage", "Reflection", "Water")
BIG_EXTENT = 3000.0        # actors with larger half-extents (wires, long splines) are judged by their location
SAMPLE = 100.0             # AABB sample step against the footprint shapes
_SHAPES = {}


def _clear_shapes():
    """Rectangles (x0, x1, y0, y1) and circles (x, y, r) whose dress goes."""
    if "v" in _SHAPES:
        return _SHAPES["v"]
    rects = [(X_QUAY - 150.0, GAP_X1, Y_W - 150.0, Y_E + 150.0),     # basin + gaps + mole (+ wall band); chamfer below
             (7300.0, X_QUAY, -49300.0, -41700.0),                  # south quay yard: cranes, rails, wagons
             (WAREHOUSE["c"][0] - WAREHOUSE["L"] / 2 - 150.0, WAREHOUSE["c"][0] + WAREHOUSE["L"] / 2 + 150.0,
              WAREHOUSE["c"][1] - WAREHOUSE["W"] / 2 - 150.0, WAREHOUSE["c"][1] + WAREHOUSE["W"] / 2 + 150.0)]
    circles = [(x, y, 420.0) for x, y in SILOS] + [(x, y, 450.0) for _, x, y, _, _, _ in POSTS] + \
              [(c[1], c[2], 450.0) for c in CONTAINERS] + [(x, y, 950.0) for x, y, _, _ in CRANES] + \
              [(STRONGPOINT_AT[0], STRONGPOINT_AT[1], 450.0)]
    xs = [r[0] for r in rects] + [c[0] - c[2] for c in circles]
    xe = [r[1] for r in rects] + [c[0] + c[2] for c in circles]
    ys = [r[2] for r in rects] + [c[1] - c[2] for c in circles]
    ye = [r[3] for r in rects] + [c[1] + c[2] for c in circles]
    _SHAPES["v"] = (rects, circles, (min(xs), max(xe), min(ys), max(ye)))
    return _SHAPES["v"]


def _in_clear(x, y):
    rects, circles, _ = _clear_shapes()
    if x < KEEP_OUT["x_max"] and y > KEEP_OUT["y_min"]:
        return False
    for x0, x1, y0, y1 in rects:
        if x0 <= x <= x1 and y0 <= y <= y1:
            if x0 == X_QUAY - 150.0 and lane_side(x, y) < LANE_CLEAR - 150.0 and y > -43200.0:
                continue            # outside the chamfered head: the lane-side quay keeps its dress
            return True
    for cx, cy, r in circles:
        if math.hypot(x - cx, y - cy) <= r:
            return True
    return False


def box_in_clear(cx, cy, ex, ey):
    """Does the XY box (centre, half extents) overlap the footprint? Sampled on a SAMPLE grid incl. the edges."""
    _, _, (bx0, bx1, by0, by1) = _clear_shapes()
    if ex > BIG_EXTENT or ey > BIG_EXTENT:
        return _in_clear(cx, cy)
    if cx + ex < bx0 or cx - ex > bx1 or cy + ey < by0 or cy - ey > by1:
        return False
    nx = max(1, int(math.ceil(2.0 * ex / SAMPLE)))
    ny = max(1, int(math.ceil(2.0 * ey / SAMPLE)))
    for i in range(nx + 1):
        x = cx - ex + 2.0 * ex * i / nx
        for j in range(ny + 1):
            if _in_clear(x, cy - ey + 2.0 * ey * j / ny):
                return True
    return False


def _is_dress(a, label, cls):
    """Dress = map decoration that may go (ruins, footprints, heaps, cover, props, litter, decals)."""
    if label.startswith(PFX) or label.startswith(KEEP_LABELS):
        return False
    if isinstance(a, unreal.DecalActor):
        return True
    if isinstance(a, unreal.NiagaraActor):
        return label.startswith("AMB_Litter") or label.startswith("DET_")
    if any(s in cls for s in CLEAR_SKIP_CLS):
        return False
    if isinstance(a, unreal.StaticMeshActor):
        return True
    return label.startswith(DRESS_LABELS) or cls.startswith(("BP_Berlin", "BP_Cover", "BP_Dest_", "BP_Ruin"))


def _actor_box(a):
    if isinstance(a, unreal.DecalActor):
        loc = a.get_actor_location()
        s = a.decal.decal_size
        sc = a.get_actor_scale3d()
        r = max(abs(s.y * sc.y), abs(s.z * sc.z))        # projected footprint (decal X = projection depth)
        return loc.x, loc.y, r, r
    o, e = a.get_actor_bounds(False)
    return o.x, o.y, e.x, e.y


def _instance_box(t, mb):
    """World XY AABB of one instance from its transform and the mesh's local bounds."""
    xs, ys = [], []
    for lx in (mb.min.x, mb.max.x):
        for ly in (mb.min.y, mb.max.y):
            p = t.transform_location(unreal.Vector(lx, ly, 0.0))
            xs.append(p.x)
            ys.append(p.y)
    return (min(xs) + max(xs)) / 2.0, (min(ys) + max(ys)) / 2.0, (max(xs) - min(xs)) / 2.0, (max(ys) - min(ys)) / 2.0


def _is_bp_actor(a):
    return "_C" == a.get_class().get_name()[-2:]


def _inst_key(e):
    return "%s|%s|%d|%d|%d" % (e["owner"], e["comp"], round(e["loc"][0]), round(e["loc"][1]), round(e["loc"][2]))


def collect_removals(survey=False):
    """(actors, decals, instances, others). others = non-dress actors / construction-script instances that overlap
    the footprint and stay (printed for review)."""
    acts, decals, insts, others = [], [], [], []
    gone = set()
    actors = list(all_actors())
    # pass 1: actors and decals
    for a in actors:
        label = a.get_actor_label()
        if label.startswith(PFX):
            continue
        cls = a.get_class().get_name()
        try:
            cx, cy, ex, ey = _actor_box(a)
        except Exception:
            continue
        if isinstance(a, unreal.LandscapeProxy) or "RecastNavMesh" in cls:
            continue
        if not box_in_clear(cx, cy, ex, ey):
            continue
        if not _is_dress(a, label, cls):
            if not label.startswith(("NAVFIX_",)):
                others.append((label, cls, round(cx), round(cy), round(ex), round(ey)))
            continue
        loc = a.get_actor_location()
        rot = a.get_actor_rotation()
        sc = a.get_actor_scale3d()
        entry = dict(label=label, cls=cls, cls_path=a.get_class().get_path_name(), folder=str(a.get_folder_path()),
                     loc=[loc.x, loc.y, loc.z], rot=[rot.roll, rot.pitch, rot.yaw], scale=[sc.x, sc.y, sc.z])
        if isinstance(a, unreal.DecalActor):
            mat = a.decal.get_decal_material()
            entry["material"] = mat.get_path_name() if mat else None
            entry["size"] = [a.decal.decal_size.x, a.decal.decal_size.y, a.decal.decal_size.z]
            entry["sort_order"] = a.decal.get_editor_property("sort_order")
            decals.append(entry)
        else:
            if isinstance(a, unreal.StaticMeshActor):
                comp = a.static_mesh_component
                m = comp.static_mesh
                entry["mesh"] = m.get_path_name() if m else None
                entry["materials"] = [(comp.get_material(i).get_path_name() if comp.get_material(i) else None)
                                      for i in range(comp.get_num_materials())]
            if isinstance(a, unreal.NiagaraActor):
                ns = a.niagara_component.get_asset()
                entry["niagara"] = ns.get_path_name() if ns else None
            acts.append(entry)
        gone.add(label)
    # pass 2: nav fixes that belong to removed ruins
    for a in actors:
        label = a.get_actor_label()
        if label.startswith("NAVFIX_") and label[len("NAVFIX_"):] in gone:
            loc = a.get_actor_location()
            rot = a.get_actor_rotation()
            sc = a.get_actor_scale3d()
            acts.append(dict(label=label, cls=a.get_class().get_name(), cls_path=a.get_class().get_path_name(),
                             folder=str(a.get_folder_path()), loc=[loc.x, loc.y, loc.z],
                             rot=[rot.roll, rot.pitch, rot.yaw], scale=[sc.x, sc.y, sc.z], navfix=True))
    # pass 3: every ISM / HISM instance (any mesh, any owner but ours / other POIs / actors removed whole)
    for a in actors:
        label = a.get_actor_label()
        if label.startswith(PFX) or label in gone or label.startswith(("BLV_", "CHU_", "GSO_")):
            continue
        comps = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if not comps:
            continue
        bp_owner = _is_bp_actor(a) and not isinstance(a, unreal.InstancedFoliageActor)
        for comp in comps:
            mesh = comp.get_editor_property("static_mesh")
            n = comp.get_instance_count()
            if mesh is None or n == 0:
                continue
            mb = mesh.get_bounding_box()
            rad = math.hypot(max(abs(mb.min.x), abs(mb.max.x)), max(abs(mb.min.y), abs(mb.max.y)))
            _, _, (bx0, bx1, by0, by1) = _clear_shapes()
            for i in range(n):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                r = rad * max(abs(t.scale3d.x), abs(t.scale3d.y))
                if p.x + r < bx0 or p.x - r > bx1 or p.y + r < by0 or p.y - r > by1:
                    continue
                if not box_in_clear(*_instance_box(t, mb)):
                    continue
                if bp_owner:
                    others.append((label + "/" + comp.get_name() + "#%d" % i, "BP-instance " + mesh.get_name(),
                                   round(p.x), round(p.y), 0, 0))
                    continue
                rr = t.rotation.rotator()
                insts.append(dict(owner=label, comp=comp.get_name(), mesh=mesh.get_path_name(), i=i,
                                  loc=[p.x, p.y, p.z], rot=[rr.roll, rr.pitch, rr.yaw],
                                  scale=[t.scale3d.x, t.scale3d.y, t.scale3d.z]))
    if survey:
        print("SURVEY actors %d, decals %d, instances %d, others %d" % (len(acts), len(decals), len(insts), len(others)))
        for e in acts:
            print("  ACT", e["label"], e["cls"], [round(v) for v in e["loc"]])
        by_owner = {}
        for e in insts:
            by_owner[e["owner"] + "|" + e["mesh"].rsplit("/", 1)[-1]] = by_owner.get(e["owner"] + "|" + e["mesh"].rsplit("/", 1)[-1], 0) + 1
        for k, v in sorted(by_owner.items()):
            print("  INST", k, v)
        for o in others:
            print("  OTHER", o)
    return acts, decals, insts, others


def _merge_record(fresh, acts, decals, insts):
    """removed.json: a fresh map (no HBR_ actors at the start) starts a new record (the old one is kept as
    removed_prev_<time>.json); a re-run in the same editor merges, de-duplicated by label / instance key."""
    old = {"actors": [], "decals": [], "instances": []}
    if os.path.exists(REMOVED_FILE):
        if fresh:
            import time
            os.replace(REMOVED_FILE, SAVED + "removed_prev_%s.json" % time.strftime("%Y%m%d_%H%M%S"))
        else:
            old = json.load(open(REMOVED_FILE))
    seen = {e["label"] for e in old["actors"] + old["decals"]}
    keys = {_inst_key(e) for e in old["instances"]}
    rec = dict(actors=old["actors"] + [e for e in acts if e["label"] not in seen],
               decals=old["decals"] + [e for e in decals if e["label"] not in seen],
               instances=old["instances"] + [e for e in insts if _inst_key(e) not in keys])
    os.makedirs(SAVED, exist_ok=True)
    json.dump(rec, open(REMOVED_FILE, "w"), indent=1)
    return rec


def clear_dress(fresh=True):
    acts, decals, insts, others = collect_removals()
    rec = _merge_record(fresh, acts, decals, insts)
    by_label = {a.get_actor_label(): a for a in all_actors()}
    n_act = n_dec = 0
    for e in acts + decals:
        a = by_label.get(e["label"])
        if a is not None and eas().destroy_actor(a):
            if e in decals:
                n_dec += 1
            else:
                n_act += 1
    groups = {}
    for e in insts:
        groups.setdefault((e["owner"], e["comp"]), []).append(e)
    n_inst = 0
    for (owner, comp_name), entries in groups.items():
        a = by_label.get(owner)
        if a is None:
            continue
        comp = next((c for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent)
                     if c.get_name() == comp_name), None)
        if comp is None:
            continue
        a.modify()
        comp.modify()
        for e in sorted(entries, key=lambda e: -e["i"]):    # descending: each removal shifts the indices above it
            t = comp.get_instance_transform(e["i"], True)
            if math.hypot(t.translation.x - e["loc"][0], t.translation.y - e["loc"][1]) > 1.0:
                continue
            if comp.remove_instance(e["i"]):
                n_inst += 1
    print("clear: actors %d/%d, decals %d/%d, instances %d/%d, kept (non-dress) %d -> %s (record: %d/%d/%d)" % (
        n_act, len(acts), n_dec, len(decals), n_inst, len(insts), len(others), REMOVED_FILE,
        len(rec["actors"]), len(rec["decals"]), len(rec["instances"])))
    return dict(actors=n_act, decals=n_dec, instances=n_inst, kept_other=len(others))


def footprint_leftovers():
    """For check(): dress actors / decals / instances still overlapping the footprint (own HBR_ actors excluded)."""
    acts, decals, insts, others = collect_removals()
    bp_inst = [o for o in others if o[1].startswith("BP-instance")]
    return acts, decals, insts, bp_inst


def _first_of_class(cls_path):
    return next((a for a in all_actors() if a.get_class().get_path_name() == cls_path
                 and not a.get_actor_label().startswith(PFX)), None)


def restore_removed():
    """Puts the recorded dress back: Blueprint actors and static meshes via spawn_actor_from_object (safe under
    -nullrhi), decals / Niagara / other native actors by duplicating a level actor of the same class, instances with
    add_instance. Per-actor BP property edits (if any) are not recorded; the map backup is the full undo."""
    rec = json.load(open(REMOVED_FILE))
    have = {a.get_actor_label() for a in all_actors()}
    n = 0
    missing = []
    for e in rec["actors"] + rec["decals"]:
        if e["label"] in have:
            continue
        rot = unreal.Rotator(roll=e["rot"][0], pitch=e["rot"][1], yaw=e["rot"][2])
        loc = unreal.Vector(*e["loc"])
        a = None
        if e.get("mesh"):
            a = eas().spawn_actor_from_object(load(e["mesh"]), loc, rot)
            if a is not None:
                for i, mp in enumerate(e.get("materials", [])):
                    if mp:
                        a.static_mesh_component.set_material(i, load(mp))
        elif e["cls"].endswith("_C"):
            bp_path = e["cls_path"].rsplit(".", 1)[0]
            a = eas().spawn_actor_from_object(load(bp_path), loc, rot)
        else:
            src = _first_of_class(e["cls_path"])
            if src is not None:
                a = eas().duplicate_actor(src, world(), unreal.Vector(0, 0, 0))
                if a is not None:
                    a.set_actor_location_and_rotation(loc, rot, False, True)
        if a is None:
            missing.append(e["label"])
            continue
        a.set_actor_scale3d(unreal.Vector(*e["scale"]))
        a.set_actor_label(e["label"])
        a.set_folder_path(e["folder"])
        if "material" in e and isinstance(a, unreal.DecalActor):
            if e["material"]:
                a.decal.set_decal_material(load(e["material"]))
            a.decal.set_editor_property("decal_size", unreal.Vector(*e["size"]))
            if "sort_order" in e:
                a.decal.set_editor_property("sort_order", e["sort_order"])
        if e.get("niagara") and isinstance(a, unreal.NiagaraActor):
            a.niagara_component.set_asset(load(e["niagara"]))
        n += 1
    by_label = {a.get_actor_label(): a for a in all_actors()}
    ni = 0
    for e in rec["instances"]:
        a = by_label.get(e["owner"])
        comp = next((c for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent)
                     if c.get_name() == e["comp"]), None) if a else None
        if comp is None:
            missing.append(_inst_key(e))
            continue
        comp.modify()
        comp.add_instance(unreal.Transform(unreal.Vector(*e["loc"]),
                                           unreal.Rotator(roll=e["rot"][0], pitch=e["rot"][1], yaw=e["rot"][2]),
                                           unreal.Vector(*e["scale"])), True)
        ni += 1
    print("restored actors/decals %d, instances %d, missing %d %s" % (n, ni, len(missing), missing[:10]))


# ------------------------------------------------------------------ 2. landscape cut
def _grid(land):
    ltf = land.get_actor_transform()
    inv = ltf.inverse()
    x0, x1, y0, y1 = LAND_REGION
    lo = inv.transform_location(unreal.Vector(x0, y0, 0))
    hi = inv.transform_location(unreal.Vector(x1, y1, 0))
    i0, i1 = int(math.ceil(min(lo.x, hi.x))), int(math.floor(max(lo.x, hi.x)))
    j0, j1 = int(math.ceil(min(lo.y, hi.y))), int(math.floor(max(lo.y, hi.y)))
    return ltf, i0, j0, i1, j1


def _layers(land):
    tl = land.get_editor_property("target_layers")
    names = [str(k) for k in tl.keys()]
    infos = [tl[k].get_editor_property("layer_info_obj") for k in tl.keys()]
    return names, infos


def _read(path, fmt, n):
    return list(struct.unpack("<%d%s" % (n, fmt), open(path, "rb").read()))


def _write(path, fmt, vals):
    open(path, "wb").write(struct.pack("<%d%s" % (len(vals), fmt), *vals))


def _pave_t(x, y):
    """1 inside a pave rectangle, feathered to 0 over PAVE_FEATHER outside."""
    best = 0.0
    for x0, x1, y0, y1 in PAVE:
        dx = max(x0 - x, 0.0, x - x1)
        dy = max(y0 - y, 0.0, y - y1)
        d = math.hypot(dx, dy)
        if d < PAVE_FEATHER:
            best = max(best, 1.0 - d / PAVE_FEATHER)
    return best


def land_cut():
    land = landscape()
    ltf, i0, j0, i1, j1 = _grid(land)
    names, infos = _layers(land)
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    os.makedirs(LAND_DIR, exist_ok=True)
    cur_h = LAND_DIR + "cur_height.r16"
    cur_l = [LAND_DIR + "cur_%s.r8" % n for n in names]
    ok = unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, cur_h, infos, cur_l)
    assert ok, "landscape export failed"
    orig_h = LAND_DIR + "orig_height.r16"
    meta = LAND_DIR + "region.json"
    if not os.path.exists(orig_h):
        open(orig_h, "wb").write(open(cur_h, "rb").read())
        for n, f in zip(names, cur_l):
            open(LAND_DIR + "orig_%s.r8" % n, "wb").write(open(f, "rb").read())
        json.dump(dict(i0=i0, j0=j0, i1=i1, j1=j1, layers=names, region=LAND_REGION), open(meta, "w"))
    m = json.load(open(meta))
    assert (m["i0"], m["j0"], m["i1"], m["j1"]) == (i0, j0, i1, j1), "region changed since the originals were kept"
    base_h = _read(orig_h, "H", nx * ny)
    base_l = [_read(LAND_DIR + "orig_%s.r8" % n, "B", nx * ny) for n in names]
    cur = _read(cur_h, "H", nx * ny)
    sz = ltf.scale3d.z
    to_h = lambda z: int(round((z - ltf.translation.z) * 128.0 / sz + 32768))
    bed = to_h(BED_Z)
    new_h = list(base_h)
    new_l = [list(v) for v in base_l]
    li = {n: k for k, n in enumerate(names)}
    n_cut = n_paint = 0
    for j in range(ny):
        for i in range(nx):
            w = ltf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            k = j * nx + i
            if is_water(w.x, w.y):
                new_h[k] = min(base_h[k], bed)
                for L in new_l:
                    L[k] = 0
                for n, v in BED_W.items():
                    new_l[li[n]][k] = v
                n_cut += 1
                continue
            t = _pave_t(w.x, w.y)
            if t > 0.0:
                tgt = [0] * len(names)
                for n, v in PAVE_W.items():
                    tgt[li[n]] = v
                vals = [base_l[q][k] * (1.0 - t) + tgt[q] * t for q in range(len(names))]
                s = sum(vals) or 1.0
                vals = [int(round(v * 255.0 / s)) for v in vals]
                vals[li["BerlinCobble"]] += 255 - sum(vals)
                for q in range(len(names)):
                    new_l[q][k] = vals[q]
                n_paint += 1
    if cur != base_h and cur != new_h:
        changed = sum(1 for a, b in zip(cur, base_h) if a != b)
        print("WARNING: landscape heights differ from the kept originals at %d vertices (and are not our cut)" % changed)
    _write(LAND_DIR + "new_height.r16", "H", new_h)
    for n, L in zip(names, new_l):
        _write(LAND_DIR + "new_%s.r8" % n, "B", L)
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(
        land, i0, j0, i1, j1, LAND_DIR + "new_height.r16", infos, [LAND_DIR + "new_%s.r8" % n for n in names])
    print("land cut: region i %d..%d j %d..%d, %d vertices cut to %.0f cm, %d painted, import %s" % (
        i0, i1, j0, j1, n_cut, BED_Z, n_paint, ok))
    assert ok
    return n_cut


def restore_land():
    land = landscape()
    names, infos = _layers(land)
    m = json.load(open(LAND_DIR + "region.json"))
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(
        land, m["i0"], m["j0"], m["i1"], m["j1"], LAND_DIR + "orig_height.r16", infos,
        [LAND_DIR + "orig_%s.r8" % n for n in names])
    print("restore land", ok)


# ------------------------------------------------------------------ 3. set pieces
def place_water():
    src = next(a for a in all_actors() if a.get_actor_label() == WATER_SOURCE_LABEL)
    mesh = src.static_mesh_component.static_mesh
    mat = src.static_mesh_component.get_material(0)
    x0, x1, y0, y1 = X_QUAY - 100.0, 12000.0, Y_W - 100.0, Y_E + 100.0     # butts the Spree plane (X >= 12000)
    a = spawn_mesh(PFX + "Basin_Water", mesh, (x0 + x1) / 2, (y0 + y1) / 2, src.get_actor_location().z,
                   scale=((x1 - x0) / 100.0, (y1 - y0) / 100.0, 1.0), nav=False, collision=False)
    comp = a.static_mesh_component
    comp.set_material(0, mat)
    comp.set_editor_property("cast_shadow", False)
    return a


def wall_mesh():
    for path in (WALL_MESH,):
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            return load(path)
    bp = unreal.EditorAssetLibrary.load_blueprint_class(WALL_BP)
    cdo = unreal.get_default_object(bp)
    for c in cdo.get_components_by_class(unreal.StaticMeshComponent):
        if c.static_mesh is not None:
            return c.static_mesh
    raise RuntimeError("no wall mesh")


WALL_LEN = 2260.0      # SM_Wall_14 spans local X -2260..0 (rail-yard memory); measured again in wall_info()
WALL_TOP_ABOVE = 12.0  # coping above the quay ground


def wall_info():
    m = wall_mesh()
    b = m.get_bounding_box()
    return m, b


def quay_segments():
    """(name, (x0,y0), (x1,y1), water side +1 = left of a->b / -1 = right)."""
    (cqx, cqy), (chx, chy) = chamfer_points()
    e_head = spree_edge_x(Y_E) - 50.0
    e_west = spree_edge_x(Y_W) - 50.0
    return [("South", (X_QUAY, Y_W), (X_QUAY, cqy)),
            ("Chamfer", (cqx, cqy), (chx, chy)),
            ("Head", (chx, Y_E), (e_head, Y_E)),
            ("West", (X_QUAY, Y_W), (e_west, Y_W)),
            ("MoleS", (X_MOLE_S, Y_MOLE_W), (X_MOLE_S, Y_MOLE_E)),
            ("MoleN", (X_MOLE_N, Y_MOLE_W), (X_MOLE_N, Y_MOLE_E)),
            ("MoleW", (X_MOLE_S, Y_MOLE_W), (X_MOLE_N, Y_MOLE_W)),
            ("MoleE", (X_MOLE_S, Y_MOLE_E), (X_MOLE_N, Y_MOLE_E))]


def place_quay_walls():
    """Quay faces from the Rus concrete wall mesh (plain static meshes: the Rus_Wall BP is an owned, targetable
    building). The face is laid on the land side of each edge; the module is shortened only by overlap."""
    m, b = wall_info()
    length = b.max.x - b.min.x
    thick = b.max.y - b.min.y
    height = b.max.z - b.min.z
    out = []
    for name, a, c in quay_segments():
        dx, dy = c[0] - a[0], c[1] - a[1]
        L = math.hypot(dx, dy)
        ux, uy = dx / L, dy / L
        # land side normal: away from the water
        mx, my = (a[0] + c[0]) / 2, (a[1] + c[1]) / 2
        nx, ny = -uy, ux
        if is_water(mx + nx * 150.0, my + ny * 150.0) and not in_mole(mx + nx * 150.0, my + ny * 150.0):
            nx, ny = -nx, -ny
        n = max(1, int(math.ceil(L / (length - 20.0))))
        step = (L - length) / (n - 1) if n > 1 else 0.0
        yaw = math.degrees(math.atan2(uy, ux))
        for k in range(n):
            s = (k * step + length / 2.0) if n > 1 else L / 2.0
            cx, cy = a[0] + ux * s + nx * (thick / 2.0), a[1] + uy * s + ny * (thick / 2.0)
            zg = max(gz(cx + nx * thick, cy + ny * thick), gz(a[0] + ux * s + nx * 200, a[1] + uy * s + ny * 200))
            z = zg + WALL_TOP_ABOVE - b.max.z
            # mesh local: X -length..0 along, Y centred on (b.min.y + b.max.y)/2
            off_x = -(b.min.x + b.max.x) / 2.0
            off_y = -(b.min.y + b.max.y) / 2.0
            r = math.radians(yaw)
            px = cx + off_x * math.cos(r) - off_y * math.sin(r)
            py = cy + off_x * math.sin(r) + off_y * math.cos(r)
            roll = 0.0
            pitch = 0.0
            zz = z
            if name == "MoleE":           # the blown root: the face lies broken, tipped into the gap
                pitch, roll, zz = 4.0, -12.0, z - 120.0
            out.append(spawn_mesh("%sQuay_%s_%d" % (PFX, name, k), m, px, py, zz, yaw=yaw, pitch=pitch, roll=roll))
    print("quay faces: %d modules (%.0f x %.0f x %.0f cm)" % (len(out), length, thick, height))
    return out


def place_cranes():
    out = []
    for k, (x, y, yaw, state) in enumerate(CRANES):
        if state == "stand":
            # the BP's boom points along its local -Y: actor yaw = boom heading + 90
            a = spawn_bp("%sCrane_%d" % (PFX, k), CRANE_BP, x, y, gz(x, y) - 5.0, yaw=yaw + 90.0)
            out.append(a)
        else:
            fx, fy = fallen_origin()
            a = spawn_mesh(PFX + "Crane_Fallen", CRANE_FALLEN, fx, fy, gz(fx, fy) - 5.0, yaw=yaw, nav=False,
                           collision=False)
            out.append(a)
    return out


WALK_PROFILE = [(-250.0, -8.0), (100.0, 30.0), (2580.0, 30.0), (2860.0, -12.0)]   # (d cm beyond the front edge, z)
WALK_WIDTH = 160.0


def place_walkway(placeholder=False):
    fx, fy = fallen_origin()
    y = fy + WALK_OFFSET_Y
    if not placeholder:
        a = spawn_mesh(PFX + "CraneBridge_Walk", WALK_MESH, fx, y, gz(fx, y), yaw=0.0, nav=True)
        return [a]
    # placeholder: engine cubes along the profile (the proof of the riskiest part before modelling)
    cube = load("/Engine/BasicShapes/Cube")
    z0 = gz(fx, y)
    zm = gz(fx + 2860.0, y)
    out = []
    for k, ((d0, z_0), (d1, z_1)) in enumerate(zip(WALK_PROFILE, WALK_PROFILE[1:])):
        za = z0 + z_0
        zb = (zm if k == len(WALK_PROFILE) - 2 else z0) + z_1
        L = math.hypot(d1 - d0, zb - za)
        pitch = math.degrees(math.atan2(zb - za, d1 - d0))
        cx, cz = fx + (d0 + d1) / 2.0, (za + zb) / 2.0 - 10.0
        out.append(spawn_mesh("%sTest_Walk_%d" % (PFX, k), cube, cx, y, cz, pitch=pitch,
                              scale=((L + 40.0) / 100.0, WALK_WIDTH / 100.0, 0.2)))
    return out




TANK_BLOCK_D = (-60.0, 2700.0)     # on the ramp foot (quay) and on the mole landing
TANK_BLOCK_SCALE = (4.0, 4.0, 4.0)


def place_tank_blockers():
    """Extra stop for vehicles at both walkway ends (a nav modifier: on this DynamicModifiersOnly map it works in
    PIE / game only; the 1.6 m walkway width is what keeps tank nav off it in every world)."""
    fx, fy = fallen_origin()
    out = []
    for k, d in enumerate(TANK_BLOCK_D):
        x, y = fx + d, fy + WALK_OFFSET_Y
        a = spawn_bp("%sTankBlock_%d" % (PFX, k), TANK_BLOCKER, x, y, gz(x, y))
        a.set_actor_scale3d(unreal.Vector(*TANK_BLOCK_SCALE))      # the BP box is 64 cm: 2.6 m over each walkway end
        out.append(a)
    return out


BARGE_DRAFT = 150.0    # floating draft (cm); the mesh origin is the keel


def place_barges():
    out = []
    for label, x, y, yaw, sink, roll, pitch in BARGES:
        z = WATER_Z - BARGE_DRAFT - sink * 100.0
        a = spawn_bp(label, BARGE_BP, x, y, z, yaw=yaw, pitch=pitch, roll=roll)
        for comp in a.get_components_by_class(unreal.StaticMeshComponent):
            comp.set_editor_property("can_ever_affect_navigation", False)
        out.append(a)
    return out


def place_silos():
    out = []
    m = load(SILO)
    b = m.get_bounding_box()
    for k, (x, y) in enumerate(SILOS):
        z = min(gz(x + dx, y + dy) for dx in (-200, 0, 200) for dy in (-200, 0, 200)) - b.min.z - 5.0
        out.append(spawn_mesh("%sSilo_%d" % (PFX, k), m, x, y, z, yaw=17.0 + 31.0 * k))
    return out


RUIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_"
# (kit id, local x, local y, yaw) round WAREHOUSE["c"]; kit lengths measured 2026-12-01 (pieces run along local Y):
# B2_Facade2St_A 13.0 m / 8.3 m high, B4_Firewall 13.0 m / 17.2 m, B1_Facade1St_A/B 7.0 m / 5 m, B6_Stub_A 10.0 m /
# 1.6 m, B8_DebrisBed 11.5 x 9 m. A 13 x 39 m brick shell: firewalled back (west), a 10 m cart opening in the quay side,
# the east end half open, two debris beds inside.
WAREHOUSE_PARTS = [
    ("B4_Firewall", -650.0, -1350.0, 0.0), ("B2_Facade2St_A", -650.0, 0.0, 0.0), ("B4_Firewall", -650.0, 1350.0, 0.0),
    ("B2_Facade2St_A", 650.0, -1350.0, 180.0), ("B1_Facade1St_A", 650.0, 650.0, 180.0),
    ("B6_Stub_A", 650.0, 1500.0, 180.0),
    ("B2_Facade2St_A", 0.0, -2000.0, 90.0), ("B1_Facade1St_B", -300.0, 2000.0, -90.0),
    ("B8_DebrisBed", 0.0, -650.0, 90.0), ("B8_DebrisBed", -50.0, 700.0, 80.0),
]


def place_warehouse():
    cx, cy = WAREHOUSE["c"]
    out = []
    for k, (kit, lx, ly, yaw) in enumerate(WAREHOUSE_PARTS):
        x, y = cx + lx, cy + ly
        out.append(spawn_bp("%sWarehouse_%d_%s" % (PFX, k, kit.split("_")[0]), RUIN + kit, x, y, gz(x, y), yaw=yaw))
    return out


def place_rail():
    (x0, y0), (x1, y1) = RAIL
    n = 4
    pts = [(x0 + (x1 - x0) * k / (n - 1), y0 + (y1 - y0) * k / (n - 1)) for k in range(n)]
    a = spawn_bp(PFX + "Rail", ROAD_SPLINE, pts[0][0], pts[0][1], gz(*pts[0]) - RAIL_SINK)
    spline = a.get_component_by_class(unreal.SplineComponent)
    spline.set_spline_points([unreal.Vector(x, y, gz(x, y) - RAIL_SINK) for x, y in pts],
                             unreal.SplineCoordinateSpace.WORLD, True)
    a.set_editor_property("RoadMesh", load(RAIL_MESH))
    a.set_editor_property("RoadMaterial", None)
    a.set_editor_property("bUseCollision", False)
    a.set_editor_property("bAllowDecals", False)
    try:
        a.rerun_construction_scripts()
    except Exception:
        pass
    out = [a]
    for k, (path, x, y, yaw) in enumerate(WAGONS):
        m = load(path)
        b = m.get_bounding_box()
        z = gz(x, y) - RAIL_SINK + 113.5 - b.min.z      # wheels on the rail tops (113.5 cm above the track pivot)
        out.append(spawn_mesh("%sWagon_%d" % (PFX, k), m, x, y, z, yaw=yaw))
    return out


def place_props():
    out = []
    for k, (path, x, y, yaw) in enumerate(CONTAINERS):
        m = load(path)
        out.append(spawn_mesh("%sContainer_%d" % (PFX, k), m, x, y, gz(x, y) - m.get_bounding_box().min.z - 3.0, yaw=yaw))
    for k, (n, x, y, yaw) in enumerate(BOATS):
        out.append(spawn_mesh("%sRowboat_%d" % (PFX, k), BOAT % n, x, y, WATER_Z - 35.0, yaw=yaw, roll=6.0 - 12.0 * k,
                              nav=False))
    # bollards along the south quay and the mole south face
    m = load(PILAR)
    ys = [Y_W + 600.0 + 800.0 * i for i in range(9)]
    for k, y in enumerate(ys):
        x = X_QUAY - 60.0
        if lane_side(x, y) < LANE_CLEAR + 200.0:
            continue
        out.append(spawn_mesh("%sBollard_S%d" % (PFX, k), m, x, y, gz(x, y), yaw=0.0, nav=False))
    for k, y in enumerate((Y_MOLE_W + 700.0, Y_MOLE_W + 1700.0, Y_MOLE_E - 900.0)):
        x = X_MOLE_S + 60.0
        out.append(spawn_mesh("%sBollard_M%d" % (PFX, k), m, x, y, gz(x, y), yaw=180.0, nav=False))
    return out


def place_garrison():
    sx, sy = STRONGPOINT_AT
    # native class: copy an existing strongpoint (spawn_actor_from_class crashes under -nullrhi) and reset it
    srcs = [x for x in all_actors() if isinstance(x, unreal.EnemyStrongpoint) and not x.get_actor_label().startswith(PFX)]
    src = next((x for x in srcs if x.get_actor_label() == "RY_Strongpoint"), srcs[0] if srcs else None)
    if src is None:
        raise RuntimeError("no EnemyStrongpoint on the map to duplicate")
    sp = duplicate_native(src, PFX + "Strongpoint", sx, sy, gz(sx, sy))
    sp.tags = []
    # as boulevard_place: release / timing stay as duplicated from RY_Strongpoint (release Never = hold the posts)
    reinf = sp.get_editor_property("reinforcements")
    reinf.set_editor_property("spawners", [])
    sp.set_editor_property("reinforcements", reinf)
    tr = sp.get_editor_property("trenches")
    tr.set_editor_property("dig_trenches", False)
    sp.set_editor_property("trenches", tr)
    mm = sp.get_editor_property("minimap")
    mm.set_editor_property("show_on_minimap", False)
    sp.set_editor_property("minimap", mm)
    sp.set_editor_property("units_set_by_mission", False)
    sp.set_editor_property("strongpoint_id", "Harbour")
    sp.set_editor_property("enemy_player", SOVIET)
    posts = []
    for post_id, x, y, yaw, kind, sub in POSTS:
        unit = unreal.EnemyPlacementUnit()
        if kind == "vehicle":
            unit.set_editor_property("kind", unreal.EnemyPlacementUnitKind.VEHICLE)
            unit.set_editor_property("vehicle_subtype", getattr(unreal.TankSubtype, sub))
        else:
            unit.set_editor_property("kind", unreal.EnemyPlacementUnitKind.SQUAD)
            unit.set_editor_property("squad_subtype", getattr(unreal.SquadSubtype, sub))
        post = unreal.EnemyStrongpointPost()
        post.set_editor_property("post_id", post_id)
        post.set_editor_property("post", unreal.Transform(unreal.Vector(x - sx, y - sy, 0.0),
                                                          unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(1, 1, 1)))
        post.set_editor_property("unit_options", [unit])
        post.set_editor_property("dig_in", False)
        post.set_editor_property("take_nearby_cover", False)
        posts.append(post)
    sp.set_editor_property("posts", posts)
    return [sp]


def place_test():
    """Riskiest-first proof: cut + placeholder walkway + water (no models)."""
    delete_own()
    land_cut()
    place_water()
    place_walkway(placeholder=True)


def place():
    n_own = delete_own()
    report = {"deleted_own": n_own}
    report["clear"] = clear_dress(fresh=(n_own == 0))
    report["land_vertices_cut"] = land_cut()
    steps = [("water", place_water), ("quay", place_quay_walls), ("cranes", place_cranes), ("walk", place_walkway),
             ("tank_blockers", place_tank_blockers), ("barges", place_barges), ("silos", place_silos),
             ("warehouse", place_warehouse), ("rail", place_rail), ("props", place_props),
             ("garrison", place_garrison)]
    for name, fn in steps:
        res = fn()
        n = len(res) if isinstance(res, list) else 1
        report[name] = n
    labels = sorted(a.get_actor_label() for a in all_actors() if a.get_actor_label().startswith(PFX))
    report["actors"] = len(labels)
    print("HARBOUR PLACE", json.dumps(report))
    return report
