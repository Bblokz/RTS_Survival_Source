"""Things on the ground round the headquarters that block nothing: decals and duckboards (coordinator, 29 December). Read by camp_place.py, camp_ground_ue.py and camp_ground_look.py.
Places are metres north, east from the headquarters; yaw 0 = the long side runs north. A building may stand on all of this."""
import math

WS = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/Textures/T_VEL_WS_Yard_'                     # decal atlas of the package workshop, read only
MASTER = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal'                      # read only
DUCKBOARD = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/Meshes/SM_VEL_GUN_Duckboard'                 # package guns, read only
DEPTH = 15.0                                                                     # cm above and below the ground: hardly climbs the wall of a building on top
SINK = 4.6                                                                       # the duckboard is 9.4 cm high; 4.8 cm stay above the ground
TOP = 9.4
OWN = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Textures/T_VEL_CampGround_'                    # own atlas (camp_ground_tex.py): paths, places of tents, ruts
# type: atlas, cell, half length, half width (cm), tint, opacity, roughness factor. Wet spots of the yard atlas have a roughness of .10 to .22 and would mirror the moon: the factor lifts them above .4
W = (1.0, 1.0, 1.0)
DECALS = {
    'PathA': (OWN, 0, 600, 165, W, 1.0, 1.0), 'PathB': (OWN, 1, 600, 165, W, 1.0, 1.0), 'PathC': (OWN, 2, 600, 165, W, 1.0, 1.0),
    'TentA': (OWN, 3, 300, 235, W, 1.0, 1.0), 'TentB': (OWN, 4, 290, 230, W, 1.0, 1.0),
    'Ruts': (OWN, 5, 480, 175, W, 1.0, 1.0),
    'Oil_A': (WS, 0, 140, 140, W, .90, 4.5), 'Oil_C': (WS, 2, 140, 140, W, .90, 4.5), 'Drips': (WS, 4, 130, 130, W, .90, 4.5),
}
BOARD_TINT = (1.9, 1.75, 1.45)                                                    # weathered wood; in its own colour the board vanishes at night
PLACES = [                                                                       # type, north, east, yaw, scale
    ('PathA', 25.3, -15.0, 157, 1.0), ('PathB', 18.4, -11.7, 151.5, 1.0), ('PathC', 12.0, -7.8, 146, 1.0),                   # tents to the headquarters; each piece lies over the next by a third
    ('PathC', 7.6, -23.2, 110, 1.0), ('PathA', 4.6, -16.3, 117, 1.0),                                                          # handcart and fuel dump to the headquarters
    ('PathB', 14.8, -22.4, 142, 1.0), ('PathC', 9.6, -18.4, 141, 1.0),                                                           # stove cart to the headquarters
    ('PathB', -10.6, -23.0, 60, 1.0), ('PathA', -7.4, -16.0, 69, 1.0), ('PathC', -5.2, -8.4, 79, 1.0),                      # from the lower left to the vehicles: the free lower half of the first view
    ('Ruts', -16.6, 7.0, 12, 1.0), ('Ruts', -10.4, 8.0, 5, 1.0),                                                               # a lorry came from the south and stood over the oil
    ('Oil_A', -5.4, 8.6, 30, 1.0), ('Oil_C', 1.4, -25.0, 200, .9), ('Drips', -3.0, -9.4, 0, 1.0),
    ('Duckboard', 20.4, -12.8, 156, 1.1), ('Duckboard', 17.5, -11.1, 148, 1.1), ('Duckboard', 14.8, -9.5, 151, 1.1),            # on the path to the tents
]


def rules():
    """What the coordinator asked for, as far as numbers can say it."""
    bad = []
    n = sum(p[0] != 'Duckboard' for p in PLACES)
    if n > 15:
        bad.append('%d ground decals, at most 15' % n)
    if TOP - SINK >= 6:
        bad.append('duckboard stands %.1f cm high' % (TOP - SINK))
    for k, north, east, _, s in PLACES:
        if k == 'Duckboard' and s > 1.2:
            bad.append('duckboard scaled up')
        if math.hypot(north, east) > 45:
            bad.append('%s outside the build radius' % k)
    return bad
