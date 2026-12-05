"""PIE: eight close-up frames, 0.5 s apart, of one soundscape effect (default the power arc), with the camera pawn moved
40 m away so it is not in the picture. Saved/BerlinSoundscape/shots/<round>/frames_<system>_<n>.png. Never saves."""
import os
import time

import unreal

ROUND = globals().get("SHOT_ROUND", "arc")
SYSTEM = globals().get("SHOT_SYSTEM", "NS_BerlinSnd_PowerArc")
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinSoundscape/shots/%s/" % ROUND
os.makedirs(OUT, exist_ok=True)
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
S = {"phase": "start", "t": time.time(), "n": 0}


def world():
    return UES.get_game_world()


def tick():
    now = time.time()
    if S["phase"] == "start":
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < 25.0:
            return False
        actor = [a for a in unreal.GameplayStatics.get_all_actors_with_tag(world(), "BerlinSoundscape")
                 if isinstance(a, unreal.NiagaraActor) and a.niagara_component.get_asset().get_name() == SYSTEM][0]
        at = actor.get_actor_location()
        pc = unreal.GameplayStatics.get_player_controller(world(), 0)
        pawn = pc.get_controlled_pawn()
        pawn.set_actor_location(unreal.Vector(at.x - globals().get("PAWN_OFFSET", 4000.0), at.y, pawn.get_actor_location().z), False, True)
        if globals().get("USE_PAWN_VIEW"):
            pc.set_view_target_with_blend(pawn, 0.0)      # the game camera, as a player sees the spot
        else:
            eye = unreal.Vector(at.x - 750.0, at.y, at.z + 450.0)
            cam = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), unreal.CameraActor, eye, unreal.Rotator(0, 0, 0))
            cam.set_actor_location_and_rotation(eye, unreal.Rotator(roll=0.0, pitch=-30.0, yaw=0.0), False, False)
            pc.set_view_target_with_blend(cam, 0.0)
        S["phase"], S["t"] = "frames", now + 2.0
        return False
    if S["phase"] == "frames":
        if now - S["t"] < globals().get("FRAME_GAP", 0.5):
            return False
        if S["n"] >= 8:
            LES.editor_request_end_play()
            print("frames in", OUT)
            return True
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + "frames_%s_%d.png" % (SYSTEM, S["n"]))
        S["n"] += 1
        S["t"] = now
        return False
    return True


_defer = tick
