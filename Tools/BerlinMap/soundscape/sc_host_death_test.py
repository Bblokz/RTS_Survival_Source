"""PIE test of URTSHostBoundSpotSubsystem on Ger_Berlin (throwaway editor built with the subsystem; never saves).
Kills the three hosts the way the game does: damage for the power bay and the church tower, the scavenge-finish call
(TriggerDestroyActor Scavenging) for the bus. Then asserts their spots fade out and are destroyed, and that the other
spots keep playing. The expected links come from sc_links.py, not from the map: a link that is missing on the map is a FAIL. Prints SND_HOSTTEST lines and a final PASS / FAIL. Run through sc_cmd.py."""
import sys
import time

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape")
import sc_links

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
HOSTS = {"BER_Power_Bay_1": "damage", "CHU_Tower": "damage", "BER_AlexBus": "scavenged"}
S = {"phase": "start", "t": time.time(), "fails": []}


def world():
    return UES.get_game_world()


def say(text):
    print("SND_HOSTTEST " + text)


def by_label():
    return {a.get_actor_label(): a for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor)}


def spot_sounds():
    return {a.get_actor_label(): a for a in unreal.GameplayStatics.get_all_actors_with_tag(world(), "BerlinSoundscape")}


def tick():
    now = time.time()
    if S["phase"] == "start":
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < 20.0:
            return False
        unreal.GameplayStatics.set_game_paused(world(), False)
        spots = spot_sounds()
        # Only the spots of the three hosts killed here (round 2 spots are linked to other hosts: sc2_test.py).
        S["linked"] = {spot: host for host, names in sc_links.ROUND_1.items() for spot in names}
        S["fails"] += sc_links.problems(by_label().values())
        S["fails"] += ["%s missing in PIE" % spot for spot in S["linked"] if spot not in spots]
        say("spot actors %d, to end %s" % (len(spots), S["linked"]))
        for label, actor in sorted(spots.items()):
            if isinstance(actor, unreal.AmbientSound) and not actor.audio_component.is_playing():
                S["fails"].append("%s not playing before the kills" % label)
        labels = by_label()
        for host_label, how in HOSTS.items():
            host = labels.get(host_label)
            if host is None:
                S["fails"].append("host %s missing in PIE" % host_label)
                continue
            if how == "damage":
                unreal.GameplayStatics.apply_damage(host, 1.0e9, None, None, unreal.DamageType)
            else:
                host.trigger_destroy_actor(unreal.RTSDeathType.SCAVENGING)
            say("killed %s by %s" % (host_label, how))
        S["phase"], S["t"] = "faded", now
        return False
    if S["phase"] == "faded":
        if now - S["t"] < 4.0:
            return False
        for label, actor in sorted(spot_sounds().items()):
            if not isinstance(actor, unreal.AmbientSound):
                continue
            playing = actor.audio_component.is_playing()
            want = label not in S["linked"]
            say("%-20s playing=%s (want %s) after 4 s" % (label, playing, want))
            if playing != want:
                S["fails"].append("%s playing=%s after 4 s" % (label, playing))
        S["phase"], S["t"] = "gone", now
        return False
    if S["phase"] == "gone":
        if now - S["t"] < 6.0:
            return False
        left = spot_sounds()
        for label in S["linked"]:
            if label in left:
                S["fails"].append("%s still exists 10 s after its host died" % label)
        say("spot actors left %d: linked ones left %s" % (len(left), [l for l in S["linked"] if l in left]))
        LES.editor_request_end_play()
        say("PASS" if not S["fails"] else "FAIL " + "; ".join(S["fails"]))
        return True
    return True


_defer = tick
