# Which agent class gets where on the river: bridges, stairs, strip, sludge.
import math
import paris_nav_check as nc
import seine_line as SL
navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
flt = {k: unreal.EditorAssetLibrary.load_blueprint_class(nc.FILTERS + f) for k, f in nc.AGENTS}
def ends(at, yaw, d):
    a = math.radians(yaw)
    return [(at[0] + s * d * math.cos(a), at[1] + s * d * math.sin(a)) for s in (-1, 1)]
bh, cc = ends((-3850, -20000), 7, 5600), ends((-140, 25000), 5, 5600)
rows = [("Bir-Hakeim", *bh, 112, "yyyy"), ("Concorde", *cc, 112, "yynn")]
for pid, s in SL.stairs().items():
    a = math.radians(s["yaw"])
    top = (s["top"][0] - 700 * math.cos(a), s["top"][1] - 700 * math.sin(a))
    rows.append(("stair " + pid, top, s["link"][1], math.hypot(top[0] - s["link"][1][0], top[1] - s["link"][1][1]) / 100, "ynnn"))
st = SL.strip()
for k in range(6):
    p, q = st[k * (len(st) - 1) // 6], st[(k + 1) * (len(st) - 1) // 6]
    rows.append(("strip %d Y %d..%d" % (k, p[1], q[1]), p, q, math.hypot(p[0] - q[0], p[1] - q[1]) / 100, "ynnn"))
bad = 0
def pt(p, deck):
    return unreal.Vector(p[0], p[1], pc.ground_z(*p) + 40)
def leg(nav, f, a, b):
    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), pt(a, 0), pt(b, 0), nav, f)
    if r is None or not r.is_valid() or r.is_partial() or len(r.path_points) < 2:
        return None
    e = r.path_points[-1]; s = r.path_points[0]
    if math.hypot(e.x - b[0], e.y - b[1]) > 300 or math.hypot(s.x - a[0], s.y - a[1]) > 300 or abs(e.z - pt(b, 0).z) > 250:
        return None
    return r.get_path_length() / 100
for name, a, b, want, rule in rows:
    cells = []
    for (agent, _), y in zip(nc.AGENTS, rule):
        d = leg(navs[agent], flt[agent], a, b)
        crossed = d is not None and d < want * 1.35 + 8
        ok = crossed == (y == "y")
        bad += not ok
        cells.append("%s %-7s %s" % (agent, "closed" if d is None else "%.0f m" % d, "ok" if ok else "WRONG"))
    print("%-26s %4.0f m  %s" % (name, want, " | ".join(cells)))
hit = unreal.SystemLibrary
for name, at, yaw, half in (("Bir-Hakeim", (-3850, -20000), 7, 420), ("Concorde", (-140, 25000), 5, 60)):   # steps along the lane
    a, worst, last = math.radians(yaw), 0, None
    for side in (-half, -half // 3, half // 3):
        last = None
        for d in range(-5400, 5401, 20):
            x, y = at[0] + d * math.cos(a) - side * math.sin(a), at[1] + d * math.sin(a) + side * math.cos(a)
            h = hit.line_trace_single(pc.world(), unreal.Vector(x, y, 400), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            z = h.to_tuple()[4].z if h else None
            if last is not None and z is not None and abs(z - last) > abs(worst):
                worst, where = z - last, (d, side, round(z))
            last = z
    print("largest step on the", name, "lane: %.1f cm at" % worst, where)
for a in pc.all_actors():
    if a.get_actor_label() in ("PNAV_Strip", "PNAV_Stairs"):
        b = a.get_components_by_class(unreal.BoxComponent)
        print(a.get_actor_label(), len(b), [[round(v) for v in c.get_world_location().to_tuple()] for c in b[:4]])
print("wrong:", bad)
