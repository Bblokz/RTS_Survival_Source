"""PIE test of the Berlin soundscape round 2 (throwaway editor with Ger_Berlin open; never saves). Run through sc_cmd.py.
1. All 24 round 2 spots play after begin play.
2. Tree duck: SND_RadTree_05's whisper sinks when it stands next to a unit (moved there in PIE), another tree's does not.
3. Host death: kills the switch tower, the Brandenburg Gate and the first tree by damage, the air control tower (a
   building expansion, no generic damage) with TriggerDestroyActor;
   their spots must stop within 4 s and be gone 10 s later; every other round 2 spot keeps playing.
Prints SND2_TEST lines and PASS / FAIL."""
import re
import time

import unreal

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
MINE = re.compile(r"^SND_(SwitchTower|GateWind|TowerChatter|RadTree_\d+|Garden_G\d+)$")
KILL = ["RY_Target_SwitchTower", "POI_BrandenburgGateRuin", "ACT_Rus_Building_AirControlTower",
        "RADTREE_Crater_1_Giftlaub_Flaschenbaum"]
S = {"phase": "start", "t": time.time(), "fails": []}


def world():
    return UES.get_game_world()


def say(text):
    print("SND2_TEST " + text)


def actors():
    return {a.get_actor_label(): a for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor)}


def spots():
    return {l: a for l, a in actors().items() if MINE.match(l)}


def playing(actor):
    comp = actor.get_component_by_class(unreal.AudioComponent)
    return comp is not None and comp.is_playing()


def linked(spot):
    for t in spot.tags:
        if str(t).startswith("SpotOf_"):
            return str(t)[len("SpotOf_"):]
    return None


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
        sp = spots()
        say("round 2 spots in PIE: %d" % len(sp))
        if len(sp) != 24:
            S["fails"].append("expected 24 spots, got %d" % len(sp))
        for l, a in sorted(sp.items()):
            if not playing(a):
                S["fails"].append("%s not playing at start" % l)
        # tree duck
        units = list(unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.TankMaster)) + \
            list(unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.SquadUnit))
        say("units in world %d" % len(units))
        near_tree, far_tree = sp["SND_RadTree_05"], sp["SND_RadTree_03"]
        if units:
            p = units[0].get_actor_location()
            near_tree.set_actor_location(unreal.Vector(p.x + 300.0, p.y, p.z), False, True)
            for tree in (near_tree, far_tree):
                tree.get_component_by_class(unreal.RTSAmbientUnitDuckComponent).check_nearby_units_now()
            dn = near_tree.get_component_by_class(unreal.RTSAmbientUnitDuckComponent).get_is_ducked()
            df = far_tree.get_component_by_class(unreal.RTSAmbientUnitDuckComponent).get_is_ducked()
            say("tree next to %s ducked=%s (want True); SND_RadTree_03 ducked=%s (want False)" % (units[0].get_name(), dn, df))
            if not dn or df:
                S["fails"].append("tree duck near=%s far=%s" % (dn, df))
        else:
            S["fails"].append("no units to test the tree duck")
        S["linked"] = {l: linked(a) for l, a in sp.items()}
        al = actors()
        for host in KILL:
            h = al.get(host)
            if h is None:
                S["fails"].append("host %s missing" % host)
                continue
            if isinstance(h, unreal.BuildingExpansion):
                # A building expansion does not take generic damage; its health component ends it like this.
                h.trigger_destroy_actor(unreal.RTSDeathType.KINETIC)
                say("destroyed %s (building expansion)" % host)
            else:
                unreal.GameplayStatics.apply_damage(h, 1.0e9, None, None, unreal.DamageType)
                say("damaged %s" % host)
        S["phase"], S["t"] = "faded", now
        return False
    if S["phase"] == "faded":
        if now - S["t"] < 4.0:
            return False
        al = actors()
        for host in KILL:
            say("host %s after damage: %s" % (host, "still there" if host in al else "gone"))
        for l, a in sorted(spots().items()):
            want = S["linked"].get(l) not in KILL
            got = playing(a)
            if got != want:
                S["fails"].append("%s playing=%s (want %s) 4 s after the kills" % (l, got, want))
            if not want:
                say("%-16s playing=%s after its host died" % (l, got))
        S["phase"], S["t"] = "gone", now
        return False
    if S["phase"] == "gone":
        if now - S["t"] < 7.0:
            return False
        left = spots()
        dead = [l for l, h in S["linked"].items() if h in KILL]
        still = [l for l in dead if l in left]
        say("spots of killed hosts: %s; still there 11 s later: %s; spots left %d" % (dead, still, len(left)))
        if still:
            S["fails"].append("still there: %s" % still)
        LES.editor_request_end_play()
        say("PASS" if not S["fails"] else "FAIL " + "; ".join(S["fails"]))
        return True
    return True


_defer = tick
