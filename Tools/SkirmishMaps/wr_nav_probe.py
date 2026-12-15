"""Navmesh reach check for SK_Wrack, per nav agent (run() in the map's editor with the navmesh built).

Asks the real navmeshes what wr_terrain_gen.py's offline check predicts (WR_layout.json "probes", "gaps", "walls"):
  - reach: every target of routes.md, room, tower pickup and resource node, per start and class. The breach pieces
    carry heavy-only navmesh from match start, so heavies are compared with the BREACHED table (same reach as standing).
  - gaps: at the middle of every narrow opening only the classes that fit have navmesh.
  - walls: no infantry navmesh on any wall line away from the openings.
  - breach: on each plating piece's wall line, navmesh for heavy tanks only.
Writes Saved/SkirmishMaps/Wrack/nav_report.json.

    import wr_nav_probe; wr_nav_probe.run()
"""
import json
import math

import unreal as u

import wr_map_build as G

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


def run(verbose=False):
    layout = G.L()
    world = G.W.world()
    ns = u.NavigationSystemV1.get_navigation_system(world)
    if ns.is_navigation_being_built(world):
        print("NAV STILL BUILDING")
        return None
    N = navs()
    FC = {ag: u.EditorAssetLibrary.load_blueprint_class(F + fl) for ag, fl in AGENTS}
    starts = {"hq_s": layout["starts"]["south"], "hq_n": layout["starts"]["north"]}
    zof = {(pk["x"], pk["y"]): pk["z"] for pk in layout["pickups"]}
    rows, bad = [], []
    for p in layout["probes"]:
        at = tuple(p["at"])
        zb = zof.get(at)
        for sname, want in p["want"].items():
            hq = starts[sname]
            got, lens = "", []
            for ag, _ in AGENTS:
                q = query(world, N[ag], FC[ag], hq, at, p["tol"], zb)
                if q is None and p["tol"] >= 1000.0:      # target inside a pit or crane footprint: aim beside it
                    for r in (500.0, 800.0):
                        for k in range(8):
                            ring = (at[0] + r * math.cos(k * math.pi / 4.0), at[1] + r * math.sin(k * math.pi / 4.0))
                            q = query(world, N[ag], FC[ag], hq, ring, p["tol"] - r, G.gz(*at) if zb is None else zb)
                            if q is not None:
                                break
                        if q is not None:
                            break
                got += "0" if q is None else "1"
                lens.append(q)
            rows.append({"name": p["name"], "from": sname, "got": got, "want": want, "len_m": lens})
            if got != want:
                bad.append("%s from %s at (%d, %d): got %s want %s %s" % (p["name"], sname, at[0], at[1], got, want, lens))
            if verbose:
                print("%-28s %-5s %s %s %s" % (p["name"], sname, got, want, lens))

    def on_nav(ag, x, y, z, r=20.0):
        hit = ns.project_point_to_navigation(world, u.Vector(x, y, z + 60.0), N[ag], FC[ag], u.Vector(r, r, 400.0))
        return hit is not None and math.hypot(hit.x - x, hit.y - y) < r and abs(hit.z - z) < 200.0

    gap_bad = []
    for g in layout["gaps"]:
        x, y = g["at"]
        z = G.gz(x, y)
        got = "".join("1" if on_nav(ag, x, y, z, 60.0) else "0" for ag, _ in AGENTS)
        # a man needs navmesh in the gap; a vehicle that should not fit must have none
        fault = (g["want"][0] == "1" and got[0] == "0") or any(w == "0" and h == "1" for w, h in zip(g["want"], got))
        rows.append({"name": "gap " + g["id"], "at": g["at"], "got": got, "want": g["want"]})
        if fault:
            gap_bad.append("gap %s at (%d, %d): got %s want %s" % (g["id"], x, y, got, g["want"]))
    opens = [g["at"] for g in layout["gaps"]] + [f["points"][0] for f in layout["features"] if f["kind"] in ("gate", "ramp", "pass", "bridge")]
    on_wall = samples = 0
    wall_bad = []
    for w in layout["walls"]:
        if w["style"] == "plating":
            continue
        pts = w["points"]
        for a, b in zip(pts[:-1], pts[1:]):
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            for t in (0.31, 0.69):
                if ln < 800.0:
                    continue
                mx, my = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                if any(math.hypot(mx - q[0], my - q[1]) < 1500.0 for q in opens):
                    continue
                samples += 1
                if on_nav("Character", mx, my, G.gz(mx, my), 15.0):
                    on_wall += 1
                    wall_bad.append("navmesh on %s wall %s at (%d, %d)" % (w["style"], w["id"], mx, my))
    breach = {ag: 0 for ag, _ in AGENTS}
    pieces = 0
    breach_bad = []
    for actor in G.W.all_actors():
        if not actor.get_actor_label().startswith(G.PREFIX + "Breach_"):
            continue
        pieces += 1
        for lx in (125.0, 375.0):
            p = actor.get_actor_transform().transform_location(u.Vector(lx, 0.0, 0.0))
            for ag, _ in AGENTS:
                on = on_nav(ag, p.x, p.y, p.z, 20.0)
                breach[ag] += 1 if on else 0
                if on != (ag == "HeavyTank"):      # info only: the game excludes the area per querying unit
                    breach_bad.append("%s %s: %s" % (actor.get_actor_label(), ag, "open" if on else "closed"))
    json.dump({"rows": rows, "bad": bad, "gap_bad": gap_bad, "wall_bad": wall_bad, "wall_samples": samples,
               "breach_open": breach, "breach_bad": breach_bad}, open(OUT, "w"), indent=0)
    print("NAV PROBE: %d reach rows, %d differ; gaps %d, %d faults; navmesh on %d of %d wall samples; breach pieces %d, "
          "navmesh per agent %s (info: editor queries carry no unit, so the heavy-only area is not applied), %d notes" % (len(layout["probes"]) * 2, len(bad), len(layout["gaps"]), len(gap_bad), on_wall,
                                            samples, pieces, breach, len(breach_bad)))
    for line in bad + gap_bad[:30] + wall_bad[:30]:
        print("  " + line)
    return bad + gap_bad + wall_bad
