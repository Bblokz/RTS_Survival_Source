"""Nav checks for the gasometer POI (B "Halbes Geruest"), after gasometer_place.place() and a finished nav build.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/gasometer")
    import gasometer_check as gc; importlib.reload(gc)
    gc.check()          # prints PASS / FAIL lines, returns the number of FAILs; writes Saved/BerlinPOI/gasometer/check.json
    gc.check(lanes=True)  # also berlin_nav_check (central + south lane and every other lane leg)

Every path query uses one agent's RecastNavMesh with its RTS nav filter (RTS_NavFilter_Characters / LightTanks /
MediumTanks / HeavyTanks): BP_NavBlocker_VolumeBlockTanks only blocks under the three tank filters.
"direct" = a full path no longer than 1.5 x the straight distance + 15 m (berlin_nav_probe's rule).
"crossing blocked" = the straight line leaves that agent's navmesh under its filter (25 cm samples), and for the tangles
and the cave the agent's path is also a detour (none / partial / > straight + 10 m).
The last line before the lanes says the footprint is clear (gasometer_place.collect() finds nothing left).
"""
import importlib
import json
import math
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/gasometer"
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import gasometer_layout as G   # noqa: E402

importlib.reload(G)

NS = unreal.NavigationSystemV1
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/gasometer/check.json"
AGENTS = (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"),
          ("HeavyTank", "HeavyTanks"))
TANKS = ("LightTank", "MediumTank", "HeavyTank")
F = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C"

# test points, rel cm (see gasometer_layout: S bay centre 180 deg, ESE bay centre 112.5 deg, WSW bays 225 / 247.5 deg)
S_OUT = (-4700.0, -150.0)        # 17 m outside the S breach, on the approach road
IN_S = (-1900.0, 600.0)          # on the fill, just inside the S breach
IN_MID = (-1600.0, 1500.0)       # middle of the south half (road bend)
ESE_OUT = (-2050.0, 4700.0)      # 19 m outside the ESE breach, on the exit road
W_IN = (-1500.0, -1700.0)        # on the fill near the WSW breach
W_OUT_A = G.pol(247.5, 4000.0)   # outside bay 10 (between the col 10 and col 11 tangles)
W_OUT_B = G.pol(225.0, 4000.0)   # outside bay 9
CAVE = G.SQUAD_POST[:2]


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def ground(x, y):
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


def navs():
    out = {}
    for n in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.RecastNavMesh):
        key = next((a for a in TANKS if a in n.get_name()), "Character")
        out.setdefault(key, n)
    return out


def filters():
    return {a: unreal.load_class(None, F % (f, f)) for a, f in AGENTS}


def project(nav, p, ext=300.0):
    x, y = G.world(p)
    q = NS.project_point_to_navigation(world(), unreal.Vector(x, y, ground(x, y) + 60.0), nav, None,
                                       unreal.Vector(ext, ext, 400.0))
    if q is None or (q.x == 0 and q.y == 0 and q.z == 0):
        return None
    return q


def path(nav, flt, a, b, ext=300.0):
    """(state, length m, straight m): state ok / partial / none / off-nav."""
    pa, pb = project(nav, a, ext), project(nav, b, ext)
    straight = math.hypot(a[0] - b[0], a[1] - b[1]) / 100.0
    if pa is None or pb is None:
        return "off-nav", 0.0, straight
    p = NS.find_path_to_location_synchronously(world(), pa, pb, nav, flt)
    pts = list(p.path_points) if p else []
    if not pts:
        return "none", 0.0, straight
    ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) / 100.0
    end = pts[-1]
    if p.is_partial() or math.hypot(end.x - pb.x, end.y - pb.y) > 120:
        return "partial", ln, straight
    return "ok", ln, straight


def direct(res):
    state, ln, straight = res
    return state == "ok" and ln <= straight * 1.5 + 15.0


def crossing_blocked(nav, flt, a, b, step=25.0):
    """True if the straight line a -> b leaves this agent's navmesh under its filter: every 25 cm a point is projected
    with a 40 cm search box onto `nav` with `flt` (so polys of an excluded area, e.g. RTS_NavArea_BlockAllTanks for the
    tank filters, do not count). The engine navigation_raycast ran on the default (Character) navmesh, not the agent's."""
    n = int(math.hypot(b[0] - a[0], b[1] - a[1]) / step)
    for i in range(n + 1):
        p = (a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n)
        x, y = G.world(p)
        q = NS.project_point_to_navigation(world(), unreal.Vector(x, y, ground(x, y) + 60.0), nav, flt,
                                           unreal.Vector(40.0, 40.0, 400.0))
        if q is None or (q.x == 0 and q.y == 0 and q.z == 0):
            return True
    return False


def detour(res, extra_m=10.0):
    """No path, a partial one, or one at least extra_m longer than the straight line."""
    state, ln, straight = res
    return state != "ok" or ln > straight + extra_m


def clear_width(nav, centre_bearing, r_cm, half_span_cm=900.0, step=25.0):
    """Longest run (m) of navmesh across a breach bay (tangential line at radius r_cm), 25 cm steps."""
    cx, cy = G.pol(centre_bearing, r_cm)
    tx, ty = -math.sin(math.radians(centre_bearing)), math.cos(math.radians(centre_bearing))
    best = cur = 0
    n = int(half_span_cm / step)
    for i in range(-n, n + 1):
        p = (cx + tx * i * step, cy + ty * i * step)
        on = project(nav, p, ext=30.0) is not None
        cur = cur + 1 if on else 0
        best = max(best, cur)
    return best * step / 100.0


def piece_rects():
    """XY rectangles (label, cx, cy, hx, hy, yaw) of the placed GSO_ set pieces: static meshes by their mesh box under
    the actor transform, Blueprint yard pieces by their colliding-component bounds. The ring frame, walkway and crown are
    left out (their box is the whole 62 m disc, which the 42 m clear ring covers)."""
    out = []
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        lab = a.get_actor_label()
        if not lab.startswith(G.PFX) or "Nav_" in lab or "Strongpoint" in lab:
            continue
        if any(k in lab for k in ("Frame_Standing", "Frame_Broken", "OP_Walkway", "Bell_Crown")):
            continue
        smc = a.get_components_by_class(unreal.StaticMeshComponent)
        if isinstance(a, unreal.StaticMeshActor) and smc and smc[0].get_editor_property("static_mesh"):
            b = smc[0].get_editor_property("static_mesh").get_bounding_box()
            t = smc[0].get_world_transform()
            c = t.transform_location(unreal.Vector((b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, 0))
            out.append((lab, c.x, c.y, (b.max.x - b.min.x) / 2 * abs(t.scale3d.x),
                        (b.max.y - b.min.y) / 2 * abs(t.scale3d.y), t.rotation.rotator().yaw))
        else:
            o, e = a.get_actor_bounds(True)
            if 0 < e.x < 5000 and 0 < e.y < 5000:
                out.append((lab, o.x, o.y, e.x, e.y, 0.0))
    return out


def overlap_left(gp, tol=50.0):
    """Independent of the clearing rule: every non-GSO_ actor / ISM-HISM instance whose XY footprint reaches tol cm into a
    set piece's rectangle (decals, effects and lights by their pivot; the moved fire is skipped)."""
    rects = piece_rects()

    def inside(x, y):
        for lab, cx, cy, hx, hy, yaw in rects:
            r = math.radians(yaw)
            dx, dy = x - cx, y - cy
            if abs(dx * math.cos(r) + dy * math.sin(r)) < hx - tol and abs(-dx * math.sin(r) + dy * math.cos(r)) < hy - tol:
                return lab
        return None

    def sample(points_of, x0, y0, x1, y1, step=100.0):
        nx = max(1, min(30, int(math.ceil((x1 - x0) / step))))
        ny = max(1, min(30, int(math.ceil((y1 - y0) / step))))
        for i in range(nx + 1):
            for j in range(ny + 1):
                h = inside(*points_of(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny))
                if h:
                    return h
        return None

    hits = []
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(G.PFX) or lab in gp.MOVE or gp._own(a) or isinstance(a, (unreal.LandscapeProxy,
                                                                                      unreal.InstancedFoliageActor)):
            continue
        cls = a.get_class().get_name()
        if any(k in cls for k in ("RecastNavMesh", "WorldSettings", "Volume", "Brush", "Sky", "Fog", "Directional",
                                  "PostProcess", "Atmosphere", "Cloud", "Spline", "Strongpoint", "Spawner")):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or comp.get_instance_count() == 0:
                continue
            b = mesh.get_bounding_box()
            for i in comp.get_instances_overlapping_sphere(gp.ZONE_SPHERE[0], gp.ZONE_SPHERE[1] + 2000.0, True):
                t = comp.get_instance_transform(i, True)

                def tw(lx, ly, t=t):
                    w = t.transform_location(unreal.Vector(lx, ly, 0.0))
                    return w.x, w.y
                h = sample(tw, b.min.x, b.min.y, b.max.x, b.max.y)
                if h:
                    hits.append("%s[%d] in %s" % (lab, i, h))
        if a.get_components_by_class(unreal.InstancedStaticMeshComponent) and cls in ("Actor", "StaticMeshActor"):
            continue
        loc = a.get_actor_location()
        if any(k in cls for k in gp.PIVOT_ONLY) or isinstance(a, unreal.Light):
            h = inside(loc.x, loc.y)
        else:
            o, e = a.get_actor_bounds(False)
            if e.x > 3000 or e.y > 3000:
                continue
            h = sample(lambda x, y: (x, y), o.x - e.x, o.y - e.y, o.x + e.x, o.y + e.y)
        if h:
            hits.append("%s in %s" % (lab, h))
    return hits


def check(lanes=False):
    N, FC = navs(), filters()
    lines, fails = [], 0
    res = {}

    def line(ok, text):
        nonlocal fails
        fails += 0 if ok else 1
        lines.append(("PASS " if ok else "FAIL ") + text)
        print(lines[-1])

    def fmt(r):
        return "%s %.0f m (straight %.0f)" % r

    # 1. through road, every class, each breach as its own leg (no way round the ring counts)
    for name, a, b in (("S approach -> inside S breach", S_OUT, IN_S), ("inside S breach -> south half", IN_S, IN_MID),
                       ("south half -> ESE exit", IN_MID, ESE_OUT), ("S approach -> ESE exit (whole road)", S_OUT,
                                                                        ESE_OUT)):
        row = {ag: path(N[ag], FC[ag], a, b) for ag, _ in AGENTS}
        res[name] = row
        for ag, r in row.items():
            line(direct(r), "road %-36s %-10s %s" % (name, ag, fmt(r)))
    # 2. breach clear widths (on each agent's navmesh; vehicle nav is already shrunk by the agent radius)
    for bay, label in ((G.BAY_S, "S"), (G.BAY_ESE, "ESE")):
        row = {ag: clear_width(N[ag], G.bay_centre(bay), G.R_COL) for ag, _ in AGENTS}
        res["width " + label] = row
        line(row["HeavyTank"] >= 1.0, "breach %-3s clear nav width at the column line: %s" % (
            label, ", ".join("%s %.2f m" % (k, v) for k, v in row.items())))
    # 3. the west side is closed to vehicles, open to infantry
    for name, a, b in (("WSW bay 10 outside -> basin", W_OUT_A, W_IN), ("WSW bay 9 outside -> basin", W_OUT_B, W_IN)):
        row = {ag: path(N[ag], FC[ag], a, b) for ag, _ in AGENTS}
        res[name] = row
        line(direct(row["Character"]), "west %-30s Character %s" % (name, fmt(row["Character"])))
        for ag in TANKS:
            blocked = crossing_blocked(N[ag], FC[ag], a, b)
            line(blocked and not direct(row[ag]), "west %-30s %-10s crossing blocked %s, path %s" % (
                name, ag, blocked, fmt(row[ag])))
    for i, base, bz, d, ln in G.fallen():
        mid = G.pol(d, ln * 0.55, base)
        nrm = d + 90.0
        a, b = G.pol(nrm, 900.0, mid), G.pol(nrm + 180.0, 900.0, mid)
        row = {ag: path(N[ag], FC[ag], a, b) for ag, _ in AGENTS}
        res["across fallen %d" % i] = row
        line(direct(row["Character"]), "tangle col %02d across (18 m)       Character %s" % (i, fmt(row["Character"])))
        for ag in TANKS:
            blocked = crossing_blocked(N[ag], FC[ag], a, b)
            line(blocked and detour(row[ag]), "tangle col %02d across (18 m)       %-10s crossing blocked %s, path %s" % (
                i, ag, blocked, fmt(row[ag])))
    # 4. the cave: infantry in, vehicles out
    row = {ag: path(N[ag], FC[ag], IN_MID, CAVE) for ag, _ in AGENTS}
    res["south half -> cave"] = row
    line(direct(row["Character"]), "cave south half -> squad post     Character %s" % fmt(row["Character"]))
    for ag in TANKS:
        blocked = crossing_blocked(N[ag], FC[ag], IN_MID, CAVE)
        line(blocked and detour(row[ag]), "cave south half -> squad post     %-10s crossing blocked %s, path %s" % (ag, blocked,
                                                                                             fmt(row[ag])))
    r = path(N["Character"], FC["Character"], S_OUT, CAVE)
    line(direct(r), "cave S approach -> squad post     Character %s" % fmt(r))
    # 5. garrison posts stand on infantry nav
    for name, p in (("squad", G.SQUAD_POST[:2]), ("MG", G.MG_POST[:2])):
        q = project(N["Character"], p, ext=80.0)
        line(q is not None, "post %-6s on infantry nav within 80 cm: %s" % (name, q))
    # 6. the footprint is clear: no ruin actor, ISM/HISM instance or decal of the old map is left in the zone
    #    (gasometer_place.collect() is the clearing rule itself; GSO_ actors and their children are skipped)
    import gasometer_place as gp
    importlib.reload(gp)
    acts, insts, decs, _moved = gp.collect()
    fol = gp.foliage_in_zone()
    res["footprint_left"] = dict(actors=[e["label"] for e in acts], instances=["%s %s %d" % (e["owner"], e["comp"],
                                                                                            e["i"]) for e in insts],
                                 decals=[e["label"] for e in decs], foliage=len(fol))
    line(not acts and not insts and not decs and not fol,
         "footprint clear: ruin/other actors %d, ISM/HISM instances %d, decals %d, foliage instances %d %s" % (
             len(acts), len(insts), len(decs), len(fol), [e["label"] for e in acts][:8] + [
                 e["owner"] for e in insts][:8]))
    over = overlap_left(gp)
    res["overlap_left"] = over
    line(not over, "set pieces overlap no old actor / instance (independent bounds test): %d %s" % (len(over), over[:10]))
    res["lines"] = lines
    # 7. lanes (the whole map's lane legs, berlin_nav_check; baseline NAV PROBLEMS 0)
    if lanes:
        sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap")
        import berlin_nav_check
        importlib.reload(berlin_nav_check)
        probs = berlin_nav_check.run()
        line(probs is not None and len(probs) == 0, "lanes berlin_nav_check problems: %s" % probs)
    print("GSO CHECK: %d FAIL" % fails)
    json.dump(res, open(OUT, "w"), indent=1, default=str)
    return fails
