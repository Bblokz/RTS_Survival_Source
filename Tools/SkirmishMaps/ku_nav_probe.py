"""Navmesh reach check for SK_Kursk, per nav agent (run() in the map's editor with the navmesh built).

  - reach: every supply point, resource node and HQ, from all four starts, for the four agents.
  - streams: between the crossings no agent has navmesh on the water; at every crossing all four do.
  - trenches: a man can stand inside every trench (navmesh on its floor within 1.5 m of the line).
Writes Saved/SkirmishMaps/Kursk/nav_report.json.

    import ku_nav_probe; ku_nav_probe.run()
"""
import json
import math

import unreal as u

import ku_map_build as G

F = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = [("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks")]
OUT = G.SAVED + "nav_report.json"
STAGES = 8          # the game continues a search-limited path from where it stopped (node budget 4096)


def navs():
    return {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in G.W.all_actors() if isinstance(a, u.RecastNavMesh)}


def zat(x, y, zhint=None):
    return G.gz(x, y) if zhint is None else zhint


def query(world, nav, filt, a, b, tol, zb=None):
    pb = u.Vector(b[0], b[1], zat(b[0], b[1], zb) + 30.0)
    pa = u.Vector(a[0], a[1], G.gz(*a) + 30.0)
    total = 0.0
    for _ in range(STAGES):
        path = u.NavigationSystemV1.find_path_to_location_synchronously(world, pa, pb, nav, filt)
        if path is None or not path.is_valid():
            return None
        pts = path.path_points
        if len(pts) < 2:
            return None
        end = pts[-1]
        total += path.get_path_length()
        if not path.is_partial():
            if math.hypot(end.x - b[0], end.y - b[1]) > tol or abs(end.z - pb.z) > 120.0:
                return None
            return round(total / 100.0)
        if math.hypot(end.x - b[0], end.y - b[1]) <= tol and abs(end.z - pb.z) < 120.0:
            return round(total / 100.0)     # stopped at a pit or crane footprint, within reach of the target
        before = math.hypot(pa.x - b[0], pa.y - b[1])
        if math.hypot(end.x - pa.x, end.y - pa.y) < 500.0 or math.hypot(end.x - b[0], end.y - b[1]) > before - 500.0:
            return None
        pa = end
    return None


def run():
    layout = G.L()
    world = G.W.world()
    ns = u.NavigationSystemV1.get_navigation_system(world)
    if ns.is_navigation_being_built(world):
        print("NAV STILL BUILDING")
        return None
    N = navs()
    FC = {ag: u.EditorAssetLibrary.load_blueprint_class(F + fl) for ag, fl in AGENTS}
    rows, bad = [], []
    for sname, hq in layout["starts"].items():
        for p in layout["probes"]:
            at = tuple(p["at"])
            if math.dist(at, hq) < 200.0:
                continue
            for ag, _ in AGENTS:
                q = query(world, N[ag], FC[ag], hq, at, p["tol"])
                if q is None:                                      # the target stands in its own footprint: aim beside it
                    for k in range(8):
                        r = min(p["tol"], 900.0)
                        q = query(world, N[ag], FC[ag], hq, (at[0] + r * math.cos(k * math.pi / 4), at[1] + r * math.sin(k * math.pi / 4)), 500.0)
                        if q is not None:
                            break
                rows.append({"name": p["name"], "from": sname, "agent": ag, "len_m": q})
                if q is None:
                    bad.append("%s cannot reach %s from %s" % (ag, p["name"], sname))

    def on_nav(ag, x, y, r):
        hit = ns.project_point_to_navigation(world, u.Vector(x, y, G.gz(x, y) + 60.0), N[ag], FC[ag], u.Vector(r, r, 300.0))
        return hit is not None and math.hypot(hit.x - x, hit.y - y) <= r

    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/MapDesigner/Skirmish/Kursk")
    import gen_kursk as K
    wet = 0
    boxes = G.dress()["navboxes"]
    for cx, cy, *_rest in boxes:
        for ag, _ in AGENTS:
            if on_nav(ag, cx, cy, 40.0):
                wet += 1
    for name, _kind, (x, y), _w in K.crossings():
        for ag, _ in AGENTS:
            if not on_nav(ag, x * 100.0, y * 100.0, 300.0):
                bad.append("%s has no navmesh on %s" % (ag, name))
    dry = 0
    for pts in K.trenches():
        for a, b in zip(pts, pts[1:]):
            if not on_nav("Character", (a[0] + b[0]) * 50.0, (a[1] + b[1]) * 50.0, 150.0):
                dry += 1
    if wet:
        bad.append("%d stream samples have navmesh" % wet)
    if dry:
        bad.append("%d trench samples have no infantry navmesh" % dry)
    json.dump({"rows": rows, "bad": bad}, open(OUT, "w"), indent=0)
    print("nav probe: %d queries, %d stream boxes, bad %d" % (len(rows), len(boxes), len(bad)))
    for line in bad[:40]:
        print("  ", line)
    return bad
