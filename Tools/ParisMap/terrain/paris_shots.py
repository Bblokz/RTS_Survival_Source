"""The fixed picture set of Coop_Paris. In a request:  _defer = paris_shots.start("r1")  -> Saved/Paris/terrain/<tag>/<name>.png
Game views: 58 degrees down, 42 m above the target, looking west like the game camera. Overviews: whole map."""
import math
import os

import unreal

import paris_common as pc

# name, target x, y, camera height over the target, pitch down, yaw of the view
VIEWS = [
    ("01_hq1", -12800, 27500, 4200, 58, -90), ("02_hq2", 13000, 22800, 4200, 58, -90),
    ("03_tower", -7000, -4600, 6500, 50, -90), ("04_wreck", 700, -4400, 5200, 55, -90),
    ("05_arc", 13800, 3200, 4600, 55, -90), ("06_invalides", -14000, 8000, 4600, 55, -90),
    ("07_bir_hakeim", -3850, -20000, 5000, 55, -90), ("08_river_metro", -800, 12600, 4800, 55, -90),
    ("09_street_south", -13800, 19000, 4200, 58, -90), ("10_kleber", 11000, -10500, 4200, 58, -90),
    ("11_champ_de_mars", -15500, -4800, 4600, 55, -90), ("12_soviet", 8500, -28500, 4600, 55, -90),
    ("13_nest_arc", 16200, -2700, 3400, 55, -90), ("47_nest_tower", -9000, -10300, 3400, 55, -90), ("48_nest_invalides", -16200, 1600, 3400, 55, -90),
]
SPECIAL = [   # name, camera x, y, z, pitch, yaw
    ("20_overview_top", 0, 0, 52000, -89.9, 0), ("21_overview_east", -14000, 60000, 24000, -26, -78),
    ("22_film_tower", 1900, 8200, 6900, -30, -96), ("23_play_edge_north", 14000, 9000, 5200, -34, 0),
    # what a player can see at most: arm 5200, tilted up to -52, the pivot at the camera's limit (north and south 240 m by the mission's boundary, east and west 350 m); 30 m zoom over two yards
    ("31_edge_north", 20798, 6000, 4097, -52, 0),
    ("32_edge_south", -20798, -6000, 4097, -52, 180),
    ("33_edge_east", 9000, 31798, 4097, -52, 90),
    ("34_edge_west", -9000, -31798, 4097, -52, -90),
    ("02z_hq2_30m", 13000, 25426, 2819, -70, -90),
    ("12z_soviet_30m", 8300, -27473, 2819, -70, -90),
]


def _player(name, x, y, pitch=60.0, yaw=-90.0):
    """What a player sees with the camera all the way out (arm 52 m) over the point x, y."""
    c, s, r = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), math.radians(pitch)
    return name, x - 5200.0 * math.cos(r) * c, y - 5200.0 * math.cos(r) * s, 5200.0 * math.sin(r), -pitch, yaw


SPECIAL += [_player("35_back_street", 19300, 1200), _player("36_back_street_north", 19800, 4200, 55.0, 0.0),                 # round 7
            _player("41_concorde", -300, 25000), _player("42_field_1", -6900, 32900), _player("43_field_2", 8660, 29700),
            _player("44_hall_orsay", -6900, 16400), _player("45_hall_palais", 8800, 12500), _player("46_river_east", -700, 34600, 52.0, 90.0),
            _player("03p_tower", -7000, -4600), _player("22p_tower", 1900, -2500, 52.0, -96.0), _player("23p_edge_north", 20500, 9000, 52.0, 0.0),
            _player("61_roofs_south", -11800, 16300), _player("62_roofs_north", 19500, -2400), _player("63_roofs_west", -16975, -18875),
            _player("64_river_boat", -6993, -32200, 52.0, -90.0), _player("65_river_barge", -2010, 32700, 52.0, 90.0)]                 # round 8


def start(tag, only=None, warm=300):
    out = pc.WORK + tag + "/"
    os.makedirs(out, exist_ok=True)
    jobs = []
    for name, x, y, h, pitch, yaw in VIEWS:
        back = h / math.tan(math.radians(pitch))
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        jobs.append((name, (x - back * c, y - back * s, pc.ground_z(x, y) + h), -pitch, yaw))
    jobs += [(n, (x, y, z), p, w) for n, x, y, z, p, w in SPECIAL]
    jobs = [j for j in jobs if not only or any(k in j[0] for k in only)]
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    state = {"i": 0, "n": -warm}
    pc.actors_sub().clear_actor_selection_set()
    for command in ("ShowFlag.Selection 0", "r.ScreenPercentage 100"):
        unreal.SystemLibrary.execute_console_command(pc.world(), command)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)

    def tick():
        if state["i"] >= len(jobs):
            print("pictures", len(jobs), out)
            return True
        name, at, pitch, yaw = jobs[state["i"]]
        n = state["n"]
        if n in (-warm, 0):
            ues.set_level_viewport_camera_info(unreal.Vector(*at), pc.rot(yaw, pitch))
        if n in (-10, 70):
            unreal.AutomationLibrary.finish_loading_before_screenshot()
        if n == 100:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, out + name + ".png")
        state["n"] += 1
        if state["n"] > 125:
            state["n"], state["i"] = 0, state["i"] + 1
        return False
    return tick
