"""The crushable plants on SK_Kursk, in a play session of the throwaway editor (never saves the map).

    python ku_cmd.py --timeout 300 -c "import importlib, ku_plant_test as T; importlib.reload(T); _defer = T.run()"

A light tank drives through two placed patches of every kind: plants must go down, with this map's own cue. Also: no patch is empty,
and the foliage is there in play without collision. -> Saved/SkirmishMaps/Kursk/plant_test.json"""
import json
import math

import unreal as u

import gh_battle_test as B

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/plant_test.json"
KINDS = ("Sunflowers", "Reeds", "ThistleThicket", "Blackthorn", "Tumbleweed", "Burdock", "Wormwood", "TallGrass")
T = {}


def kind(a):
    n = a.get_class().get_name()
    return n[len("BP_KU_Veg_"):-2] if n.startswith("BP_KU_Veg_") else None


def start_spot(w, x, y):
    """A flat dry spot 17 m away, the flattest way in."""
    best = None
    for k in range(16):
        a = math.radians(k * 22.5)
        zs = [B.ground(w, x + d * math.cos(a), y + d * math.sin(a)) for d in (0, 500, 1000, 1700)]
        cost = max(abs(p - q) for p, q in zip(zs, zs[1:])) + (9e3 if min(zs[1:]) < -40.0 else 0.0)
        if best is None or cost < best[0]:
            best = (cost, a)
    return best[1]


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
            if kind(a):
                fields.setdefault(kind(a), []).append(a)
        T["count"] = {k: [len(v), sum(a.get_num_plants() for a in v), min(a.get_num_plants() for a in v)] for k, v in fields.items()}
        T["empty"] = [a.get_actor_label() for v in fields.values() for a in v if a.get_num_plants() == 0]
        T["foliage"] = {}
        for a in u.GameplayStatics.get_all_actors_of_class(w, u.InstancedFoliageActor):
            for c in a.get_components_by_class(u.InstancedStaticMeshComponent):
                T["foliage"][c.static_mesh.get_name()] = [c.get_instance_count(), str(c.get_collision_enabled())]
        for k in KINDS:
            some = sorted(fields.get(k, []), key=lambda a: a.get_actor_location().x)
            for a in ([some[0], some[len(some) // 2]] if len(some) > 1 else some):
                p = a.get_actor_location()
                b = start_spot(w, p.x, p.y)
                s = u.Vector(p.x + 1700.0 * math.cos(b), p.y + 1700.0 * math.sin(b), 0)
                s.z = B.ground(w, s.x, s.y) + 120.0
                t = u.MissionMapTestLibrary.map_test_spawn_actor(w, u.load_class(None, B.FACTION["ger"]["light"]), s, u.Rotator(0, 0, math.degrees(b) + 180.0))
                fx = a.get_editor_property("CrushFX")
                T["runs"].append(dict(kind=k, a=a, t=t, b=b, n0=a.get_num_standing_plants(), at=(round(p.x), round(p.y)), cue=fx.collapse_sfx.get_name() if fx.collapse_sfx else None,
                                      near=fx.sfx_attenuation is not None and fx.sfx_concurrency is not None, first=None))
        T["phase"], T["t0"] = "drive", B.now(w)
        return False
    age = B.now(w) - T["t0"]
    if age > 4.0 and not T.get("go"):
        T["go"] = True
        for r in T["runs"]:
            B.set_owner(r["t"], 1)
            p = r["a"].get_actor_location()
            q = u.Vector(p.x - 700.0 * math.cos(r["b"]), p.y - 700.0 * math.sin(r["b"]), 0)
            q.z = B.ground(w, q.x, q.y)
            if r["kind"] == "Reeds":                                            # the far side is water
                q = p
            s = r["t"].get_actor_location()
            r["from"] = (round(s.x), round(s.y), round(s.z - B.ground(w, s.x, s.y)))
            r["order"] = str(r["t"].move_to_location(q, True, u.Rotator(0, 0, math.degrees(r["b"]) + 180.0), False))
    for r in T["runs"]:
        r["n"] = r["a"].get_num_standing_plants()
        if r["n"] < r["n0"] and r["first"] is None:
            r["first"] = round(age, 1)
    if age < 34.0:
        return False
    for r in T["runs"]:
        s = r["t"].get_actor_location()
        r["to"] = (round(s.x), round(s.y), round(s.z - B.ground(w, s.x, s.y)))
    rows = [dict(order=r["order"], start=r["from"], end=r["to"], kind=r["kind"], at=r["at"], plants=r["n0"], left=r["n"], first_s=r["first"], cue=r["cue"], sound_settings=r["near"], ok=r["n"] < r["n0"] and r["cue"] is not None and r["cue"].startswith("Cue_KU_Crush"))
            for r in T["runs"]]
    solid = [k for k, v in T["foliage"].items() if "NO_COLLISION" not in v[1]]
    out = dict(patches=T["count"], empty=T["empty"], foliage=sum(v[0] for v in T["foliage"].values()), foliage_kinds=len(T["foliage"]), solid=solid, runs=rows)
    json.dump(out, open(OUT, "w"), indent=1)
    for r in rows:
        print(r)
    print({k: v for k, v in out.items() if k != "runs"})
    print("PLANT TEST", "PASS" if all(r["ok"] for r in rows) and len(rows) == 2 * len(KINDS) and not solid and not T["empty"] and out["foliage"] > 0 else "CHECK")
    B.les().editor_request_end_play()
    return True


def run():
    T.clear()
    T.update({"phase": "pie", "runs": []})
    return tick
