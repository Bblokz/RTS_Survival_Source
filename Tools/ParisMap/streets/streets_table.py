"""One table for the whole Paris street set: rules for crushing, health, cover, and where each piece belongs.
Used by streets_blueprints.py, streets_test.py and make_kit_table.py. No unreal import here."""
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Paris/Streets'
SOURCE = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisStreets/'
SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Paris/streets/'
ANY, MEDIUM, HEAVY = 'ANY_TANK', 'MEDIUM_OR_HEAVY_TANK', 'HEAVY_TANK'
NAV_AREA = {ANY: 'RTS_NavArea_BlockChar', MEDIUM: 'RTS_NavArea_BlockCharLight', HEAVY: 'RTS_NavArea_BlockCharLightMedium'}


def _p(rule, health, dr, tip, sink, time, cue, remnant, debris, aim, places, spacing, weight, face='street', nav='all', note=''):
    return dict(rule=rule, health=health, dr=dr, tip=tip, sink=sink, time=time, cue=cue, remnant=remnant, debris=debris, aim=aim,
                places=places, spacing_m=spacing, weight=weight, face=face, nav=nav, note=note)


# places: kerb (0.6 m inside the pavement edge), tree_row, pavement, wall (back against a facade), median, square, carriageway,
# choke (across a street). face: street = +X looks to the road, away_from_wall = +X looks away from the facade, any.
# nav: all = one box over the footprint, hulls = one box per low hull, post = a thin box at the pivot only, none.
PROPS = {
    'LampCluster':          _p(ANY, 160, 2, .85, 25, 1.05, 'metal', 'Iron', 'Iron', [(0, 0, 200)], ['kerb', 'median', 'square'], 25, 6, 'any'),
    'LampCluster_Fallen':   _p(ANY, 120, 2, .10, 60, 1.0, 'metal', 'Iron', 'Iron', [(0, 0, 60)], ['kerb', 'square'], 25, 2, 'any', 'hulls'),
    'LampSingle':           _p(ANY, 140, 2, .85, 25, 1.05, 'metal', 'Iron', 'Iron', [(0, 0, 200)], ['kerb'], 25, 6, 'any'),
    'LampSingle_Bent':      _p(ANY, 100, 2, .85, 25, 1.05, 'metal', 'Iron', 'Iron', [(0, 0, 80)], ['kerb'], 25, 2, 'any', 'post'),
    'AdColumn':             _p(MEDIUM, 450, 4, .70, 60, 1.25, 'metal', 'Iron', 'Iron', [(0, 0, 170)], ['pavement', 'square'], 70, 3, 'any'),
    'AdColumn_Fallen':      _p(MEDIUM, 350, 4, .08, 150, 1.4, 'metal', 'Iron', 'Iron', [(0, 0, 40), (210, -30, 60)], ['pavement', 'square'], 70, 1, 'any', 'hulls'),
    'AdPanelWall_A':        _p(ANY, 120, 0, .30, 140, 1.0, 'metal', 'Iron', 'Iron', [(4, 0, 230)], ['wall'], 30, 3, 'away_from_wall', 'none',
                               'hangs on the facade, bottom edge 1.3 m above the ground'),
    'AdPanelWall_B':        _p(ANY, 140, 0, .30, 60, 1.0, 'metal', 'Iron', 'Iron', [(4, 0, 140)], ['wall'], 30, 3, 'away_from_wall'),
    'AdHoarding':           _p(ANY, 220, 0, .85, 25, 1.1, 'wood', 'Wood', 'Wood', [(0, 0, 180)], ['pavement', 'square'], 60, 2, 'street', 'hulls'),
    'Kiosk':                _p(MEDIUM, 420, 2, .55, 70, 1.25, 'metal', 'Wood', 'Iron', [(0, 0, 130)], ['pavement', 'square'], 90, 3, 'street'),
    'Kiosk_Burnt':          _p(MEDIUM, 300, 2, .40, 90, 1.2, 'metal', 'Iron', 'Iron', [(0, 0, 110)], ['pavement', 'square'], 90, 2, 'street'),
    'Bench':                _p(ANY, 130, 0, .16, 105, 1.0, 'wood', 'Wood', 'Wood', [(0, 0, 50)], ['pavement', 'square', 'median'], 18, 5, 'street'),
    'Bench_Broken':         _p(ANY, 90, 0, .16, 105, 1.0, 'wood', 'Wood', 'Wood', [(0, 0, 45)], ['pavement', 'square', 'median'], 18, 4, 'street'),
    'Fountain':             _p(MEDIUM, 420, 6, .60, 60, 1.2, 'metal', 'Iron', 'Iron', [(0, 0, 110)], ['pavement', 'square'], 120, 2, 'any'),
    'TreeDead':             _p(MEDIUM, 450, 2, .62, 40, 1.45, 'stump', 'Tree', 'Wood', [(0, 0, 170)], ['tree_row', 'median', 'square'], 8, 7, 'any'),
    'TreeStump':            _p(MEDIUM, 300, 2, .30, 130, 1.1, 'stump', 'Wood', 'Wood', [(0, 0, 90)], ['tree_row', 'median', 'square'], 8, 3, 'any', 'post'),
    'CafeSet':              _p(ANY, 90, 0, .12, 110, 1.0, 'wood', 'Wood', 'Wood', [(0, -62, 60)], ['wall_front', 'square'], 6, 4, 'any'),
    'CafeSet_Tumbled':      _p(ANY, 80, 0, .12, 110, 1.0, 'wood', 'Wood', 'Wood', [(0, 70, 40)], ['wall_front', 'square', 'pavement'], 6, 5, 'any'),
    'AwningFrame':          _p(ANY, 110, 0, .10, 320, 1.2, 'metal', 'Iron', 'Wood', [(80, 0, 270)], ['wall'], 8, 5, 'away_from_wall', 'none',
                               'back edge on the facade; put a CafeSet 1 m in front of the wall below it'),
    'TramStop':             _p(MEDIUM, 380, 2, .20, 280, 1.3, 'metal', 'Iron', 'Iron', [(-62, 0, 90)], ['kerb'], 180, 2, 'street', 'hulls'),
    'BollardChain':         _p(ANY, 200, 6, .14, 105, 1.0, 'metal', 'Iron', 'Iron', [(0, 0, 50)], ['kerb', 'square'], 4, 5, 'street'),
    'BollardChain_Broken':  _p(ANY, 160, 6, .14, 105, 1.0, 'metal', 'Iron', 'Iron', [(0, 180, 50)], ['kerb', 'square'], 4, 3, 'street', 'hulls'),
    'MetroEntrance':        _p(MEDIUM, 900, 6, .05, 330, 2.0, 'metal', 'Iron', 'Iron', [(0, 0, 50), (250, 150, 180)], ['pavement', 'square'], 250, 1, 'any',
                               note='+X is the stair mouth: turn it along the pavement'),
    'MetroEntrance_Broken': _p(MEDIUM, 700, 6, .05, 330, 2.0, 'metal', 'Iron', 'Iron', [(0, 0, 50)], ['pavement', 'square'], 250, 1, 'any',
                               note='+X is the stair mouth: turn it along the pavement'),
}


def _side(kind, xs, y, start=1):
    """Sockets along both long sides (X direction), Unreal axes, looking at the body."""
    out = []
    for s in (1, -1):
        out += [(kind, x, s * y, -90.0 * s) for x in xs]
    return out


# Natural cover: (type, x, y, yaw) in Unreal mesh axes, z = 0.
COVER = {
    'CarSaloon': dict(rule=MEDIUM, health=900, dr=6, cue='metal', remnant='Car', debris='Iron', places=['carriageway', 'kerb'], spacing_m=22, weight=6,
                      sockets=_side('crouch', (-120, 0, 120), 118)),
    'CarSmall': dict(rule=MEDIUM, health=800, dr=6, cue='metal', remnant='Car', debris='Iron', places=['carriageway', 'kerb'], spacing_m=22, weight=6,
                     sockets=_side('crouch', (-105, 0, 105), 114)),
    'CarVan': dict(rule=MEDIUM, health=1000, dr=6, cue='metal', remnant='Car', debris='Iron', places=['carriageway', 'kerb'], spacing_m=30, weight=4,
                   sockets=[('crouch', 110, 106, -90.0), ('crouch', 110, -106, 90.0), ('standing', -128, 116, -90.0), ('standing_right', -128, -116, 90.0)]),
    'BusFallen': dict(rule=HEAVY, health=2600, dr=10, cue='metal', remnant='Iron', debris='Iron', places=['carriageway', 'choke'], spacing_m=200, weight=1,
                      sockets=[('standing', 365, -182, 90.0), ('standing_right', -412, -182, 90.0), ('standing_right', 300, 170, -90.0), ('standing', -375, 170, -90.0)]),
    'PavingBarricade': dict(rule=MEDIUM, health=1500, dr=10, cue='rock', remnant='Stones', debris='Stone', places=['choke', 'carriageway'], spacing_m=80, weight=3,
                            sockets=[('crouch', s * 118, y, 180.0 if s > 0 else 0.0) for s in (1, -1) for y in (-220, -110, 0, 110, 220)]),
    'PavingBarricade_Short': dict(rule=MEDIUM, health=1000, dr=10, cue='rock', remnant='Stones', debris='Stone', places=['choke', 'carriageway'], spacing_m=60, weight=3,
                                  sockets=[('crouch', s * 118, y, 180.0 if s > 0 else 0.0) for s in (1, -1) for y in (-55, 55)]),
}
STATION = ('MetroStation', 'MetroStation_Barricade', 'MetroStation_Signal')
