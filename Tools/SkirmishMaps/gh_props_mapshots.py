"""The greenhouse room props under SK_Greenhouse's own light (GPU editor on the map; spawned for the pictures only,
NEVER saved — the map is unchanged).

    GH_CMD_DIR=.../cmd_ghp sh gh_editor_gpu.sh            (opens SK_Greenhouse)
    python gh_cmd.py -c "import gh_props_mapshots as PM; _defer = PM.run('m1')"

Two groups in the specimen dome's open floor (not where the map will hold them: placement is a later map round):
cover props in a row west of the dome centre, clutter + static pieces east of it. Game camera at max zoom-out
(spi_capture: 50 m arm, pitch -65, fov 60, looking north) plus close 3/4 views. Pictures: shots/props_<tag>/.
"""
import json
import math
import os

import unreal

import gh_map_build as G

P = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Props/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/shots/"
# (key, asset, x north, y east, yaw)
PLACE = [
    # row A (north): the breakable cover props
    ("sacks", "BP_GHP_PeatSacks", 1500.0, -2400.0, 0.0),
    ("pots", "BP_GHP_PotPallets", 1500.0, -800.0, 0.0),
    ("rack", "BP_GHP_PalletRack", 1500.0, 800.0, 0.0),
    ("crates", "BP_GHP_SaplingCrates", 1500.0, 2400.0, 0.0),
    # row B: heating mains + the two static heavy pieces
    ("pipes", "BP_GHP_HeatingPipes", 100.0, -2300.0, 0.0),
    ("hopper", "SM_GHP_SoilHopper", 100.0, -200.0, 0.0),
    ("tank", "SM_GHP_WaterTank", 100.0, 1700.0, 0.0),
    # row C (south): crushable clutter
    ("trolleys", "BP_GHP_Trolleys", -1200.0, -1600.0, 0.0),
    ("cases", "BP_GHP_WardianCases", -1200.0, 0.0, 0.0),
    ("clutter", "BP_GHP_GardenClutter", -1200.0, 1600.0, 0.0),
]
GAME_ARM, GAME_PITCH, GAME_FOV = 5000.0, 65.0, 60.0
# name -> (target x, y, yaw, pitch, distance, fov)
VIEWS = {
    "map_game_all": (100.0, 0.0, 0.0, -GAME_PITCH, GAME_ARM, GAME_FOV),
    "map_mid_rowA": (1500.0, 0.0, 0.0, -GAME_PITCH, 2600.0, GAME_FOV),
    "map_mid_rowB": (100.0, 0.0, 0.0, -GAME_PITCH, 2600.0, GAME_FOV),
    "map_mid_rowC": (-1200.0, 0.0, 0.0, -GAME_PITCH, 2600.0, GAME_FOV),
    "map_close_west": (800.0, -1600.0, 30.0, -30.0, 2400.0, 55.0),
    "map_close_east": (800.0, 1600.0, -30.0, -30.0, 2400.0, 55.0),
}


def run(tag, wait_ticks=120, size=(1920, 1080)):
    folder = OUT + "props_" + tag + "/"
    os.makedirs(folder, exist_ok=True)
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    state = {"n": 0, "made": False, "todo": list(VIEWS), "missing": [], "z": {}}

    def build():
        for old in [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("PM_")]:
            sub.destroy_actor(old)
        for key, name, x, y, yaw in PLACE:
            z = G.gz(x, y)
            state["z"][key] = z
            loc, rot = unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw)
            asset = unreal.load_asset(P + name)
            if asset is None:
                state["missing"].append(name)
                continue
            if name.startswith("BP_"):
                a = sub.spawn_actor_from_class(asset.generated_class(), loc, rot)
            else:
                a = sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
                a.static_mesh_component.set_static_mesh(asset)
            a.set_actor_label("PM_" + key)
        cam = sub.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, 5000.0))
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        cam.set_actor_label("PM_cam")
        state["cam"] = cam
        unreal.log_warning("GH_PROPS_MAPSHOTS built, missing %s, z %s" % (state["missing"], state["z"]))

    def aim(name):
        tx, ty, yaw, pitch, dist, fov = VIEWS[name]
        tz = G.gz(tx, ty) + 80.0
        horiz = dist * math.cos(math.radians(-pitch))
        eye = unreal.Vector(tx - horiz * math.cos(math.radians(yaw)), ty - horiz * math.sin(math.radians(yaw)),
                            tz + dist * math.sin(math.radians(-pitch)))
        state["cam"].set_actor_location_and_rotation(eye, unreal.Rotator(0.0, pitch, yaw), False, False)
        state["cam"].camera_component.set_field_of_view(float(fov))

    def tick():
        state["n"] += 1
        if not state["made"]:
            build()
            state["made"] = True
            aim(state["todo"][0])
            return False
        if state["n"] % wait_ticks:
            return False
        if state.get("warm", 0) < 3:
            state["warm"] = state.get("warm", 0) + 1
            unreal.AutomationLibrary.take_high_res_screenshot(size[0], size[1], folder + "_warmup.png", state["cam"])
            return False
        if state.get("pending"):
            state["pending"] = None
            if state["todo"]:
                aim(state["todo"][0])
                return False
            json.dump({"missing": state["missing"], "z": state["z"]}, open(folder + "done.json", "w"))
            return True
        name = state["todo"].pop(0)
        unreal.AutomationLibrary.take_high_res_screenshot(size[0], size[1], folder + name + ".png", state["cam"])
        state["pending"] = name
        return False
    return tick
