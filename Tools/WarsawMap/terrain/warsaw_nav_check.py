"""Path lengths on Ger_Warschau per agent class against MapDesigner/Warsaw/out_C/check.txt, and what must stay closed.

    warsaw_nav_check.run("r1")       in the editor with the navmesh built. Writes Saved/Warsaw/terrain/<tag>/nav.json and nav.txt.

Long routes are asked in legs along the layout tool's own ways: the search has a node limit (DefaultMaxSearchNodes 4096)."""
import json
import math
import os

import unreal

import warsaw_common as pc

FILTERS = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks"))
CLASSES = ("infantry", "small", "medium", "heavy")
WAYS = pc.WORK + "gen/nav_ways.json"            # written by warsaw_nav_ways.py (offline, layout tool)
STEPS = ((-10300, -4920.0, -7520.0), (-1500, -5900.0, -8500.0), (8200, -6640.0, -9080.0))     # x, y of the foot, y of the head
CORNERS = {}                                    # sharp turns of vehicles where navigation lies over the ground, see _corners
# stair North: the street corner lies beside the head of Mostowa, which is as near. Escarpment's own ends: open ground at the foot, the yard behind the houses above
STEP_ENDS = {8200: ((8250.0, -6100.0), (8000.0, -11200.0))}
LEGS = []                                       # (metres, straight, end) of the last way


def _point(p):
    return unreal.Vector(p[0], p[1], pc.ground_z(*p) + 40.0)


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


def _dense(points):
    """A point about every 3 m: the test begins and ends on the street right beside the stair, not at the next corner of the layout."""
    out = [tuple(points[0][:2])]
    for a, b in zip(points[:-1], points[1:]):
        n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 300.0))
        out += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(1, n + 1)]
    return out


def steps():
    """An infantry squad goes from the river road to the nearest upper street, and its way must lead over the steps themselves (within 3 m of their
    middle). [(text, ok)]"""
    navs, filters = navs_and_filters()
    roads, out = pc.LAYOUT["roads"], []
    for x, foot, head in STEPS:
        low = min(_dense(roads["rd_river"]["points"]), key=lambda p: math.hypot(p[0] - x, p[1] - foot))
        upper = [(math.hypot(p[0] - x, p[1] - head), rid, p) for rid, r in roads.items() for p in _dense(r["points"]) if p[1] < head - 300.0 and pc.ground_z(p[0], p[1]) > 1150.0]
        _, rid, high = min(upper, key=lambda t: t[0])
        if x in STEP_ENDS:
            (low, high), rid = STEP_ENDS[x], "rd_ot_n"
        for a, b, way in ((low, high, "up"), (high, low, "down")):
            route = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _point(a), _point(b), navs["Character"], filters["Character"])
            good = route is not None and route.is_valid() and not route.is_partial() and len(route.path_points) > 1
            pts, near = list(route.path_points) if good else [], 1e9
            for p, q in zip(pts, pts[1:]):
                for k in range(21):
                    near = min(near, math.hypot(p.x + (q.x - p.x) * k / 20.0 - x, p.y + (q.y - p.y) * k / 20.0 - (foot + head) / 2.0))
            ok = good and near < 300.0 and math.hypot(pts[-1].x - b[0], pts[-1].y - b[1]) < 300.0
            out.append(("steps x %-7d %-5s (%d, %d) river road %s (%d, %d) %s: %s, passes the middle of the steps at %s" % (
                x, way, low[0], low[1], "->" if way == "up" else "<-", high[0], high[1], rid, "%d m" % (route.get_path_length() / 100.0) if good else "NO PATH",
                "%.1f m" % (near / 100.0) if good else "-"), ok))
    return out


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
    climbs = steps()
    bad += sum(1 for _, ok in climbs if not ok)
    closed = []
    for name, a, b, shut, limit in ways["closed"]:
        for (agent, _), cls in zip(AGENTS, CLASSES):
            if cls not in shut:
                continue
            length = _find(navs[agent], filters[agent], a, b)
            ok = length is None or length > limit
            closed.append("%-34s%-12s%s" % (name, cls, ("closed" if length is None else "closed, way round %d" % length) if ok else "OPEN %d m" % length))
            bad += 0 if ok else 1
    out = pc.WORK + tag + "/"
    os.makedirs(out, exist_ok=True)
    lines = ["%-26s" % "map/layout, cN = corners" + "".join("%-26s" % a for a, _ in AGENTS)]
    lines += ["%-26s" % r["route"] + "".join("%-26s" % r[a] for a, _ in AGENTS) for r in rows]
    lines += ["", "infantry over the stone steps"] + [("" if ok else "BAD  ") + t for t, ok in climbs]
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
    """What each class can stand on, as numbers for warsaw_nav_picture.py: 1 = on its mesh (within 1 m)."""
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
