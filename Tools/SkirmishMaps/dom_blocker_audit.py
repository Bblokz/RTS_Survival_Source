"""SK_Domruine blocker audit (run in an editor with the map open; editor world, or the PIE world when one runs).

Two kinds of trouble the owner saw in play (2026-12-09):
  * invisible infantry blockers: ground that carries no infantry navmesh although nothing visible stands there;
  * physics blockers: collision that stops a hull or a soldier where the navmesh says the ground is open, so path
    following drives into it and sticks.

    import dom_blocker_audit as A
    A.inventory()        # every primitive that blocks pawns / vehicles, grouped; flags hidden and nav-less ones
    A.check()            # PASS/FAIL: no hidden component may block soldiers or hulls
    A.raster()           # 1 m raster: navmesh per agent vs visible solid geometry -> invisible blocker clusters
Results go to Saved/SkirmishMaps/Domruine/qa/.
"""
import collections
import json
import math
import os
import time

import unreal as u

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/qa/"
os.makedirs(OUT, exist_ok=True)
CH = u.CollisionChannel
CR = u.CollisionResponseType
CE = u.CollisionEnabled
HALF = 30600.0          # playable half size (612 m map)


def world():
    sub = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    return sub.get_game_world() or sub.get_editor_world()


def all_actors(w=None):
    return u.GameplayStatics.get_all_actors_of_class(w or world(), u.Actor)


def _blocks(comp, channel):
    try:
        return comp.get_collision_response_to_channel(channel) == CR.ECR_BLOCK
    except Exception:
        return False


def _physics_on(comp):
    try:
        return comp.get_collision_enabled() in (CE.QUERY_AND_PHYSICS, CE.PHYSICS_ONLY, CE.PROBE_AND_PHYSICS) \
            if hasattr(CE, "PROBE_AND_PHYSICS") else comp.get_collision_enabled() in (CE.QUERY_AND_PHYSICS, CE.PHYSICS_ONLY)
    except Exception:
        return False


def _visible(comp, actor):
    try:
        if comp.get_editor_property("hidden_in_game") or not comp.get_editor_property("visible"):
            return False
    except Exception:
        pass
    try:
        if actor.get_editor_property("hidden"):
            return False
    except Exception:
        pass
    if isinstance(comp, u.ShapeComponent):
        return False                       # boxes, spheres, capsules never render in game
    if isinstance(comp, u.StaticMeshComponent):
        return comp.get_editor_property("static_mesh") is not None
    return isinstance(comp, (u.MeshComponent,))


def _affects_nav(comp):
    try:
        return bool(comp.get_editor_property("can_ever_affect_navigation"))
    except Exception:
        return False


PLAYER_OBJ, ENEMY_OBJ = CH.ECC_PLAYER_OBJ, CH.ECC_ENEMY_OBJ


def _otype(comp):
    try:
        return comp.get_collision_object_type()
    except Exception:
        return None


def unit_block(comp):
    """(blocks infantry, blocks vehicles) as the real units collide (FRTS_CollisionSetup, 2026-12):
    infantry capsule = PlayerObj / EnemyObj, QueryOnly, blocks only WorldStatic (CharacterMovement sweeps);
    vehicle hull = PlayerObj / EnemyObj, simulating, blocks every channel but WorldDynamic and Destructible (overlap).
    A pair blocks only when both sides answer Block."""
    if not _physics_on(comp) and not _query_on(comp):
        return False, False
    ot = _otype(comp)
    env_blocks_units = _blocks(comp, PLAYER_OBJ) or _blocks(comp, ENEMY_OBJ)
    inf = ot == CH.ECC_WORLD_STATIC and env_blocks_units
    veh = _physics_on(comp) and env_blocks_units and ot not in (CH.ECC_WORLD_DYNAMIC, CH.ECC_DESTRUCTIBLE)
    return inf, veh


def _query_on(comp):
    try:
        return comp.get_collision_enabled() != CE.NO_COLLISION
    except Exception:
        return False


def _has_body(comp):
    """A response flag is not a body: splines and empty geometry collections have none."""
    if isinstance(comp, (u.SplineComponent,)):
        return False
    if isinstance(comp, u.StaticMeshComponent):
        m = comp.get_editor_property("static_mesh")
        if m is None:
            return False
    o, e, r = u.SystemLibrary.get_component_bounds(comp)
    return r > 1.0


def inventory(path_out=None):
    """Every primitive component that blocks infantry or vehicles as the real units collide, grouped by actor class
    and component. hidden: nothing to see; no-nav: the navmesh does not know about it (units drive into it)."""
    w = world()
    groups = collections.OrderedDict()
    rows = []
    t0 = time.time()
    for a in all_actors(w):
        if isinstance(a, (u.Pawn, u.Controller)):
            continue
        cls = a.get_class().get_name()
        if "Landscape" in cls:
            continue
        for c in a.get_components_by_class(u.PrimitiveComponent):
            if isinstance(c, u.LandscapeHeightfieldCollisionComponent) or not _has_body(c):
                continue
            bi, bv = unit_block(c)
            if not (bi or bv):
                continue
            vis = _visible(c, a)
            nav = _affects_nav(c)
            o, e, _r = u.SystemLibrary.get_component_bounds(c)
            key = (cls, c.get_class().get_name(), c.get_name(), bi, bv, vis, nav,
                   str(c.get_collision_profile_name()), str(_otype(c)))
            g = groups.setdefault(key, {"n": 0, "ex": []})
            g["n"] += 1
            if len(g["ex"]) < 3:
                g["ex"].append(a.get_actor_label())
            rows.append({"label": a.get_actor_label(), "cls": cls, "comp": c.get_name(), "ccls": c.get_class().get_name(),
                         "inf": bi, "veh": bv, "visible": vis, "nav": nav,
                         "x": round(o.x), "y": round(o.y), "z": round(o.z),
                         "ex": [round(e.x), round(e.y), round(e.z)]})
    out = []
    for (cls, ccls, cname, bi, bv, vis, nav, prof, otype), g in sorted(groups.items(), key=lambda kv: -kv[1]["n"]):
        out.append({"cls": cls, "ccls": ccls, "comp": cname, "inf": bi, "veh": bv, "visible": vis, "nav": nav,
                    "profile": prof, "otype": otype, "n": g["n"], "ex": g["ex"]})
    json.dump({"world": w.get_name(), "groups": out, "rows": rows}, open(path_out or OUT + "inventory.json", "w"), indent=0)
    print("INVENTORY %s: %d unit-blocking components in %d groups (%.1f s)" % (w.get_name(), len(rows), len(out), time.time() - t0))
    for g in out:
        flag = ("HIDDEN " if not g["visible"] else "") + ("NO-NAV " if not g["nav"] else "")
        print("  %4d %-30s %-26s %-22s inf=%d veh=%d %-12s %-22s %s%s" % (g["n"], g["cls"][:30], g["ccls"][:26], g["comp"][:22],
              g["inf"], g["veh"], g["profile"][:12], g["otype"].replace("CollisionChannel.", "")[:22], flag, g["ex"][:2]))
    return out


ALLOWED_HIDDEN = ("Boundary",)      # map-edge BlockingVolumes: hidden by design, keep hulls on the map


def _see_through(comp):
    """True when every material slot is translucent / additive / modulate (mist, light shafts, fog cards): such a
    mesh renders, yet reads as air, so collision on it is an invisible wall."""
    if not isinstance(comp, u.StaticMeshComponent):
        return False
    try:
        mats = comp.get_materials()
    except Exception:
        return False
    if not mats:
        return False
    for m in mats:
        base = m
        try:
            while isinstance(base, u.MaterialInstance):
                base = base.get_editor_property("parent")
            if base is None or base.get_editor_property("blend_mode") in (u.BlendMode.BLEND_OPAQUE,
                                                                         u.BlendMode.BLEND_MASKED):
                return False
        except Exception:
            return False
    return True


def check():
    """Pass/fail gate for the map (rerun after any map step or a save from another editor): FAIL on any component
    that blocks soldiers or hulls and cannot be seen as solid: hidden, or see-through (the 2026-12-09 invisible-wall
    bug: 132 DOM_Scare_* mist / shaft planes, translucent, on BlockAll)."""
    inventory()
    w = world()
    bad = []
    for a in all_actors(w):
        if isinstance(a, (u.Pawn, u.Controller)) or a.get_actor_label().startswith(ALLOWED_HIDDEN):
            continue
        for c in a.get_components_by_class(u.PrimitiveComponent):
            if isinstance(c, u.LandscapeHeightfieldCollisionComponent) or not _has_body(c):
                continue
            bi, bv = unit_block(c)
            if not (bi or bv):
                continue
            why = "hidden" if not _visible(c, a) else ("see-through" if _see_through(c) else None)
            if why:
                o = u.SystemLibrary.get_component_bounds(c)[0]
                bad.append({"label": a.get_actor_label(), "comp": c.get_name(), "inf": bi, "veh": bv,
                            "x": round(o.x), "y": round(o.y), "why": why})
    print("CHECK %s: %s (%d hidden or see-through unit blockers)" % (w.get_name(), "PASS" if not bad else "FAIL", len(bad)))
    for r in bad[:20]:
        print("   ", r["why"], r["label"], r["comp"], "inf=%s veh=%s" % (r["inf"], r["veh"]), (r["x"], r["y"]))
    return not bad


# ======================================================================================================== raster
AGENTS = (("Character", 35.0), ("LightTank", 120.0), ("MediumTank", 160.0), ("HeavyTank", 200.0))
OBJ_QUERY = None


def navs(w):
    out = {}
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.RecastNavMesh):
        out[a.get_actor_label().replace("RecastNavMesh-", "") or a.get_name()] = a
    if len(out) < 4:                                    # in PIE the labels are gone: match by agent radius
        for a in u.GameplayStatics.get_all_actors_of_class(w, u.RecastNavMesh):
            r = a.get_editor_property("agent_radius")
            for name, ar in AGENTS:
                if abs(r - ar) < 1.0:
                    out[name] = a
    return out


def _ignored_actors(w):
    keep = []
    for a in all_actors(w):
        lab = a.get_actor_label() if hasattr(a, "get_actor_label") else a.get_name()
        if lab.startswith(("DOM_Scare_", "DOM_Fog")) or isinstance(a, (u.Pawn, u.BlockingVolume)):
            keep.append(a)
    return keep


def _hits(w, x, y, ignore):
    global OBJ_QUERY
    if OBJ_QUERY is None:
        OBJ_QUERY = [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1, u.ObjectTypeQuery.OBJECT_TYPE_QUERY2,
                     u.ObjectTypeQuery.OBJECT_TYPE_QUERY4, u.ObjectTypeQuery.OBJECT_TYPE_QUERY6]
    r = u.SystemLibrary.line_trace_multi_for_objects(w, u.Vector(x, y, 6000.0), u.Vector(x, y, -3000.0), OBJ_QUERY, False,
                                                      ignore, u.DrawDebugTrace.NONE, True)
    if isinstance(r, tuple):
        r = r[-1] if isinstance(r[-1], (list, tuple)) else r[0]
    return r or []


def _ground_and_solid(w, x, y, ignore, cache_vis):
    """(landscape z, top z of a visible obstacle standing on it or None, obstacle label)."""
    land, solid, lab = None, None, ""
    for h in _hits(w, x, y, ignore):
        t = h.to_tuple()
        loc, actor, comp = t[4], t[9], t[10]
        if actor is None or comp is None:
            continue
        cls = actor.get_class().get_name()
        if "Landscape" in cls:
            land = loc.z if land is None else max(land, loc.z)
            continue
        key = comp.get_path_name()
        vis = cache_vis.get(key)
        if vis is None:
            vis = _visible(comp, actor) and comp.get_name() != "PathSpline"
            cache_vis[key] = vis
        if not vis:
            continue
        if solid is None or loc.z > solid:
            solid, lab = loc.z, (actor.get_actor_label() if hasattr(actor, "get_actor_label") else actor.get_name())
    return land, solid, lab


def raster(step=100.0, tag=None, region=None, agents=("Character", "LightTank", "MediumTank", "HeavyTank")):
    """Every `step` cm: navmesh per agent, landscape height, the top of any visible obstacle. A cell with no navmesh
    for an agent and no visible obstacle within (agent radius + 1.5 m) and no ground step there is an INVISIBLE
    block for that agent. Clusters are written with the nearest actors."""
    w = world()
    tag = tag or ("pie" if "UEDPIE" in w.get_path_name() else "editor")
    N = navs(w)
    ns = u.NavigationSystemV1.get_navigation_system(w)
    ignore = _ignored_actors(w)
    x0, x1, y0, y1 = region or (-HALF, HALF, -HALF, HALF)
    nx, ny = int((x1 - x0) / step) + 1, int((y1 - y0) / step) + 1
    land = [[None] * ny for _ in range(nx)]
    solid = [[False] * ny for _ in range(nx)]
    solid_lab = {}
    nav = {ag: [[False] * ny for _ in range(nx)] for ag in agents}
    cache = {}
    t0 = time.time()
    ext = u.Vector(step * 0.3, step * 0.3, 260.0)
    for i in range(nx):
        x = x0 + i * step
        for j in range(ny):
            y = y0 + j * step
            gz, sz, lab = _ground_and_solid(w, x, y, ignore, cache)
            land[i][j] = gz
            if sz is not None and (gz is None or sz > gz + 40.0):
                solid[i][j] = True
                solid_lab[(i, j)] = lab
            z = (gz if gz is not None else 0.0)
            for ag in agents:
                hit = ns.project_point_to_navigation(w, u.Vector(x, y, z + 60.0), N[ag], None, ext)
                nav[ag][i][j] = hit is not None and abs(hit.x - x) <= step * 0.3 + 1 and abs(hit.y - y) <= step * 0.3 + 1
    t_scan = time.time() - t0
    n_mesh = _mesh_mask(w, x0, y0, step, nx, ny, land, solid)
    # distance (in cells) to the nearest visible obstacle, by a two-pass chamfer transform
    INF = 10 ** 6
    dist = [[0 if solid[i][j] else INF for j in range(ny)] for i in range(nx)]
    for i in range(nx):
        for j in range(ny):
            d = dist[i][j]
            if i > 0: d = min(d, dist[i - 1][j] + 1)
            if j > 0: d = min(d, dist[i][j - 1] + 1)
            dist[i][j] = d
    for i in range(nx - 1, -1, -1):
        for j in range(ny - 1, -1, -1):
            d = dist[i][j]
            if i < nx - 1: d = min(d, dist[i + 1][j] + 1)
            if j < ny - 1: d = min(d, dist[i][j + 1] + 1)
            dist[i][j] = d

    def step_ground(i, j):
        g = land[i][j]
        if g is None:
            return True
        for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1), (2, 0), (-2, 0), (0, 2), (0, -2)):
            a, b = i + di, j + dj
            if 0 <= a < nx and 0 <= b < ny and land[a][b] is not None and abs(land[a][b] - g) > 70.0 * max(abs(di), abs(dj)):
                return True
        return False

    report = {"tag": tag, "step": step, "region": [x0, x1, y0, y1], "scan_s": round(t_scan), "agents": {}}
    for ag, rad in AGENTS:
        if ag not in agents:
            continue
        pad = int(math.ceil((rad + 150.0) / step))
        bad = [[(not nav[ag][i][j]) and dist[i][j] > pad and not step_ground(i, j) for j in range(ny)] for i in range(nx)]
        seen = [[False] * ny for _ in range(nx)]
        clusters = []
        for i in range(nx):
            for j in range(ny):
                if not bad[i][j] or seen[i][j]:
                    continue
                stack, cells = [(i, j)], []
                seen[i][j] = True
                while stack:
                    a, b = stack.pop()
                    cells.append((a, b))
                    for da, db in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        c, d = a + da, b + db
                        if 0 <= c < nx and 0 <= d < ny and bad[c][d] and not seen[c][d]:
                            seen[c][d] = True
                            stack.append((c, d))
                area = len(cells) * (step / 100.0) ** 2
                # only an edge units meet matters: invisible cells that touch this agent's navmesh
                edge = 0
                for a, b in cells:
                    if any(0 <= a + da < nx and 0 <= b + db < ny and nav[ag][a + da][b + db]
                           for da, db in ((1, 0), (-1, 0), (0, 1), (0, -1), (2, 0), (-2, 0), (0, 2), (0, -2))):
                        edge += 1
                edge_m = edge * step / 100.0
                if area < 2.0 or edge_m < 2.0:
                    continue
                cx = x0 + step * sum(c[0] for c in cells) / len(cells)
                cy = y0 + step * sum(c[1] for c in cells) / len(cells)
                xs = [x0 + step * c[0] for c in cells]
                ys = [y0 + step * c[1] for c in cells]
                clusters.append({"x": round(cx), "y": round(cy), "area_m2": round(area, 1), "edge_m": edge_m,
                                 "box": [round(min(xs)), round(max(xs)), round(min(ys)), round(max(ys))]})
        clusters.sort(key=lambda c: -c["edge_m"])
        navcells = sum(sum(1 for v in row if v) for row in nav[ag])
        report["agents"][ag] = {"nav_cells": navcells, "invisible_m2": round(sum(c["area_m2"] for c in clusters), 1),
                                "edge_m": round(sum(c["edge_m"] for c in clusters), 1),
                                "clusters": clusters}
    _attribute(w, report)
    json.dump(report, open(OUT + "raster_%s.json" % tag, "w"), indent=0)
    json.dump({"nx": nx, "ny": ny, "x0": x0, "y0": y0, "step": step,
               "solid": ["".join("1" if v else "0" for v in row) for row in solid],
               "nav": {ag: ["".join("1" if v else "0" for v in row) for row in nav[ag]] for ag in agents}},
              open(OUT + "raster_%s_grid.json" % tag, "w"))
    print("RASTER %s: %d x %d cells at %d cm, scan %.0f s" % (tag, nx, ny, step, t_scan))
    for ag, r in report["agents"].items():
        print("  %-10s nav cells %7d  invisible blocks %7.1f m2, edge units meet %6.1f m, %d clusters" % (
            ag, r["nav_cells"], r["invisible_m2"], r["edge_m"], len(r["clusters"])))
        for c in r["clusters"][:14]:
            print("     edge %5.1f m %7.1f m2 at (%6d, %6d)  near %s" % (c["edge_m"], c["area_m2"], c["x"], c["y"],
                                                                        c.get("near", [])[:3]))
    return report


SKIP_MESH = ("DOM_Scare_", "DOM_Fog", "DOM_Lane_", "DOM_Decal", "DOM_Ruin_Backdrop")


def _mesh_mask(w, x0, y0, step, nx, ny, land, solid):
    """Mark cells under the footprint of every visible mesh (instances too, collision or not) that stands more than
    40 cm above the ground: a man sees it there even when no trace hits it. Bounding boxes, so lenient."""
    count = 0

    def mark(tf, bmin, bmax):
        nonlocal count
        top = tf.transform_location(u.Vector((bmin.x + bmax.x) / 2, (bmin.y + bmax.y) / 2, bmax.z)).z
        pts = [tf.transform_location(u.Vector(px, py, bmin.z)) for px, py in
               ((bmin.x, bmin.y), (bmax.x, bmin.y), (bmax.x, bmax.y), (bmin.x, bmax.y))]
        xs, ys = [p.x for p in pts], [p.y for p in pts]
        i0, i1 = max(0, int((min(xs) - x0) / step)), min(nx - 1, int((max(xs) - x0) / step) + 1)
        j0, j1 = max(0, int((min(ys) - y0) / step)), min(ny - 1, int((max(ys) - y0) / step) + 1)
        if i1 - i0 > 400 or j1 - j0 > 400:
            return
        inv = tf.inverse()
        for i in range(i0, i1 + 1):
            for j in range(j0, j1 + 1):
                g = land[i][j]
                if g is None or top < g + 40.0 or solid[i][j]:
                    continue
                lp = inv.transform_location(u.Vector(x0 + i * step, y0 + j * step, g))
                if bmin.x - step * 0.5 <= lp.x <= bmax.x + step * 0.5 and bmin.y - step * 0.5 <= lp.y <= bmax.y + step * 0.5:
                    solid[i][j] = True
                    count += 1

    for a in all_actors(w):
        lab = a.get_actor_label() if hasattr(a, "get_actor_label") else a.get_name()
        if lab.startswith(SKIP_MESH) or isinstance(a, (u.Pawn,)) or "Landscape" in a.get_class().get_name():
            continue
        for c in a.get_components_by_class(u.StaticMeshComponent):
            if not _visible(c, a):
                continue
            mesh = c.get_editor_property("static_mesh")
            box = mesh.get_bounding_box()
            bmin, bmax = box.min, box.max
            if isinstance(c, u.InstancedStaticMeshComponent):
                for k in range(c.get_instance_count()):
                    mark(c.get_instance_transform(k, True), bmin, bmax)
            else:
                mark(c.get_world_transform(), bmin, bmax)
    return count


def _nav_relevant_bounds(w):
    """World boxes of everything that can shape the navmesh but draws nothing (nav boxes, breach nav blocks,
    nav modifiers) plus visible actors, for naming a cluster."""
    out = []
    for a in all_actors(w):
        if isinstance(a, (u.Pawn, u.Controller, u.RecastNavMesh)) or "Landscape" in a.get_class().get_name():
            continue
        lab = a.get_actor_label() if hasattr(a, "get_actor_label") else a.get_name()
        for c in a.get_components_by_class(u.SceneComponent):
            nm = c.get_class().get_name()
            if isinstance(c, u.InstancedStaticMeshComponent):
                continue                                   # bounds span every instance
            if isinstance(c, u.PrimitiveComponent):
                if not _affects_nav(c):
                    continue
                o, e, _r = u.SystemLibrary.get_component_bounds(c)
            elif nm == "NavModifierComponent":
                o, e = a.get_actor_bounds(False)[0], a.get_actor_bounds(False)[1]
            else:
                continue
            out.append((o.x - e.x, o.x + e.x, o.y - e.y, o.y + e.y, "%s.%s(%s)" % (lab, c.get_name(), nm)))
    return out


def _attribute(w, report):
    boxes = _nav_relevant_bounds(w)
    for ag, r in report["agents"].items():
        for c in r["clusters"][:400]:
            bx0, bx1, by0, by1 = c["box"]
            hits = [b[4] for b in boxes if b[0] <= bx1 and b[1] >= bx0 and b[2] <= by1 and b[3] >= by0]
            c["near"] = hits[:8]
            c["n_near"] = len(hits)


# ======================================================================================================== sweeps
def sweep_checks(limit=None):
    """A response flag is not a body: sweep a soldier capsule (r 34, half height 88) and a light hull box
    (2.4 x 1.4 x 0.9 m half 120/70/45) across every unit-blocking component found by inventory(), through its centre
    at body height, and report which really stop a unit (hit on that component)."""
    w = world()
    rows = json.load(open(OUT + "inventory.json"))["rows"]
    res = collections.Counter()
    hits_out = []
    for r in rows[:limit]:
        if r["cls"] in ("BlockingVolume",):
            continue
        x, y = r["x"], r["y"]
        land = _hits(w, x, y, [])
        gz = None
        for h in land:
            t = h.to_tuple()
            if t[9] is not None and "Landscape" in t[9].get_class().get_name():
                gz = t[4].z
        gz = gz if gz is not None else r["z"]
        span = max(r["ex"][0], r["ex"][1]) + 200.0
        stopped = []
        for kind, half in (("capsule", None), ("box", u.Vector(120.0, 70.0, 45.0))):
            for dx, dy in ((1, 0), (0, 1)):
                a = u.Vector(x - dx * span, y - dy * span, gz + (92.0 if kind == "capsule" else 60.0))
                b = u.Vector(x + dx * span, y + dy * span, a.z)
                if kind == "capsule":
                    hit = u.SystemLibrary.capsule_trace_single_for_objects(w, a, b, 34.0, 88.0,
                        [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1], False, [], u.DrawDebugTrace.NONE, True)
                else:
                    hit = u.SystemLibrary.box_trace_single_for_objects(w, a, b, half, u.Rotator(0, 0, 0),
                        [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1, u.ObjectTypeQuery.OBJECT_TYPE_QUERY4],
                        False, [], u.DrawDebugTrace.NONE, True)
                if isinstance(hit, tuple):
                    hit = hit[-1] if not isinstance(hit[-1], bool) else hit[0]
                t = hit.to_tuple() if hit is not None else None
                if t and t[0] and t[9] is not None:
                    lab = t[9].get_actor_label() if hasattr(t[9], "get_actor_label") else t[9].get_name()
                    if lab == r["label"]:
                        stopped.append(kind)
                        break
        key = r["label"].rsplit("_", 1)[0] if r["label"].startswith("DOM_Scare") else r["cls"]
        res[(key, tuple(sorted(set(stopped))))] += 1
        if stopped:
            hits_out.append({"label": r["label"], "x": x, "y": y, "stops": sorted(set(stopped))})
    print("SWEEPS:")
    for (k, st), n in sorted(res.items()):
        print("  %4d %-40s stops %s" % (n, k[:40], list(st) or "nothing"))
    json.dump(hits_out, open(OUT + "sweeps_%s.json" % ("pie" if "UEDPIE" in w.get_path_name() else "editor"), "w"), indent=0)
    return hits_out
