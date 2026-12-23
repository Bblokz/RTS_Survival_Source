"""Crush and death of the Kursk destructibles (SK_Kursk, play session in the throwaway editor; never saves the map)

    python ku_cmd.py --timeout 590 -c "import importlib, ku_prop_test as T; importlib.reload(T); _defer = T.run()"

Lanes on the open build ground of start 2 (the village took the ground by the kurgan): a tank drives straight at one prop. Expected:
chalk stops a medium tank and gives way to a heavy one, wattle gives way to a light one, the concrete block to nobody.
Then three props are shot dead by plain damage: the block, the stele and the pump. Writes prop_test.json."""
import json
import math

import unreal as u

import gh_battle_test as B

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/prop_test.json"
KU = "/Game/RTS_Survival/Blueprints/Environment/Kursk/BP_KU_"
# (prop, tank class, must be crushed)
LANES = [("ChalkBoulder_A", "medium", False), ("ChalkBoulder_A", "heavy", True), ("WattleFence", "light", True), ("ConcreteBeltBlock", "medium", False),
         ("BurntLogFrame", "medium", True), ("StoveChimney", "medium", True), ("OreTub", "medium", True), ("OreTub", "light", False),
         ("Telega", "light", True), ("WoodPile", "light", True), ("HayStack", "light", True), ("BeeHives", "light", True), ("Outhouse", "light", True),
         ("ShoringFrame", "light", True)]
CX, CY = -24080.0, 14980.0
KILLS = [("ConcreteBeltBlock", -3600.0), ("MonumentStele", -2200.0), ("WindPump", -600.0), ("StoveChimney", 900.0), ("HayStack", 2200.0), ("Telega", 3400.0)]      # y
X0, XP, X1, Y0, DY, XK = CX + 2300.0, CX - 200.0, CX - 2600.0, CY - 5850.0, 900.0, CX + 4300.0
T = {}


def cls(name):
    return u.load_class(None, KU + name + ".BP_KU_" + name + "_C")


def put(w, klass, x, y, up, yaw):
    return u.MissionMapTestLibrary.map_test_spawn_actor(w, klass, u.Vector(x, y, B.ground(w, x, y) + up), u.Rotator(0.0, 0.0, yaw))


def gone(a):
    try:
        return a is None or not u.SystemLibrary.is_valid(a)
    except Exception:
        return True


def remnants(w):
    return sorted(a.get_class().get_name() for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if "KU_Remnant" in a.get_class().get_name())


def tick():
    w = B.world()
    if T["phase"] == "pie":
        if not T.get("asked"):
            if w is None:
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
        for k, (prop, tank, must) in enumerate(LANES):
            y = Y0 + k * DY
            # props lie across the lane; a spawned prop blocks navigation only after the mesh rebuilds, so the tank drives at it
            yaw = 90.0 if prop in ("WattleFence", "Telega", "WoodPile", "BeeHives", "OreTub", "ShoringFrame", "BurntLogFrame") else 0.0
            T["lanes"].append({"prop": prop, "tank": tank, "must": must, "a": put(w, cls(prop), XP, y, 0.0, yaw + (90.0 if "Concrete" in prop else 0.0)),
                               "t": put(w, u.load_class(None, B.FACTION["ger"][tank]), X0, y, 120.0, 180.0), "y": y, "near": 1e9, "crushed_at": None})
        for prop, y in KILLS:
            T["kills"].append({"prop": prop, "a": put(w, cls(prop), XK, CY + y, 0.0, 0.0)})
        T["phase"], T["t"] = "drive", B.now(w)
        return False
    age = B.now(w) - T["t"]
    if T["phase"] == "drive":
        if age > 5.0 and not T.get("go"):
            T["go"] = True
            for r in T["lanes"]:
                B.set_owner(r["t"], 1)
                x1 = XP - 100.0 if "Chalk" in r["prop"] else X1        # onto the boulder: past it the tank just drives round
                r["order"] = str(r["t"].move_to_location(u.Vector(x1, r["y"], B.ground(w, x1, r["y"])), True, u.Rotator(0.0, 0.0, 180.0), False))
        for r in T["lanes"]:
            if gone(r["a"]):
                r["crushed_at"] = r["crushed_at"] or round(age, 1)
            elif B.alive(r["t"]):
                p, q = r["t"].get_actor_location(), r["a"].get_actor_location()
                r["near"] = min(r["near"], math.hypot(p.x - q.x, p.y - q.y))
        if age < 45.0:
            return False
        T["rem_crush"] = remnants(w)
        for r in T["kills"]:
            r["z0"] = r["a"].get_actor_location().z
            r["hp0"] = B.health(r["a"])
            u.GameplayStatics.apply_damage(r["a"], 20000.0, None, None, u.DamageType)
        T["phase"], T["t"] = "die", B.now(w)
        return False
    if age < 12.0:
        return False
    out = {"lanes": [], "kills": [], "remnants_after_crush": T["rem_crush"], "remnants_at_end": remnants(w)}
    for r in T["lanes"]:
        crushed = r["crushed_at"] is not None
        p = r["t"].get_actor_location()
        out["lanes"].append({"prop": r["prop"], "tank": r["tank"], "crushed": crushed, "at_s": r["crushed_at"], "expected": r["must"], "nearest_cm": round(r["near"]),
                             "tank_end": (round(p.x), round(p.y)), "lane_y": r["y"], "order": r.get("order"), "pass": crushed == r["must"]})
    for r in T["kills"]:
        d = {"prop": r["prop"], "gone": gone(r["a"])}
        if not d["gone"]:
            t = r["a"].get_actor_rotation()
            d.update(pitch=round(t.pitch, 1), roll=round(t.roll, 1), sank=round(r["z0"] - r["a"].get_actor_location().z, 1),
                     mesh_rot=[str(c.get_editor_property("relative_rotation")) for c in r["a"].get_components_by_class(u.StaticMeshComponent)][:2])
        out["kills"].append(d)
    json.dump(out, open(OUT, "w"), indent=1)
    for k in ("lanes", "kills"):
        for r in out[k]:
            print(r)
    print("remnants", out["remnants_after_crush"], out["remnants_at_end"])
    print("PROP TEST", "PASS" if all(r["pass"] for r in out["lanes"]) else "CHECK")
    B.les().editor_request_end_play()
    return True


def run():
    T.clear()
    T.update({"phase": "pie", "lanes": [], "kills": []})
    return tick
