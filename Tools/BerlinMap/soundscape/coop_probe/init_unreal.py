"""Two-player check on Coop_Berlin: do the three round 1 spots end on host AND guest when their host dies?
Unreal runs a file with this name at the start of each game when its folder stands in UE_PYTHONPATH:

    sh Source/Tools/BerlinMap/soundscape/coop_probe/run.sh          the two-player match, not drawn and not heard
    sh Source/Tools/BerlinMap/soundscape/coop_probe/run.sh solo     one game on Ger_Berlin, only to try the probe itself
The host game kills the power bay and the church by damage and has the bus scavenged; the guest only looks. Each game
writes SND_COOP lines and one PASS or FAIL into its log and into Saved/BerlinSoundscape/link/coop_<side>.txt."""
import os
import sys
import time

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape")
import sc_links

SOLO = os.environ.get("SND_PROBE_SOLO") == "1"
MAP = sc_links.MAPS[0 if SOLO else 1]
SPOTS = {spot: host for host, spots in sc_links.ROUND_1.items() for spot in spots}
IS_HOST = SOLO or "-BerlinHost " in unreal.SystemLibrary.get_command_line() + " "
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinSoundscape/link/coop_%s.txt" % ("solo" if SOLO else "host" if IS_HOST else "guest")
KILL_AT = 60.0           # seconds of match time, on the host
FADED, GONE = 4.0, 11.0  # seconds after the host actor died
S = {"looks": 0, "next": 0.0, "actors": None, "dead": {}, "wrong": [], "done": False, "killed": False, "ended": {}, "heard": set()}


def say(text):
    unreal.log("SND_COOP %s %s" % ("host" if IS_HOST else "guest", text))
    with open(OUT, "a") as f:
        f.write(text + "\n")


def alive(actor):
    try:
        return actor is not None and unreal.SystemLibrary.is_valid(actor)
    except TypeError:      # destroyed and already collected: Python cannot even pass it on
        return False


def there(actor):
    """Not ended yet. A sound actor is always hidden, so it counts while it exists. A guest may not destroy
    every map actor and then only hides it: there a light counts while it is seen, a sound while it plays."""
    if not alive(actor):
        return False
    if isinstance(actor, unreal.AmbientSound):
        return IS_HOST or actor.audio_component.is_playing()
    return not actor.get_editor_property("hidden")


def find_world():
    """The world the local player stands in; before the match begins its time stands at 0."""
    for player in unreal.ObjectIterator(unreal.PlayerController):
        try:
            world = player.get_world()
            if world and player.is_local_player_controller() and world.get_name() == MAP.split("/")[-1]:
                return world
        except Exception:
            pass
    return None


def playing(actor):
    return alive(actor) and isinstance(actor, unreal.AmbientSound) and actor.audio_component.is_playing()


def find(world):
    everything = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    by_label = {a.get_actor_label(): a for a in everything}
    S["actors"] = {l: by_label.get(l) for l in list(SPOTS) + list(sc_links.ROUND_1)}
    S["wrong"] += sc_links.problems(everything) + ["%s missing" % l for l, a in S["actors"].items() if a is None]
    say("map is there, wrong: %s" % S["wrong"])


def kill():
    S["killed"] = True
    for label in ("BER_Power_Bay_1", "CHU_Tower"):
        unreal.GameplayStatics.apply_damage(S["actors"][label], 1.0e9, None, None, unreal.DamageType)
    S["actors"]["BER_AlexBus"].trigger_destroy_actor(unreal.RTSDeathType.SCAVENGING)
    say("killed the three hosts, the bus by scavenging")


def look(now, seconds):
    """The first sign of an ending on this PC, then what is left 4 s and 11 s later."""
    for spot, host in SPOTS.items():
        actor = S["actors"][spot]
        if playing(actor):
            S["heard"].add(spot)
        fell_silent = spot in S["heard"] and not playing(actor)
        if spot not in S["ended"] and (not alive(actor) or actor.get_life_span() > 0.0 or fell_silent or (spot.endswith("_FX") and not there(actor))):
            S["ended"][spot] = now
            say("%s ends at match time %.1f" % (spot, seconds))
    sounds = {l: playing(a) for l, a in S["actors"].items() if l in SPOTS and not l.endswith("_FX")}
    say("t=%.0f sounds %s, spots left %s" % (seconds, sounds, [l for l in SPOTS if there(S["actors"][l])]))
    if not S["ended"] or now - min(S["ended"].values()) < GONE:
        return
    S["wrong"] += ["%s was never heard" % l for l in SPOTS if l not in S["heard"] and not l.endswith("_FX")]
    S["wrong"] += ["%s did not end" % l for l in SPOTS if l not in S["ended"]]
    S["wrong"] += ["%s is still there" % l for l in SPOTS if there(S["actors"][l])]
    S["wrong"] += ["%s still sounds" % l for l, on in sounds.items() if on]
    say("actors that still exist (a guest may keep silent, hidden ones): %s" % [l for l in SPOTS if alive(S["actors"][l])])
    say("PASS" if not S["wrong"] else "FAIL " + "; ".join(S["wrong"]))
    S["done"] = True


def tick(delta):
    try:
        step()
    except Exception as error:
        S["done"] = True
        say("FAIL the probe broke: %r" % error)


def step():
    now = time.time()
    if S["done"] or now < S["next"]:
        return
    S["next"] = now + 1.0
    world = find_world()
    S["looks"] += 1
    if S["actors"] is None and S["looks"] % 10 == 1:
        players = [(c.get_name(), c.get_world().get_name() if c.get_world() else None) for c in unreal.ObjectIterator(unreal.PlayerController)]
        say("waiting: world %s, match time %.1f, players %s" % (world and world.get_name(), unreal.GameplayStatics.get_time_seconds(world) if world else 0.0, players))
    if world is None:
        return
    if SOLO:
        unreal.GameplayStatics.set_game_paused(world, False)
    seconds = unreal.GameplayStatics.get_time_seconds(world)
    if seconds < 20.0:
        return
    if S["actors"] is None:
        find(world)
    if IS_HOST and not S["killed"] and seconds > KILL_AT:
        kill()
    look(now, seconds)


if SOLO or "-BerlinHost" in unreal.SystemLibrary.get_command_line() or "-BerlinGuest" in unreal.SystemLibrary.get_command_line():
    if os.path.exists(OUT):
        os.remove(OUT)
    unreal.register_slate_post_tick_callback(tick)
    say("probe is waiting for " + MAP)
