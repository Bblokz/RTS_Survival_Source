"""PIE kill test of the destructible boulevard revetment and parked Il-2 (2026-12-01): BP_BLV_Revetment,
BP_BLV_Il2Parked. Throwaway -nullrhi editor on RTS_ToCopySmall (never Ger_Berlin), launched by revet_il2_kill_test.sh.
The map is never saved; the editor quits at the end.

Each piece is placed in the editor world, then PIE. Each gets apply_damage 1e7 in turn and is sampled mid-sink and
after its collapse time. Pass: alive with full health before the kill, lower mid-sink, destroyed after the sink.
Result: Saved/BerlinPOI/coord/revet_il2_kill.json.
"""
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord/revet_il2_kill.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard/"
# key: (Blueprint, x, expected health, collapse time of its death graph)
PIECES = {
    "revetment": (HOME + "BP_BLV_Revetment", -7000.0, 2200.0, 4.5),
    "il2": (HOME + "BP_BLV_Il2Parked", 7000.0, 740.0, 3.5),
}
ORDER = ["revetment", "il2"]
MID_SINK = 1.5
AFTER_SINK = 2.0
S = dict(t=0.0, phase="wait_load", log=[], result={}, busy=False)


def log(message):
    S["log"].append("%.1f %s" % (S["t"], message))
    unreal.log("REVIL2TEST " + message)


def finish():
    try:
        json.dump(dict(log=S["log"], result=S["result"]), open(OUT, "w"), indent=1, default=str)
    finally:
        S["phase"] = "done"
        unreal.SystemLibrary.quit_editor()


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def alive(actor):
    try:
        return actor is not None and unreal.SystemLibrary.is_valid(actor) and not actor.is_actor_being_destroyed()
    except Exception:  # noqa: BLE001
        return False


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def place_all():
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = editor_world()
    for key, (bp_path, x, _, _) in PIECES.items():
        z = ground_z(world, x, 0.0)
        piece = eas.spawn_actor_from_object(unreal.load_asset(bp_path), unreal.Vector(x, 0.0, z), unreal.Rotator(0, 0, 0))
        piece.set_actor_label("REVIL2TEST_" + key)
        log("placed %s at z %.0f" % (key, z))


def find_runtime(world):
    S["pieces"] = {}
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        label = actor.get_actor_label() if hasattr(actor, "get_actor_label") else actor.get_name()
        for key in PIECES:
            if label == "REVIL2TEST_" + key:
                S["pieces"][key] = actor
    log("runtime pieces %s" % sorted(S["pieces"]))


def snapshot(key):
    piece = S["pieces"][key]
    if not alive(piece):
        return dict(valid=False)
    mesh = piece.get_component_by_class(unreal.StaticMeshComponent)
    return dict(valid=True, z=round(piece.get_actor_location().z, 2), health=round(piece.get_editor_property("Health"), 1),
                collision=str(mesh.get_collision_enabled()) if mesh else None,
                blocks_projectile=str(mesh.get_collision_response_to_channel(unreal.CollisionChannel.ECC_PROJECTILE))
                if mesh else None)


def tick(delta):
    S["t"] += delta
    if S["busy"] or S["phase"] == "done":
        return
    phase = S["phase"]
    try:
        if phase == "wait_load" and S["t"] > 15.0:
            S["phase"] = "placing"
            place_all()
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S["phase"], S["mark"] = "wait_pie", S["t"]
        elif phase == "wait_pie":
            world = game_world()
            if world is not None and S["t"] - S["mark"] > 10.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                find_runtime(world)
                if len(S["pieces"]) != len(PIECES):
                    log("missing pieces in PIE")
                    finish()
                    return
                S["queue"] = list(ORDER)
                S["phase"], S["mark"] = "next", S["t"]
            elif S["t"] - S["mark"] > 150.0:
                log("pie never started")
                finish()
        elif phase == "next" and S["t"] - S["mark"] > 1.0:
            if not S["queue"]:
                S["result"]["all_pass"] = all(S["result"][k]["pass_"] for k in ORDER)
                log("all_pass %s" % S["result"]["all_pass"])
                finish()
                return
            key = S["queue"].pop(0)
            S["current"], S["before"], S["mid"] = key, snapshot(key), None
            unreal.GameplayStatics.apply_damage(S["pieces"][key], 1.0e7, None, None, unreal.DamageType)
            log("%s killed; before %s" % (key, S["before"]))
            S["phase"], S["mark"] = "dying", S["t"]
        elif phase == "dying":
            key = S["current"]
            collapse = PIECES[key][3]
            if S["mid"] is None and S["t"] - S["mark"] > MID_SINK:
                S["mid"] = snapshot(key)
                log("%s mid-sink %s" % (key, S["mid"]))
            if S["t"] - S["mark"] > collapse + AFTER_SINK:
                after = snapshot(key)
                before, mid = S["before"], S["mid"] or {}
                drop_mid = before["z"] - mid["z"] if mid.get("valid") else None
                ok = (before.get("valid") and abs(before["health"] - PIECES[key][2]) < 1.0
                      and drop_mid is not None and drop_mid > 20.0 and not after.get("valid"))
                S["result"][key] = dict(pass_=bool(ok), before=before, mid=mid, after=after, drop_mid_cm=drop_mid)
                log("%s result %s" % (key, json.dumps(S["result"][key], default=str)))
                S["phase"], S["mark"] = "next", S["t"]
    except Exception as error:  # noqa: BLE001 - report and quit, never hang the throwaway editor
        import traceback
        log("ERROR %s: %r %s" % (phase, error, traceback.format_exc()[-800:]))
        finish()
    if S["t"] > 400.0 and S["phase"] != "done":
        log("timeout")
        finish()


unreal.register_slate_post_tick_callback(tick)
log("script loaded")
