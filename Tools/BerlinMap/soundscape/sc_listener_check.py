"""PIE: where the audio listener is for the RTS camera, and how loud each soundscape spot is when the camera is centred
on it at the default zoom and at full zoom-out (from the attenuation settings: NaturalSound falloff in dB). Never saves.
Also prints the attenuation struct as import text. Run through sc_cmd.py."""
import math
import time

import unreal

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
S = {"phase": "start", "t": time.time(), "i": 0}
MAX_ARM = 5200.0


def world():
    return UES.get_game_world()


def gain(att, distance):
    """Volume (0..1) of the NaturalSound model: 0 dB inside the inner radius, down to dBAttenuationAtMax at the edge."""
    inner = att.get_editor_property("attenuation_shape_extents").x
    falloff = att.get_editor_property("falloff_distance")
    floor_db = att.get_editor_property("db_attenuation_at_max")
    if distance <= inner:
        return 1.0
    if distance >= inner + falloff:
        return 0.0
    alpha = (distance - inner) / falloff
    # Engine: NaturalSound = dB-linear from 0 to dBAttenuationAtMax over the falloff, then to silence at the edge.
    return 10.0 ** (floor_db * alpha / 20.0)


def tick():
    now = time.time()
    if S["phase"] == "start":
        for name in ("Att_BerlinSpot", "Att_BerlinSpot_Large"):
            att = unreal.load_asset("/Game/RTS_Survival/Sounds/Settings/Ambience/" + name)
            settings = att.get_editor_property("attenuation")
            print(name, settings.export_text()[:900])
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < 20.0:
            return False
        S["sounds"] = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.AmbientSound)
                       if a.actor_has_tag("BerlinSoundscape")]
        S["phase"], S["t"] = "spots", now
        return False
    if S["phase"] == "spots":
        if S["i"] >= len(S["sounds"]):
            LES.editor_request_end_play()
            return True
        if now - S["t"] < 1.5:
            return False
        actor = S["sounds"][S["i"]]
        at = actor.get_actor_location()
        pc = unreal.GameplayStatics.get_player_controller(world(), 0)
        pawn = pc.get_controlled_pawn()
        if S.get("moved") != S["i"]:
            pawn.set_actor_location(unreal.Vector(at.x, at.y, pawn.get_actor_location().z), False, True)
            S["moved"], S["t"] = S["i"], now
            return False
        cam = unreal.GameplayStatics.get_player_camera_manager(world(), 0).get_camera_location()
        listener = pc.get_audio_listener_position()
        listen_at = listener[0] if isinstance(listener, (tuple, list)) else listener
        wave = actor.audio_component.get_editor_property("sound")
        att = wave.get_editor_property("attenuation_settings").get_editor_property("attenuation")
        d_now = (listen_at - at).length()
        ground = pawn.get_actor_location()
        # full zoom-out: the camera sits MAX_ARM back along the arm from the pawn (same direction as now)
        arm = cam - ground
        far = ground + arm * (MAX_ARM / max(arm.length(), 1.0))
        d_far = (far - at).length()
        print("%-26s listener %.0f m from spot (camera %.0f m, arm now %.0f m): gain %.2f; full zoom-out %.0f m: gain %.2f; playing=%s" % (
            wave.get_name(), d_now / 100.0, (cam - at).length() / 100.0, arm.length() / 100.0, gain(att, d_now),
            d_far / 100.0, gain(att, d_far), actor.audio_component.is_playing()))
        S["i"] += 1
        S["t"] = now
        return False
    return True


_defer = tick
