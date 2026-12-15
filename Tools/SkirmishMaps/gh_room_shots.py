"""One fixed set of pictures per room of SK_Greenhouse, so two rounds can be compared view for view (GPU editor only).

    import gh_room_shots as RS; _defer = RS.run("r3_before")

Room overviews (high, steep) plus game-camera spots (max zoom-out, looking north). Never saves the map.
"""
import importlib

import gh_capture as cap

importlib.reload(cap)
S = cap.S

# name -> (target x north, y east, z, yaw the camera looks along, pitch, distance cm, fov, size)
ROOMS = {
    "room_dome_north": (6500, 0, 0, 0, -58, 17000, 55, (1600, 900)),
    "room_dome_south": (-9500, 0, 0, 0, -58, 17000, 55, (1600, 900)),
    "room_potting": (1000, -21500, 0, 0, -58, 17000, 55, (1600, 900)),
    "room_shipping": (1000, 21500, 0, 0, -58, 17000, 55, (1600, 900)),
    "room_nursery": (16500, -14000, 600, 0, -58, 14000, 55, (1600, 900)),
    "room_ravine": (17500, 12500, 0, 0, -58, 14000, 55, (1600, 900)),
    "room_lab": (16200, 3500, 300, 0, -58, 8000, 55, (1600, 900)),
    "room_orchid": (-21500, -17000, -300, 0, -58, 15000, 55, (1600, 900)),
    "room_boiler": (-21500, 18000, 400, 0, -58, 15000, 55, (1600, 900)),
    # round 3: a start hall with its build floor, its trade group and its name in one frame
    "room_potting_trade": (-5500, -22500, 0, 0, -58, 21000, 55, (1600, 900)),
    "room_shipping_trade": (-5500, 24000, 0, 0, -58, 21000, 55, (1600, 900)),
    "room_all": (0, 0, 0, 0, -62, 52000, 55, (2000, 1500)),
    # round 3b, sixth pass: straight down on every spot where a lane was put on drivable ground, and the two yards
    "t_gate_west": (800, -13600, 0, 0, -72, 7500, 55, (1200, 900)),
    "t_gate_east": (800, 13600, 0, 0, -72, 7500, 55, (1200, 900)),
    "t_yard_west": (1500, -20000, 0, 0, -72, 7000, 55, (1200, 900)),
    "t_yard_east": (1500, 20000, 0, 0, -72, 7000, 55, (1200, 900)),
    "t_orchid_ramp": (-16500, -12800, 0, 0, -72, 8000, 55, (1200, 900)),
    "t_orchid_west_ramp": (-16200, -20900, 0, 0, -72, 7000, 55, (1200, 900)),
    "t_orchid_door": (-14300, -17900, 0, 0, -72, 6500, 55, (1200, 900)),
    "t_gallery_stair": (-8000, -18000, 0, 0, -72, 6500, 55, (1200, 900)),
    "t_bay_lane": (11500, 26200, -150, 0, -72, 10500, 55, (1200, 900)),
    "t_ravine_link": (13000, 21300, 0, 0, -72, 7000, 55, (1200, 900)),
    "t_ravine_stair": (24400, 9300, 0, 0, -72, 7000, 55, (1200, 900)),
    "t_nursery_mouth": (13400, -24600, 0, 0, -72, 9000, 55, (1200, 900)),
    "t_nursery_link": (15300, -4600, 0, 0, -65, 7000, 55, (1200, 900)),   # r3 eighteenth: -72 -> -65 (game camera 58-65); at 72 deg the tall dome ribs' hanging panes land on the ring walk and read as "arch feet" in the path
    "t_boiler_head": (-22800, 20600, 700, 0, -72, 7000, 55, (1200, 900)),
    "t_boiler_link": (-21300, 5000, 0, 0, -72, 7000, 55, (1200, 900)),
}
# name -> (x, y, yaw): the game camera
SPOTS = {
    "g_dome_ring_w": (3000, -11500, 0),
    "g_dome_bed_w": (7000, -11000, 0),
    "g_dome_supply": (2500, 0, 0),
    "g_planting_terrace": (-8500, 7500, 0),
    "g_pool": (-9000, -5000, 0),
    "g_potting": (-6000, -24000, 0),
    "g_potting_door": (0, -16500, 0),
    "g_shipping": (-6000, 24000, 0),
    "g_shipping_bay": (9500, 25500, 0),
    "g_nursery_deck": (13500, -15500, 0),
    "g_ravine": (15000, 15000, 0),
    "g_lab": (15800, 4200, 0),
    "g_orchid_bowl": (-22500, -17500, 0),
    "g_boiler": (-21500, 17500, 0),
    "g_reactive_pods": (22700, 27300, 0),
    "g_reactive_jaws": (-18300, -19400, 0),
}
# round 3: where the room pieces stand (new views, no "before" twin)
PIECES = {
    "p_potting_terrace": (-11000, -24000, 0),
    "p_shipping_stacks": (-11000, 27200, 0),
    "p_shipping_track": (-3500, 26000, 0),
    "p_nursery_beds": (14500, -11000, 0),
    "p_lab_bench": (16200, 5600, 0),
    # round 3b: the potting hall's trade on its own floor (two groups, the pot rows round the name), the pallets
    "p_potting_floor_w": (-9200, -28700, 0),
    "p_potting_floor_e": (-9000, -15900, 0),
    "p_potting_pots": (200, -22800, 0),
    "p_shipping_pallets": (200, 22600, 0),
    # round 3b, second pass: the fern beds and the joints a reader had listed
    "p_fern_beds": (15000, 11200, 0),
    "p_fern_beds_s": (13400, 15600, 0),
    "p_gate_west": (300, -14600, 0),
    "p_gate_east": (0, 14400, 0),
    "p_pool_walk": (-11000, 2800, 0),
    "p_orchid_stair": (-23400, -22300, 0),
    "p_ravine_walk": (16500, 13800, 0),
    "p_orchid_staging": (-23100, -17500, 0),
    "p_orchid_south": (-25800, -12100, 0),
    "p_boiler_flue": (-26200, 23400, 0),
    "p_boiler_header": (-20500, 16500, 0),
    "p_dome_specimen": (-2500, 0, 0),
}


def hide_editor_markers():
    """The player starts' markers (the RTS start's decal and text, the PlayerStart sprite) showed in the shots as "a flat, unshaded cyan rectangle" (every blind reader,
    2026-12-12); it is not drawn in the game. Hidden for the editor session only (transient, not saved)."""
    import unreal
    n = 0
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if isinstance(a, (unreal.PlayerStart, unreal.TargetPoint, unreal.Note)) or "PLayerStart" in a.get_class().get_name():
            a.set_is_temporarily_hidden_in_editor(True)
            n += 1
    unreal.log("GH shots: %d editor markers hidden" % n)
    return n


def run(tag, only=None, rooms=True, spots=True, pieces=True):
    hide_editor_markers()
    S.VIEWS = dict(ROOMS) if rooms else {}
    S.FAR_VIEWS = tuple(S.VIEWS)
    S.GAME_VIEWS = dict(SPOTS) if spots else {}
    if pieces:
        S.GAME_VIEWS.update(PIECES)
    return S.shots_hrs(tag, only=only)
