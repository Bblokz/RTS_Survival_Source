"""SK_Domruine drive test: real units drive real routes in a play session and every stall is logged.

Run in the throwaway editor (dom_editor_nullrhi.sh) with PIE running and its navmesh built:
    import dom_drive_test as T; T.start(tag)        # spawns, orders, then the editor loop calls T.tick via _defer
The result goes to Saved/SkirmishMaps/Domruine/qa/drive_<tag>.json and is printed (T.summary()).

Units (player 1): Squad_Ger_Mauser (infantry), Panzer38T (light), PanzerIV H (medium), Tiger H1 (heavy). Each class
drives to the destinations its navmesh is meant to reach (nav_report.json "want", south half and its north twin),
from spread start points in the south home court, all at once as in a real game.
A unit has STALLED when it moved less than 1 m in STALL_S seconds while still more than ARRIVE_CM from its goal; a
stall that lasts GIVE_UP_S is STUCK. For every stall: position, whether the spot has navmesh for that class, the
actors within 8 m.
"""
import json
import math
import os
import random
import time

import unreal as u

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/"
OUT = ROOT + "qa/"
CLASSES = {
    "infantry": "/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C",
    "light": "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T.Ger_Vehicle_Panzer38T_C",
    "medium": "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C",
    "heavy": "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C",
}
WANT_INDEX = {"infantry": 0, "light": 1, "medium": 2, "heavy": 3}
AGENT_RADIUS = {"infantry": 35.0, "light": 120.0, "medium": 160.0, "heavy": 200.0}
ARRIVE_CM = {"infantry": 900.0, "light": 1100.0, "medium": 1200.0, "heavy": 1300.0}
HQ_S = (-22600.0, -4500.0)
STALL_S, GIVE_UP_S, MAX_S = 8.0, 40.0, 420.0
SAMPLE_S = 1.0
S = {}


def world():
    return u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()


def _now(w):
    return u.GameplayStatics.get_time_seconds(w)


def _ground(w, x, y):
    hits = u.SystemLibrary.line_trace_multi_for_objects(w, u.Vector(x, y, 6000.0), u.Vector(x, y, -3000.0),
                                                         [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1], False, [],
                                                         u.DrawDebugTrace.NONE, True)
    if isinstance(hits, tuple):
        hits = hits[-1]
    for h in hits or []:
        t = h.to_tuple()
        if t[9] is not None and "Landscape" in t[9].get_class().get_name():
            return t[4].z
    return 0.0


def destinations(max_per_class=None, seed=7):
    """(name, x, y, classes allowed) from the editor nav probe report: rooms, resource nodes and capture points."""
    rep = json.load(open(ROOT + "nav_report.json"))
    out = []
    for row in rep["rows"]:
        x, y = row["spot"] if row.get("spot") else row["at"]
        want = row["want"]
        out.append((row["name"], float(x), float(y), want))
    return out


def _spawn_spots(n, seed):
    rng = random.Random(seed)
    spots = []
    # the south home court round the HQ (x -27000..-18000, y -9500..500), away from the HQ itself
    while len(spots) < n:
        x, y = rng.uniform(-27500, -17500), rng.uniform(-10000, 1000)
        if math.hypot(x - HQ_S[0], y - HQ_S[1]) < 2200:
            continue
        if all(math.hypot(x - a, y - b) > 650 for a, b in spots):
            spots.append((x, y))
    return spots


def _project(w, cls, x, y, z):
    nav = None
    ns = u.NavigationSystemV1.get_navigation_system(w)
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.RecastNavMesh):
        if abs(a.get_editor_property("agent_radius") - AGENT_RADIUS[cls]) < 1.0:
            nav = a
    if nav is None:
        return None, None
    p = ns.project_point_to_navigation(w, u.Vector(x, y, z + 60.0), nav, None, u.Vector(400.0, 400.0, 400.0))
    return p, nav


def start_game(w):
    pc = u.GameplayStatics.get_player_controller(w, 0)
    try:
        pc.pause_game(u.RTSPauseGameOptions.FORCE_UNPAUSE)
    except Exception as e:
        print("unpause:", e)


TEST_CLASS_PREFIXES = ("Squad_Ger_Mauser_C", "Ger_Inf_Mauser_C", "Ger_Vehicle_Panzer38T_C", "Ger_Vehicle_PanzerIV_H_C",
                       "Ger_Vehicle_TigerH1_C", "Ger_Turret_PZ38T_C", "Ger_Turret_PanzerIV_", "Ger_Turret_Tiger_H1_C",
                       "Ger_Weapon_PanzerFaust_C")


def clear_test_units(w=None):
    """Remove every unit of a test class (and its turret / weapon) before a run: a stuck unit from an earlier run that
    was never destroyed parks in a gate and fails every later test through it (seen 2026-12-09)."""
    w = w or world()
    n = 0
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor):
        if a.get_class().get_name().startswith(TEST_CLASS_PREFIXES) and u.SystemLibrary.is_valid(a):
            a.destroy_actor()
            n += 1
    if n:
        print("cleared %d leftover test actors" % n)
    return n


def start(tag, classes=("infantry", "light", "medium", "heavy"), per_class=12, seed=3, only=None):
    """only: list of destination names (else per_class destinations each, spread over the map)."""
    w = world()
    if w is None:
        raise RuntimeError("no PIE world")
    start_game(w)
    clear_test_units(w)
    dests = destinations()
    rng = random.Random(seed)
    plan = []
    for cls in classes:
        allowed = [d for d in dests if d[3][WANT_INDEX[cls]] == "1" and (only is None or d[0] in only)]
        rng.shuffle(allowed)
        for d in allowed[:per_class if only is None else len(allowed)]:
            plan.append((cls, d))
    spots = _spawn_spots(len(plan), seed)
    units = []
    for (cls, (name, gx, gy, want)), (sx, sy) in zip(plan, spots):
        klass = u.load_class(None, CLASSES[cls])
        sz = _ground(w, sx, sy)
        p, nav = _project(w, cls, sx, sy, sz)
        if p is None:
            print("no nav for %s at (%d, %d)" % (cls, sx, sy))
            continue
        yaw = math.degrees(math.atan2(gy - sy, gx - sx))
        actor = u.MissionMapTestLibrary.map_test_spawn_actor(w, klass, u.Vector(p.x, p.y, p.z + 120.0),
                                                             u.Rotator(0.0, 0.0, yaw))
        if actor is None:
            print("spawn failed %s" % cls)
            continue
        gz = _ground(w, gx, gy)
        goal, _ = _project(w, cls, gx, gy, gz)
        units.append({"cls": cls, "dest": name, "actor": actor, "start": (p.x, p.y), "goal_xy": (gx, gy),
                      "goal": (goal.x, goal.y, goal.z) if goal else (gx, gy, gz), "ordered": False,
                      "soldiers": [], "track": [], "stalls": [], "arrived_at": None, "stuck": False})
    S.clear()
    S.update({"tag": tag, "units": units, "t0": None, "spawned_wall": time.time(), "last_sample": -1.0,
              "nav": {}, "done": False})
    for cls in classes:
        S["nav"][cls] = _project(w, cls, 0, 0, 0)[1]
    print("spawned %d units: %s" % (len(units), {c: sum(1 for x in units if x["cls"] == c) for c in classes}))
    return len(units)


def _claim_soldiers(w, units):
    """Each soldier goes to exactly one squad: the nearest squad actor (soldiers spawn round their squad)."""
    squads = [un for un in units if un["cls"] == "infantry"]
    for un in squads:
        un["soldiers"] = []
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.Character):
        l = a.get_actor_location()
        best, bd = None, 1500.0
        for un in squads:
            d = (un["actor"].get_actor_location() - l).length()
            if d < bd:
                best, bd = un, d
        if best is not None:
            best["soldiers"].append(a)


def _order(unit):
    g = unit["goal"]
    try:
        err = unit["actor"].move_to_location(u.Vector(g[0], g[1], g[2]), True, u.Rotator(0, 0, 0), False)
    except Exception as e:
        err = "EXC %s" % e
    unit["order_result"] = str(err)
    unit["ordered"] = True


def _bodies(unit):
    if unit["cls"] == "infantry":
        alive = [s for s in unit["soldiers"] if s is not None and u.SystemLibrary.is_valid(s)]
        return alive
    return [unit["actor"]] if u.SystemLibrary.is_valid(unit["actor"]) else []


def _near_actors(w, x, y, z, r=800.0):
    names = []
    for a in u.SystemLibrary.sphere_overlap_actors(w, u.Vector(x, y, z), r, [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1,
                                                   u.ObjectTypeQuery.OBJECT_TYPE_QUERY2, u.ObjectTypeQuery.OBJECT_TYPE_QUERY6],
                                                   None, []) or []:
        lab = a.get_actor_label() if hasattr(a, "get_actor_label") else a.get_name()
        if lab.startswith(("DOM_Inst_", "Landscape")) or "Landscape" in a.get_class().get_name():
            continue
        names.append(lab)
    return sorted(set(names))[:10]


def _on_nav(w, cls, x, y, z):
    nav = S["nav"].get(cls)
    if nav is None:
        return None
    ns = u.NavigationSystemV1.get_navigation_system(w)
    p = ns.project_point_to_navigation(w, u.Vector(x, y, z), nav, None, u.Vector(30.0, 30.0, 300.0))
    return p is not None and math.hypot(p.x - x, p.y - y) < 40.0


def tick():
    """Called every editor tick by the server's _defer. Returns True when the test is over."""
    w = world()
    if w is None:
        S["done"] = True
        S["aborted"] = "PIE ended"
        return True
    now = _now(w)
    units = S["units"]
    if S["t0"] is None:
        # squads spawn their soldiers a moment after the squad actor: wait, then claim them and order everyone
        if time.time() - S["spawned_wall"] < 6.0:
            return False
        _claim_soldiers(w, units)
        for un in units:
            _order(un)
        S["t0"] = now
        S["last_sample"] = now
        return False
    if now - S["last_sample"] < SAMPLE_S:
        return False
    S["last_sample"] = now
    t = now - S["t0"]
    active = 0
    for un in units:
        if un["arrived_at"] is not None or un["stuck"]:
            continue
        bodies = _bodies(un)
        if not bodies:
            un["stuck"] = True
            un["why"] = "dead or gone"
            continue
        locs = [b.get_actor_location() for b in bodies]
        cx, cy, cz = sum(l.x for l in locs) / len(locs), sum(l.y for l in locs) / len(locs), sum(l.z for l in locs) / len(locs)
        gx, gy = un["goal"][0], un["goal"][1]
        dist = math.hypot(cx - gx, cy - gy)
        un["track"].append((round(t, 1), round(cx), round(cy), round(dist)))
        arrive = S.get("arrive_override") or ARRIVE_CM[un["cls"]]
        inside = sum(1 for l in locs if math.hypot(l.x - gx, l.y - gy) < arrive)
        if dist < arrive or inside * 2 > len(locs):
            un["arrived_at"] = round(t, 1)
            continue
        active += 1
        # stalled: the centre moved less than 1 m over the last STALL_S seconds
        back = [p for p in un["track"] if p[0] <= t - STALL_S]
        if not back:
            continue
        ref = back[-1]
        moved = math.hypot(cx - ref[1], cy - ref[2])
        cur = un["stalls"][-1] if un["stalls"] and un["stalls"][-1]["end"] is None else None
        if moved < 100.0:
            if cur is None:
                un["stalls"].append({"t": round(t - STALL_S, 1), "end": None, "x": round(cx), "y": round(cy),
                                     "on_nav": _on_nav(w, un["cls"], cx, cy, cz + 50.0), "dist_m": round(dist / 100.0),
                                     "near": _near_actors(w, cx, cy, cz)})
            elif t - cur["t"] > GIVE_UP_S:
                un["stuck"] = True
                cur["end"] = "stuck"
        elif cur is not None:
            cur["end"] = round(t, 1)
    if active == 0 or t > MAX_S:
        S["done"] = True
        S["game_s"] = round(t, 1)
        summary(write=True)
        return True
    return False


def summary(write=False):
    units = S["units"]
    res = {"tag": S["tag"], "game_s": S.get("game_s"), "classes": {}, "units": []}
    for un in units:
        c = res["classes"].setdefault(un["cls"], {"n": 0, "arrived": 0, "stuck": 0, "timeout": 0, "stalls": 0,
                                                  "stall_s": 0.0, "time_sum": 0.0})
        c["n"] += 1
        stall_s = sum(((s["end"] if isinstance(s["end"], float) else (S.get("game_s") or 0)) - s["t"]) for s in un["stalls"])
        c["stalls"] += len(un["stalls"])
        c["stall_s"] += stall_s
        if un["arrived_at"] is not None:
            c["arrived"] += 1
            c["time_sum"] += un["arrived_at"]
        elif un["stuck"]:
            c["stuck"] += 1
        else:
            c["timeout"] += 1
        res["units"].append({k: v for k, v in un.items() if k not in ("actor", "soldiers", "track")} |
                            {"n_soldiers": len(un["soldiers"]), "path": un["track"][::5]})
    for c in res["classes"].values():
        c["mean_arrival_s"] = round(c["time_sum"] / c["arrived"], 1) if c["arrived"] else None
        c["stall_s"] = round(c["stall_s"], 1)
        del c["time_sum"]
    if write:
        json.dump(res, open(OUT + "drive_%s.json" % S["tag"], "w"), indent=1, default=str)
    print("DRIVE %s after %s game s" % (S["tag"], res["game_s"]))
    for cls, c in res["classes"].items():
        print("  %-9s %2d units: arrived %2d, stuck %2d, timeout %2d | stalls %3d (%5.0f s) | mean arrival %s s" % (
            cls, c["n"], c["arrived"], c["stuck"], c["timeout"], c["stalls"], c["stall_s"], c["mean_arrival_s"]))
    for un in res["units"]:
        for s in un["stalls"]:
            print("    %-8s -> %-22s stall t=%5.1f end=%-6s at (%6d, %6d) nav=%s %3d m to go near %s" % (
                un["cls"], un["dest"][:22], s["t"], s["end"], s["x"], s["y"], s["on_nav"], s["dist_m"], s["near"][:5]))
    return res


# ======================================================================================================== gate runs
def gate_pairs(cls, ids=None, side=1.0, off=1600.0, clear=375.0, along=0.0, exclude=()):
    """(cls, start, goal, name) across every gate of the given clear width (or ids), from one side to the other:
    perpendicular to the wall line the gate cuts, `off` cm out on each side."""
    L = json.load(open(ROOT + "terrain/DOM_layout.json"))
    walls = [p for p in L["paths"] if p["kind"] == "wall"]
    out = []
    for g in L["gates"]:
        if (ids and g["id"] not in ids) or (not ids and abs(g["clear"] - clear) > 1.0) or                 any(g["id"].startswith(e) for e in exclude):
            continue
        gx, gy = g["x"], g["y"]
        best = None
        for w in walls:
            for p, q in zip(w["points"], w["points"][1:]):
                ln = math.hypot(q[0] - p[0], q[1] - p[1])
                if ln < 1.0:
                    continue
                ux, uy = (q[0] - p[0]) / ln, (q[1] - p[1]) / ln
                s = (gx - p[0]) * ux + (gy - p[1]) * uy
                d = abs(-(gx - p[0]) * uy + (gy - p[1]) * ux)
                if -50 < s < ln + 50 and (best is None or d < best[0]):
                    best = (d, ux, uy)
        if best is None or best[0] > 200:
            continue
        nx, ny = -best[2] * side, best[1] * side
        ax, ay = best[1] * along * side, best[2] * along * side      # along the wall: the start sits beside the gate
        out.append((cls, (gx - nx * off + ax, gy - ny * off + ay), (gx + nx * off, gy + ny * off),
                    "%s_%s%s" % (g["id"], "ab" if side > 0 else "ba", "_turn" if along else "")))
    return out


def start_pairs(tag, pairs):
    """Spawn one unit per (cls, start, goal, name) and order it; T.tick drives the rest."""
    w = world()
    start_game(w)
    clear_test_units(w)
    units = []
    for cls, (sx, sy), (gx, gy), name in pairs:
        klass = u.load_class(None, CLASSES[cls])
        p, nav = _project(w, cls, sx, sy, _ground(w, sx, sy))
        goal, _ = _project(w, cls, gx, gy, _ground(w, gx, gy))
        if p is None or goal is None:
            print("no nav for %s %s" % (cls, name))
            continue
        yaw = math.degrees(math.atan2(gy - sy, gx - sx))
        actor = u.MissionMapTestLibrary.map_test_spawn_actor(w, klass, u.Vector(p.x, p.y, p.z + 120.0), u.Rotator(0.0, 0.0, yaw))
        if actor is None:
            continue
        units.append({"cls": cls, "dest": name, "actor": actor, "start": (p.x, p.y), "goal_xy": (gx, gy),
                      "goal": (goal.x, goal.y, goal.z), "ordered": False, "soldiers": [], "track": [], "stalls": [],
                      "arrived_at": None, "stuck": False})
    S.clear()
    S.update({"tag": tag, "units": units, "t0": None, "spawned_wall": time.time(), "last_sample": -1.0, "nav": {},
              "done": False, "arrive_override": 350.0})
    for cls in set(p[0] for p in pairs):
        S["nav"][cls] = _project(w, cls, 0, 0, 0)[1]
    print("%s: spawned %d" % (tag, len(units)))
    return len(units)


def destroy_units():
    for un in S.get("units", []):
        for a in [un["actor"]] + list(un.get("soldiers", [])):
            # A unit that died or was cleaned up leaves a stale wrapper that IsValid itself cannot take.
            try:
                if a is not None and u.SystemLibrary.is_valid(a):
                    a.destroy_actor()
            except (TypeError, RuntimeError):
                pass
