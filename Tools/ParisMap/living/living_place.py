"""Puts the Paris living objects on the open map by rule. run(world) is called by paris_placement_import through
Saved/Paris/living/place.py, and can be run again: it removes its own actors (PAR_LIVING_*) and tags first.

Run it AFTER every other package (Tower, Haussmann, streets, Seine): walls, decks and free ground are found by traces.
  free ground   every object has a list of candidate places; the first one with nothing standing within 3 m is taken, or it is left out
  walls         rays from the avenues against ruin walls; an awning needs 4 m of flat wall, a shutter needs a window
  the Tower     rays outward from the middle of the first floor find the edge of its hole; girder and cables hang there
  the Arc       rays down find a level ledge for the pigeons
A wall piece belongs to its ruin through the tags SpotHost_PARLIV_<n> / SpotOf_PARLIV_<n> (URTSHostBoundSpotSubsystem).
What was placed, and what was left out and why: Saved/Paris/living/placed.json.
"""
import json
import math
import random

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/BP_PAR_LIV_"
LAYOUT = ROOT + "MapDesigner/ParisCoop/paris_A.layout.json"
OUT = ROOT + "Saved/Paris/living/placed.json"
PREFIX, FOLDER, KEY = "PAR_LIVING_", "Paris/Packages/living", "PARLIV_"
LITTER = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Ambient/Litter/NS_BerlinStreetLitter_B"
DOVES = "/Game/RTS_Survival/Blueprints/Environment/Animated/Birds/DesertFlocks/BP_BirdFlock_Dove"
# walls that may carry an awning or shutters: actor label or class path contains one of these
RUIN_WORDS = ("HAUSSMANN", "RUINKIT", "BERLINRUIN", "PARISRUIN", "PAR_BLOCK")
VISIBILITY = unreal.TraceTypeQuery.TRACE_TYPE_QUERY1
WALL_LIMIT = {"Awning": 9, "ShutterPair": 9}
CLEAR = 300.0            # cm: nothing may stand nearer to the middle of a prop, or 1 m from its edge when it is a big one
SMALL = 500.0            # cm half size: above this a thing is a building

W, SPAWN, RNG, REPORT, CLASSES, PLACED, OBSTACLES = None, None, None, None, {}, [], []


def log(text):
    unreal.log("PARLIV " + str(text))


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def default_spawn(cls, location, rotation):
    return actors_sub().spawn_actor_from_class(cls, location, rotation)


# ---- traces ------------------------------------------------------------------------------------------------------------
def ray(a, b):
    """(location, normal, actor, distance) of the first thing on the way, or None. Complex, so holes in ruins are holes."""
    hit = unreal.SystemLibrary.line_trace_single(W, unreal.Vector(*a), unreal.Vector(*b), VISIBILITY, True, PLACED, unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    h = hit.to_tuple()
    if not h[0]:
        return None
    return h[4], h[6], h[9], h[3]


def ground(x, y):
    """Top of the landscape, looking through everything that stands on it; without a landscape the lowest thing hit."""
    ignore, top, low = list(PLACED), 9000.0, None
    for _ in range(14):
        hit = unreal.SystemLibrary.line_trace_single(W, unreal.Vector(x, y, top), unreal.Vector(x, y, -3000.0), VISIBILITY, True, ignore, unreal.DrawDebugTrace.NONE, True)
        h = hit.to_tuple() if hit is not None else None
        if h is None or not h[0]:
            break
        low = h[4].z
        if isinstance(h[9], unreal.LandscapeProxy) or h[9] is None:
            return low
        ignore.append(h[9])
    try:
        import paris_common as pc
        if pc.LAYOUT:
            return pc.ground_z(x, y)
    except ImportError:
        pass
    return low


def collect_obstacles():
    """Everything on the map that stands up and is not a big building, as (x, y, half size x, y, yaw, bottom, top, label). Taken from the
    meshes' own size, because a thin lamp or a stump slips between rays and much of the dressing has no collision."""
    OBSTACLES.clear()
    for actor in actors_sub().get_all_level_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX) or isinstance(actor, unreal.LandscapeProxy) or actor.get_editor_property("hidden"):
            continue
        for comp in actor.get_components_by_class(unreal.MeshComponent):
            if not comp.is_visible():
                continue
            if isinstance(comp, unreal.StaticMeshComponent):
                mesh = comp.get_editor_property("static_mesh")
                if mesh is None:
                    continue
                box = mesh.get_bounding_box()
                low, high = box.min, box.max
                many = isinstance(comp, unreal.InstancedStaticMeshComponent)
                poses = [comp.get_instance_transform(i, True) for i in range(comp.get_instance_count())] if many else [comp.get_world_transform()]
            else:
                origin, extent, _r = unreal.SystemLibrary.get_component_bounds(comp)
                low, high, poses = origin - extent, origin + extent, [unreal.Transform()]
            for pose in poses:
                points = [unreal.MathLibrary.transform_location(pose, unreal.Vector(px, py, pz)) for px in (low.x, high.x) for py in (low.y, high.y) for pz in (low.z, high.z)]
                bottom, top = min(p.z for p in points), max(p.z for p in points)
                middle = unreal.MathLibrary.transform_location(pose, unreal.Vector((low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2))
                yaw = pose.rotation.rotator().yaw
                c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                hx = max(abs((p.x - middle.x) * c + (p.y - middle.y) * q) for p in points)
                hy = max(abs(-(p.x - middle.x) * q + (p.y - middle.y) * c) for p in points)
                if max(hx, hy) <= SMALL:                       # bigger things are met by the rays of blocked(): a box round a ruin says nothing
                    OBSTACLES.append((middle.x, middle.y, hx, hy, yaw, bottom, top, label))
    REPORT["obstacles"] = len(OBSTACLES)


def nearest(x, y, z):
    """(distance in cm, label) of the closest standing thing, own pieces included. Lower than 30 cm (kerbs, planks, marks) does not count."""
    best = (99999.0, "")
    for ox, oy, hx, hy, yaw, bottom, top, label in OBSTACLES:
        if top < z + 30.0 or bottom > z + 600.0 or abs(ox - x) > 1600.0 or abs(oy - y) > 1600.0:
            continue
        c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        dx, dy = (x - ox) * c + (y - oy) * q, -(x - ox) * q + (y - oy) * c
        distance = math.hypot(max(0.0, abs(dx) - hx), max(0.0, abs(dy) - hy))
        if distance < best[0]:
            best = (distance, label)
    return best


def blocked(x, y, z, radius, height=250.0):
    """Something other than the landscape in a box over the ground (rays, so it also sees meshes without simple collision)."""
    for k in range(24):
        a = math.pi * k / 12
        r = ray((x, y, z + 60.0), (x + radius * math.cos(a), y + radius * math.sin(a), z + 60.0))
        if r and not isinstance(r[2], unreal.LandscapeProxy):
            return r[2]
    for dx, dy in ((0, 0), (0.6, 0), (-0.6, 0), (0, 0.6), (0, -0.6)):
        px, py = x + dx * radius, y + dy * radius
        r = ray((px, py, z + height + 400.0), (px, py, z + 25.0))
        if r and not isinstance(r[2], unreal.LandscapeProxy):
            return r[2]
    return None


# ---- spawning -----------------------------------------------------------------------------------------------------------
def can_fall(host):
    """Only what can fall takes its pieces along. The landmarks never die (living2/landmark_health.py); Tower, bridges, quays and the houses at the map edge have no health."""
    return isinstance(host, unreal.DestructableEnvActor) and not host.get_actor_label().startswith(("PAR_ARCINV_", "PAR_LANDMARKS_"))


def spawn(kind, x, y, z, yaw=0.0, host=None, pitch=0.0, roll=0.0, why="", near=None):
    if kind not in CLASSES:
        CLASSES[kind] = unreal.EditorAssetLibrary.load_blueprint_class(HOME + kind)
        if CLASSES[kind] is None:
            raise RuntimeError("missing class " + HOME + kind)
    location, rotation = unreal.Vector(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw)
    actor = SPAWN(CLASSES[kind], location, rotation)
    n = REPORT["counts"].get(kind, 0)
    actor.set_actor_location_and_rotation(location, rotation, False, True)
    actor.set_actor_label("%s%s_%02d" % (PREFIX, kind, n))
    actor.set_folder_path(FOLDER)
    if host is not None and can_fall(host):
        key = "%s%s_%02d" % (KEY, kind, n)
        host.set_editor_property("tags", list(host.get_editor_property("tags")) + ["SpotHost_" + key])
        actor.set_editor_property("tags", ["SpotOf_" + key])
    REPORT["counts"][kind] = n + 1
    REPORT["placed"].append(dict(label=actor.get_actor_label(), at=[round(x), round(y), round(z)], yaw=round(yaw, 1), host=host.get_actor_label() if host else None, why=why,
                                 nearest=[round(near[0]), near[1]] if near else None))
    PLACED.append(actor)
    return actor


def skip(kind, why):
    REPORT["skipped"].append("%s: %s" % (kind, why))
    log("left out %s: %s" % (kind, why))


def on_ground(kind, candidates, radius, why, lift=0.0, slope=60.0):
    """First free candidate (x, y, yaw). slope: the most the ground may differ under the object, cm."""
    reasons = []
    for x, y, yaw in candidates:
        z = ground(x, y)
        if z is None:
            reasons.append("no ground")
            continue
        if z < -200.0:                # over the quay wall: the bed is the river's
            reasons.append("river bed")
            continue
        around = [ground(x + radius * 0.7 * math.cos(a), y + radius * 0.7 * math.sin(a)) for a in (0, 1.57, 3.14, 4.71)]
        around = [v for v in around if v is not None] or [z]
        if max(around) - min(around) > slope:
            reasons.append("slope %d cm" % (max(around) - min(around)))
            continue
        if any(math.hypot(p.get_actor_location().x - x, p.get_actor_location().y - y) < radius + 250.0 for p in PLACED):
            reasons.append("own object near")
            continue
        near = nearest(x, y, z)
        if near[0] < max(CLEAR, radius + 100.0):
            reasons.append(near[1])
            continue
        thing = blocked(x, y, z, max(CLEAR, radius))
        if thing is not None:
            reasons.append(thing.get_actor_label())
            continue
        return spawn(kind, x, y, min(around + [z]) + lift, yaw, why=why, near=near)
    skip(kind, "%s: no free place (%s)" % (why, ", ".join(sorted(set(reasons)))))
    return None


# ---- roads --------------------------------------------------------------------------------------------------------------
def along(points, step, start=0.0):
    """(x, y, heading in degrees) every step cm along a polyline."""
    left = start
    for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
        length = math.hypot(x1 - x0, y1 - y0)
        while left <= length:
            t = left / length
            yield x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, math.degrees(math.atan2(y1 - y0, x1 - x0))
            left += step
        left -= length


def side_point(x, y, heading, offset):
    a = math.radians(heading)
    return x - math.sin(a) * offset, y + math.cos(a) * offset


def off_roads(layout, x, y, margin):
    """Distance check against every road, so nothing stands on the asphalt."""
    for p in layout["paths"]:
        if p["kind"] != "road":
            continue
        for (x0, y0), (x1, y1) in zip(p["points"][:-1], p["points"][1:]):
            dx, dy = x1 - x0, y1 - y0
            t = max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
            if math.hypot(x - x0 - t * dx, y - y0 - t * dy) < p["width"] / 2 + margin:
                return False
    return True


def ring(layout, centre, radius, toward=None, phase=0.0, margin=60.0):
    """Places round a point, off the roads. toward 'in': local +X faces the centre."""
    result = []
    for k in range(16):
        a = phase + 2 * math.pi * k / 16
        x, y = centre[0] + radius * math.cos(a), centre[1] + radius * math.sin(a)
        if off_roads(layout, x, y, margin):
            result.append((x, y, math.degrees(a) + (180.0 if toward == "in" else 0.0)))
    return result


# ---- the rules ----------------------------------------------------------------------------------------------------------
def place_streets(layout, paths, feature):
    on_ground("Carousel", [(-13050, -6300, 0), (-13050, -3700, 0), (-13000, -5000, 0), (-12950, -9400, 0), (-17200, -4900, 0)], 430, "Champ de Mars, at the foot of the Tower", 0.0, 90.0)
    for name, step, start, count in (("champs", 5200, 3300, 5), ("stgermain", 5600, 2600, 5), ("inv_north", 4000, 1500, 2), ("quay_n", 9000, 14000, 2)):
        side = 1
        for x, y, heading in list(along(paths[name]["points"], step, start))[:count]:
            spots = [side_point(x + d * math.cos(math.radians(heading)), y + d * math.sin(math.radians(heading)), heading, s * (paths[name]["width"] / 2 + 130.0))
                     for d in (0.0, 350.0, -350.0, 700.0, -700.0, 1100.0, -1100.0, 1500.0, -1500.0) for s in (side, -side)]
            on_ground("LampCluster", [(px, py, heading + (90.0 if (px - x) * -math.sin(math.radians(heading)) + (py - y) * math.cos(math.radians(heading)) < 0 else -90.0))
                                      for px, py in spots if off_roads(layout, px, py, 60.0)], 90, "kerb of " + name)
            side = -side
    for name, start in (("champs", 12200), ("stgermain", 13300), ("stgermain", 24500)):
        for x, y, heading in list(along(paths[name]["points"], 99999, start))[:1]:
            spots = [side_point(x + d * math.cos(math.radians(heading)), y + d * math.sin(math.radians(heading)), heading, s * (paths[name]["width"] / 2 + 330.0)) for d in (0, 500, -500, 1000, -1000, 1500, -1500, 2000, -2000) for s in (1, -1)]
            on_ground("TerraceCanopy", [(px, py, heading + 90.0) for px, py in spots if off_roads(layout, px, py, 150.0)], 210, "cafe terrace, " + name)
    for name, start in (("champs", 8600), ("stgermain", 8200)):
        for x, y, heading in list(along(paths[name]["points"], 99999, start))[:1]:
            spots = [side_point(x + d * math.cos(math.radians(heading)), y + d * math.sin(math.radians(heading)), heading, s * (paths[name]["width"] / 2 + 110.0)) for d in (0, 350, -350, 700, -700, 1100, -1100, 1500, -1500) for s in (1, -1)]
            on_ground("StopBell", [(px, py, 90.0) for px, py in spots if off_roads(layout, px, py, 60.0)], 90, "tram stop, " + name)
    # the sign stands beside the head of the south Metro stair and faces the camera (which looks west, yaw -90)
    top = paths["st_metro_s"]["points"][0]
    on_ground("MetroSign", [(top[0] + dx, top[1] + dy, 90.0) for dx in (-190, -270, -360, -500) for dy in (480, -480, 640, -640, 850, -850)], 170, "head of the south Metro stair")


def place_containment(layout, feature):
    for crown in ("crown_tower", "crown_arc", "crown_invalides"):
        at = feature[crown]["at"]
        name = feature[crown].get("label", crown)
        rings = [ring(layout, at, radius, "in", 0.35) for radius in (2380.0, 2700.0, 3050.0)]
        for k in range(3):
            turn = [p for spots in rings for p in spots[(k * len(spots)) // 3:] + spots[: (k * len(spots)) // 3]]
            on_ground("QuarantineFlag", [(x, y, 35.0) for x, y, _ in turn], 90, "edge of the containment ring, " + name)
    for nest in ("nest_tower", "nest_arc", "nest_invalides"):
        at = feature[nest]["at"]
        inner = ring(layout, at, 960.0, "in", 0.2, -500.0)
        half = len(inner) // 2
        on_ground("VentFan", inner, 190, "shaft of " + nest, slope=80.0)
        on_ground("SedativePump", inner[half:] + inner[:half], 190, "shaft of " + nest, slope=80.0)
        outer = ring(layout, at, 1500.0, "in", 0.0, 0.0)
        for k in (0, len(outer) // 2):
            on_ground("PennantLine", outer[k:] + outer[:k], 130, "cordon of " + nest, slope=120.0)
        on_ground("QuarantineFlag", [(x, y, 35.0) for x, y, _ in ring(layout, at, 1650.0, None, 0.6, 0.0)], 90, "cordon of " + nest)
    for group in ("g_arc", "g_inv", "g_tower_s", "g_tower_n", "g_bir"):
        at = feature[group]["at"]
        on_ground("FireBarrel", [s for r in (420.0, 700.0, 1000.0) for s in ring(layout, at, r, None, 0.8, 40.0)], 130, "sentries of " + group)
    hq = feature["hq_soviet"]["at"]
    on_ground("FireBarrel", [s for r in (500.0, 900.0, 1300.0) for s in ring(layout, (hq[0], hq[1] + 6200.0), r, None, 0.3, 40.0)], 130, "gate of the Harvest base")


def world_triangles(word):
    """[(actor, [triangle, ...])] of every visible mesh whose name contains word: for things without collision, which rays miss."""
    sheets = []
    for actor in actors_sub().get_all_level_actors():
        for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or word not in mesh.get_name() or not comp.is_visible():
                continue
            at, found = comp.get_world_transform(), []
            for section in range(mesh.get_num_sections(0)):
                vertices, triangles = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, section)[:2]
                points = [unreal.MathLibrary.transform_location(at, v) for v in vertices]
                points = [(p.x, p.y, p.z) for p in points]
                found += [(points[triangles[i]], points[triangles[i + 1]], points[triangles[i + 2]]) for i in range(0, len(triangles) - 2, 3)]
            sheets.append((actor, found))
    return sheets


def heights_at(triangles, x, y):
    """Every height at which one of the triangles lies over or under (x, y)."""
    result = []
    for a, b, c in triangles:
        if min(a[0], b[0], c[0]) <= x <= max(a[0], b[0], c[0]) and min(a[1], b[1], c[1]) <= y <= max(a[1], b[1], c[1]):
            det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(det) < 1e-6:
                continue
            u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / det
            v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / det
            if u >= 0.0 and v >= 0.0 and u + v <= 1.0:
                result.append(u * a[2] + v * b[2] + (1.0 - u - v) * c[2])
    return result


def place_river(layout):
    """Bubbles only in the closed arms: the two dead ends of the bed beyond the infantry strip. The bed between them is dry.
    When the Seine package's sludge sheets are on the map, a place must also lie on one, and the bubbles stand on its surface."""
    bed = next(r for r in layout["regions"] if r["id"] == "seine_bed")["line"]
    ys = [y for p in layout["paths"] if p["kind"] == "causeway" for _x, y in p["points"]]
    east, west = max(ys) + 700.0, min(ys) - 700.0
    sheets = world_triangles("_Sludge_")
    wet = [t for _a, found in sheets for t in found]
    REPORT["sludge"] = dict(sheets=len(sheets), closed_arms="y > %d and y < %d" % (east, west))
    side, count = 1, {}
    for x, y, heading in sorted(along(bed, 2200.0, 400.0), key=lambda p: abs(p[1])):       # from the strip outwards
        if abs(y) > layout["bounds"]["half_size"][1] - 600.0:
            continue
        arm = "east" if y > east else "west" if y < west else None
        if arm is None or count.get(arm, 0) >= 4:
            continue
        reasons = []
        for offset in (900.0 * side, -900.0 * side, 1900.0 * side, -1900.0 * side):
            px, py = side_point(x, y, heading, offset)
            def height(qx, qy):
                if sheets:
                    return max(heights_at(wet, qx, qy), default=None)
                r = ray((qx, qy, -40.0), (qx, qy, -1500.0))
                return r[0].z if r else ground(qx, qy)
            z = height(px, py)
            if z is None or z > -250.0:
                reasons.append("no wet sludge")
                continue
            corners = [height(px + dx, py + dy) for dx, dy in ((150, 0), (-150, 0), (0, 150), (0, -150))]
            if any(c is None or abs(c - z) > 9.0 for c in corners):
                reasons.append("not level")
                continue
            over = [ray((px + dx, py + dy, 4000.0), (px + dx, py + dy, z + 60.0)) for dx, dy in ((0, 0), (300, 0), (-300, 0), (0, 300), (0, -300))]
            if any(over):
                reasons.append("under " + next(o[2].get_actor_label() for o in over if o))
                continue
            near = nearest(px, py, z)
            if near[0] < 300.0:
                reasons.append(near[1])
                continue
            spawn("SludgeBubbles", px, py, z + 1.0, RNG.uniform(0, 360), why="closed %s arm of the Seine" % arm, near=near)
            count[arm] = count.get(arm, 0) + 1
            break
        else:
            skip("SludgeBubbles", "%s arm near (%d, %d): %s" % (arm, x, y, ", ".join(sorted(set(reasons)))))
        side = -side


def place_air(paths):
    system = unreal.load_asset(LITTER)
    n = 0
    for name, step, start, count in (("champs", 9000, 6000, 4), ("stgermain", 10500, 6500, 4), ("kleber", 9000, 5200, 2)):
        for x, y, heading in list(along(paths[name]["points"], step, start))[:count]:
            z = ground(x, y)
            if z is None or system is None:
                skip("litter", name)
                continue
            actor = SPAWN(unreal.NiagaraActor, unreal.Vector(x, y, z), unreal.Rotator(0, 0, heading))
            comp = actor.get_component_by_class(unreal.NiagaraComponent)
            comp.set_asset(system)
            comp.set_editor_property("cast_shadow", False)
            actor.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(0, 0, heading), False, True)
            actor.set_actor_label("%sLitter_%02d" % (PREFIX, n))
            actor.set_folder_path(FOLDER)
            n += 1
    REPORT["counts"]["Litter"] = n


def place_arc(layout):
    rect = next(r for r in layout["regions"] if r["id"] == "arc_mass")["rect"]
    (cx, cy), (sx, sy) = rect["at"], rect["size"]
    best = None
    for yaw, half, reach in ((90.0, sy / 2, sx / 2), (180.0, sx / 2, sy / 2), (0.0, sx / 2, sy / 2), (-90.0, sy / 2, sx / 2)):       # the side towards the camera first
        a = math.radians(yaw)
        for inset in range(-60, 460, 20):
            for slide in (0.0, 300.0, -300.0):
                if abs(slide) + 240.0 > reach:
                    continue
                zs, host = [], None
                for t in (-225, -110, 0, 110, 225):
                    x = cx + math.cos(a) * (half - inset) - math.sin(a) * (t + slide)
                    y = cy + math.sin(a) * (half - inset) + math.cos(a) * (t + slide)
                    r = ray((x, y, 6000.0), (x, y, 700.0))
                    if r is None:
                        break
                    zs.append(r[0].z)
                    host = r[2]
                if len(zs) == 5 and max(zs) - min(zs) < 14.0:
                    best = (cx + math.cos(a) * (half - inset - 12) - math.sin(a) * slide, cy + math.sin(a) * (half - inset - 12) + math.cos(a) * slide, min(zs), yaw, host)
                    break
            if best:
                break
        if best:
            break
    if best is None:
        skip("PigeonRow", "no level ledge above 7 m on the Arc")
    else:
        spawn("PigeonRow", best[0], best[1], best[2], best[3], host=None, why="ledge of the Arc")
    cls = unreal.EditorAssetLibrary.load_blueprint_class(DOVES)
    if cls is None:
        skip("Doves", "missing " + DOVES)
        return
    actor = SPAWN(cls, unreal.Vector(cx, cy, 0.0), unreal.Rotator(0, 0, 0))
    actor.set_actor_location(unreal.Vector(cx, cy, ground(cx + sx, cy) or 0.0), False, True)
    ellipse, flight = actor.get_editor_property("ellipse"), actor.get_editor_property("flight_settings")
    for k, v in (("semi_axis_x", 2600.0), ("semi_axis_y", 2000.0)):
        ellipse.set_editor_property(k, v)
    for k, v in (("bird_count", 7), ("flight_height", 3300.0), ("height_spread", 250.0), ("speed", 700.0), ("formation_length", 0.5), ("formation_width", 500.0),
                 ("min_scale", 0.40), ("max_scale", 0.48), ("seed", 14)):
        flight.set_editor_property(k, v)
    actor.set_editor_property("ellipse", ellipse)
    actor.set_editor_property("flight_settings", flight)
    actor.set_actor_label(PREFIX + "Doves_00")
    actor.set_folder_path(FOLDER)
    REPORT["counts"]["Doves"] = 1


def tower_edges_from_mesh():
    """The real first floor has no collision: the edge of its hole is read from the floor mesh, away from the Tower's own hanging iron.
    The hole stays free (film shots look down through it): everything hangs under the floor, 0.7 m behind the edge."""
    floors = world_triangles("ParisTower_Floor")
    if not floors:
        return []
    actor, triangles = floors[0]
    at, edges = actor.get_actor_location(), []
    own = [p for _a, found in world_triangles("ParisTower_Hanging") for t in found for p in t]
    for k in range(48):
        a = 2 * math.pi * k / 48
        for step in range(900, 3000, 30):
            if not heights_at(triangles, at.x + step * math.cos(a), at.y + step * math.sin(a)):
                continue
            x, y = at.x + (step + 70) * math.cos(a), at.y + (step + 70) * math.sin(a)
            under = heights_at(triangles, x, y)
            if under and all(math.hypot(p[0] - x, p[1] - y) > 260.0 for p in own):
                edges.append((x, y, min(under), math.degrees(a) % 360.0, actor))
            break
    return edges


def place_tower(feature):
    cx, cy = -8300.0, -5000.0
    z0 = ground(cx, cy) or 0.0
    edges = tower_edges_from_mesh()
    for k in range(0 if edges else 24):
        a = 2 * math.pi * k / 24
        previous_open = False
        for r in range(0, 3400, 60):
            x, y = cx + r * math.cos(a), cy + r * math.sin(a)
            up = ray((x, y, z0 + 350.0), (x, y, z0 + 5200.0))
            if up is None or up[0].z - z0 < 1050.0:
                previous_open = up is None
                continue
            if previous_open:
                x2, y2 = cx + (r + 70) * math.cos(a), cy + (r + 70) * math.sin(a)
                deck = ray((x2, y2, z0 + 350.0), (x2, y2, z0 + 5200.0))
                if deck and abs(deck[0].z - up[0].z) < 120.0 and "TOWER" in deck[2].get_actor_label().upper():
                    edges.append((x2, y2, deck[0].z, math.degrees(a), deck[2]))
                break
            break
    REPORT["tower_edges"] = len(edges)
    if len(edges) < 3:
        skip("TowerGirder", "found %d places on the hole edge of the Tower's first floor (needs the Tower package on the map)" % len(edges))
        return
    girder = min(edges, key=lambda e: abs((e[3] - 270.0 + 180.0) % 360.0 - 180.0))       # west rim: the camera looks west and sees it through the hole
    spawn("TowerGirder", girder[0], girder[1], girder[2] - 10.0, girder[3], girder[4], why="hole edge of the first floor")
    rest = sorted((e for e in edges if e is not girder), key=lambda e: -min(abs(e[3] - girder[3]), 360 - abs(e[3] - girder[3])))
    chosen = []
    for e in rest:
        if len(chosen) < 3 and all(math.hypot(e[0] - c[0], e[1] - c[1]) > 900.0 for c in chosen + [girder]):
            chosen.append(e)
            spawn("TowerCables", e[0], e[1], e[2] - 8.0, e[3], e[4], why="hole edge of the first floor")


def is_ruin(actor):
    text = (actor.get_actor_label() + " " + actor.get_class().get_path_name()).upper()
    return any(w in text for w in RUIN_WORDS)


def wall_depth(origin, direction, lateral, z, reach=1500.0):
    ax, ay = direction
    x, y = origin[0] - ay * lateral, origin[1] + ax * lateral
    r = ray((x, y, z), (x + ax * reach, y + ay * reach, z))
    return (reach, None, None) if r is None or not is_ruin(r[2]) else (r[3], r[2], r[1])


def place_walls(paths):
    """From the kerb towards the houses: first look for a window (shutters), then for flat wall (awning)."""
    taken = []
    for name in ("champs", "stgermain", "kleber", "inv_north", "quay_s", "quay_n"):
        for x, y, heading in along(paths[name]["points"], 450.0, 900.0):
            for s in (1, -1):
                if all(REPORT["counts"].get(k, 0) >= n for k, n in WALL_LIMIT.items()):
                    return
                a = math.radians(heading + 90.0 * s)
                d = (math.cos(a), math.sin(a))
                origin = (x + d[0] * paths[name]["width"] * 0.5, y + d[1] * paths[name]["width"] * 0.5)
                z0 = ground(*origin)
                if z0 is None:
                    continue
                near = wall_depth(origin, d, 0.0, z0 + 340.0)
                probe = wall_depth(origin, d, 0.0, z0 + 620.0)
                actor = near[1] or probe[1]
                if actor is None or any(math.hypot(t[0] - origin[0], t[1] - origin[1]) < 1100.0 for t in taken):
                    continue
                made = None
                if REPORT["counts"].get("ShutterPair", 0) <= REPORT["counts"].get("Awning", 0):
                    made = try_shutter(origin, d, z0) or try_awning(origin, d, z0)
                else:
                    made = try_awning(origin, d, z0) or try_shutter(origin, d, z0)
                if made:
                    taken.append(origin)
    for kind in WALL_LIMIT:
        if REPORT["counts"].get(kind, 0) < WALL_LIMIT[kind]:
            skip(kind, "only %d walls fitted (wanted %d)" % (REPORT["counts"].get(kind, 0), WALL_LIMIT[kind]))


def facing(points):
    """Yaw of the outward normal of a wall through measured points [(lateral, depth)], relative to the ray, and the depth at 0."""
    (l0, d0), (l1, d1) = points[0], points[-1]
    slope = (d1 - d0) / (l1 - l0)
    return slope, d0 - slope * l0


def wall_pose(origin, d, slope, depth, lateral):
    """World position on the wall at a lateral offset, and the yaw with +X out of the wall."""
    dist = depth + slope * lateral
    x, y = origin[0] + d[0] * dist - d[1] * lateral, origin[1] + d[1] * dist + d[0] * lateral
    nx, ny = -d[0] - d[1] * slope, -d[1] + d[0] * slope
    return x, y, math.degrees(math.atan2(ny, nx))


def try_awning(origin, d, z0):
    if REPORT["counts"].get("Awning", 0) >= WALL_LIMIT["Awning"]:
        return None
    for z in (330.0, 380.0, 290.0, 430.0):
        for shift in (0.0, 150.0, -150.0):
            row = [(shift + l, wall_depth(origin, d, shift + l, z0 + z)) for l in (-185, -95, 0, 95, 185)]
            if any(r[1][1] is None for r in row) or len({r[1][1].get_name() for r in row}) != 1 or row[2][1][0] < 120.0:
                continue
            slope, depth = facing([(l, r[0]) for l, r in row])
            if abs(slope) > 0.6 or any(abs(depth + slope * l - r[0]) > 14.0 for l, r in row):
                continue
            x, y, yaw = wall_pose(origin, d, slope, depth, shift)
            if nearest(x + 120.0 * math.cos(math.radians(yaw)), y + 120.0 * math.sin(math.radians(yaw)), z0)[0] < 150.0:       # a lamp in the cloth
                continue
            return spawn("Awning", x, y, z0 + z, yaw, row[2][1][1], why="shop front")
    return None


def try_shutter(origin, d, z0):
    """A window: a gap 80-170 cm wide between two pieces of the same wall, with wall under it."""
    if REPORT["counts"].get("ShutterPair", 0) >= WALL_LIMIT["ShutterPair"]:
        return None
    for z in (560.0, 700.0, 860.0, 1020.0, 250.0):
        lat = list(range(-420, 421, 20))
        hits = [wall_depth(origin, d, l, z0 + z) for l in lat]
        solid = [(l, h[0]) for l, h in zip(lat, hits) if h[1] is not None]
        if len(solid) < 8:
            continue
        front = sorted(h for _l, h in solid)[len(solid) // 4]
        wall = [(l, h) for l, h in solid if abs(h - front) < 170.0]
        if len(wall) < 6:
            continue
        slope, depth = facing([wall[0], wall[-1]])
        if abs(slope) > 0.6:
            continue
        on = [h[1] is not None and abs(depth + slope * l - h[0]) < 16.0 for l, h in zip(lat, hits)]
        i = 0
        while i < len(on):
            if on[i]:
                i += 1
                continue
            j = i
            while j < len(on) and not on[j]:
                j += 1
            width = (j - i) * 20
            if i > 1 and j < len(on) - 1 and 80 <= width <= 170 and hits[i - 1][1] == hits[j][1]:
                middle = (lat[i - 1] + lat[j]) / 2.0
                sill = None
                for down in range(0, 260, 10):
                    h = wall_depth(origin, d, middle, z0 + z - down)
                    if h[1] is not None and abs(depth + slope * middle - h[0]) < 20.0:
                        sill = z0 + z - down
                        break
                if sill is not None:
                    x, y, yaw = wall_pose(origin, d, slope, depth, middle)
                    return spawn("ShutterPair", x, y, sill, yaw, hits[j][1], why="window %d cm wide" % width)
            i = j
    return None


def clear():
    gone = 0
    for actor in actors_sub().get_all_level_actors():
        if actor.get_actor_label().startswith(PREFIX):
            actors_sub().destroy_actor(actor)
            gone += 1
            continue
        tags = [str(t) for t in actor.get_editor_property("tags")]
        keep = [t for t in tags if not t.startswith("SpotHost_" + KEY)]
        if len(keep) != len(tags):
            actor.set_editor_property("tags", keep)
    return gone


def run(world, spawner=None):
    global W, SPAWN, RNG, REPORT
    W, SPAWN, RNG = world, spawner or default_spawn, random.Random(1976)
    REPORT = {"counts": {}, "skipped": [], "placed": []}
    CLASSES.clear()
    PLACED.clear()
    REPORT["removed"] = clear()
    collect_obstacles()
    layout = json.load(open(LAYOUT, encoding="utf-8"))
    paths = {p["id"]: p for p in layout["paths"]}
    feature = {f["id"]: f for f in layout["features"]}
    for step, args in ((place_tower, (feature,)), (place_arc, (layout,)), (place_streets, (layout, paths, feature)), (place_containment, (layout, feature)), (place_river, (layout,)),
                       (place_walls, (paths,)), (place_air, (paths,))):
        try:
            step(*args)
        except Exception as error:  # noqa: BLE001   one failing rule must not cost the others
            import traceback
            REPORT["skipped"].append("%s FAILED: %s" % (step.__name__, traceback.format_exc()))
            log("ERROR %s: %s" % (step.__name__, error))
    json.dump(REPORT, open(OUT, "w"), indent=1)
    log("placed %s, left out %d, removed %d" % (REPORT["counts"], len(REPORT["skipped"]), REPORT["removed"]))
    return REPORT["counts"]
