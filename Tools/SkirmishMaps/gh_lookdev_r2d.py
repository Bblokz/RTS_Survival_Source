"""Look-dev of SK_Greenhouse round 2d under plain daylight, seen as the game camera sees it (GPU editor, never saved).

    GH_MAP=/Engine/Maps/Templates/Template_Default sh gh_editor_gpu.sh
    python gh_cmd.py -c "import gh_lookdev_r2d as LR; _defer = LR.run('r2d_1')"

On the template map's floor (run it without gh_lookdev's rows in the level): the hexagon cover walls in their three group layouts
(gh_hex_groups), the fallen hexagon roof cells with loose panes, a short run of honeycomb curtain wall, and the eight
broken-glass decals: one row of all of them at true scale, and each kind where the map generator puts it.
Pictures go to Saved/SkirmishMaps/Greenhouse/shots/lookdev_<tag>/. 'game' is the game camera: arm 50 m, 65 degrees
down, 60 degree view, looking north.
"""
import json
import math
import os
import random

import unreal

import gh_hex_groups as HG

KIT = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/shots/"
KIT_JSON = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_r2_kit.json"
DECAL = KIT + "Decals/MI_GH_GlassDecal_%02d_%s"
DECAL_NAMES = ["HexPaneShatter", "HexPaneBroken", "HoneycombPrint", "HexShardField", "CrumbFan", "GlassDust", "TwinHex",
               "SmallTiles"]
HOLE_INSTANCES = {"M_GH_Concrete": "MI_GH_Concrete_HolesField", "M_GH_Steel": "MI_GH_Steel_HolesField",
                  "M_GH_Glass": "MI_GH_Glass_HolesField", "M_GH_Soil": "MI_GH_Soil_HolesField"}
CX, CY = 0.0, 0.0                         # the scene's middle: the template floor is about 80 m square round the origin


def game_eye(target, arm=5000.0, pitch=65.0, yaw=0.0):
    p, a = math.radians(pitch), math.radians(yaw)
    return (target[0] - math.cos(p) * math.cos(a) * arm, target[1] - math.cos(p) * math.sin(a) * arm,
            target[2] + math.sin(p) * arm)


# name -> (eye, target, fov)
VIEWS = {
    "game": (game_eye((CX, CY, 0.0)), (CX, CY, 0.0), 60),
    "game_near": (game_eye((CX + 300.0, CY, 0.0), 3000.0), (CX + 300.0, CY, 0.0), 60),
    "game_east": (game_eye((CX, CY, 0.0), 4200.0, 65.0, 90.0), (CX, CY, 0.0), 60),
    "walls": (game_eye((CX + 900.0, CY, 150.0), 2600.0, 26.0), (CX + 900.0, CY, 150.0), 50),
    "tiles": (game_eye((CX - 500.0, CY - 500.0, 30.0), 1500.0, 38.0, 12.0), (CX - 500.0, CY - 500.0, 30.0), 50),
    "decals": (game_eye((CX - 1750.0, CY, 0.0), 1900.0, 58.0), (CX - 1750.0, CY, 0.0), 55),
    "decals_low": (game_eye((CX - 1750.0, CY - 700.0, 0.0), 800.0, 30.0, 20.0), (CX - 1750.0, CY - 700.0, 0.0), 50),
    "top": (game_eye((CX, CY, 0.0), 5600.0, 89.5), (CX, CY, 0.0), 50),
}


def run(tag, wait_ticks=90, size=(1920, 1080), only=None):
    folder = OUT + "lookdev_" + tag + "/"
    os.makedirs(folder, exist_ok=True)
    kit = json.load(open(KIT_JSON))["meshes"]
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    state = {"n": 0, "made": False, "cam": None, "todo": [k for k in VIEWS if not only or k in only], "missing": []}

    def mesh_actor(path, x, y, yaw, z=0.0, scale=1.0, holes=False, label=None):
        mesh = unreal.load_asset(path)
        if mesh is None:
            state["missing"].append(path.rsplit("/", 1)[1])
            return None
        actor = sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
        comp = actor.static_mesh_component
        comp.set_static_mesh(mesh)
        comp.set_editor_property("receives_decals", False)            # as in the map: kit meshes take no decals
        if holes:
            for i, slot in enumerate(mesh.get_editor_property("static_materials")):
                inst = HOLE_INSTANCES.get(str(slot.get_editor_property("material_slot_name")))
                if inst:
                    comp.set_material(i, unreal.load_asset(KIT + "Kit/Materials/" + inst))
        actor.set_actor_label("LD2_" + (label or path.rsplit("/", 1)[1]))
        return actor

    def piece(name, x, y, yaw):
        return mesh_actor(KIT + "Cover/SM_GH_" + name, x, y, yaw, holes=True)

    def decal(cell, x, y, size, yaw=0.0, color=(1.0, 1.0, 1.0, 1.0)):
        mat = unreal.load_asset(DECAL % (cell, DECAL_NAMES[cell]))
        if mat is None:
            state["missing"].append(DECAL_NAMES[cell])
            return
        actor = sub.spawn_actor_from_class(unreal.DecalActor, unreal.Vector(x, y, 20.0), unreal.Rotator(0.0, -90.0, yaw))
        comp = actor.decal
        comp.set_decal_material(mat)
        comp.set_editor_property("decal_size", unreal.Vector(140.0, size / 2.0, size / 2.0))
        comp.set_editor_property("sort_order", 2)
        comp.set_editor_property("decal_color", unreal.LinearColor(*color))
        actor.set_actor_label("LD2_Decal_%s" % DECAL_NAMES[cell])

    def build():
        for old in [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith("LD2_")]:
            sub.destroy_actor(old)
        for name in ("T_GH_GlassDecal_BCO", "T_GH_GlassDecal_NRS"):   # in memory only: no black placeholder in a picture
            tex = unreal.load_asset(KIT + "Decals/" + name)
            if tex is not None:
                tex.set_editor_property("never_stream", True)
        rng = random.Random(7)
        ca, cb, sa, sb = "Cover_HexCorner_A", "Cover_HexCorner_B", "Cover_Hex_A", "Cover_Hex_B"
        # far row: the three group layouts
        for n, x, y, yaw in HG.zig(kit, CX + 1000.0, CY - 1700.0, 90.0, [ca, cb, ca]):
            piece(n, x, y, yaw)
        arc = HG.arc(kit, CX + 950.0, CY, 180.0, [ca, ca, cb])
        for n, x, y, yaw in arc:
            piece(n, x, y, yaw)
        ax, ay = HG.arc_centre(kit, arc)
        decal(0, ax, ay, 560.0, 20.0)
        for n, x, y, yaw in HG.wye(kit, CX + 1000.0, CY + 1650.0, 0.0, [sa, sb, sa]):
            piece(n, x, y, yaw)
        for i in (0, 2):
            b = math.radians(60.0 + 120.0 * i)
            decal((2, 3)[i // 2], CX + 1000.0 + math.cos(b) * 270.0, CY + 1650.0 + math.sin(b) * 270.0, 430.0, 40.0 * i)
        for px, py, b in HG.corners_of(kit, HG.zig(kit, CX + 1000.0, CY - 1700.0, 90.0, [ca, cb, ca])):
            decal(7, px + math.cos(math.radians(b)) * 190.0, py + math.sin(math.radians(b)) * 190.0, 340.0, b)
        # behind them: honeycomb curtain wall, its inside (local +Y) towards the camera, with what lies at its foot
        for i, tier in enumerate(("Hex_C", "Hex_B", "Hex_C", "Hex_B")):
            x, y = CX + 2300.0, CY - 1000.0 + 500.0 * i
            mesh_actor(KIT + "Kit/SM_GH_Curtain_" + tier, x, y, 90.0)
            if i in (0, 2):
                size = 500.0
                decal(4, x - (size / 2.0 + 35.0), y + 250.0, size, 90.0)      # generator: decal yaw = module yaw
        decal(2, CX + 1750.0, CY + 750.0, 780.0, 15.0)
        mesh_actor(KIT + "Cover/SM_GH_GlassTile_B", CX + 1950.0, CY - 400.0, 30.0, 2.5, 1.5)
        # near row: fallen roof cells, a round 2 roof piece for size, loose panes, decals beside them
        fallen = [("RoofFall_Hex_A", -500.0, -1500.0, 25.0), ("RoofFall_Hex_B", -500.0, -350.0, 80.0),
                  ("RoofFall_Hex_C", -500.0, 900.0, 200.0), ("RoofFall_A", -500.0, 1900.0, 10.0)]
        for n, x, y, yaw in fallen:
            piece(n, CX + x, CY + y, yaw)
        for cell, x, y, size in ((3, -820.0, -1250.0, 460.0), (5, -160.0, -750.0, 480.0), (1, -180.0, 520.0, 420.0),
                                 (3, -850.0, 1350.0, 400.0)):
            decal(cell, CX + x, CY + y, size, rng.uniform(0, 360))
        placed = []
        for _ in range(60):
            x, y, s = rng.uniform(-1150.0, 250.0), rng.uniform(-2100.0, 2300.0), rng.uniform(1.0, 1.7)
            if any(abs(x - fx) < 330.0 and abs(y - fy) < 380.0 for _, fx, fy, _ in fallen):
                continue
            if any((x - ox) ** 2 + (y - oy) ** 2 < (78.0 * (s + os_) + 25.0) ** 2 for ox, oy, os_ in placed):
                continue
            placed.append((x, y, s))
            mesh_actor(KIT + "Cover/SM_GH_GlassTile_" + "ABC"[len(placed) % 3], CX + x, CY + y, rng.uniform(0, 360), 2.5, s)
            if len(placed) >= 12:
                break
        # front row: the eight decals at true scale (size 400), the name order of DECAL_NAMES from west to east
        for i in range(8):
            decal(i, CX - 1750.0, CY - 1680.0 + 480.0 * i, 400.0, 0.0)
        # a block the size of a heavy tank (6.3 x 3.7 x 3 m) and one the size of a soldier, for scale
        for sx, sy, sz, x, y in ((6.3, 3.7, 3.0, -1000.0, -2350.0), (0.5, 0.5, 1.8, -1000.0, -1950.0)):
            cube = mesh_actor("/Engine/BasicShapes/Cube", CX + x, CY + y, 0.0, sz * 50.0, 1.0, label="Scale")
            if cube:
                cube.set_actor_scale3d(unreal.Vector(sx, sy, sz))
        cam = sub.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0.0, 0.0, 500.0))
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        cam.set_actor_label("LD2_Camera")
        state["cam"] = cam
        unreal.log_warning("GH_LOOKDEV_R2D built, missing %s" % state["missing"])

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
        if state.get("warm", 0) < 2:
            state["warm"] = state.get("warm", 0) + 1
            unreal.AutomationLibrary.finish_loading_before_screenshot()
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
