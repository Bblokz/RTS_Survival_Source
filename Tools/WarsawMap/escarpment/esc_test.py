"""Test of the escarpment on Ger_Warschau, without graphics; the map is never saved. Boot request of esc_test.sh.

nav      all four agents: stairs open for infantry only, ramps open for all, nobody else on the slope
play     squads up and down the three stairs, a light, a medium and a heavy tank up and down each ramp, and a tank that is sent
         to the head of each stair and must take a ramp
holes    shells on church and station; states of the palm house
Result: Saved/Warsaw/escarpment/test/result.txt. Play code: ParisMap/terrain/paris_play.py, unchanged, with the Warsaw helpers put in.
"""
import json
import math
import os
import sys
import types

import unreal

R = "D:/UE5Projects/RTS_Survival/Source/Tools/"
for p in ("ParisMap/terrain", "WarsawMap/escarpment", "WarsawMap/terrain"):
    if R + p not in sys.path:
        sys.path.insert(0, R + p)
sys.dont_write_bytecode = True
os.environ["PARIS_LEG"], os.environ["PARIS_TOTAL"] = ("90", "1240" if os.environ["ESC_PROOF"] in ("pair", "values", "slip", "roads", "convoy") else "1080") if os.environ.get("ESC_PROOF") else ("150", "620")
import warsaw_common as pc  # noqa: E402
import warsaw_nav_check as nc  # noqa: E402
import warsaw_placement_import as imp  # noqa: E402
import esc_line as E  # noqa: E402
import paris_play as P  # noqa: E402
import esc_height as HEIGHT  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/escarpment/"
LINES, BAD = [], []
VEH = P.VEH
P.BP.update(light=VEH + "Ger_Light/Panzer1/Ger_Harvester_Panzer1", pz4=VEH + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1", medium=VEH + "Rus_Medium/T34/Rus_Vehicle_T3485_Soviet", heavy=VEH + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1")
shim = types.SimpleNamespace(**{k: getattr(pc, k) for k in ("world", "rot", "ground_z", "clear_prefix", "all_actors", "actors_sub")}, WORK=OUT, GEN=pc.GEN)
P.pc = shim


def say(text, ok=True):
    LINES.append(("" if ok else "BAD  ") + text)
    if not ok:
        BAD.append(text)
    print(LINES[-1])


def write():
    os.makedirs(OUT + "test", exist_ok=True)
    with open(OUT + "test/result.txt", "w") as h:
        h.write("\n".join(LINES + ["not as wanted: %d" % len(BAD)]) + "\n")


# ---- places --------------------------------------------------------------------------------------------------------------
STAIR_ENDS = {"North": ((8250, -6100), (8000, -11200)), "Mid": ((-1450, -5300), (-2850, -8800)), "South": ((-8450, -5300), (-10950, -8100))}


def stair_ends(n):
    """Open ground (3.5 m of navmesh all round, read from nav_probe.py on the map of 25 December): the castle, the yard houses and the power station
    leave no such place straight before the steps. North: the top is the yard behind the houses, so the way leads along the terrace."""
    return STAIR_ENDS[n]


def ramp_ends(rid):
    r = E.ramps()[rid]
    out = []
    for s, sg in ((0.0, -1), (r["length"], 1)):
        x, y, a = E.ramp_at(rid, s)
        out.append((E.ramp_height(rid, s), (x + sg * 900 * math.cos(a), y + sg * 900 * math.sin(a))))
    out.sort()
    return out[0][1], (9300, -11650) if rid == "mostowa" else out[1][1]      # a barricade stands straight behind the head of Mostowa


# ---- navigation ----------------------------------------------------------------------------------------------------------
def nav():
    navs, filt = nc.navs_and_filters()
    agents = [a for a, _ in nc.AGENTS]
    for n in E.STAIRS:
        low, top = stair_ends(n)
        for a in agents:
            m = nc._find(navs[a], filt[a], low, top)
            ok = (m is not None and m < 95) if a == "Character" else (m is None or m > 110)
            say("stair %-6s %-11s %s" % (n, a, "no way" if m is None else "%.0f m" % m), ok)
    x = E.STAIRS["North"]                                      # terrain's walk: river road to the upper street must lead over the steps, not over Mostowa
    fr = E.frame(x)
    for a, b in (((9132, -3100), (9900, -11400)), ((9900, -11400), (9132, -3100))):
        r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), nc._point(a), nc._point(b), navs["Character"], filt["Character"])
        pts = [(q.x, q.y) for q in r.path_points] if r and r.is_valid() and not r.is_partial() else []
        mid = (fr[0] + math.sin(math.radians(fr[2])) * 1300, fr[1] - math.cos(math.radians(fr[2])) * 1300)
        far = E.line_dist(mid, pts) if len(pts) > 1 else 1e9
        say("walk %s to %s: %.0f m, %.1f m from the middle of stair North" % (a, b, r.get_path_length() / 100 if pts else -1, far / 100), far < 300)
    for rid in E.ramps():
        low, top = ramp_ends(rid)
        for a in agents:
            m = nc._find(navs[a], filt[a], low, top)
            want = E.ramps()[rid]["length"] / 100 + 18
            say("ramp %-9s %-11s %s (centre line %.0f m)" % (rid, a, "NO WAY" if m is None else "%.0f m" % m, want), m is not None and m < want * 1.15 + 5)
    low, _ = ramp_ends("mostowa")                              # up Mostowa and right into the glacis road (convoy, hq to the west gate)
    for a in agents[1:]:
        m = nc._find(navs[a], filt[a], low, (12500, -12750))
        say("Mostowa, then right into the glacis road, %s: %s" % (a, "NO WAY" if m is None else "%.0f m" % m), m is not None and m < 125)
    for a in agents[1:]:
        on, n = [], 0
        for x in range(-30800, 30801, 200):
            for y in range(int(E.top_y(x)) + 150, int(E.foot_y(x)) - 149, 200):
                k, d, _ = E.ramp_near((x, y))
                if d < E.ramps()[k]["width"] / 2 + 150:
                    continue
                n += 1
                p = unreal.Vector(x, y, pc.ground_z(x, y) + 40)
                q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), p, navs[a], filt[a], unreal.Vector(60, 60, 400))
                if q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0) and math.hypot(q.x - x, q.y - y) < 60:
                    on.append((x, y))
        say("slope outside the ramps, %s: on its mesh at %d of %d points %s" % (a, len(on), n, on[:8]), not on)
    write()


def near(x, y, r=1000.0):
    """ESC_NEAR="x,y": everything whose bounds reach within r of a place, and the light tank's mesh round it. Read only."""
    navs, filt = nc.navs_and_filters()
    rows = []
    for a in pc.all_actors():
        if a.get_actor_label().startswith("TEST_") or "Landscape" in a.get_class().get_name():
            continue
        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            if c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION and not isinstance(c, unreal.BoxComponent):
                continue
            o, e, _ = unreal.SystemLibrary.get_component_bounds(c)
            d = math.hypot(max(abs(o.x - x) - e.x, 0.0), max(abs(o.y - y) - e.y, 0.0))
            if d < r and max(e.x, e.y) < 6000:
                rows.append((round(d), a.get_actor_label(), c.get_name(), str(c.get_collision_profile_name()), "middle (%.0f, %.0f, %.0f)" % (o.x, o.y, o.z), "half size (%.0f, %.0f, %.0f)" % (e.x, e.y, e.z), "nav" if c.get_editor_property("can_ever_affect_navigation") else ""))
    say("NEAR (%.0f, %.0f): %d parts within %.0f m" % (x, y, len(rows), r / 100))
    for row in sorted(rows)[:70]:
        say("NEAR   %s" % (row,))
    for yy in range(int(y) - 1500, int(y) + 1501, 150):
        line = ""
        for xx in range(int(x) - 2100, int(x) + 2101, 150):
            q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(xx, yy, pc.ground_z(xx, yy) + 20), navs["LightTank"], filt["LightTank"], unreal.Vector(60, 60, 200))
            line += "." if q is None or (q.x, q.y, q.z) == (0.0, 0.0, 0.0) else "#"
        say("NAVMAP y %6d %s" % (yy, line))
    say("NAVMAP x from %.0f, 150 cm a sign, # = light tank can stand; ground heights along x at y %.0f: %s" % (x - 2100, y, [round(pc.ground_z(x - 2100 + 300 * i, y)) for i in range(15)]))
    for a, b in (((14577, -2457), (13500, -4900)), ((14577, -2457), (10714, -10236)), ((x, y), (10714, -10236))):
        w = HEIGHT.way(a, b, navs["LightTank"], filt["LightTank"])
        say("NEARWAY light %s to %s: %s" % (a, b, [(round(p[0]), round(p[1])) for p in w or []]))


def strip(name):
    """ESC_STRIP=North: infantry navmesh on the slope beside a stair, as a map, and the ways a soldier gets from places beside the foot to the top."""
    navs, filt = nc.navs_and_filters()
    x0, (low, top) = E.STAIRS[name], stair_ends(name)
    for yy in range(int(E.top_y(x0)) - 600, int(E.foot_y(x0)) + 601, 100):
        line = ""
        for xx in range(int(x0) - 1500, int(x0) + 1501, 75):
            g = pc.ground_z(xx, yy)
            best = None
            for z in range(-100, 1700, 100):
                q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(xx, yy, z), navs["Character"], filt["Character"], unreal.Vector(30, 30, 55))
                if q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0):
                    best = q.z
            line += "." if best is None else "#" if abs(best - g) < 60 else "^"
        say("STRIP y %6d ground %5.0f %s" % (yy, pc.ground_z(x0 + 300, yy), line))
    say("STRIP x from %.0f, 75 cm a sign; # navmesh on the ground, ^ navmesh above it (steps)" % (x0 - 1500))
    for dx in range(-1200, 1201, 200):
        a = (x0 + dx, E.foot_y(x0) + 600)
        w = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), nc._point(a), nc._point(top), navs["Character"], filt["Character"])
        say("STRIPWAY from %s partial %s: %s" % ((round(a[0]), round(a[1])), w.is_partial() if w else None, [(round(q.x), round(q.y), round(q.z)) for q in w.path_points] if w else None))


def heights():
    """Landscape against the line the models follow."""
    worst, over = (0, None), 0
    for x in range(-30800, 30801, 400):
        for y in range(int(E.top_y(x)) - 300, int(E.foot_y(x)) + 301, 150):
            k, d, _ = E.ramp_near((x, y))
            if d < E.ramps()[k]["width"] / 2 + 400:
                continue
            e = pc.ground_z(x, y) - E.ground(x, y)
            over += abs(e) > 60
            if abs(e) > abs(worst[0]):
                worst = (e, (x, y))
    say("landscape against the model line: worst %.0f cm at %s, %d points over 60 cm" % (worst[0], worst[1], over), abs(worst[0]) < 150)


# ---- play ----------------------------------------------------------------------------------------------------------------
def trips():
    out, delay = {}, {}
    for n in E.STAIRS:
        low, top = stair_ends(n)
        out["squad strip " + n] = ("squad", 1, low, [("up", top), ("down", low), ("up again", top)] + [("down", low), ("up", top)] * int(os.environ.get("ESC_MORE", "0")))
    for rid in E.ramps():                                     # the heavy tank first; nobody parks in a ramp mouth: the last leg ends well away from it
        low, top = ramp_ends(rid)
        a = math.atan2(low[1] - top[1], low[0] - top[0])
        for i, kind in enumerate(("heavy", "medium", "light")):
            at = (low[0] + math.cos(a) * 900 * i, low[1] + math.sin(a) * 900 * i)
            name = "%s %s" % (kind, rid)
            out[name] = (kind, 1, at, ([("up", top), ("down", low)] if kind == "heavy" else []) + [("up and away", top)])  # away_goals() moves this one
            delay[name] = 12.0 + (0, 190, 260)[i]
    for n in ("Mid", "North"):
        low, top = stair_ends(n)
        out["light detour " + n] = ("light", 1, (low[0], low[1] + 1500), [("to the head of the stair", top)])
        delay["light detour " + n] = 330.0
    if os.environ.get("ESC_NAV"):                             # trial: the medium tank alone on Ksiazeca before the Tiger, and the Tiger on the river road convoy
        delay["medium ksiazeca"], delay["heavy ksiazeca"] = 12.0, 70.0
        out["heavy convoy_b"] = ("heavy", 1, (26000, -7950), [("river road to the west gate", (11500, -14500))])
        delay["heavy convoy_b"] = 12.0
    if os.environ.get("ESC_FRESHSQUADS"):                     # four squads, each climbs stair North once, one after the other
        out, delay = {}, {}
        for i, at in enumerate(((8250, -6100), (10050, -6000), (6400, -6000), (8250, -4200))):
            out["squad fresh %d" % (i + 1)] = ("squad", 1, at, [("up", (stair_ends("North")[1][0] + 250 * (i - 1.5), stair_ends("North")[1][1]))])
            delay["squad fresh %d" % (i + 1)] = 14.0 + 22 * i
    if HEIGHT.MODE:
        out, delay = HEIGHT.trips(ramp_ends)
    only = tuple(filter(None, os.environ.get("ESC_DRIVES", "").split(",")))
    if only and not HEIGHT.MODE:                              # few units: nobody has to wait for another
        delay = {k: v if "fresh" in k else 12.0 for k, v in delay.items()}
    return {k: v for k, v in out.items() if not only or k.startswith(only)}, delay


def away_goals():
    """Free places 20 to 45 m behind the head of each ramp, one per tank, at least 9 m apart; asked from the navmesh of the heavy tank."""
    navs, filt = nc.navs_and_filters()
    for rid in E.ramps():
        _, top = ramp_ends(rid)
        found = []                                            # in the order of arrival: nobody may park on the way of the next one
        for kind in ("heavy", "medium", "light"):
            for dist, k in ((d, k) for d in (4500, 3400, 2700, 2000) for k in range(24)):
                a = math.radians(15 * k)
                g = (top[0] + dist * math.cos(a), top[1] + dist * math.sin(a))
                if E.natural(*g) < 1199 or any(math.hypot(g[0] - q[0], g[1] - q[1]) < 900 for q in found):
                    continue
                w = HEIGHT.way(top, g, navs["HeavyTank"], filt["HeavyTank"])
                if not w or HEIGHT.length(w) > dist * 1.8 or HEIGHT.dist(w[-1], g) > 100 or any(HEIGHT.off_line(q, w) < 900 for q in found):
                    continue
                found.append(g)
                if "%s %s" % (kind, rid) in P.DRIVES:
                    legs = P.DRIVES["%s %s" % (kind, rid)][3]
                    legs[-1] = (legs[-1][0], g)
                break
        say("places behind %s: %s" % (rid, [(round(g[0]), round(g[1])) for g in found]), len(found) == 3)


TRACK = {}
SEEN, NEAR, FEET = set(), {}, {}
PROOF = bool(os.environ.get("ESC_NAV")) or os.environ.get("ESC_PROOF") in ("pair", "values", "slip")      # log the height test each second
PATHS = {}


def why(now, label, m, c):
    """One line per second: what the engine's test "path point reached" sees (2D distance; height: |point - feet| <= 1.05 half heights; plane passed)."""
    w, i = unreal.AIHelperLibrary.get_current_path_points(c), unreal.AIHelperLibrary.get_current_path_index(c)
    q, v, root = m.get_actor_location(), m.get_velocity().length(), m.get_editor_property("root_component")
    o, ext, _ = unreal.SystemLibrary.get_component_bounds(root)
    feet = q.z - ext.z
    note = "no path"
    # get_current_path_index gives the start of the present segment; the tank drives to the next point
    if w and 0 <= i < len(w):
        t = w[min(i + 1, len(w) - 1)]
        dz, limit = abs(t.z - feet), 1.05 * ext.z
        g = P.S["world"]
        hit = unreal.SystemLibrary.line_trace_single(g, unreal.Vector(t.x, t.y, t.z + 150), unreal.Vector(t.x, t.y, t.z - 300), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [m] + list(m.get_attached_actors()), unreal.DrawDebugTrace.NONE, True)
        ground = hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else float("nan")
        d = w[min(i + 1, len(w) - 1)] - w[i]
        n = max(1.0, d.length())
        plane = ((t.x - q.x) * d.x + (t.y - q.y) * d.y + (t.z - feet) * d.z) / n
        ray = "last point"
        if i + 2 < len(w) and math.hypot(t.x - q.x, t.y - q.y) <= 400:
            k = NEAR.setdefault(label, [0, 0, -999.0])
            k[0], k[1], k[2] = k[0] + 1, k[1] + (dz > limit), max(k[2], dz - limit)
        if i + 2 < len(w):
            r = unreal.NavigationSystemV1.navigation_raycast(g, q, w[i + 2], None, c)
            ray = "next leg %s" % ("BLOCKED" if (r is not None and r is not False) else "free")
        note = "index %d of %d, point (%.0f, %.0f, %.0f) dist2d %.0f, ZDIFF %.1f limit %.1f %s, plane %.0f, ground under point %.0f, %s" % (
            i, len(w), t.x, t.y, t.z, math.hypot(t.x - q.x, t.y - q.y), dz, limit, "TOO HIGH" if dz > limit else "ok", plane, ground, ray)
    say("WHY %d %s | at %.0f %.0f z %.0f feet %.0f half %.1f yaw %.0f v %.0f | %s" % (now, label, q.x, q.y, q.z, feet, ext.z, m.get_actor_rotation().yaw, v, note))


def feet_on_paving(m, q):
    """How far a soldier's feet are above (+) or inside (-) the paving of a ramp, walking and standing."""
    k, d, s = E.ramp_near((q.x, q.y))
    if d > E.ramps()[k]["width"] / 2 - 120 or not 100 < s < E.ramps()[k]["length"] - 100:
        return
    half = unreal.SystemLibrary.get_component_bounds(m.get_editor_property("root_component"))[1].z
    hit = unreal.SystemLibrary.line_trace_single(P.S["world"], unreal.Vector(q.x, q.y, q.z + 60), unreal.Vector(q.x, q.y, q.z - 300), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [m], unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    if t and t[0]:
        FEET.setdefault((k, "walking" if m.get_velocity().length() > 20 else "standing"), []).append((round(q.z - half - t[4].z, 1), t[9].get_owner().get_actor_label() if t[9] else "?"))


def trace(now):
    """Where every soldier and tank is, once in 2 s: test/tracks.json."""
    if int(now) == PATHS.get("beat"):
        return
    PATHS["beat"] = int(now)
    for label, unit in P.S["units"].items():
        if HEIGHT.PAIRED and not HEIGHT.active(label):
            continue
        for i, m in enumerate(P.S["men"].get(unit.get_name(), []) if label.startswith("squad") else [unit]):
            if m and unreal.SystemLibrary.is_valid(m):
                q = m.get_actor_location()
                if HEIGHT.MODE:
                    HEIGHT.second(now, label, m, m.get_controller(), say)
                if PROOF and label.startswith(("heavy", "medium")):
                    c = m.get_controller()
                    try:
                        if label not in SEEN:
                            SEEN.add(label)
                            f = c.get_component_by_class(unreal.TrackPathFollowingComponent)
                            vals = {}
                            for n in ("dead_zone_distance", "dead_zone_angle", "dead_zone_exit_angle_offset", "dead_zone_exit_distance_multiplier", "vehicle_path_point_acceptance_radius", "vehicle_goal_acceptance_radius"):
                                try:
                                    vals[n] = f.get_editor_property(n)
                                except Exception as e:
                                    vals[n] = "not readable"
                            say("PATH VALUES %s %s, actor bounds half height %.0f" % (label, vals, m.get_actor_bounds(True)[1].z))
                        why(now, label, m, c)
                    except Exception as e:
                        say("PATH? %s" % e)
                if PROOF and label.startswith("squad"):
                    feet_on_paving(m, q)
                PATHS.setdefault("%s|%d" % (label, i), []).append((round(now), round(q.x), round(q.y), round(q.z), round(m.get_actor_rotation().yaw), round(m.get_velocity().length())))


def look_round(label, unit, i):
    """Everything within 8 m of a unit that stands with an open order, of all object types, and the surface in a cross round it."""
    q = unit.get_actor_location()
    w = P.S["world"]
    types = [getattr(unreal.ObjectTypeQuery, "OBJECT_TYPE_QUERY%d" % k) for k in range(1, 25) if hasattr(unreal.ObjectTypeQuery, "OBJECT_TYPE_QUERY%d" % k)]
    comps = unreal.SystemLibrary.sphere_overlap_components(w, q, 450.0, types, None, [unit]) or []
    print("LOOK %s|%d at %.0f, %.0f, %.0f" % (label, i, q.x, q.y, q.z))
    print("   touching 4.5 m:", sorted({"%s.%s[%s]" % (c.get_owner().get_actor_label(), c.get_name(), str(c.get_collision_object_type()).split(".")[-1].split(":")[0]) for c in comps})[:16])
    near = [(round(math.hypot(a.get_actor_location().x - q.x, a.get_actor_location().y - q.y)), a.get_actor_label(), a.get_class().get_name(), round(a.get_actor_location().z)) for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor)
            if a != unit and math.hypot(a.get_actor_location().x - q.x, a.get_actor_location().y - q.y) < 800]
    print("   actors in 8 m:", sorted(near)[:14])
    row = []
    for dx in range(-400, 401, 200):
        line = []
        for dy in range(-400, 401, 200):
            hit = unreal.SystemLibrary.line_trace_single_for_objects(w, unreal.Vector(q.x + dx, q.y + dy, q.z + 500), unreal.Vector(q.x + dx, q.y + dy, q.z - 500), types, False, [unit], unreal.DrawDebugTrace.NONE, True)
            line.append(round(hit.to_tuple()[4].z - E.ground(q.x + dx, q.y + dy)) if hit else None)
        row.append(line)
    print("   surface above the wanted ground, cm (rows south to north):", row)


STILL = {}


def stalled(now):
    """Once per order: a unit that has moved less than 40 cm in 6 s and is not at its goal."""
    for label, unit in P.S["units"].items():
        run = P.S["runs"].get(label)
        if label not in P.DRIVES or not run or not 0 <= run["i"] < len(P.DRIVES[label][3]):
            continue
        goal = P.DRIVES[label][3][run["i"]][1]
        for i, m in enumerate(P.S["men"].get(unit.get_name(), []) if label.startswith("squad") else [unit]):
            if not m or not unreal.SystemLibrary.is_valid(m):
                continue
            q = m.get_actor_location()
            k = (label, i)
            o = STILL.get(k)
            if o is None or o[3] != run["i"] or math.hypot(q.x - o[0], q.y - o[1]) > 40:
                STILL[k] = [q.x, q.y, now, run["i"], False]
            elif not o[4] and now - o[2] > 6 and math.hypot(q.x - goal[0], q.y - goal[1]) > 1400:
                o[4] = True
                look_round(label, m, i)


def _drive(now, real=P._drive):
    if HEIGHT.MODE:
        HEIGHT.one_by_one()
        HEIGHT.late(now, say)
        if int(now) % 30 == 0 and STATE.get("wrote") != int(now):      # a run that is ended from outside leaves what it has measured
            STATE["wrote"] = int(now)
            HEIGHT.dump(now)
            write()
    trace(now)
    stalled(now)
    for label, unit in P.S["units"].items():
        if label.startswith("squad") or label not in P.DRIVES or not unit or not unreal.SystemLibrary.is_valid(unit):
            continue
        p = unit.get_actor_location()
        h = E.natural(p.x, p.y)
        k, d, _ = E.ramp_near((p.x, p.y))
        if 150 < h < 1050 and d > E.ramps()[k]["width"] / 2 + 100:
            TRACK.setdefault(label, []).append((round(p.x), round(p.y), round(p.z)))
    done = real(now)
    if os.path.exists(OUT + "stop_test"):                    # the command server is deaf while a test runs: this file ends it in the normal way
        os.remove(OUT + "stop_test")
        say("stopped by request", False)
        return True
    if done or now - P.S["mark"] > float(os.environ["PARIS_TOTAL"]) - 2:
        if HEIGHT.MODE:                                      # the last tank rolls out before its place is read
            return now - STATE.setdefault("done", now) > 10
        buildings(P.S["world"])
        return True
    return False


def buildings(world):
    """In the played world: holes, then the palm house."""
    found = {a.get_actor_label(): a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_actor_label().startswith("WAR_ESC_")}
    V = unreal.Vector
    for label in ("WAR_ESC_Church", "WAR_ESC_Station"):
        a = found.get(label)
        if a is None:
            say(label + " is not on the map", False)
            continue
        for h in a.get_components_by_class(unreal.WallHoleDamageComponent):
            n = str(h.get_editor_property("WallMeshComponentName"))
            mesh = [m for m in a.get_components_by_class(unreal.StaticMeshComponent) if m.get_name() == n][0]
            o, e, _ = unreal.SystemLibrary.get_component_bounds(mesh)
            before, removed = h.get_hole_count(), 0.0
            for ang in range(0, 360, 45):
                for zz in (350, 600, 180, 1000):
                    if removed > 0:
                        break
                    d = V(math.cos(math.radians(ang)), math.sin(math.radians(ang)), -0.05)
                    start = V(o.x, o.y, max(a.get_actor_location().z + zz, o.z - e.z + 60)) - d * 5000
                    hit = mesh.line_trace_component(start, start + d * 10000, False, False, False)
                    if hit:
                        removed = h.debug_fire_test_hit(hit[0], d, 88.0)
            for ang in range(0, 360, 30):
                for up in (1.0, 2.0):
                    if removed > 0:
                        break
                    d = V(math.cos(math.radians(ang)), math.sin(math.radians(ang)), -up)
                    d = d * (1.0 / math.sqrt(d.x ** 2 + d.y ** 2 + d.z ** 2))
                    start = V(o.x, o.y, o.z) - d * 5000
                    hit = mesh.line_trace_component(start, start + d * 10000, False, False, False)
                    if hit:
                        removed = h.debug_fire_test_hit(hit[0], d, 88.0)
            say("shell on %s %s: holes %d -> %d, %.2f m2 of wall gone" % (label[8:], n, before, h.get_hole_count(), removed), h.get_hole_count() > before)
    palm = unreal.GameplayStatics.get_all_actors_with_tag(world, "WAR_PalmHouse")
    say("actors with the tag WAR_PalmHouse: %d" % len(palm), len(palm) == 1)
    for a in palm:
        lit = lambda: sum(c.is_visible() for c in a.get_components_by_tag(unreal.SceneComponent, "WarsawLit"))
        n = len(a.get_components_by_tag(unreal.SceneComponent, "WarsawLit"))
        seen = [("start", a.get_warsaw_state(), lit())]
        for state in (1, 1, 0, 1):
            a.set_warsaw_state(state, True)
            seen.append(("set %d" % state, a.get_warsaw_state(), lit()))
        say("palm house (step, state, visible lamps of %d): %s" % (n, seen), n == 6 and [s[2] for s in seen] == [0, 6, 6, 0, 6] and [s[1] for s in seen] == [0, 1, 1, 0, 1])


def levels():
    """Squads end with the order "up again": every soldier must stand on the upper level then. The next order may come before the last one is there."""
    for label, run in P.S["runs"].items():
        if label.startswith("squad"):
            last = [v[-1][3] for k, v in PATHS.items() if isinstance(k, str) and k.startswith(label + "|")]
            say("%-28s height of the soldiers at the end %s" % (label, last), len(last) > 0 and min(last) > 1200)


def finish():
    HEIGHT.finish(say) if HEIGHT.MODE else levels()
    for label, (n, bad, worst) in sorted(NEAR.items()):
        say("HEIGHT TEST %-18s seconds within 4 m of a corner %d, failed %d, worst %.1f cm over the limit" % (label, n, bad, worst), bad <= n * 0.05)
    for (rid, how), v in sorted(FEET.items()):
        z = sorted(x for x, _ in v)
        say("FEET %-9s %-9s %d samples, feet above the paving %.1f to %.1f cm, median %.1f, on %s" % (rid, how, len(z), z[0], z[-1], z[len(z) // 2], sorted({o for _, o in v})), z[0] > -5 and z[-1] < 15)
    save_again()
    PATHS.pop("beat", None)
    with open(OUT + "test/tracks.json", "w") as h:
        json.dump(PATHS, h)
    for label, run in P.S["runs"].items():
        text = "; ".join(run["out"]) or "NOTHING"
        say("%-28s %s" % (label, text), "FAILED" not in text and "NOTHING" not in text and "LOST" not in text and len(run["out"]) == len(P.DRIVES[label][3]))
    say("vehicles seen on the slope outside a ramp: %s" % ({k: (len(v), v[0]) for k, v in TRACK.items()} or "none"), not TRACK)
    write()
    print(open(OUT + "test/result.txt").read())


# ---- run -----------------------------------------------------------------------------------------------------------------
STATE = {"step": "nav", "n": 0, "play": None}


HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment/"
FILES = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/Escarpment/"
KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawEscarpment/FBX/"
UNSAVED = []


def newer(a, b):
    return os.path.getmtime(a) > os.path.getmtime(b)


def fresh_assets():
    """Own assets whose source is newer (nav line, meshes by the names in ESC_FRESH) are rebuilt before the map opens; saves a wait for a second editor.
    Another editor that has the map loaded holds the files: then the test runs with the asset in memory and finish() tries to save it again."""
    import ue_build
    names = [n for n in os.environ.get("ESC_FRESH", "").split(",") if n and newer(KIT + n + ".fbx", FILES + "Meshes/" + n + ".uasset")]
    jobs = [(HOME + "Meshes/" + n, ue_build.meshes, [n]) for n in names]
    if os.environ.get("ESC_NAV"):                            # a trial of other boxes: in memory only, never saved
        ue_build.lb.finish = lambda bp, name: unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        ue_build.nav_line()
        say("TRIAL boxes from %s, not saved" % os.environ["ESC_NAV"])
    elif newer(OUT + "nav_line.json", FILES + "BP_WAR_Esc_NavLine.uasset"):
        jobs.append((HOME + "BP_WAR_Esc_NavLine", ue_build.nav_line, []))
    for path, job, only in jobs:
        ue_build.ONLY[:] = only
        note = "saved"
        try:
            job()
        except AssertionError as e:
            note = "NOT SAVED yet (%s)" % e
            UNSAVED.append(path)
        say("rebuilt %s, %s" % (path.split("/")[-1], note))
    ue_build.ONLY[:] = []


def save_again():
    for path in list(UNSAVED):
        if unreal.EditorAssetLibrary.save_loaded_asset(unreal.load_asset(path), False):
            UNSAVED.remove(path)
        say("%s saved at the end of the test: %s" % (path.split("/")[-1], path not in UNSAVED), path not in UNSAVED)


def begin():
    pc.without_graphics()
    pc.load_layout()
    fresh_assets()
    if os.environ.get("ESC_MAP"):                            # a private copy; nothing of it is ever saved
        pc.MAP_PATH = os.environ["ESC_MAP"]
        pc.UMAP = OUT + "never_saved.umap"
    if HEIGHT.MODE == "slip":
        assert pc.MAP_PATH.startswith("/Game/_EscTest/") and os.environ.get("WARSAW_NOSAVE"), "TEST STOPPED: this run belongs on the private copy, not on " + pc.MAP_PATH
    pc.open_map()
    say("map %s, placement in: %s" % (pc.MAP_PATH, imp.run("escarpment")))
    if not os.environ.get("ESC_MISSION"):                    # no enemies, trucks and films in a driving comparison. Only in this editor's memory: the map is never saved
        assert os.environ.get("WARSAW_NOSAVE"), "TEST STOPPED: this run changes the map in memory and must not be able to save it"
        gone = [a for a in pc.all_actors() if a.get_actor_label().startswith("WAR_MISSION_")]
        say("mission left out in memory: %s" % [(a.get_actor_label(), a.destroy_actor())[0] for a in gone])
    heights()
    P.DRIVES, delay = trips()
    P.DELAY.clear()
    P.DELAY.update(delay)
    P._drive = _drive
    STATE["play"] = P.start("drive", "test")                 # spawns now (before the first tick) and rebuilds the navigation


def tick():
    if STATE["step"] == "nav":
        STATE["n"] += 1
        if STATE["n"] > 90 and not unreal.NavigationSystemV1.is_navigation_being_built(pc.world()):
            if os.environ.get("ESC_STRIP"):
                strip(os.environ["ESC_STRIP"])
                write()
            elif os.environ.get("ESC_NEAR"):
                near(*(float(v) for v in os.environ["ESC_NEAR"].split(",")))
            else:
                nav() if not HEIGHT.MODE else None
            HEIGHT.places(ramp_ends, say) if HEIGHT.MODE else away_goals()
            STATE["step"] = "play"
        return False
    if STATE["play"]():
        finish()
        return True
    return False


begin()
_defer = tick
