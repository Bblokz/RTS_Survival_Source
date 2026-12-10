"""Navmesh reach check for SK_Domruine, per nav agent (run() in an editor with the map open and the navmesh built).

Asks the real navmeshes what dom_terrain_gen.py's offline check predicts: from the south HQ, which rooms, nodes and
capture points each unit class reaches. Writes Saved/SkirmishMaps/Domruine/nav_report.json.

    import dom_nav_probe; dom_nav_probe.run()
"""
import json
import math

import unreal as u

import dom_map_build as D

F = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
AGENTS = [("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks")]
OUT = D.SAVED + "nav_report.json"


def navs():
    out = {}
    for a in D.W.all_actors():
        if isinstance(a, u.RecastNavMesh):
            out[a.get_actor_label().replace("RecastNavMesh-", "")] = a
    return out


STAGES = 4          # the game continues a search-limited path from where it stopped (node budget 4096)


def query(world, nav, filt, a, b, tol):
    """Path length in metres from a to (within tol cm of) b on this navmesh, or None. A partial path that came
    closer is continued from its end, as units do in game: a long way round can exhaust the search budget."""
    pb = u.Vector(b[0], b[1], D.gz(*b) + 30.0)
    pa = u.Vector(a[0], a[1], D.gz(*a) + 30.0)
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
    layout = D.L()
    world = D.W.world()
    if u.NavigationSystemV1.get_navigation_system(world).is_navigation_being_built(world):
        print("NAV STILL BUILDING")
        return None
    N = navs()
    FC = {ag: u.EditorAssetLibrary.load_blueprint_class(F + fl) for ag, fl in AGENTS}
    hq = D.xy("hq_s")
    hq = (hq[0] + 600.0, hq[1])
    rows, bad = [], []

    def probe(name, pt, want, tol, rings=(), room=False):
        # rings: a pit or a crane stands on its own point, so units reach it from beside it
        spots = [pt] + [(pt[0] + r * math.cos(math.radians(a)), pt[1] + r * math.sin(math.radians(a)))
                        for r in rings for a in range(0, 360, 45)]
        got = ""
        lens = []
        best = None                         # the spot the biggest arriving class used (the smoke test routes to it)
        for ag, _ in AGENTS:
            q = None
            for spot in spots:
                q = query(world, N[ag], FC[ag], hq, spot, tol)
                if q is not None:
                    best = spot
                    break
            got += "0" if q is None else "1"
            lens.append(q)
        rows.append({"name": name, "at": pt, "got": got, "want": want, "len_m": lens,
                     "spot": best if not room and (rings or len(name) > 2) else None})
        if got != want:
            bad.append("%s at (%d, %d): got %s want %s" % (name, pt[0], pt[1], got, want))

    for label, (x, y), want in layout["rooms"]:
        # rings: round 5 furniture (an altar, a sarcophagus) may stand on the room's own point
        probe(label + " S", (x, y), want, 500.0, (300.0,), True)
        probe(label + " N", (-x, y), want, 500.0, (300.0,), True)
    skip = set(layout.get("skip_nodes", []))
    for f in layout["features"]:
        if f["kind"] not in ("resource", "capture", "player_start") or f["id"] in skip or f["id"] == "hq":
            continue
        x, y = f["points"][0]
        inf_only = f["id"] in layout["inf_only"]
        rings = () if f["kind"] != "capture" else ((700.0,) if inf_only else (900.0, 1300.0))
        # nodes that are not for every hull (the apse metal: harvesters, no heavy tanks)
        want = layout.get("node_want", {"apse_metal_s": "1110", "apse_metal_n": "1110"}).get(f["id"], "1111")
        probe(f["id"], (x, y), "1000" if inf_only else want, 150.0 if rings else 1100.0, rings)
    # wall tops and wall centres carry no navmesh: sample the wall lines of the design
    on_wall = 0
    ns = u.NavigationSystemV1.get_navigation_system(world)
    samples = 0
    for p in layout["paths"]:
        if p["kind"] != "wall":
            continue
        a, b = p["points"][0], p["points"][1]
        ln = math.hypot(b[0] - a[0], b[1] - a[1])
        if ln < 1200.0:
            continue
        mx, my = a[0] + (b[0] - a[0]) * 0.31, a[1] + (b[1] - a[1]) * 0.31
        if any(math.hypot(mx - g["x"], my - g["y"]) < g["clear"] / 2.0 + 150.0 for g in layout["gates"]):
            continue
        samples += 1
        hit = ns.project_point_to_navigation(world, u.Vector(mx, my, D.gz(mx, my) + 300.0), N["Character"], FC["Character"],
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
    """Round 6: the baked navmeshes at every cover piece (BP_DomCover_*, BP_DomBlock_*). On the middle of its wall
    line a piece must carry no navmesh a man or a light vehicle may use; a very large piece none for a medium vehicle
    either. Where the bigger hulls have navmesh at all there, it must be open to them (they break the piece)."""
    world = D.W.world()
    N = navs()
    FC = {ag: u.EditorAssetLibrary.load_blueprint_class(F + fl) for ag, fl in AGENTS}
    ns = u.NavigationSystemV1.get_navigation_system(world)
    kit = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_r6_kit.json"))["meshes"]
    bad, open_to, count = [], {ag: 0 for ag, _ in AGENTS}, {"coverM": 0, "coverH": 0}
    for actor in D.W.all_actors():
        label = actor.get_actor_label()
        if not label.startswith(D.PREFIX + "Dress_R6_"):
            continue
        spec = kit["SM_Dom" + label[len(D.PREFIX + "Dress_R6_"):-6]]
        (x0, y0), (x1, y1) = spec["path_cm"][0], spec["path_cm"][1]
        p = actor.get_actor_transform().transform_location(u.Vector((x0 + x1) / 2.0, (y0 + y1) / 2.0, 0.0))
        count[spec["group"]] += 1
        closed = ("Character", "LightTank") + (("MediumTank",) if spec["group"] == "coverH" else ())
        for ag, _ in AGENTS:
            hit = ns.project_point_to_navigation(world, u.Vector(p.x, p.y, p.z + 60.0), N[ag], FC[ag], u.Vector(15.0, 15.0, 400.0))
            on = hit is not None and math.hypot(hit.x - p.x, hit.y - p.y) < 20.0
            open_to[ag] += 1 if on else 0
            if on and ag in closed:
                bad.append("%s: open to %s at (%d, %d)" % (label, ag, p.x, p.y))
    print("COVER NAV: %s pieces; navmesh open on the wall line: %s; faults %d" % (count, open_to, len(bad)))
    for line in bad[:20]:
        print("  " + line)
    return bad
