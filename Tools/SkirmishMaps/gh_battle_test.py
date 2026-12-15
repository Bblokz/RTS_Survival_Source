"""SK_Greenhouse battle test: formations of real units march through the map's corridors and fight each other.

Run in a throwaway editor on SK_Greenhouse (never saves the map):
    GH_CMD_DIR=.../cmd_ghb sh gh_editor_nullrhi.sh
    python gh_cmd.py --timeout 7200 -c "import gh_battle_test as B; _defer = B.run('b1')"
    (B.run(tag, only=[...], swap=True, mirror="ger"): swap = the German force starts east, mirror = both sides one faction)
Starts a play session itself, removes the map's skirmish AI (and anything it spawned), then plays every scenario in
turn: a German force (player 1) from the west staging point and a Soviet force (player 2) from the east one, both
attack-moving through the same corridor waypoint to the other side's staging point. Units are cleared between
scenarios. Result: Saved/SkirmishMaps/Greenhouse/battle/battle_<tag>.json (+ printed summary);
gh_battle_report.py draws the tracks, fights and jams on the plan.

Per scenario it logs, every second, each unit's centre and health. From that: first contact (where, when, at what
range), every hit (victim position), deaths, a JAM when a unit stands still (< 1 m in 8 s) with no enemy within 90 m
and no damage taken (path or crowding trouble, with the actors near it), arrivals, and the outcome (survivors and
health left per side).
"""
import json
import math
import os
import time

import unreal as u

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
OUT = ROOT + "battle/"
GV = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
SQ = "/Game/RTS_Survival/Blueprints/Squads/"


def _c(path):
    return path + "." + path.rsplit("/", 1)[1] + "_C"


FACTION = {
    "ger": {"medium": _c(GV + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H"),
            "heavy": _c(GV + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1"),
            "light": _c(GV + "Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T"),
            "infantry": _c(SQ + "Ger/Squad_Ger_Mauser")},
    "rus": {"medium": _c(GV + "Rus_Medium/T34/Rus_Vehicle_T3485_Soviet"),
            "heavy": _c(GV + "Rus_Heavy/IS-1And-2/Rus_Vehicle_IS-2_Soviet"),
            "light": _c(GV + "Rus_Light/T70/Rus_Vehicle_T-70_Soviet"),
            "infantry": _c(SQ + "Rus/Rus_Squad_Mosin_Soviet")},
}
SIDE_OWNER = {"west": 1, "east": 2}   # the west force is the human player (1), the east force the AI player (2)
# formation: rows front to back, each row a list of unit classes (lateral spacing ROW_GAP, row depth ROW_DEPTH)
FORMATIONS = {
    "armour": [["medium", "heavy", "medium"], ["medium", "medium"]],
    "combined": [["medium", "light", "medium"], ["infantry", "infantry", "infantry"]],
    "infantry": [["infantry", "infantry", "infantry"], ["infantry", "infantry"]],
}
ROW_GAP, ROW_DEPTH = 950.0, 1300.0
# corridors: waypoints from west to east (the east force uses them reversed). Staging points stand on the
# maintenance aisle in front of each HQ, outside the start halls' gate baffles.
STAGE = {"west": (3500.0, -15800.0), "east": (3500.0, 15800.0)}
CORRIDORS = {
    "north": [(16200.0, -6000.0), (17900.0, 0.0), (16200.0, 6000.0)],     # nursery approach, shared expansion, lab
    "centre": [(3200.0, -6400.0), (2500.0, 0.0), (3200.0, 6400.0)],       # maintenance aisle through the dome
    "south": [(-18300.0, -8500.0), (-21000.0, 1000.0), (-21700.0, 5800.0)],  # southern gallery, boiler floor lane
}
AGENT_RADIUS = {"infantry": 35.0, "light": 120.0, "medium": 160.0, "heavy": 200.0}
ARRIVE_CM = {"infantry": 1000.0, "light": 1200.0, "medium": 1300.0, "heavy": 1400.0}
STALL_S, JAM_ENEMY_CM, SAMPLE_S = 8.0, 9000.0, 1.0      # 90 m: tanks stand still to shoot from range
MAX_S, QUIET_S = 330.0, 70.0
LEG_REACH = 1800.0
UNIT_PREFIXES = ("Squad_Ger_Mauser_C", "Ger_Inf_Mauser", "Ger_Vehicle_", "Ger_Turret_", "Rus_Vehicle_", "Rus_Turret",
                 "Rus_Squad_Mosin", "Rus_Inf_", "Ger_Weapon_PanzerFaust")
S = {}


def les():
    return u.get_editor_subsystem(u.LevelEditorSubsystem)


def world():
    return u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()


def now(w):
    return u.GameplayStatics.get_time_seconds(w)


def scenarios(only=None, swap=False, mirror=None, ai_west=False):
    out = []
    for corr in CORRIDORS:
        for form in FORMATIONS:
            name = "%s_%s%s%s%s" % (corr, form, "_swap" if swap else "", "_mirror" if mirror else "",
                                    "_aiwest" if ai_west else "")
            if only and name not in only and name.replace("_swap", "").replace("_mirror", "") not in only:
                continue
            west, east = ("rus", "ger") if swap else ("ger", "rus")
            if mirror:                                     # both sides the same faction: only the map differs
                west = east = mirror
            out.append({"name": name, "corridor": corr, "formation": form, "west": west, "east": east,
                        "ai_west": ai_west})
    return out


# ------------------------------------------------------------------------------------------------- world helpers
def ground(w, x, y):
    hits = u.SystemLibrary.line_trace_multi_for_objects(w, u.Vector(x, y, 8000.0), u.Vector(x, y, -4000.0),
                                                         [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1], False, [],
                                                         u.DrawDebugTrace.NONE, True)
    if isinstance(hits, tuple):
        hits = hits[-1]
    for h in hits or []:
        t = h.to_tuple()
        if t[9] is not None and "Landscape" in t[9].get_class().get_name():
            return t[4].z
    return 0.0


def navmesh(w, cls):
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.RecastNavMesh):
        if abs(a.get_editor_property("agent_radius") - AGENT_RADIUS[cls]) < 1.0:
            return a
    return None


def project(w, cls, x, y, reach=600.0):
    nav = S["nav"].get(cls)
    if nav is None:
        return None
    ns = u.NavigationSystemV1.get_navigation_system(w)
    return ns.project_point_to_navigation(w, u.Vector(x, y, ground(w, x, y) + 60.0), nav, None,
                                          u.Vector(reach, reach, 600.0))


def rts(actor):
    try:
        return actor.get_component_by_class(u.RTSComponent)
    except Exception:
        return None


def owner_of(actor):
    c = rts(actor)
    return c.get_owning_player() if c is not None else None


def set_owner(actor, player):
    c = rts(actor)
    if c is not None and c.get_owning_player() != player:
        c.set_owning_player_runtime(player)
    return c is not None


def health(actor):
    try:
        hc = actor.get_component_by_class(u.HealthComponent)
        return float(hc.get_editor_property("current_health")) if hc is not None else None
    except Exception:
        return None


def alive(a):
    try:
        if a is None or not u.SystemLibrary.is_valid(a):
            return False
    except (TypeError, RuntimeError):
        return False
    hp = health(a)
    return hp is None or hp > 0.0


def clear_units(w):
    """Every unit of a test class (and its turrets / weapons), plus the map's skirmish AI and whatever it spawned."""
    n = 0
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor):
        try:
            name = a.get_class().get_name()
        except Exception:
            continue
        kill = name.startswith(UNIT_PREFIXES) or "SkirmishEnemyController" in name or "SkirmishAI" in name
        kill = kill or name.startswith("Env_Dest_")       # wrecks of earlier battles (they filled the staging points)
        if not kill and rts(a) is not None and owner_of(a) in (1, 2):
            kill = True                                   # the AI's HQ and trucks, the player's start units
        if kill:
            try:
                a.destroy_actor()
                n += 1
            except Exception:
                pass
    return n


def near_actors(w, x, y, z, r=900.0):
    names = []
    for a in u.SystemLibrary.sphere_overlap_actors(w, u.Vector(x, y, z + 100.0), r,
                                                   [u.ObjectTypeQuery.OBJECT_TYPE_QUERY1, u.ObjectTypeQuery.OBJECT_TYPE_QUERY2,
                                                    u.ObjectTypeQuery.OBJECT_TYPE_QUERY6], None, []) or []:
        try:
            lab = a.get_actor_label() if hasattr(a, "get_actor_label") else a.get_name()
            if "Landscape" in a.get_class().get_name():
                continue
            names.append(lab)
        except Exception:
            pass
    return sorted(set(names))[:12]


# ------------------------------------------------------------------------------------------------- scenario setup
def _rot(dx, dy):
    ln = math.hypot(dx, dy) or 1.0
    return dx / ln, dy / ln


def formation_slots(form, sx, sy, fx, fy):
    """(cls, lateral offset, x, y) per unit: rows across the facing (fx, fy), front row nearest the enemy."""
    px, py = -fy, fx
    out = []
    for r, row in enumerate(FORMATIONS[form]):
        for k, cls in enumerate(row):
            lat = (k - (len(row) - 1) / 2.0) * ROW_GAP
            back = r * ROW_DEPTH
            out.append((cls, lat, sx + px * lat - fx * back, sy + py * lat - fy * back))
    return out


def setup(sc):
    w = world()
    clear_units(w)
    units = []
    for side in ("west", "east"):
        fac = sc[side]
        pts = list(CORRIDORS[sc["corridor"]])
        if side == "east":
            pts.reverse()
        route = pts + [STAGE["east" if side == "west" else "west"]]
        sx, sy = STAGE[side]
        fx, fy = _rot(route[0][0] - sx, route[0][1] - sy)
        for cls, lat, x, y in formation_slots(sc["formation"], sx, sy, fx, fy):
            p = project(w, cls, x, y)
            if p is None:
                print("BATTLE %s: no %s navmesh at (%.0f, %.0f)" % (sc["name"], cls, x, y))
                continue
            klass = u.load_class(None, FACTION[fac][cls])
            actor = u.MissionMapTestLibrary.map_test_spawn_actor(w, klass, u.Vector(p.x, p.y, p.z + 120.0),
                                                                 u.Rotator(0.0, 0.0, math.degrees(math.atan2(fy, fx))))
            if actor is None:
                print("BATTLE %s: spawn failed %s %s" % (sc["name"], fac, cls))
                continue
            owner0 = owner_of(actor)
            set_owner(actor, SIDE_OWNER[side])
            units.append({"side": side, "fac": fac, "cls": cls, "lat": lat, "actor": actor, "route": route,
                          "owner0": owner0, "soldiers": [], "track": [], "hp0": None, "hits": [], "jams": [],
                          "dead_at": None, "arrived_at": None, "order": [], "leg": 0})
    S["units"] = units
    S["spawned_wall"] = time.time()
    S["t0"] = None
    S["last"] = -1.0
    S["contact"] = None
    S["last_hit"] = None
    print("BATTLE %s: spawned %d (%s)" % (sc["name"], len(units),
                                         ", ".join("%s %s owner %s->%s" % (x["fac"], x["cls"], x["owner0"], owner_of(x["actor"]))
                                                   for x in units[:2] + units[-2:])))


def own_soldiers(w):
    """Give every soldier near a test squad its side's owner as soon as it exists. A squad's soldiers spawn with the
    Blueprint's default owner (German = player 1); in a mirror run the east German squads stood for 6 s as player-1
    soldiers beside their own player-2 tanks and killed them at the staging point (run r2m, 2026-12-12)."""
    squads = [x for x in S["units"] if x["cls"] == "infantry"]
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.Character):
        l = a.get_actor_location()
        best, bd = None, 1500.0
        for x in squads:
            try:
                d = (x["actor"].get_actor_location() - l).length()
            except Exception:
                continue
            if d < bd:
                best, bd = x, d
        if best is not None:
            set_owner(a, SIDE_OWNER[best["side"]])


def claim_soldiers(w):
    squads = [x for x in S["units"] if x["cls"] == "infantry"]
    for a in u.GameplayStatics.get_all_actors_of_class(w, u.Character):
        l = a.get_actor_location()
        best, bd = None, 1500.0
        for x in squads:
            try:
                d = (x["actor"].get_actor_location() - l).length()
            except Exception:
                continue
            if d < bd:
                best, bd = x, d
        if best is not None:
            best["soldiers"].append(a)
            set_owner(a, SIDE_OWNER[best["side"]])


def leg_goal(un, k):
    """Leg k's goal: the route point, the unit keeping its lateral slot across the leg (tighter through the corridor)."""
    w = world()
    x, y = un["route"][k]
    if k == 0:
        l = un["actor"].get_actor_location()
        prev = (l.x, l.y)
    else:
        prev = un["route"][k - 1]
    fx, fy = _rot(x - prev[0], y - prev[1])
    lat = un["lat"] * (0.4 if k < len(un["route"]) - 1 else 1.0)
    tx, ty = x - fy * lat, y + fx * lat
    p = project(w, un["cls"], tx, ty, 900.0) or project(w, un["cls"], x, y, 1500.0)
    return (p if p is not None else u.Vector(tx, ty, ground(w, tx, ty))), math.degrees(math.atan2(fy, fx))


def give_orders(un, k=0):
    """Attack-move one leg at a time (a squad drops orders queued behind an attack-move): the next leg is given when
    the unit's centre comes within LEG_REACH of this one's goal (sample())."""
    goal, yaw = leg_goal(un, k)
    try:
        err = un["actor"].attack_move_to_location(goal, True, u.Rotator(0.0, 0.0, yaw), False)
    except Exception as e:
        err = "EXC %s" % e
    un.setdefault("order", []).append(str(err))
    un["leg"] = k
    un["leg_goal"] = (goal.x, goal.y)
    un["goal"] = un.get("final") or un["leg_goal"]
    if k == len(un["route"]) - 1:
        un["goal"] = un["leg_goal"]


def bodies(un):
    if un["cls"] == "infantry":
        return [s for s in un["soldiers"] if alive(s)]
    return [un["actor"]] if alive(un["actor"]) else []


def hp_of(un):
    if un["cls"] == "infantry":
        return sum(max(0.0, health(s) or 0.0) for s in un["soldiers"] if alive(s))
    return max(0.0, health(un["actor"]) or 0.0) if alive(un["actor"]) else 0.0


# ------------------------------------------------------------------------------------------------- the loop
VISION_TAG = "IsInEnemyVision"    # DeveloperSettings TagUnitInEnemyVision


def tag_seen():
    """The enemy's sight is the fog-of-war tag on player units, which a -nullrhi editor never sets (the fog runs on
    the GPU): Soviet units could not see the Germans and barely fired (run r1, 2026-12-11). Tag every player-1 test
    body every sample, as the vehicle duel bench does, so both sides see each other alike."""
    for un in S["units"]:
        if SIDE_OWNER[un["side"]] != 1:
            continue
        for a in [un["actor"]] + list(un["soldiers"]):
            try:
                if a is None or not u.SystemLibrary.is_valid(a):
                    continue
                tags = list(a.get_editor_property("tags"))
                if VISION_TAG not in [str(x) for x in tags]:
                    tags.append(VISION_TAG)
                    a.set_editor_property("tags", tags)
            except Exception:
                pass


def sample(w, t, sc):
    tag_seen()
    pos = {}
    for un in S["units"]:
        bs = bodies(un)
        if not bs:
            if un["dead_at"] is None:
                un["dead_at"] = round(t, 1)
                last = un["track"][-1] if un["track"] else None
                un["dead_xy"] = (last[1], last[2]) if last else None
            continue
        ls = [b.get_actor_location() for b in bs]
        cx, cy, cz = sum(l.x for l in ls) / len(ls), sum(l.y for l in ls) / len(ls), sum(l.z for l in ls) / len(ls)
        pos[id(un)] = (cx, cy, cz)
        hp = hp_of(un)
        if un["hp0"] is None:
            un["hp0"] = hp
        prev_hp = un["track"][-1][3] if un["track"] else hp
        un["track"].append((round(t, 1), round(cx), round(cy), round(hp, 1), len(bs)))
        if hp < prev_hp - 0.5:
            un["hits"].append((round(t, 1), round(cx), round(cy), round(prev_hp - hp, 1)))
            S["last_hit"] = t
            if S["contact"] is None:
                S["contact"] = {"t": round(t, 1), "x": round(cx), "y": round(cy), "victim": "%s %s %s" % (un["side"], un["fac"], un["cls"])}
    enemies = {side: [pos[id(x)] for x in S["units"] if x["side"] != side and id(x) in pos] for side in ("west", "east")}
    for un in S["units"]:
        if id(un) not in pos or un["arrived_at"] is not None:
            continue
        cx, cy, cz = pos[id(un)]
        if un["leg"] < len(un["route"]) - 1:
            lx, ly = un["leg_goal"]
            if math.hypot(cx - lx, cy - ly) < LEG_REACH:
                give_orders(un, un["leg"] + 1)
        gx, gy = un["final"]
        if math.hypot(cx - gx, cy - gy) < ARRIVE_CM[un["cls"]]:
            un["arrived_at"] = round(t, 1)
            continue
        back = [p for p in un["track"] if p[0] <= t - STALL_S]
        if not back:
            continue
        ref = back[-1]
        moved = math.hypot(cx - ref[1], cy - ref[2])
        foe = min((math.hypot(cx - a, cy - b) for a, b, _ in enemies[un["side"]]), default=1e9)
        hurt = any(h[0] > t - STALL_S for h in un["hits"])
        cur = un["jams"][-1] if un["jams"] and un["jams"][-1]["end"] is None else None
        if moved < 100.0 and foe > JAM_ENEMY_CM and not hurt:
            if cur is None:
                un["jams"].append({"t": round(t - STALL_S, 1), "end": None, "x": round(cx), "y": round(cy),
                                   "near": near_actors(w, cx, cy, cz)})
        elif cur is not None:
            cur["end"] = round(t, 1)
    return pos


def outcome(sc, t):
    res = {"name": sc["name"], "corridor": sc["corridor"], "formation": sc["formation"], "west": sc["west"],
           "east": sc["east"], "game_s": round(t, 1), "contact": S["contact"], "sides": {}, "units": []}
    for side in ("west", "east"):
        us = [x for x in S["units"] if x["side"] == side]
        hp0 = sum(x["hp0"] or 0.0 for x in us)
        hp1 = sum(x["track"][-1][3] if x["track"] and x["dead_at"] is None else 0.0 for x in us)
        res["sides"][side] = {"fac": sc[side], "units": len(us), "alive": sum(1 for x in us if x["dead_at"] is None),
                              "arrived": sum(1 for x in us if x["arrived_at"] is not None),
                              "hp_left": round(hp1 / hp0, 3) if hp0 else None,
                              "jams": sum(len(x["jams"]) for x in us),
                              "first_hit_taken": min((x["hits"][0][0] for x in us if x["hits"]), default=None)}
    for x in S["units"]:
        res["units"].append({"side": x["side"], "fac": x["fac"], "cls": x["cls"], "owner0": x["owner0"],
                             "order": x["order"], "legs_done": x.get("leg"), "hp0": x["hp0"], "dead_at": x["dead_at"], "dead_xy": x.get("dead_xy"),
                             "arrived_at": x["arrived_at"], "hits": x["hits"], "jams": x["jams"],
                             "n_soldiers": len(x["soldiers"]), "track": x["track"][::2]})
    w_, e_ = res["sides"]["west"], res["sides"]["east"]
    res["winner"] = ("west" if (w_["hp_left"] or 0) > (e_["hp_left"] or 0) + 0.1 else
                     "east" if (e_["hp_left"] or 0) > (w_["hp_left"] or 0) + 0.1 else "even")
    return res


def tick():
    w = world()
    ph = S["phase"]
    if ph == "pie":
        if w is not None and not S.get("asked"):
            les().editor_request_end_play()
            return False
        if not S.get("asked"):
            les().editor_request_begin_play()
            S["asked"], S["wait"] = True, 0
            return False
        S["wait"] += 1
        if w is None:
            if S["wait"] > 6000:
                raise RuntimeError("PIE never started")
            return False
        if S["wait"] < 120:
            return False
        if u.GameplayStatics.is_game_paused(w):
            u.GameplayStatics.set_game_paused(w, False)
        try:
            u.GameplayStatics.get_player_controller(w, 0).pause_game(u.RTSPauseGameOptions.FORCE_UNPAUSE)
        except Exception:
            pass
        S["nav"] = {c: navmesh(w, c) for c in AGENT_RADIUS}
        ready = all(project(w, c, *STAGE[side]) is not None for c in AGENT_RADIUS for side in STAGE)
        if not ready:                                   # nav tiles arrive a moment after the play session starts
            if S["wait"] > 9000:
                raise RuntimeError("navmesh never answered at the staging points")
            return False
        print("BATTLE PIE up; navmeshes %s; cleared %d actors" % ({c: n is not None for c, n in S["nav"].items()}, clear_units(w)))
        S["phase"], S["k"] = "setup", 0
        return False
    if w is None:
        S["results"].append({"aborted": "PIE ended"})
        return finish()
    if ph == "setup":
        if S["k"] >= len(S["list"]):
            return finish()
        setup(S["list"][S["k"]])
        S["phase"] = "wait_squads"
        return False
    if ph == "wait_squads":
        own_soldiers(w)
        if time.time() - S["spawned_wall"] < 6.0:
            return False
        claim_soldiers(w)
        for un in S["units"]:
            un["order"] = []
            fg, _ = leg_goal(un, len(un["route"]) - 1)
            un["final"] = (fg.x, fg.y)
            give_orders(un, 0)
        S["t0"] = now(w)
        S["phase"] = "fight"
        return False
    if ph == "fight":
        t = now(w) - S["t0"]
        if t - S["last"] < SAMPLE_S:
            return False
        S["last"] = t
        sc = S["list"][S["k"]]
        pos = sample(w, t, sc)
        sides_alive = {x["side"] for x in S["units"] if id(x) in pos}
        moving = [x for x in S["units"] if id(x) in pos and x["arrived_at"] is None]
        quiet = S["last_hit"] is not None and t - S["last_hit"] > QUIET_S
        if len(sides_alive) < 2 or not moving or t > MAX_S or (quiet and t > 120.0):
            res = outcome(sc, t)
            S["results"].append(res)
            print_one(res)
            json.dump(S["results"], open(OUT + "battle_%s.json" % S["tag"], "w"), indent=1, default=str)
            clear_units(w)
            S["k"] += 1
            S["phase"] = "setup"
        return False
    return False


def finish():
    json.dump(S["results"], open(OUT + "battle_%s.json" % S["tag"], "w"), indent=1, default=str)
    print("BATTLE done: %d scenarios -> %s" % (len(S["results"]), OUT + "battle_%s.json" % S["tag"]))
    if world() is not None:
        les().editor_request_end_play()
    return True


def print_one(r):
    w_, e_ = r["sides"]["west"], r["sides"]["east"]
    c = r["contact"]
    print("BATTLE %-22s %5.0f s | contact %s | west %s %d/%d alive hp %.2f jams %d | east %s %d/%d alive hp %.2f jams %d | %s" % (
        r["name"], r["game_s"], ("t=%s at (%d, %d) %s" % (c["t"], c["x"], c["y"], c["victim"])) if c else "none",
        w_["fac"], w_["alive"], w_["units"], w_["hp_left"] or 0, w_["jams"],
        e_["fac"], e_["alive"], e_["units"], e_["hp_left"] or 0, e_["jams"], r["winner"]))
    for x in r["units"]:
        for j in x["jams"]:
            print("    jam %s %s %s t=%s..%s at (%d, %d) near %s" % (x["side"], x["fac"], x["cls"], j["t"], j["end"], j["x"], j["y"], j["near"][:6]))
        if any("NO_ERROR" not in o for o in (x["order"] or [])):
            print("    order %s %s %s: %s" % (x["side"], x["fac"], x["cls"], x["order"]))


def run(tag, only=None, swap=False, mirror=None, ai_west=False):
    """ai_west: the west force is the AI player (2) and the east force the human player (1). With mirror it tells a
    map advantage from an owner advantage (r3m, 2026-12-12: the east, the AI side, won 6 of 9 mirror battles)."""
    os.makedirs(OUT, exist_ok=True)
    S.clear()
    SIDE_OWNER.update({"west": 2, "east": 1} if ai_west else {"west": 1, "east": 2})
    S.update({"tag": tag, "list": scenarios(only, swap, mirror, ai_west), "results": [], "phase": "pie"})
    print("BATTLE %s: %d scenarios %s" % (tag, len(S["list"]), [s["name"] for s in S["list"]]))
    return tick
