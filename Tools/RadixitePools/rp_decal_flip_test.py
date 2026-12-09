"""Decal UV orientation test: Trichterkette from straight above with the crater mesh hidden, once per FlipU/FlipV
combination on MI_RadixitePool_Decal_Trichterkette (restored to the build values afterwards)."""
import time
import unreal

MEL = unreal.MaterialEditingLibrary
MI = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/RadixitePools/Materials/MI_RadixitePool_Decal_Trichterkette")
OUT = "D:/UE5Projects/RTS_Survival/Saved/RadixitePools/shots/decal_flip/"
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
COMBOS = [(1, 0), (1, 1), (0, 0), (0, 1)]
S = {"phase": "start", "t": time.time(), "i": 0, "step": 0, "cam": None}


def world():
    return UES.get_game_world()


def setflip(u, v):
    MEL.set_material_instance_scalar_parameter_value(MI, "FlipU", float(u))
    MEL.set_material_instance_scalar_parameter_value(MI, "FlipV", float(v))
    MEL.update_material_instance(MI)


def tick():
    now = time.time()
    if S["phase"] == "start":
        LES.editor_request_begin_play()
        S["phase"], S["t"] = "wait", now
        return False
    if S["phase"] == "wait":
        if world() is None or now - S["t"] < 25.0:
            return False
        for a in unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor):
            n = a.get_class().get_name()
            if n.startswith("BP_FogOfWar_Manager"):
                for c in a.get_components_by_class(unreal.PostProcessComponent):
                    c.set_editor_property("enabled", False)
            if n.startswith("BP_RadixitePool_Trichterkette"):
                S["actor"] = a
                for c in a.get_components_by_class(unreal.StaticMeshComponent):
                    if c.get_name() == "Crater":
                        c.set_visibility(False, False)
        at = S["actor"].get_actor_location()
        eye = unreal.Vector(at.x, at.y, at.z + 4500)
        S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), unreal.CameraActor, eye, unreal.Rotator(0, 0, 0))
        S["cam"].set_actor_location_and_rotation(eye, unreal.Rotator(roll=0.0, pitch=-90.0, yaw=0.0), False, False)
        unreal.GameplayStatics.get_player_controller(world(), 0).set_view_target_with_blend(S["cam"], 0.0)
        S["phase"], S["t"] = "run", now
        return False
    if S["phase"] == "run":
        if S["i"] >= len(COMBOS):
            setflip(1, 0)
            LES.editor_request_end_play()
            print("done", OUT)
            return True
        u, v = COMBOS[S["i"]]
        if S["step"] == 0:
            setflip(u, v)
            S["step"], S["t"] = 1, now
        elif S["step"] == 1 and now - S["t"] > 3.0:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + "flipU%d_flipV%d.png" % (u, v))
            S["step"], S["t"] = 2, now
        elif S["step"] == 2 and now - S["t"] > 1.5:
            S["i"], S["step"] = S["i"] + 1, 0
        return False
    return True


_defer = tick
