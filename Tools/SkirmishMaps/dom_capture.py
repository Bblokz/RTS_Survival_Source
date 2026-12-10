"""Screenshots of SK_Domruine (GPU editor only, run inside dom_editor_server). The capture code is spi_capture's,
pointed at this map's folder and views.

    import dom_capture as cap; _defer = cap.shots_hrs("r1")           # real renderer, game camera + far views
    import dom_capture as cap; _defer = cap.shots_deferred("r1")      # HDR scene captures (EXR), tonemap after

Never saves the map.
"""
import importlib

import spi_capture as S

importlib.reload(S)

S.OUT_ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/shots/"
# name -> (target x, y, z, yaw the camera looks along, pitch, distance cm, fov, size); x north, y east
S.VIEWS = {
    "hero_from_south": (1000, -2000, 200, 0, -32, 62000, 60, (1920, 1080)),
    "hero_from_west": (0, 2000, 200, 90, -30, 60000, 60, (1920, 1080)),
    "hero_choir": (0, 21000, 300, 60, -28, 22000, 55, (1920, 1080)),
    "rts_nave": (0, -9000, 100, 0, -55, 16000, 55, (1600, 900)),
    "rts_west_front": (0, -26500, 100, 0, -52, 13000, 55, (1600, 900)),
    "rts_chevet": (0, 22500, 200, 0, -52, 14000, 55, (1600, 900)),
    "rts_south_court": (-22000, -4500, 100, 0, -58, 12000, 55, (1600, 900)),
    "close_arcade": (-5600, -9000, 300, 20, -24, 4200, 55, (1600, 900)),
    "close_stair": (-3000, 19700, 150, 60, -22, 2600, 55, (1600, 900)),
    "close_transept": (-15000, -22200, 400, 60, -20, 6500, 55, (1600, 900)),
    "close_west_front": (0, -28500, 600, 90, -18, 9000, 55, (1600, 900)),
}
# round 5: crypts, tiers, apse altars, statues, room fog (only these: shots_hrs(tag, only=R5_VIEWS))
S.VIEWS.update({
    "r5_close_crypt": (-4100, -13900, -200, 25, -38, 3400, 55, (1600, 900)),
    "r5_close_crypt_arm": (-28400, -20600, -200, 25, -38, 4200, 55, (1600, 900)),
    "r5_close_apse": (-3300, 23200, 100, 70, -32, 5200, 55, (1600, 900)),
    "r5_close_statues": (-8140, -5750, 150, 20, -22, 2600, 55, (1600, 900)),
    "r5_close_altar": (-15000, -27300, 100, -90, -24, 2200, 55, (1600, 900)),
    "r5_close_tower_tiers": (-6700, -29300, 400, 20, -35, 4200, 55, (1600, 900)),
    "r5_close_end_tiers": (-28700, 13000, 400, 200, -35, 4600, 55, (1600, 900)),
    "r5_close_chapel_fog": (-10800, -4500, 100, 20, -30, 4200, 55, (1600, 900)),
})
S.FAR_VIEWS = tuple(S.VIEWS)
S.TOP = ("top_down", 66000.0, (2000, 2000))
# game camera at max zoom-out: name -> (target x, y, yaw); yaw 0 = the south player's view
S.GAME_VIEWS = {
    "base_s": (-23200, -4500, 0), "base_n": (23200, -4500, 180),
    "crossing": (0, -4500, 0), "vessel_w": (-800, -13000, 0), "west_crossing": (0, -23000, 0),
    "vorhalle": (0, -28300, 0), "east_crossing": (0, 11000, 0),
    "outer_aisle_s": (-7100, -10000, 0), "inner_aisle_s": (-4100, -8000, 0), "chapel_s": (-10800, -9500, 0),
    "w_transept_s": (-15000, -22200, 0), "e_transept_s": (-15000, 12800, 0), "side_altar_s": (-16000, 16500, 0),
    "tower_s": (-6200, -28300, 0), "arm_end_s": (-28100, -27000, 0),
    "choir": (0, 18500, 0), "hochaltar": (0, 21800, 0), "stair_lettner_s": (-1100, 14900, 0),
    "stair_amb_s": (-3000, 19700, 0), "ambulatory_s": (-4100, 20500, 0), "chevet_s": (-4400, 27000, 0),
    "gunpit_s": (-15800, 800, 0), "friedhof_s": (-20000, 24500, 0), "home_rdx_s": (-27000, -4500, 0),
    "side_altar_n": (16000, 16500, 180), "outer_aisle_n": (7100, -10000, 180),
    "r5_crypt_w_s": (-4100, -13900, 0), "r5_crypt_arm_s": (-28400, -20600, 0), "r5_apse_s": (-4100, 23200, 0),
    "r5_apse_head": (-900, 27000, 0), "r5_end_tiers_s": (-28700, 13000, 0), "r5_tower_tiers_s": (-6700, -29100, 0),
    "r5_chapel_fog_s": (-10800, -4500, 0), "r5_graveyard_s": (-21500, 26200, 0),
}
R5_VIEWS = tuple(k for k in list(S.VIEWS) + list(S.GAME_VIEWS) if k.startswith("r5_"))
# round 6: cover pieces and very large blocks (only these: shots_hrs(tag, only=R6_VIEWS))
S.VIEWS.update({
    "r6_close_inner_aisle": (-4600, -1200, 100, 20, -32, 3600, 55, (1600, 900)),
    "r6_close_transept_aisle": (-16200, -18000, 100, 20, -32, 3600, 55, (1600, 900)),
    "r6_close_altar_aisle": (-6000, 17000, 100, 20, -32, 3400, 55, (1600, 900)),
    "r6_close_vessel_block": (-1700, -13300, 150, 25, -28, 3200, 55, (1600, 900)),
    "r6_close_court_tower": (-24400, -11800, 150, 25, -28, 3800, 55, (1600, 900)),
    "r6_close_gable": (-8800, -24800, 150, 60, -26, 3400, 55, (1600, 900)),
    "r6_close_end_tiers": (-27800, 13000, 300, 200, -35, 4200, 55, (1600, 900)),
    # north home court with the hand-placed radixite pool (the tower block was left out there)
    "r6_close_north_pool": (25300, -11900, 100, 200, -38, 6500, 55, (1600, 900)),
    "r6_close_north_tower": (12200, 21200, 150, 205, -28, 3800, 55, (1600, 900)),
    "r6_close_vault": (-21700, -20700, 150, 25, -28, 3600, 55, (1600, 900)),
})
R6_MERGED = ("r6_close_north_pool", "r6_close_north_tower", "r6_close_vault", "r6_close_inner_aisle",
             "r6_close_vessel_block", "r6_close_gable")
S.GAME_VIEWS.update({
    "r6_inner_aisle_s": (-4500, -1000, 0), "r6_transept_aisle_s": (-15500, -18300, 0), "r6_court_s": (-22000, -9000, 0),
    "r6_vessel_s": (-1500, -13300, 0), "r6_altar_aisle_s": (-6000, 16800, 0), "r6_chapel_s": (-10800, 5000, 0),
    "r6_w_road_s": (-9500, -23500, 0), "r6_graveyard_s": (-15000, 22500, 0), "r6_inner_aisle_n": (4500, -1000, 180),
})
S.FAR_VIEWS = tuple(S.VIEWS)
R6_VIEWS = tuple(k for k in list(S.VIEWS) + list(S.GAME_VIEWS) if k.startswith("r6_"))


def _ground(x, y):
    import dom_map_build as D
    return D.gz(x, y)


S._ground = _ground
shots = S.shots
shots_deferred = S.shots_deferred
shots_hrs = S.shots_hrs
