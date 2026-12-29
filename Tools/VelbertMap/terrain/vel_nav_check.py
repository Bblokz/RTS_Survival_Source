"""Path lengths on Ger_Velbert per agent class against the finished ground's own ways (vel_routes.py, checked against out_C/check.txt), and what must stay closed.

    vel_nav_check.run("r1")       in the editor with the navmesh built. Writes V:/RR_Velbert/terrain/<tag>/nav.json and nav.txt.

Long routes are asked in legs along the layout tool's own ways: the search has a node limit (DefaultMaxSearchNodes 4096)."""
import json
import math
import os

import unreal

import vel_common as pc

FILTERS = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks"))
CLASSES = ("infantry", "small", "medium", "heavy")
WAYS = pc.GEN + "nav_ways.json"            # written by vel_routes.py (offline)
CORNERS = {}                                    # sharp turns of vehicles where navigation lies over the ground, see _corners
LEGS = []                                       # (metres, straight, end) of the last way


def _point(p):
    z = pc.ground_z(*p)
    return unreal.Vector(p[0], p[1], (0.0 if z < -60.0 else z) + 40.0)               # over a ravine there is only a deck, at 0


def _find(nav, filt, a, b):
    route = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _point(a), _point(b), nav, filt)
    if route is None or not route.is_valid() or route.is_partial() or len(route.path_points) < 2:
        return None
    _corners(route.path_points)
    first, last = route.path_points[0], route.path_points[-1]
    if math.hypot(last.x - b[0], last.y - b[1]) > 600.0 or math.hypot(first.x - a[0], first.y - a[1]) > 600.0:
        return None
    return route.get_path_length() / 100.0


def _surface(p):
    """Height of what a tank stands on at a path point: ground, deck or paving."""
    hit = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(p.x, p.y, p.z + 90.0), unreal.Vector(p.x, p.y, p.z - 250.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None, "nothing"
    t = hit.to_tuple()
    return t[4].z, "ground" if t[9] is None or isinstance(t[9], unreal.LandscapeProxy) else t[9].get_actor_label()


CLASS = [None]                                  # vehicle class and route that _find is asked for now


def _corners(points, sharp=30.0, over=3.0):
    """A tank only counts a path point as reached if its height differs by at most 1.05 half heights, and its feet are measured too low: about 4 cm remain.
    Where the way turns by more than 30 degrees and navigation lies more than 3 cm above the surface, a tank can turn on the spot for ever (Escarpment, 25 December)."""
    if CLASS[0] is None:
        return
    for a, b, c in zip(points, points[1:], points[2:]):
        u, v = (b.x - a.x, b.y - a.y), (c.x - b.x, c.y - b.y)
        n = math.hypot(*u) * math.hypot(*v)
        if n < 1.0:
            continue
        turn = math.degrees(math.acos(max(-1.0, min(1.0, (u[0] * v[0] + u[1] * v[1]) / n))))
        if turn < sharp:
            continue
        key = (CLASS[0][0], round(b.x / 100.0), round(b.y / 100.0))
        if key in CORNERS:
            CORNERS[key]["routes"].add(CLASS[0][1])
            continue
        z, what = _surface(b)
        slope = max(abs(pc.ground_z(b.x + 100.0, b.y) - pc.ground_z(b.x - 100.0, b.y)), abs(pc.ground_z(b.x, b.y + 100.0) - pc.ground_z(b.x, b.y - 100.0))) / 2.0
        CORNERS[key] = {"at": (round(b.x), round(b.y), round(b.z)), "turn": round(turn), "over": None if z is None else round(b.z - z, 1), "on": what, "slope": round(slope, 1),
                        "high": z is None or b.z - z > over, "routes": {CLASS[0][1]}}


def corner_table():
    lines, high = [], [(k, c) for k, c in CORNERS.items() if c["high"]]
    lines.append("corners over 30 degrees on the ways of vehicles: %d, navigation more than 3 cm over the surface: %d" % (len(CORNERS), len(high)))
    lines.append("%-12s%-26s%6s%9s%9s  %-34s%s" % ("class", "at", "turn", "over cm", "slope %", "stands on", "routes"))
    for (cls, _, _), c in sorted(high, key=lambda e: (-(e[1]["over"] or 99.0), e[0])):
        lines.append("%-12s%-26s%6d%9s%9s  %-34s%s" % (cls, c["at"], c["turn"], c["over"], c["slope"], c["on"][:33], ", ".join(sorted(c["routes"]))[:110]))
    return lines


def _leg(nav, filt, a, b, depth=0):
    return _find(nav, filt, a, b)


def navs_and_filters():
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
    return navs, {k: unreal.EditorAssetLibrary.load_blueprint_class(FILTERS + f) for k, f in AGENTS}


def _walk(nav, filt, way):
    """Length over the way's points; a point that is not on the mesh is skipped. (metres or None, where it broke)"""
    total, at = 0.0, way[0]
    for k in range(1, len(way)):
        length = _find(nav, filt, at, way[k])
        if length is None:
            if k == len(way) - 1:                                # the goal itself is a thing (ammunition dump, wagon): beside it is as good
                for turn in range(8):
                    a = math.radians(45.0 * turn)
                    length = _find(nav, filt, at, (way[k][0] + 1300.0 * math.cos(a), way[k][1] + 1300.0 * math.sin(a)))
                    if length is not None:
                        return total + length, None
                return None, at
            continue
        LEGS.append((round(length), round(math.hypot(way[k][0] - at[0], way[k][1] - at[1]) / 100.0), way[k]))
        total, at = total + length, way[k]
    return total, None


def steps():
    """An infantry squad goes from the foot of every stair to its head and back, and its way must lead over the steps themselves (within 3 m of their middle). [(text, ok)]"""
    import sys
    sys.path.insert(0, pc.ROOT + "Source/Tools/VelbertMap/bridges")
    import brg_plan as brg
    navs, filters = navs_and_filters()
    out = []
    for i in brg.STAIRS:
        half = brg.frame(i)[2] / 2.0
        mid, foot, head = brg.at(i, 0.0), brg.at(i, -half - 4.0), brg.at(i, half + 6.0)
        for a, b, way in ((foot, head, "up"), (head, foot, "down")):
            route = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _point(a), _point(b), navs["Character"], filters["Character"])
            good = route is not None and route.is_valid() and not route.is_partial() and len(route.path_points) > 1
            pts, near = list(route.path_points) if good else [], 1e9
            for p, q in zip(pts, pts[1:]):
                for k in range(21):
                    near = min(near, math.hypot(p.x + (q.x - p.x) * k / 20.0 - mid[0], p.y + (q.y - p.y) * k / 20.0 - mid[1]))
            ok = good and near < 300.0 and math.hypot(pts[-1].x - b[0], pts[-1].y - b[1]) < 300.0
            out.append(("stair %s %-5s %s, passes its middle at %s" % (i, way, "%d m" % (route.get_path_length() / 100.0) if good else "NO PATH", "%.1f m" % (near / 100.0) if good else "-"), ok))
    return out


def on_mesh(nav, p, near=600.0):
    q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), _point(p), nav, None, unreal.Vector(near, near, 300.0))
    return q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0) and math.hypot(q.x - p[0], q.y - p[1]) <= near


def hill_one(half_width=1200.0):
    """How far a tank from the northern road drives to the workshop with hill 1 open, and with ramps 1 and 2 shut (the player holds the hill). Leaves the map as it was."""
    import sys
    import vel_map_build as pm
    sys.path.insert(0, pc.ROOT + "Source/Tools/VelbertMap/bridges")
    import brg_plan as brg
    navs, filters = navs_and_filters()
    with open(WAYS) as handle:
        held = json.load(handle)["hill_one"]
    lines = []
    ask = lambda agent, cls, key: _walk(navs[agent], filters[agent], held[cls][key])[0]
    for (agent, _), cls in list(zip(AGENTS, CLASSES))[2:]:
        lines.append("%s north road -> workshop, hill 1 open: %s m (ground %d)" % (cls, ask(agent, cls, "open"), held[cls]["open_m"]))
    top = (2350.0, -10950.0)
    feet = [("north foot (ramp 2)", brg.at("r2", -brg.frame("r2")[2] / 2.0 - 6.0)), ("south foot (ramp 1)", brg.at("r1", -brg.frame("r1")[2] / 2.0 - 6.0))]

    def climbs(agent):                                    # one question per ramp; end points off the mesh prove nothing
        out = []
        for name, foot in feet:
            stands = on_mesh(navs[agent], foot) and on_mesh(navs[agent], top)
            m = _find(navs[agent], filters[agent], foot, top) if stands else None
            out.append("%s -> hill top %s" % (name, "END POINT NOT ON THE MESH" if not stands else "closed" if m is None else "%d m" % m))
        return ", ".join(out)

    for (agent, _), cls in list(zip(AGENTS, CLASSES))[2:]:
        lines.append("%s, ramps open: %s" % (cls, climbs(agent)))
    boxes = []
    for i in ("r1", "r2"):
        (cx, cy), yaw, _ = brg.frame(i)
        boxes.append((cx, cy, 300.0, half_width, -200.0, 1300.0, yaw))
    pm.nav_boxes("WNAV_TestHill1", unreal.NavArea_Null.static_class(), boxes)
    pc.rebuild_navigation()
    for (agent, _), cls in list(zip(AGENTS, CLASSES))[2:]:
        lines.append("%s north road -> workshop, hill 1 held (both ramps shut): %s; way round %s m (ground %d, layout about 1084)" % (
            cls, climbs(agent), ask(agent, cls, "held"), held[cls]["held_m"]))
    pc.clear_prefix("WNAV_TestHill1")
    pc.rebuild_navigation()
    print("\n".join(lines))
    return lines


def run(tag):
    with open(WAYS) as handle:
        ways = json.load(handle)
    navs, filters = navs_and_filters()
    rows, bad, apart = [], 0, []
    CORNERS.clear()
    for name, entry in ways["routes"].items():
        row, metres = {"route": name}, {}
        for (agent, _), cls in zip(AGENTS, CLASSES):
            e = entry.get(cls)
            if not e:
                row[agent] = "-"
                continue
            del LEGS[:]
            CLASS[0] = None if cls == "infantry" else (cls, name)
            length, broke = _walk(navs[agent], filters[agent], e["way"])
            CLASS[0] = None
            want = e["metres"]
            ok = length is not None and length <= want * 1.15 + 15.0
            high = [c for (k, _, _), c in CORNERS.items() if k == cls and name in c["routes"] and c["high"]]
            if length is not None and cls != "infantry":
                metres[cls] = (length, want)
            row[agent] = "NO PATH after (%d, %d)" % tuple(broke) if length is None else ("%d/%d%s" % (length, want, "" if ok else " LONG")) + (" c%d" % len(high) if high else "")
            bad += 0 if ok else 1
            if not ok:
                print("   legs of", name, agent, [q for q in LEGS if q[0] > 1.25 * q[1] + 8])
        rows.append(row)
        if metres:                                   # a mixed group must not split: a class that goes more than 8 % further than the quickest one, where the layout gives no reason
            quick, plan = min(l / w for l, w in metres.values()), min(l for l, _ in metres.values())
            for cls, (l, w) in metres.items():
                if l > 1.08 * plan and l / w > 1.08 * quick:
                    apart.append("WARN %-24s %-8s %d m, quickest class %d m, layout %d m" % (name, cls, l, plan, w))
    exact = []
    for name, a, b in ways.get("strict", []):              # the column's own points: within 1 m of the mesh, and one leg without help from points between
        for (agent, _), cls in zip(AGENTS, CLASSES):
            off = [p for p in (a, b) if not on_mesh(navs[agent], p, 100.0)]
            m = _find(navs[agent], filters[agent], a, b)
            exact.append("%s%-28s%-10s%s%s" % ("BAD  " if off or m is None else "", name, cls, "no way" if m is None else "%d m" % m, "" if not off else ", not on the mesh: %s" % off))
            bad += bool(off) or m is None
    climbs = steps()
    bad += sum(1 for _, ok in climbs if not ok)
    closed = []
    for name, a, b, shut, limit in ways["closed"]:
        for (agent, _), cls in zip(AGENTS, CLASSES):
            if cls not in shut:
                continue
            length = _find(navs[agent], filters[agent], a, b)
            stands = on_mesh(navs[agent], a) and (on_mesh(navs[agent], b) or name.startswith("down into"))          # "no path" from a point beside the mesh proves nothing; the ravine bed has no mesh, as wanted
            ok = (length is None or length > limit) and stands
            closed.append("%-34s%-12s%s" % (name, cls, ("closed" if length is None else "closed, way round %d" % length) if ok else "END POINT NOT ON THE MESH" if not stands else "OPEN %d m" % length))
            bad += 0 if ok else 1
    out = pc.WORK + tag + "/"
    os.makedirs(out, exist_ok=True)
    lines = ["%-26s" % "map/layout, cN = corners" + "".join("%-26s" % a for a, _ in AGENTS)]
    lines += ["%-26s" % r["route"] + "".join("%-26s" % r[a] for a, _ in AGENTS) for r in rows]
    lines += ["", "the column's legs, exact points"] + exact
    lines += ["", "infantry over the stairs"] + [("" if ok else "BAD  ") + t for t, ok in climbs]
    lines += ["", "classes that go different ways: %d" % len(apart)] + apart
    lines += ["", "must be closed"] + closed + ["", "not as wanted: %d" % bad]
    table = corner_table()
    with open(out + "nav_corners.txt", "w") as handle:
        handle.write("\n".join(table) + "\n")
    with open(out + "nav_corners.json", "w") as handle:
        json.dump([dict(c, cls=k[0], routes=sorted(c["routes"])) for k, c in CORNERS.items()], handle)
    lines += [table[0] + " (nav_corners.txt)"]
    with open(out + "nav.json", "w") as handle:
        json.dump({"routes": rows, "closed": closed, "bad": bad}, handle, indent=1)
    with open(out + "nav.txt", "w") as handle:
        handle.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    return bad


def grid(tag, step=300.0):
    """What each class can stand on, as numbers for vel_nav_picture.py: 1 = on its mesh (within 1 m)."""
    b = pc.LAYOUT["bounds"]
    navs, _ = navs_and_filters()
    nx, ny = int((b["xmax"] - b["xmin"]) / step) + 1, int((b["ymax"] - b["ymin"]) / step) + 1
    out = {"step": step, "nx": nx, "ny": ny}
    for agent, _ in AGENTS:
        nav, rows = navs[agent], []
        for i in range(nx):
            row = []
            for j in range(ny):
                p = _point((b["xmin"] + i * step, b["ymin"] + j * step))
                q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), p, nav, None, unreal.Vector(80.0, 80.0, 250.0))
                row.append("1" if q is not None and abs(q.x - p.x) < 100.0 and abs(q.y - p.y) < 100.0 and (q.x, q.y, q.z) != (0.0, 0.0, 0.0) else "0")
            rows.append("".join(row))
        out[agent] = rows
    os.makedirs(pc.WORK + tag, exist_ok=True)
    with open(pc.WORK + tag + "/nav_grid.json", "w") as handle:
        json.dump(out, handle)
    print("nav grid", nx, ny)
