"""Fog-of-war look test (fog ON): a Resource_Radixite_Crater0 (existing smoke effect) is spawned beside each pool for
comparison; game-camera pictures over each pool. Pictures: Saved/RadixitePools/shots/fow/."""
import time
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/RadixitePools/shots/fow/"
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
CRATER0 = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crater0"
S = {"phase": "start", "t": time.time(), "q": []}


def world():
    return UES.get_game_world()


def pc():
    return unreal.GameplayStatics.get_player_controller(world(), 0)


def tick():
    now = time.time()
    if S["phase"] == "start":
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < 30.0:
            return False
        unreal.GameplayStatics.set_game_paused(world(), False)
        cls = unreal.EditorAssetLibrary.load_blueprint_class(CRATER0)
        pools = []
        for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):
            n = a.get_class().get_name()
            if n.startswith("BP_RadixitePool_"):
                pools.append((n, a.get_actor_location()))
            if "Squad" in n or "Tank" in n or "Harvester" in n or "HQ" in n:
                print("unit", n, a.get_actor_location())
        for n, at in sorted(pools):
            unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, unreal.Vector(at.x, at.y + 2300, at.z),
                                                              unreal.Rotator(0, 0, 0))

            def go(at=at):
                pawn = pc().get_controlled_pawn()
                pawn.set_actor_location(unreal.Vector(at.x, at.y + 1100, pawn.get_actor_location().z), False, True)
            S["q"] += [(0.1, go), (7.0, lambda n=n: unreal.AutomationLibrary.take_high_res_screenshot(
                1600, 900, OUT + n.replace("_C", "") + "_fow.png"))]
        S["phase"], S["t"] = "run", now
        return False
    if not S["q"]:
        LES.editor_request_end_play()
        print("done")
        return True
    delay, action = S["q"][0]
    if now - S["t"] >= delay:
        S["q"].pop(0)
        action()
        S["t"] = now
    return False


_defer = tick
