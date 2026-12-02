"""PIE check of two Berlin fixes (2026-12-02), in a throwaway editor:
    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
        -ExecCmds="py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nosplash
        -ini:Game:[/Script/RTS_Survival.RTSDynamicMusicSettings]:bLogStateChanges=True
Never saves.

1. Bunker intel after completion: completes Mission_Berlin_Arrival first, then fires its BP_OnCameraTourFinished, so the
   30 s bunker intel callback is scheduled by a stage that already completed (what happens when the HQ is deployed
   before the tour ends). Forces garbage collection 2, 12 and 22 s later. Pass: the Capturable Bunkers takeover opens
   (before the natural tour path could schedule its own, about 95 s in), and the Arrival stage is released after.
2. Music: logs every playing 2D sound each 2 s and the dynamic music state changes ("Dynamic battle music" lines).
   Pass: once the system has taken over, no music track keeps playing (Berlin's no combat state is empty = silence),
   only the RuinedCity ambience bed.
Results: BUNKERMUSIC lines in the editor log. Python must not hold the stage object (it would keep it alive), so the
stage is looked up fresh each time and never stored.
"""
import unreal

RUN_AFTER_SCHEDULE = 90.0
GC_AFTER = [2.0, 12.0, 22.0]
S = {"phase": "boot", "t": 0.0, "mark": 0.0, "sched_t": None, "next_sample": 0.0, "gcs": list(GC_AFTER),
     "takeover_t": None, "handle": None}


def log(message):
    unreal.log(f"BUNKERMUSIC {S['t']:.1f} {message}")


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def arrival_count():
    world = game_world()
    count = 0
    for mission in unreal.ObjectIterator(unreal.MissionBase):
        if mission.get_class().get_name().startswith("Mission_Berlin_Arrival") and mission.get_world() == world:
            count += 1
    return count


def schedule_after_completion():
    world = game_world()
    for mission in unreal.ObjectIterator(unreal.MissionBase):
        if mission.get_class().get_name().startswith("Mission_Berlin_Arrival") and mission.get_world() == world:
            mission.call_method("OnMissionComplete")
            mission.call_method("BP_OnCameraTourFinished", args=(0, True))
            return True
    return False


def takeover_open():
    for widget in unreal.ObjectIterator(unreal.UserWidget):
        if "CapturableBunkers" in widget.get_class().get_name() and widget.is_in_viewport():
            return True
    return False


def playing_sounds():
    world = game_world()
    names = []
    for component in unreal.ObjectIterator(unreal.AudioComponent):
        if component.get_world() != world or not component.is_playing():
            continue
        sound = component.get_editor_property("sound")
        if sound is not None and not component.get_editor_property("allow_spatialization"):
            names.append(sound.get_name())
    return sorted(names)


def finish(reason):
    log(f"end ({reason})")
    S["phase"] = "done"
    unreal.unregister_slate_post_tick_callback(S["handle"])
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()


def tick(delta):
    if S["phase"] == "done":
        return
    S["t"] += delta
    try:
        if S["phase"] == "boot" and S["t"] > 10.0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S["phase"], S["mark"] = "wait_pie", S["t"]
        elif S["phase"] == "wait_pie":
            world = game_world()
            if world is not None and S["t"] - S["mark"] > 15.0:
                unreal.GameplayStatics.get_player_controller(world, 0).call_method("ClickedStartGameButton")
                log("pressed start")
                S["phase"], S["mark"] = "wait_hud", S["t"]
        elif S["phase"] == "wait_hud" and S["t"] - S["mark"] > 6.0:
            log(f"arrival stages before: {arrival_count()}")
            log(f"scheduled after completion: {schedule_after_completion()}")
            S["sched_t"] = S["t"]
            S["phase"] = "watch"
        elif S["phase"] == "watch":
            since = S["t"] - S["sched_t"]
            if S["gcs"] and since >= S["gcs"][0]:
                S["gcs"].pop(0)
                unreal.SystemLibrary.execute_console_command(game_world(), "obj gc")
                log(f"forced gc at +{since:.1f}; arrival stages alive: {arrival_count()}")
            if S["takeover_t"] is None and takeover_open():
                S["takeover_t"] = since
                log(f"TAKEOVER OPEN at +{since:.1f}")
                S["gcs"].append(since + 8.0)
            if since >= S["next_sample"]:
                S["next_sample"] += 2.0
                log(f"+{since:.1f} 2D sounds: {playing_sounds()}")
            if S["takeover_t"] is not None and since > S["takeover_t"] + 12.0:
                log(f"arrival stages after takeover + gc: {arrival_count()}")
                finish("takeover seen")
            elif since > RUN_AFTER_SCHEDULE:
                log("NO TAKEOVER within the window")
                finish("timeout")
        if S["t"] > 400.0:
            finish("hard timeout")
    except Exception as error:  # noqa
        log(f"ERROR {S['phase']}: {error!r}")
        finish("error")


S["handle"] = unreal.register_slate_post_tick_callback(tick)
