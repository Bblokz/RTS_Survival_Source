"""PIE check of the boulevard Sturmovik sorties (BerlinMissionScripting.md section 18), in a throwaway editor:
    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
        -ExecCmds="py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nosplash
Never saves. In memory only it shortens DA_Berlin_SturmovikSorties (first take-off after 3 s), starts
PIE, starts the sorties directly (no alarm needed) and samples every aircraft each 0.25 s: STURMPROBE lines in the log
and Saved/BerlinSturmovik/pie_samples.json. The C++ logs RUNWAY_SORTIE lines for take-off, strafe and sortie end.
"""
import json
import os
import time

import unreal

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/BerlinSturmovik"
DA_PATH = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_SturmovikSorties"
RUN_SECONDS = 170.0
# STURMPROBE_MODE=airspawn: A/B control without the runway: one Il-2 spawned in the air 300 m south of the player HQ
# gets the same strafe order the sortie gives (75 s), as the stock strafe ability does.
MODE = os.environ.get("STURMPROBE_MODE", "runway")
IL2_CLASS = "/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Rus_Aircraft_Sturmovic.Rus_Aircraft_Sturmovic_C"
HQ = unreal.Vector(13539.6, 44444.2, -13.8)
SAMPLE_SECONDS = 0.25
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
S = {"phase": "boot", "ticks": 0, "t": 0.0, "game_t0": None, "last_sample": -1.0, "samples": [], "seen": set(),
     "handle": None, "started": False}


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def shorten_data():
    data = unreal.load_asset(DA_PATH)
    data.set_editor_property("first_sortie_delay_seconds", 3.0)
    print("STURMPROBE data shortened (not saved)")


def spawn_airborne_control(world):
    cls = unreal.load_class(None, IL2_CLASS)
    aircraft = unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, unreal.Vector(HQ.x, HQ.y - 30000.0, 2600.0),
                                                                  unreal.Rotator(0, 0, 90))
    settings = unreal.StrafeAircraftSettings()
    settings.set_editor_property("strafe_start_location", HQ)
    settings.set_editor_property("strafe_end_location", unreal.Vector(HQ.x, HQ.y + 3000.0, HQ.z))
    settings.set_editor_property("strafe_point_total_lerp_time", 2.0)
    settings.set_editor_property("total_strafe_time", 75.0)
    settings.set_editor_property("post_strafe_move_to_location", unreal.Vector(HQ.x, -40000.0, 3000.0))
    settings.set_editor_property("drop_bombs_at_pull_out", False)
    aircraft.strafe_location(settings, unreal.AircraftAttackMoveSettings())
    print("STURMPROBE airspawn control %s strafes the HQ" % aircraft.get_name())


def sample(world, game_seconds):
    for aircraft in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.AircraftMaster):
        loc = aircraft.get_actor_location()
        rot = aircraft.get_actor_rotation()
        vel = aircraft.get_velocity()
        name = aircraft.get_name()
        if "Sturmovic" not in aircraft.get_class().get_name():
            continue
        if name not in S["seen"]:
            S["seen"].add(name)
            print("STURMPROBE first seen %s at %.1f s: %s" % (name, game_seconds, loc))
        S["samples"].append({"t": round(game_seconds, 2), "name": name, "x": round(loc.x), "y": round(loc.y),
                             "z": round(loc.z), "pitch": round(rot.pitch, 1), "yaw": round(rot.yaw, 1),
                             "speed": round(vel.length())})


def tick(delta_seconds):
    S["ticks"] += 1
    now = time.time()
    if S["phase"] == "boot":
        if S["ticks"] < 120:
            return
        shorten_data()
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait_pie", now
        return
    world = game_world()
    if S["phase"] == "wait_pie":
        if world is None or now - S["t"] < 10.0:
            return
        S["phase"] = "run"
        S["game_t0"] = unreal.GameplayStatics.get_time_seconds(world)
        return
    if S["phase"] == "run":
        if world is None:
            S["phase"] = "done"
            return
        # Camera tours and takeovers pause the game; this check only watches the airstrip.
        unreal.GameplayStatics.set_game_paused(world, False)
        game_seconds = unreal.GameplayStatics.get_time_seconds(world) - S["game_t0"]
        if not S["started"] and game_seconds > 2.0 and MODE == "airspawn":
            spawn_airborne_control(world)
            S["started"] = True
        if not S["started"] and game_seconds > 2.0:
            bases = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.EnemyRunwaySortieBase)
            print("STURMPROBE airstrips in PIE: %d" % len(bases))
            started = unreal.EnemyRunwaySortieBase.start_all_runway_sorties(world)
            print("STURMPROBE started %d airstrip(s) at %.1f s" % (started, game_seconds))
            S["started"] = True
        if game_seconds - S["last_sample"] >= SAMPLE_SECONDS:
            S["last_sample"] = game_seconds
            sample(world, game_seconds)
        if game_seconds >= RUN_SECONDS:
            LES.editor_request_end_play()
            S["phase"], S["t"] = "ending", now
        return
    if S["phase"] == "ending":
        if LES.is_in_play_in_editor() or now - S["t"] < 3.0:
            return
        S["phase"] = "done"
    if S["phase"] == "done":
        os.makedirs(OUT_DIR, exist_ok=True)
        with open(OUT_DIR + "/pie_samples.json", "w", encoding="utf-8") as handle:
            json.dump(S["samples"], handle)
        print("STURMPROBE done: %d samples, %d aircraft" % (len(S["samples"]), len(S["seen"])))
        unreal.unregister_slate_post_tick_callback(S["handle"])
        unreal.SystemLibrary.quit_editor()


def safe_tick(delta_seconds):
    try:
        tick(delta_seconds)
    except Exception as error:  # noqa: BLE001 - always leave PIE and quit the throwaway editor
        print("STURMPROBE FAIL %s" % error)
        S["phase"] = "done"
        if LES.is_in_play_in_editor():
            LES.editor_request_end_play()


S["handle"] = unreal.register_slate_post_tick_callback(safe_tick)
