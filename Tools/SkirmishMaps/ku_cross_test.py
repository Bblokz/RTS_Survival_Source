"""Can a wheeled car and a squad cross the plant patches of SK_Kursk? Play session of the throwaway editor (never saves the map).

    python ku_cmd.py --timeout 200 -c "import importlib, ku_cross_test as T; importlib.reload(T); _defer = T.run()"

Both start 17 m before a patch of every kind and are sent 10 m past its middle (reeds: to the middle, behind them is water).
Pass: the car and at least 80 % of the soldiers arrive. Start it a minute after the editor is ready. -> cross_test.json"""
import json
import math

import unreal as u

import gh_battle_test as B
import ku_plant_test as P

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/cross_test.json"
CAR = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma/Ger_ArmoredCar_FlamePuma.Ger_ArmoredCar_FlamePuma_C"
T = {}


def tick():
    w = B.world()
    if T["phase"] == "pie":
        if not T.get("asked"):
            B.les().editor_request_begin_play()
            T["asked"] = True
            return False
        if w is None:
            return False
        try:
            u.GameplayStatics.get_player_controller(w, 0).pause_game(u.RTSPauseGameOptions.FORCE_UNPAUSE)
        except Exception:
            pass
        if u.GameplayStatics.is_game_paused(w) or B.now(w) < 8.0:
            return False
        B.clear_units(w)
        fields = {}
        for a in u.GameplayStatics.get_all_actors_of_class(w, u.CrushableCropFieldActor):
            if P.kind(a):
                fields.setdefault(P.kind(a), []).append(a)
        for k in P.KINDS:
            some = sorted(fields[k], key=lambda a: a.get_actor_location().x)
            for who, a in (("car", some[len(some) // 4]), ("squad", some[3 * len(some) // 4])):
                p = a.get_actor_location()
                b = P.start_spot(w, p.x, p.y)
                c, s = math.cos(b), math.sin(b)
                x, y = p.x + 1700.0 * c, p.y + 1700.0 * s
                past = 0.0 if k == "Reeds" else -1000.0
                goal = u.Vector(p.x + past * c, p.y + past * s, 0)
                goal.z = B.ground(w, goal.x, goal.y)
                unit = u.MissionMapTestLibrary.map_test_spawn_actor(w, u.load_class(None, CAR if who == "car" else B.FACTION["ger"]["infantry"]), u.Vector(x, y, B.ground(w, x, y) + 120.0),
                                                                    u.Rotator(0, 0, math.degrees(b) + 180.0))
                T["runs"].append(dict(kind=k, who=who, a=a, unit=unit, goal=goal, yaw=math.degrees(b) + 180.0, n0=a.get_num_standing_plants(), men=[], start=(x, y), s=None))
        T["phase"], T["t0"] = "go", B.now(w)
        return False
    age = B.now(w) - T["t0"]
    if age > 5.0 and not T.get("go"):
        T["go"] = True
        for a in u.GameplayStatics.get_all_actors_of_class(w, u.Character):
            p = a.get_actor_location()
            for r in T["runs"]:
                if r["who"] == "squad" and math.hypot(p.x - r["start"][0], p.y - r["start"][1]) < 1500.0 and B.rts(a) is not None:
                    r["men"].append(a)
                    B.set_owner(a, 1)
        for r in T["runs"]:
            B.set_owner(r["unit"], 1)
            r["order"] = str(r["unit"].move_to_location(r["goal"], True, u.Rotator(0, 0, r["yaw"]), False))
    if not T.get("go"):
        return False
    for r in T["runs"]:
        who = [r["unit"]] if r["who"] == "car" else [m for m in r["men"] if B.alive(m)]
        r["far"] = [round(math.hypot(m.get_actor_location().x - r["goal"].x, m.get_actor_location().y - r["goal"].y)) for m in who]
        r["ok"] = bool(who) and sum(d < 700 for d in r["far"]) >= 0.8 * len(who)
        if r["ok"] and r["s"] is None:
            r["s"] = round(age - 5.0, 1)
    if age < 45.0 and not all(r["ok"] for r in T["runs"]):
        return False
    rows = [dict(kind=r["kind"], who=r["who"], units=len(r["far"]), to_goal=r["far"], arrived_s=r["s"], crushed=r["n0"] - r["a"].get_num_standing_plants(), ok=r["s"] is not None) for r in T["runs"]]
    json.dump(rows, open(OUT, "w"), indent=1)
    for r in rows:
        print(r)
    print("CROSS TEST", "PASS" if all(r["ok"] for r in rows) else "CHECK")
    B.les().editor_request_end_play()
    return True


def run():
    T.clear()
    T.update({"phase": "pie", "runs": []})
    return tick
