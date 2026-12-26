"""Proof for UWarsawPathHeightSubsystem, part of esc_test.py: ESC_PROOF=before (switch 0, the engine's rule) or after (25 cm).

Tiger, Panzer IV and T-34, one after the other and each alone, three times there and back at six places: the three ramps, the two worst other
corners of terrain's table and the barge bridge. Every second: does the engine count the path point as reached, does the tank turn on the spot,
how far above and below itself would it accept a point. Then every tank drives home to its own place, where its stop is measured.
Result: Saved/Warsaw/escarpment/test/height_<before|after>.json
"""
import json
import math
import os
import re

import unreal

import esc_line as E
import paris_play as P
import warsaw_common as pc
import warsaw_nav_check as nc

MODE = os.environ.get("ESC_PROOF", "")
SWITCH, VALUE = "rts.Warsaw.PathPointHeightToleranceCm", {"before": 0.0, "after": 25.0}.get(MODE, float(os.environ.get("ESC_VALUE", "25")))
KINDS = ("heavy", "pz4", "medium")
CORNERS = {"slipway": (-15656, 7885), "junction": (-9937, 34124), "barge": (8398, 3382)}
RAMPS = list(E.ramps())
# pair: one Tiger at the slipway (two round trips a round, one in the last four) and one on Mostowa (one), 12 rounds. The switch is one for the whole world, so it only
# changes when both have ended their round: off, on, on, off, so that nothing that builds up during the run favours one setting.
ROUNDS, PATTERN, TRIPS = 12, (0.0, VALUE, VALUE, 0.0), {"slipway": 2, "mostowa": 1}
ROADS = MODE in ("roads", "convoy")
PAIRED = MODE in ("pair", "values", "slip", "real") or ROADS
FIXED = ("values", "slip", "real", "roads", "convoy")                                  # modes with fixed end points at the slipway
if MODE == "pair":
    KINDS, RAMPS, CORNERS = ("heavy",), ["mostowa"], {"slipway": CORNERS["slipway"]}
if MODE == "slip":                                                  # does the switch cause the failure at the slipway? On a private copy of the map of 04:45. Mostowa with its new box: Tiger, then Panzer IV
    KINDS, RAMPS, CORNERS, ROUNDS, TRIPS, PATTERN = ("heavy", "pz4"), ["mostowa"], {"slipway": CORNERS["slipway"]}, 12, {"mostowa": 1, "slipway": 1}, (0.0, VALUE, VALUE, 0.0)
if MODE == "real":                                                  # the map as it is now, only the value in use: six orders a place
    KINDS, RAMPS, CORNERS, ROUNDS, TRIPS, PATTERN = ("heavy",), ["mostowa", "ksiazeca"], {"slipway": CORNERS["slipway"]}, 3, {"mostowa": 1, "ksiazeca": 1, "slipway": 1}, (VALUE,)
if MODE == "values":                                                # which value: every value three times, never in the same order
    KINDS, RAMPS, CORNERS, ROUNDS, TRIPS = ("heavy",), ["mostowa", "ksiazeca"], {"slipway": CORNERS["slipway"]}, 12, {"mostowa": 1, "ksiazeca": 1, "slipway": 2}
    PATTERN = (15.0, 25.0, 8.0, 0.0, 0.0, 8.0, 25.0, 15.0, 25.0, 0.0, 15.0, 8.0, 8.0, 15.0, 0.0, 25.0)
# roads: the ways that players use on the map as it is: ramps, crossings, slipways. Tiger in rounds 1 to 6, Panzer IV in 7 to 12, there and back in each: 12 orders a way and value.
# convoy: both convoy roads of the mission, point by point as its layout has them. Tiger, 40 s behind it the Panzer IV; one direction a round.
CROSSINGS = {"midslip": ((-5500, 6800), (-5500, 200)), "fordwide": ((-3500, 16000), (-3500, 9500)), "fordraft": ((-14000, 17500), (-14000, 10800)),
             "bargebridge": ((8500, 5800), (8500, -2500)), "slipway": ((-16500, 9300), (-16500, 1600))}
CONVOYS = {"south": [(-30200, -7000), (-20000, -9000), (-8000, -11400), (1500, -12400), (3500, -20200), (12500, -25800), (21500, -26000), (25800, -25200), (25400, -18850)],
           "river": [(26000, -7950), (20000, -5900), (14000, -4000), (12900, -7600), (10700, -10700), (11500, -14500), (11600, -17000)]}
WAYS, STAGGER = {}, {}
if MODE == "roads":
    KINDS, RAMPS, CORNERS, ROUNDS, TRIPS = ("heavy", "pz4"), list(E.ramps()), {k: v[0] for k, v in CROSSINGS.items()}, 12, {}
    PATTERN = (0.0, VALUE, VALUE, 0.0, VALUE, 0.0)
if MODE == "convoy" and os.environ.get("ESC_WAY"):
    CONVOYS = {os.environ["ESC_WAY"]: CONVOYS[os.environ["ESC_WAY"]]}
if MODE == "convoy":
    KINDS, RAMPS, CORNERS, ROUNDS, TRIPS, PATTERN = ("heavy", "pz4"), [], {k: v[0] for k, v in CONVOYS.items()}, 4, {}, (0.0, VALUE, VALUE, 0.0)
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/escarpment/test/"
LOOPS = {("after", "pz4 mostowa"): 10}                              # it stuck there in the run before
HULLS = {}
STAT, LAST, LATE, ENDS, REACHED, HOMES, CLEAR, REACH = {}, {}, {}, {}, {}, {}, {}, unreal.WarsawPathHeightSubsystem if MODE else None


def way(a, b, nav, filt):
    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), nc._point(a), nc._point(b), nav, filt)
    if r is None or not r.is_valid() or r.is_partial() or len(r.path_points) < 2:
        return None
    return [(p.x, p.y) for p in r.path_points]


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def corner_ends(c, nav, filt):
    """Two places 28 m from the corner whose shortest way turns right there."""
    ring = [(c[0] + 2800 * math.cos(math.radians(15 * k)), c[1] + 2800 * math.sin(math.radians(15 * k))) for k in range(24)]
    best = None
    for i, a in enumerate(ring):
        for b in ring[i + 1:]:
            w = way(a, b, nav, filt)
            if not w or len(w) < 3 or dist(w[-1], b) > 300 or dist(w[0], a) > 300 or sum(dist(p, q) for p, q in zip(w, w[1:])) > 9000:
                continue
            off = min(dist(p, c) for p in w[1:-1])
            if best is None or off < best[0]:
                best = (off, a, b)
    return best


def homes(a, line, nav, filt, count=3, clear=1700):
    """Places for waiting tanks, 25 to 60 m from the start and well off the way."""
    found = []
    for d in (2500, 3200, 4000, 5000, 6000):
        for k in range(24):
            p = (a[0] + d * math.cos(math.radians(15 * k)), a[1] + d * math.sin(math.radians(15 * k)))
            if len(found) == count or any(dist(p, q) < 1100 for q in found) or any(dist(p, q) < clear for q in line):
                continue
            w = way(p, a, nav, filt)
            if w and dist(w[0], p) < 60 and dist(w[-1], a) < 300 and sum(dist(x, y) for x, y in zip(w, w[1:])) < 1.8 * d:
                found.append(p)
    return found


def trips(ramp_ends):
    out = {}
    for place in RAMPS + list(CORNERS):
        at = ramp_ends(place)[0] if place in E.ramps() else CORNERS[place]
        for i, kind in enumerate(KINDS):
            out["%s %s" % (kind, place)] = (kind, 1, (at[0], at[1] + 900 * i), [("there", at)])      # places() puts them right once the navmesh stands
    return out, {k: 1e9 for k in out}


def levels(say, nav, filt):
    """Places where tanks can drive on two levels above each other: only there could a point below be mistaken for the right one."""
    found, n = [], 0
    for x in range(-31000, 31001, 500):
        for y in range(-37000, 38001, 500):
            zs = []
            for z in range(-500, 1701, 220):
                q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, z), nav, filt, unreal.Vector(60, 60, 110))
                if q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0) and all(abs(q.z - o) > 150 for o in zs):
                    zs.append(round(q.z))
            n += bool(zs)
            if len(zs) > 1:
                found.append((x, y, zs))
    STAT["levels"] = found
    say("LEVELS drivable grid points %d, with two levels more than 1.5 m apart: %d %s" % (n, len(found), found[:12]))


# the corners in question: half-turn above Mostowa, first failed climb of Ksiazeca, failed order at the slipway
WALL_END = (9591, -10896)                                    # face of the left parapet of Mostowa at its upper end
PASS = {"mostowa": [(9956, -11153)] if MODE == "values" else [], "ksiazeca": [] if MODE == "real" else [(-22021, -3496)], "slipway": [] if MODE == "real" else [(-15656, 7885)]}


def off_line(c, line):
    """cm from c to a line of points."""
    out = 1e9
    for p, q in zip(line, line[1:]):
        l2 = (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2
        t = 0.0 if l2 == 0 else min(1.0, max(0.0, ((c[0] - p[0]) * (q[0] - p[0]) + (c[1] - p[1]) * (q[1] - p[1])) / l2))
        out = min(out, math.hypot(p[0] + (q[0] - p[0]) * t - c[0], p[1] + (q[1] - p[1]) * t - c[1]))
    return out


def must_pass(place, a, b, w, say):
    """Stops the test when it would drive another way than the one in question; a warning line was overlooked once."""
    gaps = (dist(w[0], a), dist(w[-1], b)) if w else (1e9, 1e9)
    near = {c: round(off_line(c, w)) for c in PASS.get(place, [])} if w else {}
    say("%s: from %s to %s, route starts %.0f and ends %.0f cm from the wanted points, passes %s, way %s" % (
        place, [round(v) for v in a], [round(v) for v in b], *gaps, near, [(round(p[0]), round(p[1])) for p in w or []]), bool(w))
    if max(gaps) > 100 or max(near.values(), default=0) > 200:
        raise RuntimeError("TEST STOPPED: %s does not drive the route in question: ends %.0f, %.0f cm off, corners %s" % (place, *gaps, near))


def passing(now):
    """The distance at which the tank passed each corner, for every order."""
    for label in P.DRIVES:
        place, run = label.split()[1], P.S["runs"].get(label)
        if MODE not in FIXED or not active(label):
            continue
        q, leg = P.S["units"][label].get_actor_location(), P.DRIVES[label][3][run["i"]][0]
        track = REACHED.setdefault((label, leg), [])
        track.append((q.x, q.y))
        if place in ("mostowa", "river"):
            m = P.S["units"][label]
            root, turn = m.root_component, m.get_actor_rotation()
            low, high = hull(root)
            k = root.get_world_scale()
            a = math.radians(turn.yaw)
            dx, dy = WALL_END[0] - q.x, WALL_END[1] - q.y
            fx, fy = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)     # the wall end seen from the hull
            gap = math.hypot(max(low.x * k.x - fx, 0.0, fx - high.x * k.x), max(low.y * k.y - fy, 0.0, fy - high.y * k.y))
            c = CLEAR.setdefault((label, leg), [1e9, 0.0, (high.x - low.x) * k.x, (high.y - low.y) * k.y])
            c[0] = min(c[0], gap)
            if math.hypot(dx, dy) < 700:
                c[1] = max(c[1], abs(turn.roll))


def hull(root):
    """Lowest and highest corner of the hull in its own space. The gun reaches far in front, so the tail gives the front as well."""
    if root not in HULLS:
        mesh = root.get_skeletal_mesh_asset() if isinstance(root, unreal.SkeletalMeshComponent) else root.static_mesh
        b = mesh.get_bounds()
        low, high = b.origin - b.box_extent, b.origin + b.box_extent
        HULLS[root] = low, unreal.Vector(min(high.x, -low.x), high.y, high.z)
        unreal.log_warning("HULL %s from (%.0f, %.0f) to (%.0f, %.0f), whole mesh to x %.0f" % (mesh.get_name(), low.x, low.y, HULLS[root][1].x, high.y, high.x))
    return HULLS[root]


def length(w):
    return sum(dist(p, q) for p, q in zip(w, w[1:]))


def road_places(ramp_ends, say):
    """roads and convoy: snaps the points to the navmesh, drops a way that a kind cannot drive (said plainly), and finds waiting places off all ways."""
    navs, filt = nc.navs_and_filters()
    mesh = {"heavy": (navs["HeavyTank"], filt["HeavyTank"]), "pz4": (navs["MediumTank"], filt["MediumTank"])}
    actors = {a.get_actor_label(): a for a in pc.all_actors()}

    def snap(p, nav, f):
        z = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), nc._point(p), nav, f, unreal.Vector(400, 400, 400))
        return None if z is None or (z.x, z.y, z.z) == (0.0, 0.0, 0.0) else (z.x, z.y)
    for kind in KINDS:                                              # asked by terrain: where does a Tiger leave the straight line to the north crossing?
        w = way((9500, 30500), (8500, 2263), *mesh[kind])
        say("NORTHWAY %s: %.0f m, %s" % (kind, length(w or []) / 100, [(round(x), round(y)) for x, y in w or []]))
    lines = []
    for place in RAMPS + list(CORNERS):
        points = CONVOYS[place] if MODE == "convoy" else list(ramp_ends(place) if place in E.ramps() else CROSSINGS[place])
        for kind in KINDS:
            at = [snap(p, *mesh[kind]) for p in points]
            if MODE == "convoy" and kind == "pz4" and None not in at:                   # the second tank does not aim at the place where the first one stands
                for i, j in ((0, 1), (-1, -2)):
                    d = dist(at[i], at[j])
                    at[i] = snap((at[i][0] + (at[j][0] - at[i][0]) * 1300 / d, at[i][1] + (at[j][1] - at[i][1]) * 1300 / d), *mesh[kind])
            legs = [way(a, b, *mesh[kind]) if a and b else None for a, b in zip(at, at[1:])] + [way(b, a, *mesh[kind]) if a and b else None for a, b in zip(at, at[1:])]
            limit = 9.0 if place in E.ramps() else 1.7
            bad = [i for i, w in enumerate(legs) if not w or length(w) > limit * max(600.0, dist(w[0], w[-1])) or dist(w[-1], (at[1:] + at[:-1])[i]) > 100]
            say("WAY %s %s: %s, %d points, longest shift %.0f cm%s" % (kind, place, "%.0f m" % (sum(length(w) for w in legs[:len(at) - 1]) / 100) if not bad else "NOT DRIVABLE", len(at),
                max(dist(p, q) if q else 1e9 for p, q in zip(points, at)), "" if not bad else ", bad legs %s" % [(i, w and round(length(w)), w and (round(w[-1][0]), round(w[-1][1]))) for i, w in ((i, legs[i]) for i in bad)]), not bad)
            if bad:
                continue
            WAYS[(kind, place)] = at
            lines += [(p[0] + (q[0] - p[0]) * t / 12, p[1] + (q[1] - p[1]) * t / 12) for w in legs for p, q in zip(w, w[1:]) for t in range(13)]
    taken = []
    for place in RAMPS + list(CORNERS):
        for kind in KINDS:
            label = "%s %s" % (kind, place)
            spots = []
            for clear in (1700, 1100, 700) if (kind, place) in WAYS else ():
                spots = spots or homes(WAYS[(kind, place)][0], lines + taken, *mesh["heavy"], count=1, clear=clear)
            if not spots and MODE == "convoy" and (kind, place) in WAYS:    # they wait on the road itself; the Panzer IV stands 13 m further on, so it leads
                spots, LATE["lead"] = [WAYS[(kind, place)][0]], "pz4"
            if not spots:
                if (kind, place) in WAYS:
                    say("no waiting place for %s" % label, False)
                    WAYS.pop((kind, place))
                P.DRIVES.pop(label, None)
                actors["TEST_" + label].destroy_actor()
                continue
            taken += spots
            HOMES[label], (x, y), a = spots[0], spots[0], WAYS[(kind, place)][0]
            P.DRIVES[label][3][:] = [("start", a if kind == "heavy" else spots[0])]
            actors["TEST_" + label].set_actor_location_and_rotation(unreal.Vector(x, y, P._over(x, y) + 70.0), pc.rot(math.degrees(math.atan2(a[1] - y, a[0] - x))), False, True)
            P.S["made"]["TEST_" + label] = (x, y)
    say("%s: waiting places %s" % (MODE, {k: (round(x), round(y)) for k, (x, y) in HOMES.items()}), bool(HOMES))
    if not HOMES:
        raise RuntimeError("TEST STOPPED: no way to drive")


def road_round(now, k, want):
    """Orders of round k + 1 for every way."""
    for place in RAMPS + list(CORNERS):
        kinds = [x for x in KINDS if (x, place) in WAYS]
        if MODE == "roads" and len(kinds) == 2:
            kinds = [kinds[k >= ROUNDS // 2]]
        for kind in kinds:
            at, base = WAYS[(kind, place)], "%s %s" % (kind, place)
            label = "%s %02d %02dcm" % (base, k + 1, want)
            there, back = [("there %d" % (i + 1), p) for i, p in enumerate(at[1:])], [("back %d" % (i + 1), p) for i, p in enumerate(at[-2::-1])]
            legs = there + back if MODE == "roads" else (there, back)[k % 2]
            if MODE == "roads" and kind == "heavy" and k == ROUNDS // 2 - 1:                # room for the Panzer IV
                legs = legs + [("home", HOMES[base])]
            P.S["units"][label] = P.S["units"][base]
            P.DRIVES[label] = ("heavy", 1, at[0], legs)
            STAGGER[label] = now - P.S["mark"] + 40.0 if MODE == "convoy" and kind != LATE.get("lead", "heavy") else 0.0
            P.DELAY[label] = STAGGER[label]


def places(ramp_ends, say):
    if ROADS:
        road_places(ramp_ends, say)
        unreal.SystemLibrary.execute_console_command(pc.world(), "%s %g" % (SWITCH, VALUE))
        return
    navs, filt = nc.navs_and_filters()
    if MODE == "after":
        levels(say, navs["MediumTank"], filt["MediumTank"])
    heavy, medium = (navs["HeavyTank"], filt["HeavyTank"]), (navs["MediumTank"], filt["MediumTank"])
    actors = {a.get_actor_label(): a for a in pc.all_actors()}
    for place in RAMPS + list(CORNERS):
        if place in E.ramps():
            a, b = ramp_ends(place)
        else:
            best = corner_ends(CORNERS[place], *medium)
            if MODE in FIXED:                           # the very end points of the after run, where the Tiger failed
                best = (0.0, (-12856.0, 7885.0), (-17636.0, 5905.0))
            if best is None:
                say("no way round the corner %s" % place, False)
                a = b = None
            else:
                say("corner %s: the way passes %.0f cm from it, from %s to %s" % (place, best[0], [round(v) for v in best[1]], [round(v) for v in best[2]]), best[0] < 250)
                a, b = best[1:]
        w = way(a, b, *heavy) if a else None
        if MODE in FIXED:
            must_pass(place, a, b, w, say)
            must_pass(place, b, a, way(b, a, *heavy), say)
        line = [(p[0] + (q[0] - p[0]) * t / 8, p[1] + (q[1] - p[1]) * t / 8) for p, q in zip(w, w[1:]) for t in range(9)] if w else []
        spots = homes(a, line, *heavy, count=4 if place == 'mostowa' else 3) if w else []
        if len(spots) == 4 and MODE != "slip":
            LATE['at'] = spots.pop()
        say("%s: places to wait %s" % (place, [(round(x), round(y)) for x, y in spots]), len(spots) == 3)
        for i, kind in enumerate(KINDS):
            label = "%s %s" % (kind, place)
            if i >= len(spots) or (MODE == "slip" and place == "slipway" and kind != "heavy"):
                P.DRIVES.pop(label, None)
                actors["TEST_" + label].destroy_actor()
                continue
            legs = P.DRIVES[label][3]
            ENDS[place] = (a, b)
            HOMES[label] = spots[i]
            legs[:] = [("start", a if kind == "heavy" else spots[i])] if PAIRED else [("%s %d" % (n, k + 1), g) for k in range(LOOPS.get((MODE, label), 3)) for n, g in (("there", b), ("back", a))] + [("home", spots[i])]
            x, y = spots[i]
            actors["TEST_" + label].set_actor_location_and_rotation(unreal.Vector(x, y, P._over(x, y) + 70.0), pc.rot(math.degrees(math.atan2(a[1] - y, a[0] - x))), False, True)
            P.S["made"]["TEST_" + label] = (x, y)
    LATE["class"] = unreal.EditorAssetLibrary.load_blueprint_class(P.BP["heavy"])      # cannot be loaded while the game plays
    unreal.SystemLibrary.execute_console_command(pc.world(), "%s %g" % (SWITCH, VALUE))
    say("PROOF %s: %s is %g" % (MODE, SWITCH, unreal.SystemLibrary.get_console_variable_float_value(SWITCH)))


def value():
    return unreal.SystemLibrary.get_console_variable_float_value(SWITCH)


def rounds(now):
    """pair: opens the next round when both tanks have ended theirs. Every round is an order list of its own for the same tank."""
    over = all(P.S["runs"].get(k, {"i": -1})["i"] >= len(v[3]) for k, v in P.DRIVES.items())
    k = LATE.get("round", 0)
    if not over or k >= ROUNDS:
        return
    want = PATTERN[k % len(PATTERN)]
    unreal.SystemLibrary.execute_console_command(P.S["world"], "%s %g" % (SWITCH, want))
    LATE["round"] = k + 1
    if ROADS:
        road_round(now, k, want)
        ENDS.clear()
    for place, (a, b) in ENDS.items():
        half = ROUNDS // 2
        kind = "pz4" if MODE == "slip" and place == "mostowa" and k >= half else "heavy"
        label = "%s %s %02d %s" % (kind, place, k + 1, ("on" if want else "off") if MODE == "pair" else "%02dcm" % want)
        P.S["units"][label] = P.S["units"]["%s %s" % (kind, place)]
        P.DRIVES[label] = ("heavy", 1, a, [("%s %d" % (w, n + 1), g) for n in range(TRIPS[place] if k < 8 else 1) for w, g in (("there", b), ("back", a))])
        if MODE == "slip" and place == "mostowa" and k == half - 1:       # room for the next kind
            P.DRIVES[label][3].append(("home", HOMES["heavy mostowa"]))
        P.DELAY[label] = 0.0
    print("SWITCH %d s round %d: %g" % (now, k + 1, value()))


def active(label):
    run = P.S["runs"].get(label)
    return bool(run) and label in P.DRIVES and 0 <= run["i"] < len(P.DRIVES[label][3])


def one_by_one():
    if PAIRED:
        P.DELAY.update({k: STAGGER.get(k, 0.0) for k in P.DRIVES})
        return
    for place in RAMPS + list(CORNERS):
        free = True
        for kind in KINDS:
            label = "%s %s" % (kind, place)
            if label not in P.DRIVES:
                continue
            if free:
                P.DELAY[label] = 0.0
            run = P.S["runs"].get(label)
            free = free and run is not None and run["i"] >= len(P.DRIVES[label][3])


def margin(m):
    """How far above the tank a path point may lie, asked from the engine's own test (cm)."""
    q, c = m.get_actor_location(), m.get_controller()
    z = [dz for dz in range(0, 101) if REACH.get_is_path_point_in_reach(c, unreal.Vector(q.x, q.y, q.z + dz), 400.0)]
    return z[-1] if z else -1


def late(now, say):
    """A Tiger that comes into the played world a minute after the start: it must get the value too."""
    stops()
    if PAIRED:
        rounds(now)
        passing(now)
    age = now - P.S["mark"]
    if "at" in LATE and "tank" not in LATE and age > 60 and (not PAIRED or value() > 0):
        x, y = LATE["at"]
        LATE["tank"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(P.S["world"], LATE["class"], unreal.Vector(x, y, P._over(x, y) + 70.0), pc.rot(0))
        LATE["made"] = now
    if "made" in LATE and "margin" not in LATE and now - LATE["made"] > 6 and (not PAIRED or value() > 0):
        m = LATE["tank"]
        if m and m.get_controller() is None:                  # the test's spawn call does not possess; the game's spawners do
            m.spawn_default_controller()
            LATE["note"] = "controller given by the test"
        LATE["margin"] = margin(m) if m and m.get_controller() else None
        placed = {k: margin(u) for k, u in P.S["units"].items() if u and unreal.SystemLibrary.is_valid(u) and u.get_controller()}
        STAT["late"] = dict(margin=LATE["margin"], placed=placed, note=LATE.get("note", "possessed by itself"), exists=bool(m), controller=str(m.get_controller()) if m else "")
        ok = LATE["margin"] is not None and (LATE["margin"] >= value()) == (value() > 0)
        say("PROOF late Tiger, spawned %.0f s after the start: a path point may lie %s cm above it; placed tanks: %s; switch %g" % (
            LATE["made"] - P.S["mark"], LATE["margin"], placed, unreal.SystemLibrary.get_console_variable_float_value(SWITCH)), ok)
        if m:
            m.destroy_actor()                                 # it must not get in the way of the others


def second(now, label, m, c, note):
    """One second of a tank that has an order."""
    run = P.S["runs"].get(label)
    if not run or not 0 <= run["i"] < len(P.DRIVES[label][3]):
        return
    s = STAT.setdefault(label, dict(near=0, failed=0, spin=0, reach300=0, low=0.0, high=0.0, over=[], multiplier=0.0))
    s["multiplier"] = round(REACH.get_half_height_multiplier(m), 3)
    q, yaw, v = m.get_actor_location(), m.get_actor_rotation().yaw, m.get_velocity().length()
    w, i = unreal.AIHelperLibrary.get_current_path_points(c), unreal.AIHelperLibrary.get_current_path_index(c)
    turned = abs((yaw - LAST.get(label, yaw) + 180) % 360 - 180)
    LAST[label] = yaw
    if w and 0 <= i and i + 2 < len(w):                       # the next point is a corner, not the end of the way
        t = w[i + 1]
        if math.hypot(t.x - q.x, t.y - q.y) <= 400:
            ok = REACH.get_is_path_point_in_reach(c, t, 400.0)
            s["near"], s["failed"] = s["near"] + 1, s["failed"] + (not ok)
            s["over"].append(round(t.z - q.z, 1))
            s["spin"] += v < 40 and turned > 8
            if not ok:
                note("HEIGHT %d %s at %.0f %.0f z %.0f: point %.0f %.0f %.0f not in reach, v %.0f, turned %.0f" % (now, label, q.x, q.y, q.z, t.x, t.y, t.z, v, turned))
    z = [dz for dz in range(-420, 421, 10) if REACH.get_is_path_point_in_reach(c, unreal.Vector(q.x, q.y, q.z + dz), 400.0)]
    if z:
        s["low"], s["high"] = min(s["low"], z[0]), max(s["high"], z[-1])
        s["reach300"] += z[0] <= -300 or z[-1] >= 300


def dump(now=None):
    for label, run in P.S.get("runs", {}).items():
        if label in STAT:
            STAT[label]["legs"] = run["out"]
    STAT["_"] = dict(switch=VALUE, second=now, map=os.path.getmtime("D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau.umap"))
    with open(OUT + "height_%s.json" % MODE, "w") as h:
        json.dump(STAT, h, indent=1)


def stops():
    """Where every tank stands that has driven home; asked again each second, so the last answer is the resting place."""
    for label, (_, _, _, legs) in P.DRIVES.items():
        run, unit = P.S["runs"].get(label), P.S["units"].get(label)
        if run and run["i"] >= len(legs) and label in STAT and unreal.SystemLibrary.is_valid(unit):
            q = unit.get_actor_location()
            STAT[label]["stop_cm"], STAT[label]["stop_speed"] = round(dist((q.x, q.y), legs[-1][1])), round(unit.get_velocity().length())


def finish(say):                                                  # play has ended here: the units are gone
    dump()
    if PAIRED:
        for (label, leg), track in REACHED.items():
            if label.split()[2:]:                                    # not the drive to the start
                say("PASSED %s %s: %s" % (label, leg, ", ".join("%.0f cm from (%d, %d)" % (off_line(c, track), *c) for c in PASS.get(label.split()[1], []))))
        for (label, leg), c in CLEAR.items():
            if label.split()[2:]:
                say("PARAPET %s %s: hull (%.0f x %.0f) at least %.0f cm from the wall end, tilted %.0f degrees at most beside it" % (label, leg, c[2], c[3], c[0], c[1]), c[0] > 0)
        for place in RAMPS + list(CORNERS) if ROADS else []:
            for kind in KINDS + ("",):
                for how in ("00cm", "%02dcm" % VALUE):
                    runs = [l for l in P.DRIVES if l.split()[1] == place and l.startswith(kind) and l.split()[2:] and l.endswith(how)]
                    if not runs:
                        continue
                    legs = [(l, x) for l in runs for x in P.S["runs"].get(l, {"out": []})["out"] if not x.startswith("home")]
                    secs = [float(m.group(1)) for _, x in legs for m in [re.search(r"(?:ok|FAILED) (\d+) s", x)] if m]
                    bad = [(l, x) for l, x in legs if " ok " not in x]
                    say("ROAD %-11s %-5s %s orders %d of %d, failed %d, mean %.1f s, worst %.0f s, turning on the spot %d s %s" % (place, kind or "both", how, len(legs),
                        sum(len([g for g in P.DRIVES[l][3] if g[0] != "home"]) for l in runs), len(bad), sum(secs) / max(1, len(secs)), max(secs or [0]), sum(STAT.get(l, {}).get("spin", 0) for l in runs), bad), not bad)
        for place in ENDS:
            for how in ("off", "on") if MODE == "pair" else ("00cm", "%02dcm" % VALUE) if MODE == "slip" else ("%02dcm" % VALUE,) if MODE == "real" else ("00cm", "08cm", "15cm", "25cm"):
                legs = [(l, x) for l in P.DRIVES if l.split()[1] == place and l.split()[2:] and l.endswith(how) for x in P.S["runs"].get(l, {"out": []})["out"]]
                secs = [float(re.search(r"(?:ok|FAILED) (\d+) s", x).group(1)) for _, x in legs]
                way_ = {w: [float(re.search(r"ok (\d+) s", x).group(1)) for _, x in legs if x.startswith(w) and " ok " in x] for w in ("there", "back")}
                bad = [(l[-7:], x) for l, x in legs if "FAILED" in x]
                spin = sum(STAT.get(l, {}).get("spin", 0) for l in P.DRIVES if l.split()[1] == place and l.split()[2:] and l.endswith(how))
                say("PAIR %s %-4s orders %d, failed %d, mean %.1f s, worst %.0f s, turning on the spot %d s, arrived there %s back %s %s" % (place, how, len(legs), len(bad), sum(secs) / max(1, len(secs)), max(secs or [0]), spin, way_["there"], way_["back"], bad))
    for label in P.DRIVES:
        s = STAT.get(label, {})
        say("PROOF %-17s %s" % (label, {k: v for k, v in s.items() if k not in ("legs", "over")}), s.get("failed", 1) == 0)
