"""In-engine pictures of the greenhouse room props (gh_props_build.py), GPU editor only, never saved.

    GH_MAP=/Engine/Maps/Templates/Template_Default GH_CMD_DIR=.../cmd_ghp sh gh_editor_gpu.sh
    python gh_cmd.py -c "import gh_props_lookdev as PL; _defer = PL.run('r1')"

Spawns what the map would hold: the Blueprints of the breakable props (they draw their shell-hole instances) and
StaticMeshActors for the two static ones, in two rows on the template map's floor (its sun, sky light and
atmosphere), plus a few kit pieces and 1.8 m soldiers for scale. Pictures: Saved/SkirmishMaps/Greenhouse/shots/props_<tag>/.
run(tag, floor=True) lays a soil-coloured slab under the props (the map's floor), so colours read as in the map.
"""
import json
import os

import unreal

P = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Props/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/shots/"
# (key, asset, x, y, yaw)  Blueprint when the name starts with BP_
ROW_A = 0.0
ROW_B = -1500.0
LAYOUT = [
    ("hopper", "SM_GHP_SoilHopper", ROW_A, -2600.0, 0.0),
    ("sacks", "BP_GHP_PeatSacks", ROW_A, -1300.0, 0.0),
    ("pots", "BP_GHP_PotPallets", ROW_A, -100.0, 0.0),
    ("rack", "BP_GHP_PalletRack", ROW_A, 1000.0, 0.0),
    ("crates", "BP_GHP_SaplingCrates", ROW_A, 2300.0, 0.0),
    ("pipes", "BP_GHP_HeatingPipes", ROW_B, -2500.0, 0.0),
    ("tank", "SM_GHP_WaterTank", ROW_B, -1100.0, 0.0),
    ("trolleys", "BP_GHP_Trolleys", ROW_B, 100.0, 0.0),
    ("cases", "BP_GHP_WardianCases", ROW_B, 1200.0, 0.0),
    ("clutter", "BP_GHP_GardenClutter", ROW_B, 2300.0, 0.0),
]
SOLDIER = "/Engine/BasicShapes/Cylinder"      # 1.8 m stand-in (scaled cylinder)
CUBE = "/Engine/BasicShapes/Cube"
FLOOR_MAT = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Kit/Materials/M_GH_Soil"


def _views():
    v = {
        "all_game": ((2600, 0, 4200), (-750, 0, 0), 50),
        "rowA_game": ((1900, 0, 2700), (0, 0, 80), 62),
        "rowB_game": ((400, 0, 2700), (-1500, 0, 80), 62),
    }
    for key, _, x, y, _ in LAYOUT:
        v[key + "_close"] = ((x + 900, y + 520, 520), (x, y, 110), 52)
        v[key + "_game"] = ((x + 750, y, 1250), (x, y, 80), 48)
    return v


VIEWS = _views()


def run(tag, wait_ticks=90, size=(1920, 1080), only=None, floor=True):
    folder = OUT + "props_" + tag + "/"
    os.makedirs(folder, exist_ok=True)
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    state = {"n": 0, "made": False, "cam": None, "todo": [k for k in VIEWS if not only or k in only], "missing": []}

    def mesh_actor(mesh, loc, rot, scale=(1, 1, 1), mat=None, label="PL_x"):
        a = sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        a.static_mesh_component.set_static_mesh(unreal.load_asset(mesh))
        a.set_actor_scale3d(unreal.Vector(*scale))
        if mat:
            a.static_mesh_component.set_material(0, unreal.load_asset(mat))
        a.set_actor_label(label)
        return a

    def build():
        for old in [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("PL_")]:
            sub.destroy_actor(old)
        if floor:
            mesh_actor(CUBE, unreal.Vector(-750, 0, -50), unreal.Rotator(0, 0, 0), (52, 70, 1), FLOOR_MAT, "PL_floor")
        for key, name, x, y, yaw in LAYOUT:
            loc, rot = unreal.Vector(x, y, 0.0), unreal.Rotator(0.0, 0.0, yaw)
            if name.startswith("BP_"):
                bp = unreal.load_asset(P + name)
                if bp is None:
                    state["missing"].append(name)
                    continue
                a = sub.spawn_actor_from_class(bp.generated_class(), loc, rot)
            else:
                mesh = unreal.load_asset(P + name)
                if mesh is None:
                    state["missing"].append(name)
                    continue
                a = mesh_actor(P + name, loc, rot)
            a.set_actor_label("PL_" + key)
            # a 1.8 m soldier stand-in beside every prop, in front of it from the row cameras
            mesh_actor(SOLDIER, unreal.Vector(x + 380, y - 420, 90), unreal.Rotator(0, 0, 0), (0.45, 0.45, 1.8),
                       None, "PL_soldier_" + key)
        cam = sub.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, 500.0))
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        cam.set_actor_label("PL_cam")
        state["cam"] = cam
        unreal.log_warning("GH_PROPS_LOOKDEV built, missing %s" % state["missing"])

    def aim(name):
        eye, target, fov = VIEWS[name]
        e, t = unreal.Vector(*[float(v) for v in eye]), unreal.Vector(*[float(v) for v in target])
        state["cam"].set_actor_location_and_rotation(e, unreal.MathLibrary.find_look_at_rotation(e, t), False, False)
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
            json.dump({"missing": state["missing"]}, open(folder + "done.json", "w"))
            return True
        name = state["todo"].pop(0)
        unreal.AutomationLibrary.take_high_res_screenshot(size[0], size[1], folder + name + ".png", state["cam"])
        state["pending"] = name
        return False
    return tick
