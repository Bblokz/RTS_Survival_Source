"""Does every loop follow its mesh, also after it went out of hearing and came back? Runs with -nullrhi (living_sound_test.sh), silent.

Without a graphics card the ear stays at the world origin, so the objects are moved instead: near, 400 m away, near again.
The sound's position is what the engine reports (OnAudioPlaybackPercent); the mesh's place in the loop is game time + PhaseSeconds.
Never saves. Result: Saved/Paris/living/test/result_sound.json."""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/test/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/"
KINDS = ["Carousel", "TerraceCanopy", "MetroSign", "StopBell", "TowerGirder", "ShutterPair", "VentFan", "SedativePump", "QuarantineFlag", "SludgeBubbles", "LampCluster", "PigeonRow"]
TURNS = [KINDS[i:i + 4] for i in range(0, 12, 4)]            # SC_ParisLiving lets 5 play at once
S = {"t": 0.0, "mark": 0.0, "step": "load", "turn": 0, "seen": {}, "keep": [], "result": {}}


def log(*a):
    unreal.log("PARLIV " + " ".join(str(x) for x in a))


def editor():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def now():
    return unreal.GameplayStatics.get_time_seconds(editor().get_game_world())


def go(step):
    S["step"], S["mark"] = step, S["t"]


def put(near):
    for i, kind in enumerate(TURNS[S["turn"]]):
        S["things"][kind].set_actor_location(unreal.Vector(300.0 + 150.0 * i, 0.0, 0.0) if near else unreal.Vector(40000.0, 1000.0 * i, 0.0), False, True)


def bind():
    """Fresh callbacks, because the engine drops old ones; before a start, because the engine asks for them only then."""
    S["seen"].clear()
    for kind in TURNS[S["turn"]]:
        audio = S["things"][kind].get_component_by_class(unreal.AudioComponent)
        audio.on_audio_playback_percent.clear()
        call = (lambda name: lambda _wave, percent: S["seen"].setdefault(name, []).append((percent * 24.0, now())))(kind)
        S["keep"].append(call)
        audio.on_audio_playback_percent.add_callable(call)


def compare(label):
    """The silent audio clock does not run at real speed, so only the first report after the last start counts. A start is a jump: the
    step between two reports differs by more than 1 s from the usual step. In the game both clocks are real time."""
    for kind in TURNS[S["turn"]]:
        actor, seen = S["things"][kind], S["seen"].get(kind, [])
        phase = actor.get_editor_property("PhaseSeconds")
        steps = [b[0] - a[0] for a, b in zip(seen, seen[1:])]
        usual = sorted(steps)[len(steps) // 2] if steps else 0.0
        starts = [i for i in range(len(seen)) if i == 0 or abs(steps[i - 1] - usual) > 1.0]
        off = [round((seen[i][0] - (seen[i][1] + phase) % 24.0 + 12.0) % 24.0 - 12.0, 3) for i in starts]
        speed = round((seen[-1][0] - seen[starts[-1]][0]) / max(0.001, seen[-1][1] - seen[starts[-1]][1]), 2) if seen else None
        S["result"].setdefault(kind, {})[label] = dict(starts=len(starts), offsets=off, reports=len(seen), usual_step=round(usual, 3), clock_speed=speed, last_report_ago=round(now() - seen[-1][1], 2) if seen else None)
        log(label, kind, S["result"][kind][label])


def tick(delta):
    S["t"] += delta
    wait, step = S["t"] - S["mark"], S["step"]
    if step in ("busy", "done"):
        return
    try:
        if step == "load" and wait > 12.0:
            S["step"] = "busy"
            world = editor().get_editor_world()
            for i, kind in enumerate(KINDS):
                cls = unreal.EditorAssetLibrary.load_blueprint_class(HOME + "BP_PAR_LIV_" + kind)
                unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, unreal.Vector(40000.0, 1000.0 * i, 0.0), unreal.Rotator(0, 0, 0))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            go("pie")
        elif step == "pie" and wait > 14.0 and editor().get_game_world():
            world = editor().get_game_world()
            unreal.GameplayStatics.set_game_paused(world, False)
            unreal.SystemLibrary.execute_console_command(world, "log LogAudio VeryVerbose")
            actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
            S["things"] = {a.get_class().get_name()[len("BP_PAR_LIV_"):-2]: a for a in actors if a.get_class().get_name().startswith("BP_PAR_LIV_")}
            log("objects", len(S["things"]))
            go("arrive")
        elif step == "arrive" and wait > 1.0:
            bind()
            for kind in TURNS[S["turn"]]:
                S["things"][kind].call_method("PlayInStep")          # out of hearing: from here the callbacks count
            go("in")
        elif step == "in" and wait > 1.5:
            put(True)
            go("near")
        elif step == "near" and wait > 6.0:
            compare("first")
            put(False)
            go("away")
        elif step == "away" and wait > 7.3:
            compare("away")
            bind()
            put(True)
            go("back")
        elif step == "back" and wait > 6.0:
            compare("back")
            put(False)
            S["turn"] += 1
            go("arrive" if S["turn"] < len(TURNS) else "end")
        elif step == "end" and wait > 1.0:
            os.makedirs(OUT, exist_ok=True)
            json.dump(S["result"], open(OUT + "result_sound.json", "w"), indent=1)
            S["step"] = "done"
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        log("ERROR", traceback.format_exc())
        S["step"] = "done"
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
