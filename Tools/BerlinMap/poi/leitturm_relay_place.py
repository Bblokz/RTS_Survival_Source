"""Leitturm relay on Ger_Berlin (owner pick A "Feldreparatur", 2026-11-29): puts the repaired relay and its pieces on the
map, rebuilds the navmesh, checks the relay triggers and saves. Headless, no GPU:

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file> [--dry]" -nullrhi
        -DisablePlugins=Fab,BpGeneratorUltimate

A -nullrhi commandlet may save Ger_Berlin only while no landscape proxy bakes material position offset into collision
(the PreSave shader path); the script refuses otherwise. Back the umap up before running (Saved/BerlinRelay/backup).

Placement is authored in the bunker generator's design frame (metres, before centring), read from
D:/Blender/.../BerlinZooRadioBunker/Relay/Build/relay_layout.json where the Blender build wrote it:
  pivot frame = design - (0.215, 1.295); Unreal local = (x, -y) * 100; world = POI_ZooRadioBunker transform.
Actors (label prefix LTR_, outliner folder Berlin/LeitturmRelay; rerun replaces them):
  POI_ZooRadioBunker       mesh -> SM_Berlin_LeitturmRelay (transform kept)
  LTR_RelayFlag            BP_Berlin_RelayFlag on the roof, front -Y corner
  LTR_RoofDShK             Rus_BXP_DShKPit, instance mesh SM_LTR_DShKRoofNest, tag BerlinRelayRoofGun, owner 2
  LTR_PlateBags_1/2        SM_Rus_Sandbag_SingleStraight rows weighting the patch plates (seated on the plates)
  LTR_Generator            SM_Trailer_Generator beside the +Y wall (cable riser in the relay mesh ends at it)
  LTR_CableDrum_1/2, LTR_FuelDrum_1..3
  LTR_PhonePole            SM_LTR_PhonePole; pivot at the bunker's z so the roof wire meets the insulators
Writes Saved/BerlinRelay/place_report.json and LTR_PLACE log lines.
"""
import json
import math
import sys
import traceback

import unreal

MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/LeitturmRelay/"
LAYOUT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinZooRadioBunker/Relay/Build/relay_layout.json"
REPORT = "D:/UE5Projects/RTS_Survival/Saved/BerlinRelay/place_report.json"
FOLDER = "Berlin/LeitturmRelay"
PREFIX = "LTR_"
ROOF = 375.0
CENTRE = (0.215, 1.295)
PIT_BP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Rus_BXP_DShKPit"
SANDBAG = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_SingleStraight"
MESHES = {
    "relay": HOME + "SM_Berlin_LeitturmRelay",
    "nest": HOME + "SM_LTR_DShKRoofNest",
    "pole": HOME + "SM_LTR_PhonePole",
    "generator": "/Game/IndustrialArea/Meshes/SM_Trailer_Generator",
    "spool": "/Game/Hangar/Meshes/SM_cable_spool_b",
    "barrel": "/Game/MillitaryBase/Meshes/SM_Barrel_Gasoline",
}
TRIGGER_CENTRE = unreal.Vector(-10500, -43000, 0)
TRIGGER_RADIUS = 1500.0
REACH_CENTRE = unreal.Vector(-13542, -40556, 0)
REACH_RADIUS = 4500.0
NAV_FROM = [unreal.Vector(-8000, -38000, 0), unreal.Vector(-6000, -44000, 0), unreal.Vector(-9500, -36500, 0)]
DRY = "--dry" in sys.argv
R = {"steps": []}


def log(*a):
    s = " ".join(str(x) for x in a)
    R["steps"].append(s)
    unreal.log("LTR_PLACE " + s)


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


class Frame:
    """Bunker design frame -> world."""

    def __init__(self, bunker):
        self.loc = bunker.get_actor_location()
        self.yaw = bunker.get_actor_rotation().yaw
        self.c, self.s = math.cos(math.radians(self.yaw)), math.sin(math.radians(self.yaw))

    def world(self, dx, dy, dz_cm=0.0):
        lx, ly = (dx - CENTRE[0]) * 100.0, -(dy - CENTRE[1]) * 100.0
        return unreal.Vector(self.loc.x + lx * self.c - ly * self.s, self.loc.y + lx * self.s + ly * self.c,
                             self.loc.z + dz_cm)

    def along_x_yaw(self):
        """World yaw that turns a mesh's local +Y along the bunker's design X."""
        return self.yaw - 90.0


def trace(start, end, complex_=True, ignore=(), only=None):
    """All hits from start to end (Visibility); `only` keeps hits on those actors."""
    hits = unreal.SystemLibrary.line_trace_multi(world(), start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 complex_, list(ignore), unreal.DrawDebugTrace.NONE, True)
    out = []
    only_labels = None if only is None else {o.get_actor_label() for o in only}
    for h in hits or []:
        t = h.to_tuple()
        actor = t[9]
        if only_labels is not None and (actor is None or actor.get_actor_label() not in only_labels):
            continue
        out.append((t[4].z, actor.get_actor_label() if actor else None, actor))
    return out


def landscape_actors():
    return [a for a in eas().get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)]


IGNORE = []      # every non-landscape actor near the relay (a multi trace stops at the first blocking hit)
BLOCKERS = {}


def ground_z(x, y, lands):
    hits = trace(unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), False, ignore=IGNORE)
    for z, label, _a in hits:
        if label in {l.get_actor_label() for l in lands}:
            return z
        BLOCKERS[label] = BLOCKERS.get(label, 0) + 1
    return None


def collect_ignore(centre, radius=4500.0):
    IGNORE.clear()
    for a in eas().get_all_level_actors():
        if isinstance(a, unreal.LandscapeProxy):
            continue
        l = a.get_actor_location()
        if math.hypot(l.x - centre.x, l.y - centre.y) < radius:
            IGNORE.append(a)


def tilt_to_ground(actor, mesh, land_z, name):
    """Pitch/roll the actor to the ground under its four footprint corners, then sink the lowest corner 2 cm.
    Returns the corner gaps (cm, + = above ground) after seating."""
    box = mesh.get_bounding_box()
    tf = actor.get_actor_transform()
    corners = [unreal.Vector(x, y, box.min.z) for x in (box.min.x, box.max.x) for y in (box.min.y, box.max.y)]
    g = [land_z(tf.transform_location(c).x, tf.transform_location(c).y) for c in corners]
    length = box.max.y - box.min.y
    width = box.max.x - box.min.x
    sx = actor.get_actor_scale3d()
    dz_y = ((g[1] + g[3]) - (g[0] + g[2])) / 2.0        # +Y end minus -Y end
    dz_x = ((g[2] + g[3]) - (g[0] + g[1])) / 2.0        # +X side minus -X side
    pitch_y = math.degrees(math.atan2(dz_y, length * sx.y))
    roll_x = math.degrees(math.atan2(dz_x, width * sx.x))
    r = actor.get_actor_rotation()
    # local +X tilts by pitch (nose up = +pitch), local +Y by roll (UE: +roll lowers +Y)
    actor.set_actor_rotation(unreal.Rotator(-pitch_y, roll_x, r.yaw), False)   # (roll, pitch, yaw)
    tf = actor.get_actor_transform()
    gaps = []
    for c, gz in zip(corners, g):
        w = tf.transform_location(c)
        gaps.append(w.z - land_z(w.x, w.y))
    shift = -2.0 - min(gaps)
    loc = actor.get_actor_location()
    actor.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + shift), False, False)
    gaps = [round(x + shift, 1) for x in gaps]
    log("tilt", name, "ground", [round(x, 1) for x in g], "pitch %.2f roll %.2f" % (pitch_y, roll_x), "corner gaps", gaps)
    return gaps


def mesh_local_verts(mesh):
    pts = []
    for sec in range(mesh.get_num_sections(0)):
        v, _t, _n, _uv, _tg = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, sec)
        pts += v
    return pts


def footprint_samples(actor, mesh, n=5):
    box = mesh.get_bounding_box()
    tf = actor.get_actor_transform()
    out = []
    for i in range(n):
        for j in range(n):
            lx = box.min.x + (box.max.x - box.min.x) * i / (n - 1)
            ly = box.min.y + (box.max.y - box.min.y) * j / (n - 1)
            out.append(tf.transform_location(unreal.Vector(lx, ly, 0)))
    return out


def lowest_vertex_z(actor, mesh):
    tf = actor.get_actor_transform()
    return min(tf.transform_location(p).z for p in mesh_local_verts(mesh))


def seat_on(actor, mesh, surface_z_fn, sink=2.0, name=""):
    """Lowest LOD0 vertex onto the lowest surface under the footprint, minus `sink` cm."""
    zs = []
    for p in footprint_samples(actor, mesh):
        z = surface_z_fn(p.x, p.y)
        if z is not None:
            zs.append(z)
    if not zs:
        raise RuntimeError("no surface under " + name)
    target = min(zs) - sink
    low = lowest_vertex_z(actor, mesh)
    loc = actor.get_actor_location()
    actor.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + (target - low)), False, False)
    spread = max(zs) - min(zs)
    log("seat", name, "surface min %.1f max %.1f spread %.1f" % (min(zs), max(zs), spread))
    return spread


def spawn_mesh(label, mesh, loc, yaw, scale=(1, 1, 1)):
    a = eas().spawn_actor_from_class(unreal.StaticMeshActor, loc, unreal.Rotator(0, 0, yaw))   # (roll, pitch, yaw)
    a.static_mesh_component.set_static_mesh(mesh)
    a.set_actor_scale3d(unreal.Vector(*scale))
    a.set_actor_label(label)
    a.set_folder_path(FOLDER)
    IGNORE.append(a)
    return a


def centre_on(actor, mesh, target_xy):
    """Moves the actor so its mesh bounds centre lands on target_xy."""
    box = mesh.get_bounding_box()
    c_local = unreal.Vector((box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2, 0)
    c_world = actor.get_actor_transform().transform_location(c_local)
    loc = actor.get_actor_location()
    actor.set_actor_location(unreal.Vector(loc.x + target_xy.x - c_world.x, loc.y + target_xy.y - c_world.y, loc.z),
                             False, False)


def nav_stats(tag):
    """Infantry (default nav data) reach: trigger-ring points, the door, the ReachLeitturm centre."""
    nav = unreal.NavigationSystemV1
    w = world()
    out = {"ring_reachable": 0, "ring_points": 0, "ring_on_nav": 0}
    starts = []
    for s in NAV_FROM:
        p = nav.project_point_to_navigation(w, unreal.Vector(s.x, s.y, 0), None, None, unreal.Vector(500, 500, 3000))
        if p is not None:
            starts.append(p)
    out["starts_on_nav"] = len(starts)
    best = 1e9
    for r in (600, 900, 1200, 1450):
        for k in range(16):
            a = 2 * math.pi * k / 16
            q = unreal.Vector(TRIGGER_CENTRE.x + r * math.cos(a), TRIGGER_CENTRE.y + r * math.sin(a), 0)
            out["ring_points"] += 1
            p = nav.project_point_to_navigation(w, q, None, None, unreal.Vector(60, 60, 3000))
            if p is None:
                continue
            out["ring_on_nav"] += 1
            for s in starts:
                path = nav.find_path_to_location_synchronously(w, s, p)
                if path and path.is_valid() and not path.is_partial():
                    out["ring_reachable"] += 1
                    d = math.hypot(p.x - TRIGGER_CENTRE.x, p.y - TRIGGER_CENTRE.y)
                    best = min(best, d)
                    break
    out["closest_reachable_to_bunker_cm"] = round(best)
    for name, q in (("door_front", FRAME.world(6.5, 2.0)), ("reach_centre", REACH_CENTRE)):
        p = nav.project_point_to_navigation(w, unreal.Vector(q.x, q.y, 0), None, None, unreal.Vector(200, 200, 3000))
        ok = False
        if p is not None and starts:
            path = nav.find_path_to_location_synchronously(w, starts[0], p)
            ok = bool(path and path.is_valid() and not path.is_partial())
        out[name] = {"on_nav": p is not None, "reachable": ok}
    # negative check: nav must go round the bunker, not through its walls. Paths between ground points on opposite
    # sides are compared with the straight line (a project/height check is unreliable: failed projections return 0).
    out["through_paths"] = {}
    for name, (a_, b_) in {"south_north": ((-2.0, -10.5), (-2.5, 10.5)), "front_back": ((7.5, -2.0), (-8.6, -2.0))}.items():
        pa, pb = FRAME.world(*a_), FRAME.world(*b_)
        qa = nav.project_point_to_navigation(w, unreal.Vector(pa.x, pa.y, FRAME.loc.z), None, None, unreal.Vector(150, 150, 300))
        qb = nav.project_point_to_navigation(w, unreal.Vector(pb.x, pb.y, FRAME.loc.z), None, None, unreal.Vector(150, 150, 300))
        rec = {"a_on_nav": qa is not None, "b_on_nav": qb is not None}
        if qa is not None and qb is not None:
            path = nav.find_path_to_location_synchronously(w, qa, qb)
            rec["straight_m"] = round(math.hypot(qa.x - qb.x, qa.y - qb.y) / 100, 1)
            if path and path.is_valid():
                pts = path.get_editor_property("path_points")
                rec["path_m"] = round(sum(math.hypot(p2.x - p1.x, p2.y - p1.y) for p1, p2 in zip(pts, pts[1:])) / 100, 1)
                rec["partial"] = bool(path.is_partial())
                # a path through the block would stay within the footprint (13 x 15 m) around the centre
                rec["min_dist_to_centre_m"] = round(min(_seg_dist(p1, p2, FRAME.loc) for p1, p2 in zip(pts, pts[1:])) / 100, 2)
        out["through_paths"][name] = rec
    room = FRAME.world(0.4, 0.0)
    p = nav.project_point_to_navigation(w, unreal.Vector(room.x, room.y, FRAME.loc.z), None, None, unreal.Vector(60, 60, 120))
    reach = False
    if p is not None and starts:
        path = nav.find_path_to_location_synchronously(w, starts[0], p)
        reach = bool(path and path.is_valid() and not path.is_partial())
    out["radio_room"] = {"on_nav": p is not None, "reachable": reach}
    out["bunker_collides"] = bool(trace(unreal.Vector(FRAME.loc.x, FRAME.loc.y, FRAME.loc.z + 3000),
                                        unreal.Vector(FRAME.loc.x, FRAME.loc.y, FRAME.loc.z - 100), False,
                                        only=[a for a in eas().get_all_level_actors()
                                              if a.get_actor_label() == "POI_ZooRadioBunker"]))
    log("nav", tag, json.dumps(out))
    return out


def _seg_dist(p1, p2, c):
    ax, ay, bx, by = p1.x, p1.y, p2.x, p2.y
    dx, dy = bx - ax, by - ay
    t = 0.0 if dx == dy == 0 else max(0.0, min(1.0, ((c.x - ax) * dx + (c.y - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(ax + t * dx - c.x, ay + t * dy - c.y)


def rebuild_nav():
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")
    building = unreal.NavigationSystemV1.get_navigation_system(world()).is_navigation_being_built(world())
    log("RebuildNavigation done, still building:", building)
    return building


FRAME = None


def place(lay):
    global FRAME
    acts = {a.get_actor_label(): a for a in eas().get_all_level_actors()}
    for label, a in list(acts.items()):
        if label.startswith(PREFIX):
            eas().destroy_actor(a)
    bunker = acts["POI_ZooRadioBunker"]
    FRAME = Frame(bunker)
    m = {k: unreal.load_asset(v) for k, v in MESHES.items()}
    m["sandbag"] = unreal.load_asset(SANDBAG) or unreal.load_asset(
        "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/SM_Rus_Sandbag_SingleStraight")
    if m["sandbag"] is None:
        found = unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival", True, False)
        path = next(p for p in found if p.endswith("SM_Rus_Sandbag_SingleStraight.SM_Rus_Sandbag_SingleStraight"))
        m["sandbag"] = unreal.load_asset(path)
    for k, v in m.items():
        if v is None:
            raise RuntimeError("missing mesh " + k)
    old = bunker.static_mesh_component.static_mesh.get_path_name()
    bunker.static_mesh_component.set_static_mesh(m["relay"])
    log("bunker mesh", old, "->", m["relay"].get_path_name(), "at", bunker.get_actor_location(), "yaw", FRAME.yaw)
    lands = landscape_actors()
    collect_ignore(FRAME.loc)

    def roof_z(x, y):
        """Analytic: the roof slab top is flat at +375 cm (the relay mesh's UCX block top; a -nullrhi commandlet does not
        rebuild the swapped mesh's collision, so traces miss it). Placements keep clear of the mortar-filled cracks."""
        return FRAME.loc.z + ROOF

    def plate_z(x, y):
        """Lowest patch plate top (plate 1: ROOF + 26 + 1.5 cm); the bags sink 1 cm, into the higher plates by <= 7 cm."""
        return FRAME.loc.z + ROOF + 27.5

    def land_z(x, y):
        return ground_z(x, y, lands)

    report = {}
    probe = FRAME.world(0.0, 0.0)
    for cx in (False, True):
        raw = trace(unreal.Vector(probe.x, probe.y, FRAME.loc.z + 3000), unreal.Vector(probe.x, probe.y, FRAME.loc.z - 100), cx)
        log("roof probe complex=%s" % cx, [(round(z, 1), lb) for z, lb, _a in raw][:6])
    # --- relay flag on the roof (front -Y corner): roof flat check under the foot and the three stays
    fx, fy = 3.5, -4.4
    flag_cls = unreal.EditorAssetLibrary.load_blueprint_class(HOME + "BP_Berlin_RelayFlag")
    zs = [roof_z(*[(FRAME.world(fx + dx, fy + dy).x, FRAME.world(fx + dx, fy + dy).y)][0])
          for dx, dy in ((0, 0), (0.75, 0), (-0.375, 0.65), (-0.375, -0.65))]
    flag = eas().spawn_actor_from_class(flag_cls, FRAME.world(fx, fy, ROOF), unreal.Rotator(0, 0, FRAME.yaw))
    flag.set_actor_location(unreal.Vector(flag.get_actor_location().x, flag.get_actor_location().y, max(zs)), False, False)
    flag.set_actor_label(PREFIX + "RelayFlag")
    IGNORE.append(flag)
    flag.set_folder_path(FOLDER)
    report["flag"] = {"roof_z_under_foot": zs, "z": flag.get_actor_location().z}
    # --- roof DShK pit with the berm-less nest mesh
    pit_cls = unreal.EditorAssetLibrary.load_blueprint_class(PIT_BP)
    px, py = 2.3, 3.3
    pit = eas().spawn_actor_from_class(pit_cls, FRAME.world(px, py, ROOF), unreal.Rotator(0, 0, 45.0))
    pit.set_actor_label(PREFIX + "RoofDShK")
    IGNORE.append(pit)
    pit.set_folder_path(FOLDER)
    pit.tags = [unreal.Name("BerlinRelayRoofGun")]
    bmc = [c for c in pit.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "BuildingMeshComponent"][0]
    bmc.set_static_mesh(m["nest"])
    ring = []
    for k in range(12):
        a = 2 * math.pi * k / 12
        for rr in (0.0, 1.2, 2.1):
            w_ = FRAME.world(px + rr * math.cos(a), py + rr * math.sin(a))
            ring.append(roof_z(w_.x, w_.y))
    ring = [z for z in ring if z is not None]
    pit.set_actor_location(unreal.Vector(pit.get_actor_location().x, pit.get_actor_location().y,
                                         min(ring) - lowest_vertex_z_local(m["nest"]) - 2.0), False, False)
    rtsc = pit.get_components_by_class(unreal.RTSComponent) if hasattr(unreal, "RTSComponent") else []
    owner = None
    if rtsc:
        owner = rtsc[0].get_editor_property("owning_player")
        if owner != 2:
            rtsc[0].set_editor_property("owning_player", 2)
            owner = rtsc[0].get_editor_property("owning_player")
    report["pit"] = {"roof_min": min(ring), "roof_max": max(ring), "z": pit.get_actor_location().z, "owner": owner,
                     "mesh": bmc.static_mesh.get_name()}
    # --- sandbag rows on the patch plates
    yaw = FRAME.along_x_yaw()
    sb_len = m["sandbag"].get_bounding_box().max.y - m["sandbag"].get_bounding_box().min.y
    rows = (((-2.0, -3.95), (2.6, -3.95)), ((-2.0, -0.45), (2.6, -0.45)))
    report["plate_bags"] = []
    for i, (p0, p1) in enumerate(rows, 1):
        mid = FRAME.world((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2, ROOF + 40)
        sy = (p1[0] - p0[0]) * 100.0 / sb_len
        a = spawn_mesh(PREFIX + "PlateBags_%d" % i, m["sandbag"], mid, yaw, (0.55, sy, 0.35))
        centre_on(a, m["sandbag"], mid)
        spread = seat_on(a, m["sandbag"], plate_z, 1.0, a.get_actor_label())
        report["plate_bags"].append({"label": a.get_actor_label(), "spread_cm": round(spread, 1),
                                     "z": a.get_actor_location().z})
    # --- generator beside the +Y wall, drums at its ends
    gen_xy = lay["generator"]["design_loc"]
    target = FRAME.world(gen_xy[0], gen_xy[1])
    gen = spawn_mesh(PREFIX + "Generator", m["generator"], target, yaw)
    centre_on(gen, m["generator"], target)
    seat_on(gen, m["generator"], land_z, 2.0, "generator")
    report["generator_corner_gaps"] = tilt_to_ground(gen, m["generator"], land_z, "generator")
    props = [("CableDrum_1", "spool", (-3.2, 8.0), 15.0, 0.8), ("CableDrum_2", "spool", (-4.0, 9.3), -20.0, 0.7),
             ("FuelDrum_1", "barrel", (3.5, 7.4), 0.0, 0.85), ("FuelDrum_2", "barrel", (4.0, 8.3), 40.0, 0.85),
             ("FuelDrum_3", "barrel", (3.4, 9.0), 80.0, 0.85)]
    for label, key, (dx, dy), dyaw, sc in props:
        t = FRAME.world(dx, dy)
        a = spawn_mesh(PREFIX + label, m[key], t, FRAME.yaw + dyaw, (sc, sc, sc))
        centre_on(a, m[key], t)
        seat_on(a, m[key], land_z, 2.0, label)
    # --- phone pole: pivot at the bunker z (wire end in the relay mesh is 3.3 m above it)
    pp = lay["phone_pole"]["design_loc"]
    t = FRAME.world(pp[0], pp[1], 0.0)
    pole = spawn_mesh(PREFIX + "PhonePole", m["pole"], t, FRAME.yaw - lay["phone_pole"]["design_yaw"])
    g = land_z(t.x, t.y)
    hits = trace(unreal.Vector(t.x, t.y, 20000), unreal.Vector(t.x, t.y, -20000), True,
                 ignore=[a for a in eas().get_all_level_actors() if a.get_actor_label().startswith(PREFIX)])
    report["phone_pole"] = {"pivot_z": t.z, "ground_z": g, "buried_cm": None if g is None else round(t.z - g + 30, 1),
                            "first_hit": hits[0][1] if hits else None}
    if g is None or not (-25.0 <= g - t.z <= 25.0):
        log("WARN phone pole ground out of range", g, t.z)
    # --- what each ground prop stands on (first hit under its centre)
    under = {}
    for a in eas().get_all_level_actors():
        lb = a.get_actor_label()
        if lb.startswith(PREFIX) and lb not in (PREFIX + "RelayFlag", PREFIX + "RoofDShK") and "PlateBags" not in lb:
            c = a.get_actor_location()
            h = trace(unreal.Vector(c.x, c.y, c.z + 50), unreal.Vector(c.x, c.y, c.z - 400), True, ignore=[a])
            under[lb] = h[0][1] if h else None
    report["standing_on"] = under
    report["ground_trace_blockers"] = BLOCKERS
    R["placement"] = report
    log("placed", json.dumps(report, default=str))


def lowest_vertex_z_local(mesh):
    return min(p.z for p in mesh_local_verts(mesh))


def fix_pit_hole_materials(pit):
    """Report only. The pit's WallHoleDamage DamagedMaterials are per slot of SM_DShKPit: [None, None, sandbag holes] for
    (RL_Earth, RL_Timber, RL_Sandbag). The roof nest keeps the last two slots, so the sandbag-hole entry (index 2) has
    no slot and the nest shows no shell holes; nothing wrong is applied. The array is EditDefaultsOnly (a child BP
    would be needed to remap it)."""
    if pit is None:
        return
    for c in pit.get_components_by_class(unreal.ActorComponent):
        if c.get_class().get_name() != "WallHoleDamageComponent":
            continue
        dm = list(c.get_editor_property("damaged_materials"))
        mesh_name = c.get_editor_property("wall_mesh_component_name")
        R["pit_hole_materials_before"] = [m.get_name() if m else None for m in dm]
        R["pit_hole_mesh_component"] = str(mesh_name)
        R["pit_hole_materials_after"] = [m.get_name() if m else None for m in c.get_editor_property("damaged_materials")]
        log("pit hole materials", R["pit_hole_materials_before"], "->", R["pit_hole_materials_after"], "component", mesh_name)


def nav_resave():
    """--nav-only: in a fresh load (the saved relay mesh collides here) rebuild the navmesh, check it and save."""
    global FRAME
    acts = {a.get_actor_label(): a for a in eas().get_all_level_actors()}
    FRAME = Frame(acts["POI_ZooRadioBunker"])
    fix_pit_hole_materials(acts.get(PREFIX + "RoofDShK"))
    building = rebuild_nav()
    R["nav_fresh"] = st = nav_stats("fresh")
    # the block is 9.4 x 12.4 m round the pivot: no path may come closer than 4.5 m to the centre
    bad = [k for k, v in st["through_paths"].items() if v.get("min_dist_to_centre_m", 99) < 4.5]
    if not st["bunker_collides"] or bad or not st["door_front"]["reachable"] or st["ring_reachable"] < 40:
        raise RuntimeError("nav check failed: collides=%s through=%s" % (st["bunker_collides"], bad))
    if DRY or building:
        log("not saved (dry or still building)")
        return
    R["saved"] = bool(unreal.EditorLoadingAndSavingUtils.save_map(world(), MAP))
    log("saved", R["saved"])


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    if "--nav-only" in sys.argv:
        lands = landscape_actors()
        if any(l.get_editor_property("bake_material_position_offset_into_collision") for l in lands):
            raise RuntimeError("landscape bakes WPO into collision")
        nav_resave()
        return
    lands = landscape_actors()
    bakes = [l.get_editor_property("bake_material_position_offset_into_collision") for l in lands]
    R["landscape_bake_flags"] = bakes
    log("landscape proxies", len(lands), "bake flags", bakes)
    if any(bakes):
        raise RuntimeError("a landscape bakes material position offset into collision: a commandlet save would crash")
    lay = json.load(open(LAYOUT))
    acts = {a.get_actor_label(): a for a in eas().get_all_level_actors()}
    global FRAME
    FRAME = Frame(acts["POI_ZooRadioBunker"])
    rebuild_nav()
    R["nav_before"] = nav_stats("before")
    place(lay)
    building = rebuild_nav()
    R["nav_after"] = nav_stats("after")
    if DRY:
        log("dry run: not saved")
        return
    if building:
        raise RuntimeError("navigation still building: not saving")
    ok = unreal.EditorLoadingAndSavingUtils.save_map(world(), MAP)
    R["saved"] = bool(ok)
    log("saved", ok)


try:
    main()
except Exception:
    log("FAIL", traceback.format_exc())
finally:
    with open(REPORT, "w") as h:
        json.dump(R, h, indent=1, default=str)
    log("DONE")
