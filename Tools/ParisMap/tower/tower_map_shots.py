"""Pictures of the Tower on the real map (Coop_Paris is only opened, never saved). In a GPU editor through paris_cmd.py:
    tower_map_shots.open_map()          then        _defer = tower_map_shots.start("map1")     -> Saved/Paris/tower/<tag>/"""
import math
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain")
import paris_common as pc  # noqa: E402
import paris_shots as ps  # noqa: E402
import tower_test  # noqa: E402

pc.WORK = "D:/UE5Projects/RTS_Survival/Saved/Paris/tower/"
pc.ground_z = lambda x, y: 0.0            # street level at the tower
FILM = ("hero_0", "hero_1", "hero_2", "break_2", "victory_1")


def open_map():
    print("open", unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/RTS_Survival/Maps/COOP/Coop_Paris"))


def heart_views():
    """The player's camera (RTS_BP_CameraPawn: arm 30 m, 70 degrees down, FOV 90; zoom to 52 m, tilt up to 52 degrees) with
    the pivot on the heart. Four directions each; the circle of 25 m is marked with small cubes that are never saved."""
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    glow = unreal.load_asset("/Engine/EngineMaterials/EmissiveMeshMaterial") or unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
    for i in range(60):
        a = 2 * math.pi * i / 60
        m = pc.actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(-8300 + 2500 * math.cos(a), -5000 + 2500 * math.sin(a), 60))
        m.static_mesh_component.set_static_mesh(cube)
        m.static_mesh_component.set_material(0, glow)
        m.set_actor_scale3d(unreal.Vector(0.8, 0.8, 0.8))
    rows = []
    for name, arm, pitch in (("normal", 3000, 70), ("normal_tilt", 3000, 52), ("far", 5200, 70), ("far_tilt", 5200, 52)):
        for yaw in (0, 90, 180, -90):
            c, w = math.cos(math.radians(pitch)) * arm, math.radians(yaw)
            rows.append(("heart_%s_%d" % (name, yaw % 360), -8300 - c * math.cos(w), -5000 - c * math.sin(w),
                         100 + arm * math.sin(math.radians(pitch)), -pitch, yaw))
    return rows


def start(tag, only=None, warm=300):
    ps.VIEWS = [("03_tower", -7000, -4600, 6500, 50, -90), ("04_wreck", 700, -4400, 5200, 55, -90),
                ("05_wreck_close", 2600, -4200, 2600, 50, -20), ("06_leg_close", -5600, -2300, 3000, 48, 200),
                ("07_top_close", 8400, -3500, 2600, 50, -20)]
    ps.SPECIAL = [("22_film_tower", 1900, 8200, 6900, -30, -96)]
    for n in FILM:
        (x, y, z), (a, b, c), _ = tower_test.VIEWS[n]
        ps.SPECIAL.append((n, x, y, z, -math.degrees(math.atan2(z - c, math.hypot(a - x, b - y))), math.degrees(math.atan2(b - y, a - x))))
    return ps.start(tag, only, warm)


def start_heart(tag, warm=60):
    """After start(): the marks of the circle stay in the level until the editor closes."""
    ps.VIEWS, ps.SPECIAL = [], heart_views()
    return ps.start(tag, None, warm)
