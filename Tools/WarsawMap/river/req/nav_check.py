# Which agent class gets over the river, and where not. Writes Saved/Warsaw/river/nav.txt.
import json, math
import warsaw_nav_check as nc
navs, flt = nc.navs_and_filters()
AG = [a for a, _ in nc.AGENTS]
bad, lines, blind, shut = 0, [], [], []
def say(t):
    lines.append(t); print(t)
def stand(agent, x, y, reach=600):
    """Nearest place of the navmesh for this class, so that a blocked end point cannot pass for a closed way."""
    q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, pc.ground_z(x, y) + 40), navs[agent], None, unreal.Vector(reach, reach, 200))
    return None if q is None or (q.x, q.y) == (0, 0) else (q.x, q.y)
def top(x, y):
    h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 900), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return (h.to_tuple()[4].z, h.to_tuple()[9].get_actor_label() if h.to_tuple()[9] else "?") if h else None
def leg(agent, a, b, near=250):
    P = [unreal.Vector(p[0], p[1], pc.ground_z(*p) + 40) for p in (a, b)]
    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), P[0], P[1], navs[agent], flt[agent])
    if r is None or not r.is_valid() or r.is_partial() or len(r.path_points) < 2:
        return None
    s, e = r.path_points[0], r.path_points[-1]
    if math.hypot(e.x - b[0], e.y - b[1]) > near or math.hypot(s.x - a[0], s.y - a[1]) > near:
        return None
    return r.get_path_length() / 100
def row(name, a, b, rule, slack=1.3):
    """rule: y = straight through, n = closed or a long way round, per agent class."""
    global bad
    want, cells = math.hypot(a[0] - b[0], a[1] - b[1]) / 100, []
    for agent, y in zip(AG, rule):
        A, B = stand(agent, *a), stand(agent, *b)
        if A is None or B is None:
            bad += y == "y"
            blind.append((name, agent))
            cells.append("%-10s nobody stands at the %s%s" % (agent, "start" if A is None else "end", " WRONG" if y == "y" else ""))
            continue
        want = math.hypot(A[0] - B[0], A[1] - B[1]) / 100
        d = leg(agent, A, B)
        ok = (d is not None and d < want * slack + (6 if slack > 1.1 else 1)) == (y == "y")
        bad += not ok
        if not ok and y == "y" and agent == "Character":
            shut.append((name, a, b))
        cells.append("%-10s %-8s%s" % (agent, "closed" if d is None else "%.0f m" % d, "" if ok else " WRONG"))
    say("%-32s %4.0f m  %s" % (name, want, " | ".join(cells)))
PTS = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/nav_points.json"))          # wr_points.py
for title, rows in PTS["rows"].items():
    say(title)
    for r in rows:
        row(*r)
say("no answer, because no place to stand near an end point: %d" % len(blind))
say("centre lines of the channels, a point every 2 m: how many lie on the navmesh")
for tag, pts in PTS["mid"].items():
    res = {}
    for agent in AG:
        on = [p for p in pts for q in [stand(agent, *p, reach=60)] if q and math.hypot(q[0] - p[0], q[1] - p[1]) < 60]
        res[agent] = len(on)
        bad += len(on) > 0
        if on:
            say("   %s %s at %s" % (tag, agent, [(round(p[0]), round(p[1])) for p in on[:8]]))
    say("%s channel, %d points: %s%s" % (tag, len(pts), res, " WRONG" if any(res.values()) else ""))
for name, a, b in shut:                                                    # an open way that came out closed: other end points, and what stands there
    tries = []
    for da in (-900, -450, 0, 450, 900):
        for db in (-600, 0, 600):
            A, B = stand("Character", a[0] + da, a[1]), stand("Character", b[0] + db, b[1])
            d = leg("Character", A, B) if A and B else None
            tries.append("%d/%d %s" % (da, db, "-" if d is None else "%.0f m" % d))
    say("%s, infantry from other end points: %s" % (name, ", ".join(tries)))
    for v in range(12):
        x, y = a[0] + (b[0] - a[0]) * v / 11, a[1] + (b[1] - a[1]) * v / 11
        say("   y %d: " % y + " ".join("%s%.0f" % ("." if stand("Character", x + u, y, 45) else "#", top(x + u, y)[0]) for u in range(-400, 401, 100)))
    for q in pc.all_actors():
        o, e = q.get_actor_bounds(False)
        if max(e.x, e.y) < 3000 and abs(o.x - a[0]) < 900 + e.x and abs(o.y - (a[1] + b[1]) / 2) < 1400 + e.y:
            say("   %s at (%.0f, %.0f, %.0f) half (%.0f, %.0f, %.0f)" % (q.get_actor_label(), o.x, o.y, o.z, e.x, e.y, e.z))
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/river/wr_assets.py").read())
say("ships and piers: nobody stands inside")
for a in pc.all_actors():
    n = a.get_actor_label()
    if not n.startswith("WAR_RIV_") or not any(k in n for k in ("Steamer", "wreck", "cover", "Pier", "Span")):
        continue
    boxes = MESHES[SM + a.get_class().get_name()[7:-2]]["boxes"]
    t, inside = a.get_actor_transform(), {}
    for agent in AG:
        k = m = 0
        for b in boxes:
            for u in (.25, .5, .75):
                for v in (.3, .7):
                    p = t.transform_location(unreal.Vector(b[0] + (b[3] - b[0]) * u, b[1] + (b[4] - b[1]) * v, 0))
                    g = pc.ground_z(p.x, p.y)
                    q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(p.x, p.y, g + 30), navs[agent], None, unreal.Vector(15, 15, 120))
                    k += q is not None and abs(q.x - p.x) < 15 and abs(q.y - p.y) < 15 and (q.x, q.y) != (0, 0)
                    m += 1
        inside[agent] = k
        bad += k > 0
    say("%-24s points on the navmesh of %d: %s%s" % (n, m, inside, " WRONG" if any(inside.values()) else ""))
say("walk surface: largest step per 20 cm along five lines")
for n, lines_ in PTS["walks"].items():
    worst = (0, None)
    for k, pts in enumerate(lines_):
        last = None
        for i, p in enumerate(pts):
            z, who = top(*p) or (None, "")
            if z is not None and last is not None and abs(z - last) > abs(worst[0]):
                worst = (z - last, "line %d, %.0f m, z %.0f on %s at (%.0f, %.0f)" % (k, i * .2, z, who, *p))
            last = z
    bad += abs(worst[0]) > 22
    say("%-22s %.1f cm at %s" % (n, *worst))
say("not as wanted: %d" % bad)
open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/nav.txt", "w").write("\n".join(lines) + "\n")
