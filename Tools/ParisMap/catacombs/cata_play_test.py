"""Play test in SK_Kursk (throwaway editor, -nullrhi is enough, nothing is saved): SetBurst and SetRunning at runtime, light tanks
crush every loose piece, damage kills them too.
    run_editor.sh ue 560 "import sys; sys.path.insert(0, '<this folder>'); import cata_play_test as T; _defer = T.run()"""
import json
import sys

import unreal as u

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import gh_battle_test as B  # noqa: E402

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Catacombs/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/catacombs/play_test.json"
PIECES = ("Sandbags", "Drums", "Pipe", "PipeValve", "PipeDive", "PipeBlock", "Marker")
CX, CY = -24080.0, 14980.0
X0, XP, X1, Y0, DY = CX + 2300.0, CX - 200.0, CX - 2600.0, CY - 4000.0, 1150.0
T = {}


CONTROL = "/Game/RTS_Survival/Blueprints/Environment/Kursk/BP_KU_WattleFence.BP_KU_WattleFence_C"       # known to be crushed by a light tank


def cls(name):
    return u.load_class(None, HOME + name + "." + name + "_C")


def put(w, klass, x, y, up=0.0, yaw=0.0):
    return u.MissionMapTestLibrary.map_test_spawn_actor(w, klass, u.Vector(x, y, B.ground(w, x, y) + up), u.Rotator(0.0, 0.0, yaw))


def gone(a):
    try:
        return a is None or not u.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001
        return True


def entrance_state(a):
    out = {"burst": a.get_is_burst()}
    for comp in a.get_components_by_class(u.StaticMeshComponent):
        out[comp.get_name()] = (comp.is_visible(), str(comp.get_collision_enabled()).split(".")[-1].split(":")[0], comp.static_mesh.get_name() if comp.static_mesh else None)
    return out


def stray_meshes(a):
    """Meshes that are not within 35 m of their actor: a part whose attachment failed lies at the world's origin."""
    at = a.get_actor_location()
    return [c.get_name() for c in a.get_components_by_class(u.StaticMeshComponent) if (c.get_world_location() - at).length() > 3500.0 or c.get_attach_parent() is None]


def station_state(a):
    lights = a.get_components_by_class(u.PointLightComponent)
    return {"running": a.get_is_running(), "lights_on": sum(x.is_visible() for x in lights), "lights": len(lights),
            "meshes": len(a.get_components_by_class(u.StaticMeshComponent)), "nav_boxes": len(a.get_components_by_class(u.BoxComponent))}


def check(name, ok, info=""):
    T["checks"].append((name, bool(ok), str(info)))


def begin(w):
    B.clear_units(w)
    for k, name in enumerate(("Pavilion", "Quarry", "Street")):
        a = put(w, cls("BP_ParisCatacomb_" + name), CX + 6000, CY - 3000 + k * 2500)
        T["entrances"].append(a)
        check(name + " meshes attached", not stray_meshes(a), stray_meshes(a))
        s = entrance_state(a)
        check(name + " starts sealed", not s["burst"] and s["SealedMesh"][0] and not s["BurstMesh"][0], s)
        a.set_burst(True)
        s = entrance_state(a)
        check(name + " burst", s["burst"] and s["BurstMesh"][0] and not s["SealedMesh"][0] and s["SealedMesh"][1] == "NO_COLLISION" and s["BurstMesh"][1] != "NO_COLLISION", s)
        a.set_burst(True)
        check(name + " repeated call", a.get_is_burst())
        d = a.get_nest_transform().translation - a.get_actor_location()
        check(name + " nest anchor", d.length() < 1.0, d)
    for k, name in enumerate(("Tower", "Arc", "Invalides")):
        a = put(w, cls("BP_ParisStation_" + name), CX - 9000, CY - 6000 + k * 6000)
        check(name + " parts attached", not stray_meshes(a), stray_meshes(a))
        s = station_state(a)
        check(name + " starts running", s["running"] and s["lights_on"] == s["lights"] > 0, s)
        a.set_running(False)
        s = station_state(a)
        check(name + " dead", not s["running"] and s["lights_on"] == 0, s)
        a.set_running(True)
        s = station_state(a)
        check(name + " running again", s["running"] and s["lights_on"] == s["lights"], s)
    for k, name in enumerate(PIECES + ("CONTROL",)):
        y = Y0 + k * DY
        klass = u.load_class(None, CONTROL) if name == "CONTROL" else cls("BP_ParisCata_" + name)
        T["lanes"].append({"piece": name, "a": put(w, klass, XP, y, 0.0, 90.0 if name.startswith("Pipe") or name == "CONTROL" else 0.0), "y": y, "crushed_at": None, "minx": 1e9,
                           "t": put(w, u.load_class(None, B.FACTION["ger"]["light"]), X0, y, 120.0, 180.0)})
        if name == "CONTROL":
            continue
        T["shot"].append({"piece": name, "a": put(w, cls("BP_ParisCata_" + name), CX + 3600, y)})


def remnants(w):
    return sorted(a.get_class().get_name() for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if "ParisCata_Remnant" in a.get_class().get_name())


def tick():
    w = B.world()
    if T["phase"] == "nav":                      # play too early finds no navmesh and no tank moves
        T["wait"] += 1
        if T["wait"] < 400 or (T["wait"] < 12000 and u.NavigationSystemV1.is_navigation_being_built(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world())):
            return False
        T["phase"] = "pie"
    if T["phase"] == "pie":
        if not T.get("asked"):
            B.les().editor_request_begin_play()
            T["asked"] = True
            return False
        if w is None:
            return False
        try:
            u.GameplayStatics.get_player_controller(w, 0).pause_game(u.RTSPauseGameOptions.FORCE_UNPAUSE)
        except Exception:  # noqa: BLE001
            pass
        if u.GameplayStatics.is_game_paused(w) or B.now(w) < 8.0:
            return False
        B.S["nav"] = {c: B.navmesh(w, c) for c in B.AGENT_RADIUS}
        begin(w)
        T["phase"], T["t"] = "drive", B.now(w)
        return False
    age = B.now(w) - T["t"]
    if T["phase"] == "drive":
        if age > 5.0 and not T.get("go"):
            T["go"] = True
            for r in T["lanes"]:
                B.set_owner(r["t"], 1)
                r["order"] = str(r["t"].move_to_location(u.Vector(X1, r["y"], B.ground(w, X1, r["y"])), True, u.Rotator(0.0, 0.0, 180.0), False))
        for r in T["lanes"]:
            if not gone(r["t"]):
                r["minx"] = min(r["minx"], r["t"].get_actor_location().x)
                r["end"] = (round(r["t"].get_actor_location().x - XP), round(r["t"].get_actor_location().y - r["y"]))
            if gone(r["a"]):
                r["crushed_at"] = r["crushed_at"] or round(age, 1)
        if age < 40.0:
            return False
        T["rem"] = remnants(w)
        for r in T["shot"]:
            u.GameplayStatics.apply_damage(r["a"], 20000.0, None, None, u.DamageType)
        T["phase"], T["t"] = "die", B.now(w)
        return False
    if age < 10.0:
        return False
    for r in T["lanes"]:
        check(r["piece"] + " crushed by a light tank", r["crushed_at"] is not None,
              "at %s s, order %s, tank end from piece %s, nearest x %.0f" % (r["crushed_at"], r.get("order"), r.get("end"), r["minx"] - XP))
    for r in T["shot"]:
        check(r["piece"] + " dies from damage", gone(r["a"]))
    check("remnants after the crush", len(T["rem"]) == len(PIECES), T["rem"])
    json.dump(T["checks"], open(OUT, "w"), indent=1)
    for row in T["checks"]:
        print("ok  " if row[1] else "BAD ", row[0], row[2])
    print("PLAY TEST", "PASS" if all(row[1] for row in T["checks"]) else "FAIL")
    B.les().editor_request_end_play()
    return True


def run():
    T.clear()
    T.update(phase="nav", wait=0, checks=[], entrances=[], lanes=[], shot=[])
    u.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/Skirmish/SK_Kursk")
    u.SystemLibrary.execute_console_command(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world(), "RebuildNavigation")
    return tick
