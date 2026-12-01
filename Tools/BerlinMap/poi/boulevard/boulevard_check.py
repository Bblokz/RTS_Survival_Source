"""Ger_Berlin boulevard airstrip C "Behelfspiste": nav + placement checks (PASS/FAIL lines). Read-only.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
    import boulevard_check as bc; importlib.reload(bc)
    bc.check()                 # after boulevard_place.place() and a finished navmesh rebuild
    bc.check(baseline=True)    # routes only, on the untouched map (writes Saved/BerlinPOI/boulevard/nav_baseline.json)

Queries use the 4 RTS nav filters (RTS_NavFilter_Characters / LightTanks / MediumTanks / HeavyTanks) on each agent's
RecastNavMesh, as airfield/airfield_nav_check.py. Concept C promises: all four classes reach the whole strip, the ring
and all five arms (Gate -> star -> every arm end); revetments, fuel dump, truck and flak stay outside the 60 m corridor;
no infantry-only link exists in C. The map is DynamicModifiersOnly: the BXP NavModifiers and the strongpoint garrison
appear in PIE only; editor queries see mesh collision.
"""
import importlib
import json
import math
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else \
    "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard"
sys.path.insert(0, HERE)
import boulevard_layout as L  # noqa: E402
importlib.reload(L)

NS = unreal.NavigationSystemV1
AGENTS = ("Character", "LightTank", "MediumTank", "HeavyTank")
FILTER_NAMES = {"Character": "Characters", "LightTank": "LightTanks", "MediumTank": "MediumTanks",
                "HeavyTank": "HeavyTanks"}
RESULTS = {"pass": 0, "fail": 0, "lines": []}


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def report(ok, text):
    line = ("PASS " if ok else "FAIL ") + text
    RESULTS["pass" if ok else "fail"] += 1
    RESULTS["lines"].append(line)
    print(line)


def info(text):
    line = "INFO " + text
    RESULTS["lines"].append(line)
    print(line)


def navs():
    out = {}
    for nav in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.RecastNavMesh):
        key = next((a for a in ("LightTank", "MediumTank", "HeavyTank") if a in nav.get_name()), "Character")
        out.setdefault(key, nav)
    return out


_FILTERS = {}


def nav_filter(agent):
    if agent not in _FILTERS:
        n = FILTER_NAMES[agent]
        _FILTERS[agent] = unreal.load_class(None, "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C"
                                            % (n, n))
    return _FILTERS[agent]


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


def project(nav, agent, x, y, ext=350.0):
    q = NS.project_point_to_navigation(world(), unreal.Vector(x, y, ground(x, y) + 60.0), nav, nav_filter(agent),
                                       unreal.Vector(ext, ext, 500.0))
    if q is None or (q.x == 0 and q.y == 0 and q.z == 0):
        return None
    return q


def path(nav, agent, a, b):
    """'ok' + length (m), or a reason."""
    pa, pb = project(nav, agent, *a), project(nav, agent, *b)
    if pa is None or pb is None:
        return "off-nav", 0.0
    p = NS.find_path_to_location_synchronously(world(), pa, pb, nav, nav_filter(agent))
    pts = list(p.get_editor_property("path_points")) if p else []
    if not pts:
        return "none", 0.0
    length = sum((pts[k + 1] - pts[k]).length() for k in range(len(pts) - 1)) / 100.0
    if p.is_partial():
        return "partial", length
    return "ok", length


def route(name, a, b, agents=AGENTS, table=None):
    row = {}
    for agent in agents:
        nav = navs().get(agent)
        if nav is None:
            row[agent] = ("no-nav", 0.0)
            continue
        row[agent] = path(nav, agent, a, b)
    ok = all(r[0] == "ok" for r in row.values())
    report(ok, "%s: %s" % (name, ", ".join("%s %s %.0fm" % (k[:5], v[0], v[1]) for k, v in row.items())))
    if table is not None:
        table[name] = {k: [v[0], round(v[1], 1)] for k, v in row.items()}
    return row


def by_label():
    return {a.get_actor_label(): a for a in eas().get_all_level_actors()}


# ---------------------------------------------------------------- route set (shared by baseline and check)
def routes(table):
    mouths = L.arm_mouths()
    route("Gate(E side) -> Gate(W) strip start", L.GATE_E, L.GATE_W, table=table)
    for k, p in L.STAR_RING.items():
        route("Gate(W) -> star ring %s" % k, L.GATE_W, p, table=table)
    for a, p in mouths.items():
        route("star ring E -> arm %s end (t %.2f: %.0f, %.0f)" % (a, L.ARM_T[a], p[0], p[1]), L.STAR_RING["E"], p,
              table=table)
        route("Gate(W) -> arm %s end via star" % a, L.GATE_W, p, table=table)
    for a, lane in L.ONWARD.items():
        route("arm %s end -> %s %s" % (a, lane, L.LANE_POINTS[lane]), mouths[a], L.LANE_POINTS[lane], table=table)
    lp = L.LANE_POINTS
    route("central lane: Gate(E) -> central_1", L.GATE_E, lp["central_1"], table=table)
    route("central lane: central_1 -> central_2", lp["central_1"], lp["central_2"], table=table)
    route("north lane: north_1 -> north_2", lp["north_1"], lp["north_2"], table=table)
    acts = by_label()
    pr = acts.get("RT_PatrolRoute_Gate")
    if pr is None:
        report(False, "RT_PatrolRoute_Gate missing")
    else:
        o = pr.get_actor_location()
        pts = [(o.x + v.x, o.y + v.y) for v in pr.get_editor_property("patrol_points")]
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            route("RT_PatrolRoute_Gate leg %d->%d" % (i, (i + 1) % len(pts)), a, b, table=table)


def baseline():
    table = {}
    routes(table)
    os.makedirs(L.SAVED, exist_ok=True)
    with open(L.SAVED + "nav_baseline.json", "w") as f:
        json.dump(table, f, indent=1)
    print("baseline written", L.SAVED + "nav_baseline.json")
    return table


# ---------------------------------------------------------------- placement checks
def blv_actors():
    return {lb: a for lb, a in by_label().items() if lb.startswith(L.PFX)}


def check_pieces():
    acts = blv_actors()
    info("%d %s actors in %s" % (len(acts), L.PFX, L.FOLDER))
    wrong_folder = [lb for lb, a in acts.items() if str(a.get_folder_path()) != L.FOLDER]
    report(not wrong_folder, "every %s actor in folder %s %s" % (L.PFX, L.FOLDER, wrong_folder[:5]))
    # Revetments, planes, dump, truck, flak, Storch and squad stay outside the 60 m corridor (bounds corners).
    inside = []
    for lb, a in acts.items():
        if not lb.startswith((L.PFX + "Revetment", L.PFX + "Il2", L.PFX + "Fuel", L.PFX + "Flak", L.PFX + "Storch",
                              L.PFX + "Strongpoint")):
            continue
        o, e = a.get_actor_bounds(False)
        if lb.startswith(L.PFX + "Strongpoint"):
            corners = [(o.x, o.y)]
        else:
            corners = [(o.x + sx * e.x, o.y + sy * e.y) for sx in (-1, 1) for sy in (-1, 1)]
        bad = [c for c in corners if L.corridor(c) and L.axis_dist(c)[0] <= L.HALF_CLEAR]
        if bad:
            inside.append(lb)
    report(not inside, "revetments, Il-2s, fuel, flak, Storch outside the 60 m corridor %s" % inside)
    # Keep-out untouched by our actors
    ko = [lb for lb, a in acts.items() if L.in_keepout((a.get_actor_location().x, a.get_actor_location().y), 0.0)]
    report(not ko, "no %s actor in the Reichstag forecourt keep-out %s" % (L.PFX, ko))
    # Garrison owner
    for lb, a in acts.items():
        rts = a.get_components_by_class(unreal.RTSComponent)
        if rts:
            own = rts[0].get_editor_property("owning_player")
            report(own == L.SOVIET, "%s owner %s" % (lb, own))
    sp = acts.get(L.PFX + "Strongpoint")
    if sp is None:
        report(False, "strongpoint %sStrongpoint missing" % L.PFX)
    else:
        posts = list(sp.get_editor_property("posts"))
        o = sp.get_actor_location()
        gates = [a for a in eas().get_all_level_actors() if "WallGate" in a.get_class().get_name()]
        for post in posts:
            t = post.get_editor_property("post").translation
            px, py = o.x + t.x, o.y + t.y
            dg = min([math.hypot(px - g.get_actor_location().x, py - g.get_actor_location().y) for g in gates] or [1e9])
            report(dg > 2500.0, "post %s at (%.0f, %.0f): nearest wall gate %.0f m (> 25 m)" % (
                post.get_editor_property("post_id"), px, py, dg / 100.0))
            report(not L.corridor((px, py)), "post %s outside the corridor" % post.get_editor_property("post_id"))
        report(len(posts) <= 1, "garrison: at most one rifle squad post (%d)" % len(posts))
    zones = [a for a in eas().get_all_level_actors() if "DetectionZone" in a.get_class().get_name() or
             str(a.get_folder_path()).startswith("Berlin/DetectionZones") or a.get_actor_label().startswith("dz_")]
    info("detection zones on the map: %d" % len(zones))
    try:
        removed = json.load(open(L.SAVED + "removed.json"))["actors"]
    except Exception:
        removed = {}
    touched = [z.get_actor_label() for z in zones if z.get_actor_label() in removed or
               L.in_cleared((z.get_actor_location().x, z.get_actor_location().y))]
    report(not touched, "detection zones (%d) neither removed nor inside the cleared footprint %s" % (
        len(zones), touched))


def _dump_positions():
    try:
        d = json.load(open("D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/dump/boulevard.json"))
    except Exception:
        return {}
    return {a[0]: (a[2], a[3], a[4]) for a in d["actors"]}


def check_protected():
    """Reichstag base, the Gate, the patrol route: present and unmoved against the 11:00 dump; ground under them
    unchanged against the saved original heights."""
    base = _dump_positions()
    acts = by_label()
    want = [lb for lb in base if lb.startswith(("RT_Base_", "RT_PatrolRoute_")) or lb == "POI_BrandenburgGateRuin"]
    missing, moved = [], []
    for lb in want:
        a = acts.get(lb)
        if a is None:
            missing.append(lb)
            continue
        l = a.get_actor_location()
        bx, by, bz = base[lb]
        if abs(l.x - bx) > 2 or abs(l.y - by) > 2 or abs(l.z - bz) > 2:
            moved.append(lb)
    report(not missing and not moved, "Reichstag base, Gate, patrol routes present and unmoved (%d): missing %s moved %s"
           % (len(want), missing, moved))
    orig = L.SAVED + "land/ground_probe_original.json"
    if os.path.exists(orig):
        probe = json.load(open(orig))
        diffs = []
        for lb, (x, y, z0) in probe.items():
            if lb not in acts:
                continue            # removed by the clear (a ruin in the footprint): its ground may change
            z = ground(x, y)
            if abs(z - z0) > 2.0:
                diffs.append("%s %.0f->%.0f" % (lb, z0, z))
        report(not diffs, "ground under protected actors unchanged (%d probes) %s" % (len(probe), diffs[:6]))
    else:
        info("no ground probe file yet (%s)" % orig)


def check_blockers():
    """Paths across the column and a revetment go round them (the obstacle is in the navmesh)."""
    sx, sy = L.STERN
    for agent in ("Character", "MediumTank"):
        nav = navs()[agent]
        res, length = path(nav, agent, (sx, sy + 1450.0), (sx, sy - 1450.0))
        straight = 29.0
        report(res == "ok" and length > straight * 1.25,
               "%s path across the column goes round it: %s %.0f m (straight %.0f m)" % (agent, res, length, straight))
    for i, (x, y, yaw) in enumerate(L.REVETMENTS):
        a = math.radians(yaw)
        ux, uy = math.cos(a), math.sin(a)
        px, py = -uy, ux
        # from inside the bay (in front of the plane's tail) to straight behind the back wall
        p_in = (x - ux * 600.0 + px * 600.0, y - uy * 600.0 + py * 600.0)
        p_out = (x - ux * 1500.0 + px * 600.0, y - uy * 1500.0 + py * 600.0)
        nav = navs()["Character"]
        res, length = path(nav, "Character", p_in, p_out)
        report(res == "ok" and length > 9.0 * 1.6,
               "Character path through revetment %d's back wall goes round: %s %.0f m (straight 9 m)" % (i, res, length))
    info("C has no infantry-only link (no NavLink, no tank-blocker gap)")


def check_cleared():
    """Owner ask: the footprint is really clear. Re-runs boulevard_place.collect() on the placed map: nothing may be
    left to remove (ruin/dress actors, ISM/HISM instances, rubble decals, trees in the felled band)."""
    sys.path.insert(0, HERE)
    import boulevard_place as bp
    importlib.reload(bp)
    actors, instances, decals, felled, kept = bp.collect()
    ruin_like = [a.get_actor_label() for a in actors]
    inst = sorted(set("%s#%d" % (r["owner"], r["i"]) for _a, _c, _i, r in instances))
    report(not ruin_like and not inst,
           "cleared footprint: no ruin/dress actor and no ISM/HISM instance left (actors %d %s, instances %d %s)" % (
               len(ruin_like), ruin_like[:6], len(inst), inst[:6]))
    report(not decals, "cleared footprint: no rubble/debris decal left, no crater decal on the paved shape (%d)" % len(decals))
    report(not felled, "felled band: no standing tree left (%d)" % len(felled))
    info("kept in the footprint (not ruins): %s" % sorted(set(k[0] for k in kept)))
    left = []
    for a in eas().get_all_level_actors():
        if not a.get_class().get_name().startswith("RTS_BP_NavBlocker"):
            continue
        l = a.get_actor_location()
        if L.in_cleared((l.x, l.y)):
            par = a.get_attach_parent_actor()
            left.append("%s(%s)" % (a.get_actor_label(), par.get_actor_label() if par else "no parent"))
    report(not left, "no RTS_BP_NavBlocker left in the cleared footprint (%d) %s" % (len(left), left[:6]))
    try:
        data = json.load(open(L.SAVED + "removed.json"))
        info("removed.json: %d actors+decals, %d instances, %d felled trees" % (
            len(data["actors"]), len(data["instances"]), len(data["felled"])))
    except Exception as exc:
        report(False, "removed.json unreadable (%s)" % exc)


def check(baseline=False):
    RESULTS["pass"], RESULTS["fail"], RESULTS["lines"] = 0, 0, []
    w = world()
    if NS.is_navigation_being_built(w):
        print("FAIL nav still building: wait and run again")
        return None
    if baseline:
        return globals()["baseline"]()
    table = {}
    routes(table)
    try:
        base = json.load(open(L.SAVED + "nav_baseline.json"))
        worse = []
        for name, row in table.items():
            b = base.get(name)
            if not b:
                continue
            for agent, (res, length) in row.items():
                if b[agent][0] == "ok" and (res != "ok" or length > b[agent][1] * 1.3 + 15):
                    worse.append("%s %s %s %.0f (was %.0f)" % (name, agent, res, length, b[agent][1]))
        report(not worse, "no route worse than the baseline %s" % worse[:6])
    except Exception as exc:
        info("no baseline comparison (%s)" % exc)
    check_blockers()
    check_cleared()
    check_pieces()
    check_protected()
    try:
        sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap")
        import berlin_nav_check
        importlib.reload(berlin_nav_check)
        problems = berlin_nav_check.run()
        report(problems is not None and not problems, "berlin_nav_check: %s problems" % (
            "?" if problems is None else len(problems)))
    except Exception as exc:
        report(False, "berlin_nav_check raised %s" % exc)
    print("SUMMARY %d PASS, %d FAIL" % (RESULTS["pass"], RESULTS["fail"]))
    with open(L.SAVED + "check_last.txt", "w") as f:
        f.write("\n".join(RESULTS["lines"]) + "\nSUMMARY %d PASS, %d FAIL\n" % (RESULTS["pass"], RESULTS["fail"]))
    return RESULTS["fail"] == 0
