"""Large (3840 x 2160) overview pictures of SK_Greenhouse, one per part of the map plus the whole map (GPU editor only).

    import gh_big_shots as BS; _defer = BS.run("big_1212")

Same camera rig as gh_room_shots (target, yaw, pitch, distance, fov), looking north. Never saves the map.
Pictures go to Saved/SkirmishMaps/Greenhouse/shots/<tag>/.
"""
import math
import os

import unreal

import gh_room_shots as RS

OUT_ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/shots/"
SIZE = (3840, 2160)
# name -> (target x north, y east, z, yaw the camera looks along, pitch, distance cm, fov); cm, x north, y east
BIG = {
    "big_all": (0, 0, 0, 0, -62, 52000, 55),
    "big_whole_map": (-1500, 0, 0, 0, -62, 95000, 55),
    "big_dome": (-2000, 0, 0, 0, -58, 24000, 55),
    "big_west_potting_nursery": (4000, -20000, 0, 0, -58, 27000, 55),
    "big_east_shipping_ravine": (4000, 20000, 0, 0, -58, 27000, 55),
    "big_north_nursery_lab_ravine": (17000, 0, 300, 0, -58, 30000, 55),
    "big_south_orchid_boiler": (-20000, 0, 0, 0, -58, 30000, 55),
}


def _sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def run(tag, only=None, wait_ticks=150):
    RS.hide_editor_markers()
    folder = OUT_ROOT + tag + "/"
    os.makedirs(folder, exist_ok=True)
    plan = [(n, v) for n, v in BIG.items() if only is None or n in only]
    state = {"i": 0, "wait": 0, "cam": None, "done": []}
    _sub().select_nothing()

    def tick():
        state["wait"] += 1
        if state["wait"] < wait_ticks:
            return False
        state["wait"] = 0
        if state["cam"] is not None:
            _sub().destroy_actor(state["cam"])
            state["cam"] = None
        if state["i"] >= len(plan):
            unreal.log("GH_BIG_SHOTS %s" % state["done"])
            return True
        name, (tx, ty, tz, yaw, pitch, dist, fov) = plan[state["i"]]
        state["i"] += 1
        horiz = dist * math.cos(math.radians(-pitch))
        eye = unreal.Vector(tx - horiz * math.cos(math.radians(yaw)), ty - horiz * math.sin(math.radians(yaw)),
                            tz + dist * math.sin(math.radians(-pitch)))
        cam = _sub().spawn_actor_from_class(unreal.CameraActor, eye, unreal.Rotator(0.0, pitch, yaw))
        cc = cam.camera_component
        cc.set_editor_property("constrain_aspect_ratio", False)
        cc.set_field_of_view(fov)
        state["cam"] = cam
        unreal.AutomationLibrary.take_high_res_screenshot(SIZE[0], SIZE[1], folder + name + ".png", cam)
        state["done"].append(name)
        return False
    return tick
