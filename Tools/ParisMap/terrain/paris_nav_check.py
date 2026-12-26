"""Path lengths on Coop_Paris per agent class against the layout's numbers. run("r1") in the editor with the navmesh built.
Writes Saved/Paris/terrain/<tag>/nav.json and nav.txt. Long routes are asked in legs: the search has a node limit."""
import json
import math
import os

import unreal

import paris_common as pc

FILTERS = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks"))
H1, H2, SOV = (-12500, 29200), (13000, 24400), (8500, -28500)
TOWER, ARC, INV, HEART = (-4300, -4900), (14000, 4600), (-13500, 8000), (-8300, -5000)
METRO, WS, WN = (-1000, 13050), (-4300, -5000), (6000, -3700)
BS, BN, CS, CN = (-9000, -20700), (2300, -19200), (-5600, 24500), (5300, 25450)
# name, waypoints, layout metres for Character / LightTank / MediumTank / HeavyTank (None = there must be no way)
ROUTES = [
    ("hq1 to tower", [H1, TOWER], (376, 376, 376, 376)), ("hq1 to arc over the wreck", [H1, WS, WN, ARC], (None, None, 578, 578)),
    ("hq1 to arc over Concorde", [H1, CS, CN, ARC], (411, 430, -1, -1)), ("hq1 to invalides", [H1, INV], (220, 220, 220, 220)),
    ("hq1 to hq2 over Concorde", [H1, CS, CN, H2], (275, 275, -1, -1)), ("hq1 to hq2 over the wreck", [H1, WS, WN, H2], (None, None, 763, 763)),
    ("hq1 to own radixite", [H1, (-18700, 31500)], (None,) * 4), ("hq2 to own radixite", [H2, (17500, 29000)], (None,) * 4),
    ("hq1 to own metal", [H1, (-8000, 31900)], (None,) * 4), ("hq2 to own metal", [H2, (9700, 28700)], (None,) * 4),
    ("hq1 to heart", [H1, HEART], (359, 359, 359, 359)),
    ("hq2 to arc", [H2, ARC], (208, 208, 208, 208)), ("hq2 to tower over the wreck", [H2, WN, WS, TOWER], (405, 405, 405, 405)),
    ("hq2 to heart", [H2, WN, WS, HEART], (445, 445, 445, 445)), ("hq2 to invalides over the wreck", [H2, WN, WS, INV], (None, None, 555, 555)),
    ("hq2 to invalides over Concorde", [H2, CN, CS, INV], (344, 375, -1, -1)),
    ("hq1 to metro", [H1, METRO], (228, -1, -1, -1)), ("hq2 to metro", [H2, METRO], (176, -1, -1, -1)),
    ("soviet to tower over the wreck", [SOV, WN, TOWER], (343, 343, 343, 343)), ("soviet to arc", [SOV, ARC], (353, 353, 353, 353)),
    ("soviet to invalides", [SOV, WN, WS, INV], (500, 500, 500, 500)), ("soviet to metro", [SOV, (-1490, -13500), METRO], (477, -1, -1, -1)),
    ("cross Concorde", [CS, CN], (110, 110, -1, -1)), ("cross Bir-Hakeim", [BS, BN], (114, 114, 114, 114)),
    ("cross the wreck", [WS, WN], (104, 104, 104, 104)), ("strip end to end", [(-6000, -26000), (100, 22300)], (510, -1, -1, -1)),
    ("Orsay hall", [(-3900, 16500), (-7300, 16500)], (36, 36, 36, 36)), ("Palais hall", [(5700, 12500), (8800, 12500)], (33, 33, 33, 33)),
    ("through the Arc", [(14000, 900), (14000, 4000)], (31, 31, 31, 31)), ("under the stump", [(-3700, -5000), (-12400, -5000)], (87, 87, 87, 87)),
]


def _point(p):
    return unreal.Vector(p[0], p[1], pc.ground_z(*p) + 30.0)


def _leg(nav, filt, a, b):
    route = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), _point(a), _point(b), nav, filt)
    if route is None or not route.is_valid() or route.is_partial() or len(route.path_points) < 2:
        return None
    first, last = route.path_points[0], route.path_points[-1]
    if math.hypot(last.x - b[0], last.y - b[1]) > 500.0 or math.hypot(first.x - a[0], first.y - a[1]) > 500.0:
        return None
    return route.get_path_length() / 100.0


def run(tag):
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
    filters = {k: unreal.EditorAssetLibrary.load_blueprint_class(FILTERS + f) for k, f in AGENTS}
    rows, bad = [], 0
    for name, points, wanted in ROUTES:
        row = {"route": name}
        for (agent, _), want in zip(AGENTS, wanted):
            legs = [_leg(navs[agent], filters[agent], points[i], points[i + 1]) for i in range(len(points) - 1)]
            if want == -1:                                  # must be closed: no path, or a long way round
                length = None if None in legs else sum(legs)
                straight = sum(math.hypot(points[i + 1][0] - points[i][0], points[i + 1][1] - points[i][1]) for i in range(len(points) - 1)) / 100.0
                ok = length is None or length > 1.8 * straight + 60.0
                text = "closed" if length is None else "%d%s" % (length, " (way round)" if ok else " OPEN")
            else:
                length = None if None in legs else sum(legs)
                ok = length is not None and (want is None or length <= want * 1.12 + 12.0)
                text = "NO PATH leg %d" % legs.index(None) if length is None else "%d%s%s" % (length, "" if want is None else "/%d" % want, "" if ok else " LONG")
            row[agent] = text
            bad += 0 if ok else 1
        rows.append(row)
    out = pc.WORK + tag + "/"
    os.makedirs(out, exist_ok=True)
    lines = ["%-34s" % "metres: map/layout" + "".join("%-20s" % a for a, _ in AGENTS)]
    lines += ["%-34s" % r["route"] + "".join("%-20s" % r[a] for a, _ in AGENTS) for r in rows]
    lines.append("not as wanted: %d" % bad)
    by, number = {r["route"]: r for r in rows}, lambda t: float(t.split("/")[0].split(" ")[0]) if t[0].isdigit() else None
    lines.append("player 2 against player 1 (may be up to 10 % longer; the Tower route on foot 13 %, accepted by the coordinator, the design says 10 %)")
    for what, one, two in (("Tower crown", "hq1 to tower", "hq2 to tower over the wreck"), ("own radixite", "hq1 to own radixite", "hq2 to own radixite"),
                                  ("own metal", "hq1 to own metal", "hq2 to own metal"), ("nearest crown", "hq1 to invalides", "hq2 to arc")):
        cells = []
        for agent, _ in AGENTS:
            most = 13 if what == "Tower crown" and agent == "Character" else 10
            a, b = number(by[one][agent]), number(by[two][agent])
            cells.append("no path" if not a or not b else "%d / %d (%+.0f%%)%s" % (a, b, 100 * (b / a - 1), "" if 100 * (b / a - 1) <= most else " HIGH"))
        lines.append("%-34s" % what + "".join("%-20s" % c for c in cells))
    with open(out + "nav.json", "w") as handle:
        json.dump(rows, handle, indent=1)
    with open(out + "nav.txt", "w") as handle:
        handle.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    return bad


def broken_crossings():
    """The bridges some class can not cross although it should: straight over, bank to bank."""
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
    filters = {k: unreal.EditorAssetLibrary.load_blueprint_class(FILTERS + f) for k, f in AGENTS}
    out = []
    for name, route in (("wreck", "cross the wreck"), ("bir_hakeim", "cross Bir-Hakeim"), ("concorde", "cross Concorde")):
        points, wanted = next((p, w) for n, p, w in ROUTES if n == route)
        for (agent, _), want in zip(AGENTS, wanted):
            length = _leg(navs[agent], filters[agent], points[0], points[-1]) if want > 0 else 0.0
            if length is None or length > max(want, 0) * 1.12 + 12.0:
                out.append(name)
                break
    return out


def lane_check(tag):
    """Every actor with collision inside a bridge lane (generator: LANES), apart from the bridges, the wreck and the ground.
    Balls of 1 m half a step apart, from 0.6 m above the deck. Also counts the collision profiles of the Seine kit. Adds to <tag>/nav.txt."""
    lines, kinds, total = ["in the bridge lanes, with 15 m of approach"], [getattr(unreal.ObjectTypeQuery, "OBJECT_TYPE_QUERY%d" % i) for i in range(1, 7)], 0
    own = ("PAR_SEINE_", "PAR_SEINEKIT_Strip", "PAR_SEINEKIT_Quay", "PAR_TOWER_Wreck", "PAR_TOWER_Stump", "Paris_Landscape", "PNAV_")
    for name, lane in pc.LAYOUT["lanes"].items():
        found, pts = {}, lane["axis"]
        for a, b in zip(pts[:-1], pts[1:]):
            length = math.hypot(b[0] - a[0], b[1] - a[1])
            u = ((b[0] - a[0]) / length, (b[1] - a[1]) / length)
            for i in range(int(length / 150.0) + 1):
                n = int((lane["half"] - 100.0) / 150.0) + 1
                for j in range(-n, n + 1):
                    off = max(-lane["half"] + 100.0, min(lane["half"] - 100.0, j * 150.0))
                    x, y = a[0] + u[0] * i * 150.0 - u[1] * off, a[1] + u[1] * i * 150.0 + u[0] * off
                    hit = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 900.0), unreal.Vector(x, y, -700.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                                 False, [], unreal.DrawDebugTrace.NONE, True)
                    deck = hit.to_tuple()[4].z if hit is not None else 0.0
                    owner = hit.to_tuple()[9] if hit is not None else None
                    label = owner.get_actor_label() if owner else ""
                    if label and not label.startswith(own):
                        found[label] = found.get(label, 0) + 1
                        deck = pc.ground_z(x, y)
                    for comp in unreal.SystemLibrary.sphere_overlap_components(pc.world(), unreal.Vector(x, y, deck + 160.0), 100.0, kinds, None, []) or []:
                        label = comp.get_owner().get_actor_label()
                        if comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION and not label.startswith(own) and "Trigger" not in str(comp.get_collision_profile_name()) \
                                and not isinstance(comp.get_owner(), (unreal.Volume, unreal.LandscapeProxy)):
                            found[label] = found.get(label, 0) + 1
        total += len(found)
        lines.append("%-34s%s" % (name, ", ".join(sorted(found)) or "nothing"))
    profiles = {}
    for actor in pc.all_actors():
        if actor.get_actor_label().startswith("PAR_SEINEKIT_"):
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            key = str(comp.get_collision_profile_name()) if comp else "no mesh"
            profiles[key] = profiles.get(key, 0) + 1
    lines.append("collision profiles of the Seine kit: %s" % ", ".join("%s %d" % kv for kv in sorted(profiles.items())))
    with open(pc.WORK + tag + "/nav.txt", "a") as handle:
        handle.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    return total
