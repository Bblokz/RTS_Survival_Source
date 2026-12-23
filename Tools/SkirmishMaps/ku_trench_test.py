"""Do the map's trenches cover every player? (SK_Kursk, play session in the throwaway editor; never saves the map)

    python ku_cmd.py --timeout 900 -c "import importlib, ku_trench_test as T; importlib.reload(T); _defer = T.run()"

Trials of two squads (players 1..4, two factions) that stand 9 m from a trench each and get the 'take cover there'
order (EnterCargo on the trench). Pass: at the end at least 70 % of each squad's living soldiers are in cover by the game's own record (M_CoverRuntimeState).
Standing near a socket proves nothing: the first version of this test measured that and passed squads without cover. Idle squads take cover by themselves, so the count is logged from the spawn on (it starts
at 0) and through the walk; soldiers off a socket are listed with their distance. The skirmish AI is removed first.
Writes Saved/SkirmishMaps/Kursk/trench_test.json."""
import json
import math

import unreal as u

import gh_battle_test as B

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/trench_test.json"
# trials: (player, trench index, west to east) pairs. One trench on each hill, 400 m apart: squads that see an enemy fight and leave
TRIALS = [((1, 0), (2, 7)), ((3, 1), (4, 6)), ((2, 2), (1, 5)), ((4, 0), (3, 7))]
ORDER = "move"     # "move": a player's move order into the middle of the trench; "enter": EnterCargo on the trench; None: no order
SQUADS = {1: "ger", 2: "rus", 3: "ger", 4: "rus"}
WAIT_S = 25.0
T = {}
COVERED = ("ENTERING_COVER", "PROTECTED", "EXPOSED")


def sockets(trench):
    out = []
    for c in trench.get_components_by_class(u.StaticMeshComponent):
        for name in c.get_all_socket_names():
            if str(name).startswith("cargo"):
                p = c.get_socket_location(name)
                out.append((p.x, p.y, p.z))
    return out


def on_socket(rec):
    n = alive = 0
    for s in rec["soldiers"]:
        if not B.alive(s):
            continue
        alive += 1
        p = s.get_actor_location()
        if min(math.hypot(p.x - a, p.y - b) for a, b, _z in rec["sockets"]) < 90.0:
            n += 1
    return n, alive


def state(soldier):
    """The game's own record: (cover state, does the point lie on a trench socket's spot)."""
    try:
        c = soldier.get_editor_property("M_CoverRuntimeState")
        return str(c.get_editor_property("state")).split(".")[-1].split(":")[0]
    except Exception as e:
        return "unreadable %s" % str(e)[:80]


def tick():
    w = B.world()
    T["n"] += 1
    if T["phase"] == "pie":
        if not T.get("asked"):
            if w is None:
                # the editor rebuilds the navmesh after loading a map: a play session started before that has none
                ew = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
                if u.NavigationSystemV1.is_navigation_being_built_or_locked(ew) or T["n"] < 30:
                    return False
                B.les().editor_request_begin_play()
                T["asked"] = True
            else:
                B.les().editor_request_end_play()
            return False
        if w is None:
            return False
        try:
            u.GameplayStatics.get_player_controller(w, 0).pause_game(u.RTSPauseGameOptions.FORCE_UNPAUSE)
        except Exception:
            pass
        if u.GameplayStatics.is_game_paused(w) or B.now(w) < 8.0:
            return False
        B.S["nav"] = {c: B.navmesh(w, c) for c in B.AGENT_RADIUS}
        B.clear_units(w)
        T["phase"], T["t"] = "spawn", B.now(w)
        return False
    if T["phase"] == "spawn":
        if B.now(w) - T["t"] < 3.0:
            return False
        trenches = sorted((a for a in u.GameplayStatics.get_all_actors_of_class(w, u.RTSFieldTrenchSpline)), key=lambda a: (round(a.get_actor_location().y / 1500.0), a.get_actor_location().x))
        for player, trench in ((p, trenches[k]) for p, k in TRIALS[T["trial"]]):
            socks = sockets(trench)
            cx, cy = sum(s[0] for s in socks) / len(socks), sum(s[1] for s in socks) / len(socks)
            side = 1.0 if math.hypot(cx, cy) > 1.0 else 0.0
            p = B.project(w, "infantry", cx + 900.0 * side, cy)
            squad = u.MissionMapTestLibrary.map_test_spawn_actor(w, u.load_class(None, B.FACTION[SQUADS[player]]["infantry"]),
                                                                 u.Vector(p.x, p.y, p.z + 120.0), u.Rotator(0.0, 0.0, 0.0))
            B.set_owner(squad, player)
            T["recs"].append({"player": player, "fac": SQUADS[player], "trench": trench, "squad": squad, "sockets": socks, "soldiers": [],
                              "at": (cx, cy)})
        T["phase"], T["t"] = "settle", B.now(w)
        return False
    if T["phase"] == "settle":
        if B.now(w) - T["t"] < 6.0:
            return False
        for a in u.GameplayStatics.get_all_actors_of_class(w, u.Character):
            p = a.get_actor_location()
            for r in T["recs"]:
                q = r["squad"].get_actor_location()
                if math.hypot(p.x - q.x, p.y - q.y) < 1500.0 and B.rts(a) is not None:
                    r["soldiers"].append(a)
                    B.set_owner(a, r["player"])
        for r in T["recs"]:
            r["before"] = on_socket(r)
            sx, sy, sz = min(r["sockets"], key=lambda q: math.hypot(q[0] - r["at"][0], q[1] - r["at"][1]))
            r["order"] = "none" if not ORDER else str(r["squad"].enter_cargo(r["trench"], True) if ORDER == "enter" else
                                                      r["squad"].move_to_location(u.Vector(sx, sy, sz), True, u.Rotator(0.0, 0.0, 0.0), False))
        T["phase"], T["t"] = "walk", B.now(w)
        return False
    if B.now(w) - T["t"] < WAIT_S:
        k = int((B.now(w) - T["t"]) / 5.0)
        if k != T.get("k"):
            T["k"] = k
            for r in T["recs"]:
                r.setdefault("series", []).append("%d/%s" % (on_socket(r)[0], "".join(state(a)[0] for a in r["soldiers"] if B.alive(a))))
        return False
    for r in T["recs"]:
        n, alive = on_socket(r)
        living = [a for a in r["soldiers"] if B.alive(a)]
        states = [state(a) for a in living]
        types = [str(a.get_editor_property("M_CoverRuntimeState").get_editor_property("assigned_cover_point").get_editor_property("cover_type")).split(".")[-1].split(":")[0]
                 for a in living]
        T["res"].append({"player": r["player"], "faction": r["fac"], "alive": alive, "covered": sum(x in COVERED for x in states), "on_socket": n,
                         "stand_up": sum(t == "TRENCH_STAND_UP" for t in types), "speed": [round(a.get_velocity().length()) for a in living],
                         "series": r.get("series"), "pass": alive > 0 and sum(x in COVERED for x in states) >= 0.7 * alive})
        print(T["res"][-1])
        for a in living:
            a.destroy_actor()
        r["squad"].destroy_actor()
    T["recs"], T["trial"] = [], T["trial"] + 1
    if T["trial"] < len(TRIALS):
        T["phase"], T["t"], T["k"] = "spawn", B.now(w), None
        return False
    json.dump(T["res"], open(OUT, "w"), indent=1)
    print("TRENCH TEST %d of %d squads in cover" % (sum(x["pass"] for x in T["res"]), len(T["res"])))
    B.les().editor_request_end_play()
    return True


def run():
    T.clear()
    T.update({"phase": "pie", "n": 0, "recs": [], "res": [], "trial": 0})
    return tick
