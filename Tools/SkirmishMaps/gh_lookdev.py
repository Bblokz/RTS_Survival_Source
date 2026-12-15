"""Look-dev pictures of the greenhouse kit under plain daylight (GPU editor only, never saved).

    GH_MAP=/Engine/Maps/Templates/Template_Default sh gh_editor_gpu.sh
    python gh_cmd.py -c "import gh_lookdev as LD; _defer = LD.run('pbr1')"

Lines the pieces up on the template map's floor (its sun, sky light and atmosphere), in three rows: the breakable
walls and benches, the fallen roof glass with the rubble pieces, the tall static kit beside round 1 modules.
Pictures go to Saved/SkirmishMaps/Greenhouse/shots/lookdev_<tag>/.
"""
import json
import os

import unreal

KIT = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/shots/"
ROWS = [
    # (row x, yaw, spacing, [mesh])
    (0.0, 0.0, 560.0, ["Cover/SM_GH_Cover_" + n for n in ("Low_A", "Low_B", "Low_C", "Corner_A", "Bench_A", "Bench_B", "Med_A", "Med_B")]),
    (-1300.0, 0.0, 640.0, ["Cover/SM_GH_RoofFall_" + n for n in "ABCDE"]
     + ["Cover/SM_GH_Debris_Concrete_1", "Cover/SM_GH_Debris_Glass_1", "Cover/SM_GH_Debris_Steel_0"]),
    (-3400.0, 90.0, 720.0, ["Kit/SM_GH_Curtain_A", "Kit/SM_GH_Curtain_B", "Kit/SM_GH_Post_Tall", "Kit/SM_GH_Pylon_A", "Kit/SM_GH_Pylon_B",
                            "Kit/SM_GH_DomeRib_Tall", "Kit/SM_GH_Wall_Tall_A", "Kit/SM_GH_Wall_Mid_A", "Kit/SM_GH_DomeRib_B"]),
    # a run of honeycomb curtain modules between two of the straight curtains (behind the tall row)
    (-8500.0, 90.0, 500.0, ["Kit/SM_GH_Curtain_" + n for n in ("A", "Hex_C", "Hex_B", "Hex_A", "Hex_A", "Hex_B", "Hex_A", "Hex_C", "B")]),
    # roots (M_GH_Root) and the quarantine shutters (hazard yellow + black paint on steel)
    (3200.0, 0.0, 1100.0, ["Kit/SM_GH_Root_Arch", "Kit/SM_GH_Root_Seg_A", "Kit/SM_GH_Root_Tip", "Kit/SM_GH_Shutter_A", "Kit/SM_GH_Shutter_B"]),
]
# The breakable pieces draw with these in the map (their Blueprints override every slot): slot name -> instance
HOLE_INSTANCES = {"M_GH_Concrete": "MI_GH_Concrete_HolesField", "M_GH_Steel": "MI_GH_Steel_HolesField",
                  "M_GH_Glass": "MI_GH_Glass_HolesField", "M_GH_Soil": "MI_GH_Soil_HolesField"}
# name -> (eye, target, fov)
VIEWS = {
    "walls_left": ((1500, 840, 760), (0, 840, 90), 38),
    "walls_right": ((1500, 3080, 760), (0, 3080, 110), 38),
    "med_close": ((620, 3900, 300), (0, 3640, 130), 40),
    "bench_close": ((560, 2450, 260), (0, 2380, 60), 40),
    "low_close": ((520, 300, 230), (0, 280, 60), 40),
    "glass_left": ((300, 960, 900), (-1300, 960, 20), 38),
    "glass_right": ((300, 3300, 900), (-1300, 3300, 20), 38),
    "glass_close": ((-640, 700, 330), (-1300, 640, 20), 40),
    "tall_all": ((1900, 2880, 1500), (-3400, 2880, 800), 42),
    "tall_base": ((-2300, 500, 520), (-3400, 420, 260), 42),
    "tall_game": ((-600, 2200, 3800), (-3400, 2200, 300), 30),
    "hex_all": ((-3900, 2250, 1300), (-8500, 2250, 1250), 56),
    "hex_close": ((-7500, 1900, 420), (-8500, 1650, 520), 50),
    "hex_game": ((-5600, 2250, 5200), (-8500, 2250, 500), 32),
    "hex_back": ((-12600, 2250, 900), (-8500, 2250, 1200), 56),
    "root_close": ((4700, 500, 520), (3200, 600, 220), 50),
    "root_seg": ((4300, 1500, 420), (3200, 1650, 150), 50),
    "shutter_close": ((4800, 3500, 420), (3200, 3550, 280), 50),
    "shutter_band": ((3900, 3400, 180), (3200, 3450, 90), 45),
}


def run(tag, wait_ticks=90, size=(1920, 1080), only=None, holes=True):
    """holes: the breakable pieces (Cover/SM_GH_Cover_*, SM_GH_RoofFall_*) wear their shell-hole instances, as their
    Blueprints do in the map; False shows the plain masters the meshes carry."""
    folder = OUT + "lookdev_" + tag + "/"
    os.makedirs(folder, exist_ok=True)
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    state = {"n": 0, "made": False, "cam": None, "todo": [k for k in VIEWS if not only or k in only], "missing": []}

    def build():
        for old in [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("LD_")]:
            sub.destroy_actor(old)                                   # a second run lines up afresh (holes may differ)
        for row_x, yaw, spacing, meshes in ROWS:
            for i, name in enumerate(meshes):
                mesh = unreal.load_asset(KIT + name)
                if mesh is None:
                    state["missing"].append(name)
                    continue
                actor = sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(row_x, i * spacing, 0.0),
                                                   unreal.Rotator(0.0, 0.0, yaw))
                comp = actor.static_mesh_component
                comp.set_static_mesh(mesh)
                short = name.split("/")[-1]
                if holes and (short.startswith("SM_GH_Cover_") or short.startswith("SM_GH_RoofFall_")):
                    for i_slot, slot in enumerate(mesh.get_editor_property("static_materials")):
                        inst = HOLE_INSTANCES.get(str(slot.get_editor_property("material_slot_name")))
                        if inst is None:
                            state["missing"].append("%s slot %s" % (short, slot.get_editor_property("material_slot_name")))
                            continue
                        comp.set_material(i_slot, unreal.load_asset(KIT + "Kit/Materials/" + inst))
                        state["swapped"] = state.get("swapped", 0) + 1
                actor.set_actor_label("LD_" + name.split("/")[-1])
        cam = sub.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, 500.0))
        cc = cam.camera_component
        cc.set_editor_property("constrain_aspect_ratio", False)
        state["cam"] = cam
        unreal.log_warning("GH_LOOKDEV built, missing %s, hole instances on %d slots" % (state["missing"], state.get("swapped", 0)))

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
        if state.get("warm", 0) < 2:                 # shaders and textures of the new materials come in first
            state["warm"] = state.get("warm", 0) + 1
            unreal.AutomationLibrary.take_high_res_screenshot(size[0], size[1], folder + "_warmup.png", state["cam"])
            return False
        if state.get("pending"):
            state["pending"] = None
            if state["todo"]:
                aim(state["todo"][0])
                return False
            json.dump({"missing": state["missing"], "hole_instance_slots": state.get("swapped", 0)}, open(folder + "done.json", "w"))
            return True
        name = state["todo"].pop(0)
        unreal.AutomationLibrary.take_high_res_screenshot(size[0], size[1], folder + name + ".png", state["cam"])
        state["pending"] = name
        return False
    return tick
