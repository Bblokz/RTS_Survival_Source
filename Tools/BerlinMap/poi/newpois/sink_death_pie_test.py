"""PIE test of the straight 350 cm sink death (2026-12-01): BP_BLV_VictoryColumn, BP_Church_Nave, BP_Church_Tower.
Throwaway -nullrhi editor on RTS_ToCopySmall (never Ger_Berlin), launched by sink_death_pie_test.sh. The map is never
saved; the editor quits at the end.

Each piece is placed in the editor world with a rider attached the way the map has it (column: banner bar at the top;
tower: the spotter post 21 m up), then PIE. Each piece gets apply_damage 1e7 in turn and is sampled until 2 s after its
sink time: z, pitch/roll, valid. After all deaths a second damage round must not move anything again.
Pass: still valid, ends SinkDeltaZ (350) lower within 5 cm, tilt under 0.5 deg, the rider moved the same.
Result: Saved/BerlinPOI/coord/sink_death_pie.json.
"""
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord/sink_death_pie.json"
PIECES = {
    "column": ("/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard/BP_BLV_VictoryColumn", -7000.0,
               "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/SM_RusBannerHolder",
               4440.0),
    "nave": ("/Game/RTS_Survival/Blueprints/Environment/Berlin/Church/BP_Church_Nave", 0.0, None, 0.0),
    "tower": ("/Game/RTS_Survival/Blueprints/Environment/Berlin/Church/BP_Church_Tower", 7000.0,
              "/Game/RTS_Survival/Blueprints/Environment/Berlin/Church/SM_Church_SpotterPost", 2100.0),
}
ORDER = ["column", "nave", "tower"]
EXPECT_SINK = 350.0
SINK_TOLERANCE = 5.0
TILT_TOLERANCE = 0.5
AFTER_SINK = 2.0
S = dict(t=0.0, phase="wait_load", log=[], result={}, busy=False)


def log(message):
    S["log"].append("%.1f %s" % (S["t"], message))
    unreal.log("SINKDEATHTEST " + message)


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
        return actor is not None and unreal.SystemLibrary.is_valid(actor)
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
    # The church Blueprints may not be saved with the new sink yet (held by another editor): apply the values the
    # builder sets (church_assets.SINK_DEATH) to their class defaults in memory, never saved.
    import importlib
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church")
    import church_assets
    importlib.reload(church_assets)
    for key in ("nave", "tower"):
        bp = unreal.load_asset(PIECES[key][0])
        cdo = unreal.get_default_object(bp.generated_class())
        for name, value in church_assets.SINK_DEATH.items():
            cdo.set_editor_property(name, value)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        log("%s in-memory sink %s" % (key, {n: cdo.get_editor_property(n) for n in church_assets.SINK_DEATH}))
    for key, (bp_path, x, rider_path, rider_z) in PIECES.items():
        z = ground_z(world, x, 0.0)
        piece = eas.spawn_actor_from_object(unreal.load_asset(bp_path), unreal.Vector(x, 0.0, z), unreal.Rotator(0, 0, 90))
        piece.set_actor_label("SINKTEST_" + key)
        if rider_path:
            rider = eas.spawn_actor_from_object(unreal.load_asset(rider_path), unreal.Vector(x, 0.0, z + rider_z),
                                                unreal.Rotator(0, 0, 90))
            rider.set_actor_label("SINKTEST_" + key + "_rider")
            for c in rider.get_components_by_class(unreal.SceneComponent):
                c.set_mobility(unreal.ComponentMobility.MOVABLE)
            rider.attach_to_actor(piece, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                                  unreal.AttachmentRule.KEEP_WORLD, False)
        log("placed %s at z %.0f" % (key, z))


def find_runtime(world):
    S["pieces"], S["riders"] = {}, {}
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        label = actor.get_actor_label() if hasattr(actor, "get_actor_label") else actor.get_name()
        for key in PIECES:
            if label == "SINKTEST_" + key:
                S["pieces"][key] = actor
            elif label == "SINKTEST_" + key + "_rider":
                S["riders"][key] = actor
    log("runtime pieces %s riders %s" % (sorted(S["pieces"]), sorted(S["riders"])))


def snapshot(key):
    piece = S["pieces"][key]
    if not alive(piece):
        return dict(valid=False)
    rot = piece.get_actor_rotation()
    out = dict(valid=True, z=round(piece.get_actor_location().z, 2), pitch=round(rot.pitch, 3), roll=round(rot.roll, 3),
               yaw=round(rot.yaw, 3), health=round(piece.get_editor_property("Health"), 1))
    rider = S["riders"].get(key)
    if rider is not None:
        out["rider_valid"] = alive(rider)
        out["rider_z"] = round(rider.get_actor_location().z, 2) if alive(rider) else None
    return out


def judge(key, before, after, sink_time):
    drop = before["z"] - after["z"] if after.get("valid") else None
    tilt = max(abs(after.get("pitch", 99)), abs(after.get("roll", 99))) if after.get("valid") else None
    rider_drop = (before["rider_z"] - after["rider_z"]) if before.get("rider_z") is not None and after.get("rider_z") \
        is not None else None
    ok = (after.get("valid") and drop is not None and abs(drop - EXPECT_SINK) <= SINK_TOLERANCE and tilt <= TILT_TOLERANCE
          and (rider_drop is None and "rider_z" not in before or rider_drop is not None
               and abs(rider_drop - drop) <= SINK_TOLERANCE))
    return dict(pass_=bool(ok), drop_cm=drop, tilt_deg=tilt, rider_drop_cm=rider_drop, sink_time=sink_time,
                before=before, after=after)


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
                S["phase"], S["mark"] = "second", S["t"]
                return
            key = S["queue"].pop(0)
            piece = S["pieces"][key]
            S["current"], S["before"] = key, snapshot(key)
            S["sink_time"] = piece.get_editor_property("SinkTime")
            unreal.GameplayStatics.apply_damage(piece, 1.0e7, None, None, unreal.DamageType)
            log("%s killed; before %s sink_time %.1f" % (key, S["before"], S["sink_time"]))
            S["phase"], S["mark"] = "dying", S["t"]
        elif phase == "dying":
            key = S["current"]
            world = game_world()
            if unreal.GameplayStatics.get_time_seconds(world) is None:
                return
            if S["t"] - S["mark"] > S["sink_time"] + AFTER_SINK:
                after = snapshot(key)
                S["result"][key] = judge(key, S["before"], after, S["sink_time"])
                log("%s result %s" % (key, json.dumps(S["result"][key], default=str)))
                S["phase"], S["mark"] = "next", S["t"]
        elif phase == "second":
            S["settled"] = {k: snapshot(k) for k in ORDER}
            for k in ORDER:
                piece = S["pieces"][k]
                if alive(piece):
                    unreal.GameplayStatics.apply_damage(piece, 1.0e7, None, None, unreal.DamageType)
                    piece.trigger_destroy_actor(unreal.RTSDeathType.KINETIC)
            S["phase"], S["mark"] = "second_wait", S["t"]
        elif phase == "second_wait" and S["t"] - S["mark"] > 8.0:
            again = {k: snapshot(k) for k in ORDER}
            moved = {k: (round(S["settled"][k].get("z", 0) - again[k].get("z", 0), 2) if again[k].get("valid") else "gone")
                     for k in ORDER}
            S["result"]["second_damage_moved_cm"] = moved
            S["result"]["all_pass"] = all(S["result"][k]["pass_"] for k in ORDER) and all(m == 0 for m in moved.values())
            log("second damage moved %s; all_pass %s" % (moved, S["result"]["all_pass"]))
            finish()
    except Exception as error:  # noqa: BLE001 - report and quit, never hang the throwaway editor
        import traceback
        log("ERROR %s: %r %s" % (phase, error, traceback.format_exc()[-800:]))
        finish()
    if S["t"] > 400.0 and S["phase"] != "done":
        log("timeout")
        finish()


unreal.register_slate_post_tick_callback(tick)
log("script loaded")
