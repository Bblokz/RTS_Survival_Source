"""PIE look test of the radixite pools on RTS_RadixitePools_Test (throwaway editor via rp_cmd.py; never saves).
Per pool: two game-camera frames 2.5 s apart (motion check), a medium shot and two liquid close-ups 1.5 s apart from a
CameraActor, plus the Niagara components' active state. Pictures: Saved/RadixitePools/shots/<ROUND>/."""
import math
import os
import time

import unreal

ROUND = globals().get("SHOT_ROUND", "r1")
OUT = "D:/UE5Projects/RTS_Survival/Saved/RadixitePools/shots/%s/" % ROUND
os.makedirs(OUT, exist_ok=True)
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
NAMES = ["Siedetopf", "Spaltquelle", "Trichterkette"]
# (distance cm, pitch down, look-at height, yaw) for the medium shot and the liquid close-up
MEDIUM = {"Siedetopf": (3200.0, 38.0, 150.0, -60.0), "Spaltquelle": (3600.0, 35.0, 50.0, -75.0),
          "Trichterkette": (3800.0, 38.0, 40.0, -70.0)}
CLOSE = {"Siedetopf": (900.0, 42.0, 200.0, -60.0), "Spaltquelle": (900.0, 38.0, 42.0, -80.0),
         "Trichterkette": (1000.0, 40.0, 36.0, -70.0)}
POOL_AT = {"Trichterkette": (50.0, -120.0)}      # close-up target offset from the actor (cm): the middle shell hole
S = {"phase": "start", "t": time.time(), "jobs": [], "cam": None}


def world():
    return UES.get_game_world()


def pc():
    return unreal.GameplayStatics.get_player_controller(world(), 0)


def jobs():
    found = {}
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):
        cls = actor.get_class().get_name()
        for n in NAMES:
            if cls.startswith("BP_RadixitePool_" + n):
                found[n] = actor
    return [(n, found[n]) for n in NAMES if n in found and (not globals().get("ONLY") or n in globals()["ONLY"])]


def look(at, spec):
    dist, pitch, height, yaw = spec
    r, p = math.radians(yaw), math.radians(pitch)
    target = unreal.Vector(at.x, at.y, at.z + height)
    eye = unreal.Vector(target.x - dist * math.cos(p) * math.cos(r), target.y - dist * math.cos(p) * math.sin(r),
                        target.z + dist * math.sin(p))
    if S["cam"] is None:
        S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), unreal.CameraActor, eye,
                                                                     unreal.Rotator(0, 0, 0))
    S["cam"].set_actor_location_and_rotation(eye, unreal.Rotator(roll=0.0, pitch=-pitch, yaw=yaw), False, False)
    pc().set_view_target_with_blend(S["cam"], 0.0)


def shot(name):
    unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + ".png")


# (delay before the step, action)
def steps(name, actor):
    at = actor.get_actor_location()
    off = POOL_AT.get(name, (0.0, 0.0))
    pool = unreal.Vector(at.x + off[0], at.y + off[1], at.z)

    def game():
        pawn = pc().get_controlled_pawn()
        pawn.set_actor_location(unreal.Vector(at.x, at.y, pawn.get_actor_location().z), False, True)
        pc().set_view_target_with_blend(pawn, 0.0)

    def report():
        comps = actor.get_components_by_class(unreal.NiagaraComponent)
        cam = unreal.GameplayStatics.get_player_camera_manager(world(), 0)
        print("%s niagara %d active %s; game camera %.0f m away" % (
            name, len(comps), [c.is_active() for c in comps], (cam.get_camera_location() - at).length() / 100.0))

    return [(0.0, game), (7.0, report), (0.1, lambda: shot(name + "_game_a")), (2.5, lambda: shot(name + "_game_b")),
            (1.5, lambda: look(at, MEDIUM[name])), (3.0, lambda: shot(name + "_medium")),
            (1.0, lambda: look(pool, CLOSE[name])), (4.0, lambda: shot(name + "_close_a")),
            (1.0, lambda: shot(name + "_close_b")), (1.0, lambda: shot(name + "_close_c")), (2.0, lambda: None)] + decal_test(name, actor, at)


def decal_test(name, actor, at):
    """Decal orientation proof: crater mesh hidden, straight down from 45 m; the decal's apron (mask A) must sit
    exactly around the liquid pools if the decal UVs match the mesh UVs."""
    if name != "Trichterkette":
        return []
    crater = [c for c in actor.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "Crater"]

    def hide(flag):
        for c in crater:
            c.set_visibility(not flag, False)
    return [(0.1, lambda: hide(True)), (0.1, lambda: look(at, (4500.0, 89.0, 0.0, 0.0))),
            (3.0, lambda: shot(name + "_decal_test")), (0.5, lambda: hide(False))]


def tick():
    now = time.time()
    if S["phase"] == "start":
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < globals().get("WARMUP", 30.0):
            return False
        unreal.GameplayStatics.set_game_paused(world(), False)
        for actor in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):
            if actor.get_class().get_name().startswith("BP_FogOfWar_Manager"):     # look test: no fog of war
                for comp in actor.get_components_by_class(unreal.PostProcessComponent):
                    comp.set_editor_property("enabled", False)
        S["queue"] = [s for n, a in jobs() for s in steps(n, a)]
        print("steps", len(S["queue"]))
        S["phase"], S["t"] = "run", now
        return False
    if S["phase"] == "run":
        if not S["queue"]:
            LES.editor_request_end_play()
            print("shots in", OUT)
            return True
        delay, action = S["queue"][0]
        if now - S["t"] >= delay:
            S["queue"].pop(0)
            action()
            S["t"] = now
        return False
    return True


_defer = tick
