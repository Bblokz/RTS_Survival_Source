"""Navmesh reach check for SK_Greenhouse, per nav agent (run() in an editor with the map open and the navmesh built).

Asks the real navmeshes what gh_terrain_gen.py's offline check predicts: from BOTH starts, which of the design's
probes (MapDesigner/Skirmish/Greenhouse/out/routes.md), resource nodes and infantry gaps each unit class reaches.
Writes Saved/SkirmishMaps/Greenhouse/nav_report.json.

    import gh_nav_probe; gh_nav_probe.run()
"""
import json
import math

import unreal as u

import gh_map_build as G

F = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = [("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks")]
OUT = G.SAVED + "nav_report.json"
STAGES = 6          # the game continues a search-limited path from where it stopped (node budget 4096)


def navs():
    out = {}
    for a in G.W.all_actors():
        if isinstance(a, u.RecastNavMesh):
            out[a.get_actor_label().replace("RecastNavMesh-", "")] = a
    return out


def query(world, nav, filt, a, b, tol):
    """Path length in metres from a to (within tol cm of) b on this navmesh, or None. A partial path that came
    closer is continued from its end, as units do in game: a long way round can exhaust the search budget."""
    pb = u.Vector(b[0], b[1], G.gz(*b) + 30.0)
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
            if math.hypot(end.x - b[0], end.y - b[1]) > tol:
                return None
            return round(total / 100.0)
        before = math.hypot(pa.x - b[0], pa.y - b[1])
        if math.hypot(end.x - pa.x, end.y - pa.y) < 500.0 or math.hypot(end.x - b[0], end.y - b[1]) > before - 500.0:
            return None                      # stuck, or no nearer: the goal is cut off
        pa = end
    return None


def run(verbose=False):
    layout = G.L()
    world = G.W.world()
    if u.NavigationSystemV1.get_navigation_system(world).is_navigation_being_built(world):
        print("NAV STILL BUILDING")
        return None
    N = navs()
    FC = {ag: u.EditorAssetLibrary.load_blueprint_class(F + fl) for ag, fl in AGENTS}
    starts = [("Potting", layout["starts"]["potting"]), ("Shipping", layout["starts"]["shipping"])]
    rows, bad = [], []

    def probe(name, pt, want, tol, rings=()):
        spots = [pt] + [(pt[0] + r * math.cos(math.radians(a)), pt[1] + r * math.sin(math.radians(a)))
                        for r in rings for a in range(0, 360, 45)]
        for sname, hq in starts:
            src = (hq[0], hq[1] + (700.0 if sname == "Potting" else -700.0))
            got, lens = "", []
            for ag, _ in AGENTS:
                q = None
                for spot in spots:
                    if math.hypot(spot[0] - src[0], spot[1] - src[1]) < 900.0:
                        q = 0
                        break
                    q = query(world, N[ag], FC[ag], src, spot, tol)
                    if q is not None:
                        break
                got += "0" if q is None else "1"
                lens.append(q)
            rows.append({"name": name, "from": sname, "at": pt, "got": got, "want": want, "len_m": lens})
            if got != want:
                bad.append("%s from %s at (%d, %d): got %s want %s" % (name, sname, pt[0], pt[1], got, want))
            if verbose:
                print("%-28s %-8s %s %s" % (name, sname, got, lens))

    for label, (x, y), veh in layout["probes"]:
        pool = "home Radixite" in label
        probe(label, (x, y), "1111" if veh else "1000", 500.0, (1300.0,) if pool else (300.0,))
    for n in layout["nodes"]:
        probe("node " + n["label"], (n["x"], n["y"]), "1111", 1100.0, (1300.0,) if n["pool"] else ())
    for c in layout["captures"]:
        probe("capture " + c["label"], (c["x"], c["y"]), "1111", 150.0, (900.0, 1300.0))
    # wall lines carry no navmesh: sample the design's walls away from every opening
    ns = u.NavigationSystemV1.get_navigation_system(world)
    opens = [f["points"] for f in layout["features"] if f["kind"] in ("gate", "ramp")]
    on_wall = samples = 0
    for p in layout["paths"]:
        if p["kind"] != "wall":
            continue
        pts = p["points"]
        for a, b in zip(pts[:-1], pts[1:]):
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            if ln < 1200.0:
                continue
            mx, my = a[0] + (b[0] - a[0]) * 0.31, a[1] + (b[1] - a[1]) * 0.31
            if any(math.hypot(mx - q[0], my - q[1]) < 2600.0 for o in opens for q in o):
                continue
            samples += 1
            hit = ns.project_point_to_navigation(world, u.Vector(mx, my, G.gz(mx, my) + 300.0), N["Character"], FC["Character"],
                                                 u.Vector(20.0, 20.0, 1500.0))
            if hit is not None and math.hypot(hit.x - mx, hit.y - my) < 25.0:
                on_wall += 1
                if verbose:
                    print("nav on wall %s at (%d, %d) z %.0f" % (p["id"], mx, my, hit.z))
    json.dump({"rows": rows, "bad": bad, "wall_samples": samples, "nav_on_wall": on_wall}, open(OUT, "w"), indent=0)
    print("NAV PROBE: %d probes, %d differ from the design; navmesh on %d of %d wall samples" % (
        len(rows), len(bad), on_wall, samples))
    for line in bad:
        print("  " + line)
    return bad


def cover_check():
    """Round 2: the baked navmeshes at every breach piece (BP_GH_Cover_*, BP_GH_RoofFall_*), on the middle of each
    leg of its wall line. A wall piece must carry no navmesh a man or a light vehicle may use, fallen roof glass
    none a man may use. Counts per agent where the navmesh is open (the hulls that break the piece)."""
    world = G.W.world()
    N = navs()
    FC = {ag: u.EditorAssetLibrary.load_blueprint_class(F + fl) for ag, fl in AGENTS}
    ns = u.NavigationSystemV1.get_navigation_system(world)
    kit = json.load(open(G.KIT_SRC + "gh_r2_kit.json"))["meshes"]
    closed = {"coverM": ("Character", "LightTank"), "glass": ("Character",)}
    bad, count = [], {}
    open_to = {g: {ag: 0 for ag, _ in AGENTS} for g in closed}
    for actor in G.W.all_actors():
        label = actor.get_actor_label()
        if not label.startswith(G.PREFIX + "Cover_"):
            continue
        spec = kit["SM_GH_" + label[len(G.PREFIX + "Cover_"):-4]]
        g = spec["group"]
        path = spec["path_cm"]
        for (x0, y0), (x1, y1) in zip(path, path[1:]):
            p = actor.get_actor_transform().transform_location(u.Vector((x0 + x1) / 2.0, (y0 + y1) / 2.0, 0.0))
            count[g] = count.get(g, 0) + 1
            for ag, _ in AGENTS:
                hit = ns.project_point_to_navigation(world, u.Vector(p.x, p.y, p.z + 60.0), N[ag], FC[ag], u.Vector(15.0, 15.0, 400.0))
                on = hit is not None and math.hypot(hit.x - p.x, hit.y - p.y) < 20.0
                open_to[g][ag] += 1 if on else 0
                if on and ag in closed[g]:
                    bad.append("%s: open to %s at (%d, %d)" % (label, ag, p.x, p.y))
    print("COVER NAV: %s wall-line samples; navmesh open there: %s; faults %d" % (count, open_to, len(bad)))
    for line in bad[:20]:
        print("  " + line)
    return bad
