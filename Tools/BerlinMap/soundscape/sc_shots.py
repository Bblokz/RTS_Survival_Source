"""Look test of the soundscape effects in PIE (rendering throwaway editor on Ger_Berlin, through sc_cmd.py; never saves).
For each SND_*_FX NiagaraActor: one picture through the game camera (the camera pawn moved onto the effect) and one
close-up from a CameraActor 14 m off, plus whether the component is active. Pictures:
Saved/BerlinSoundscape/shots/<round>/<name>_{game,close}.png."""
import math
import os
import time

import unreal

ROUND = globals().get("SHOT_ROUND", "r1")
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinSoundscape/shots/%s/" % ROUND
os.makedirs(OUT, exist_ok=True)
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
S = {"phase": "start", "t": time.time(), "jobs": [], "cam": None}
# close-up: (distance cm, pitch down deg, look-at height above the system, yaw the camera looks along)
CLOSE = {"NS_BerlinSnd_PowerArc": (900.0, 30.0, 60.0, 0.0),
         "NS_BerlinSnd_RubbleTrickle": (2200.0, 12.0, 450.0, 0.0),
         "NS_BerlinSnd_CrystalMotes": (2200.0, 25.0, 350.0, 0.0)}


def world():
    return UES.get_game_world()


def pc():
    return unreal.GameplayStatics.get_player_controller(world(), 0)


def build_jobs():
    jobs = []
    for actor in unreal.GameplayStatics.get_all_actors_with_tag(world(), "BerlinSoundscape"):
        if not isinstance(actor, unreal.NiagaraActor):
            continue
        system = actor.niagara_component.get_asset().get_name()
        jobs.append((system, actor))
    return sorted(jobs, key=lambda j: j[0])


def tick():
    now = time.time()
    if S["phase"] == "start":
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < 25.0:
            return False
        unreal.GameplayStatics.set_game_paused(world(), False)
        S["jobs"] = [j for j in build_jobs() if not globals().get("ONLY") or j[0] in globals().get("ONLY")]
        print("jobs", [j[0] for j in S["jobs"]])
        S["phase"], S["i"], S["step"], S["t"] = "jobs", 0, 0, now
        return False
    if S["phase"] == "jobs":
        if S["i"] >= len(S["jobs"]):
            LES.editor_request_end_play()
            print("shots in", OUT)
            return True
        system, actor = S["jobs"][S["i"]]
        at = actor.get_actor_location()
        step = S["step"]
        if step == 0:
            pawn = pc().get_controlled_pawn()
            pawn.set_actor_location(unreal.Vector(at.x, at.y, pawn.get_actor_location().z), False, True)
            pc().set_view_target_with_blend(pawn, 0.0)
            S["step"], S["t"] = 1, now
        elif step == 1 and now - S["t"] > 4.0:
            comp = actor.niagara_component
            cam = unreal.GameplayStatics.get_player_camera_manager(world(), 0)
            print("%s active=%s camera at %s, %.0f m away" % (system, comp.is_active(), cam.get_camera_location(),
                                                           (cam.get_camera_location() - at).length() / 100.0))
            shot = S.get("shot", 0)
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + system + "_game%s.png" % (shot or ""))
            S["shot"] = shot + 1
            if S["shot"] < globals().get("GAME_SHOTS", 1):
                S["t"] = now - 1.5      # next game picture 2.5 s later
            else:
                S["shot"] = 0
                S["step"], S["t"] = 2, now
        elif step == 2 and now - S["t"] > 2.0:
            dist, pitch, height, yaw = CLOSE.get(system, (1500.0, 30.0, 100.0, 0.0))
            r, p = math.radians(yaw), math.radians(pitch)
            target = unreal.Vector(at.x, at.y, at.z + height)
            eye = unreal.Vector(target.x - dist * math.cos(p) * math.cos(r), target.y - dist * math.cos(p) * math.sin(r),
                                target.z + dist * math.sin(p))
            if S["cam"] is None:
                S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), unreal.CameraActor, eye, unreal.Rotator(0, 0, 0))
            S["cam"].set_actor_location_and_rotation(eye, unreal.Rotator(roll=0.0, pitch=-pitch, yaw=yaw), False, False)
            pc().set_view_target_with_blend(S["cam"], 0.0)
            S["step"], S["t"] = 3, now
        elif step == 3 and now - S["t"] > 3.0:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + system + "_close.png")
            S["step"], S["t"] = 4, now
        elif step == 4 and now - S["t"] > 2.0:
            S["i"], S["step"] = S["i"] + 1, 0
        return False
    return True


_defer = tick
