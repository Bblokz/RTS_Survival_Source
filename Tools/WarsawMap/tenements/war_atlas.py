"""Atlas of the Warsaw house textures, shared by the texture generator and the Blender generator (pure Python).

One texture tile is 16 m x 16 m (RuinWallTile 0.25; UV0 is 1 unit = 4 m). It repeats freely in U. In V it is split into bands, so
plaster, papered rooms, roof tiles, tarred sheet, wood and iron share one material slot. A face must stay inside its band.
"""
TILE = 16.0
PAD = 0.06
STOREY = 3.3                 # wall metres of one plaster / room period
GROUND = 3.9                 # height of the ground floor; storey lines at 0.6 + 3.3 k
LINE0 = 0.6
LEVELS = [0.0, 3.9, 7.2, 10.5, 13.8, 17.1]
BANDS = {                    # metres of texture from the bottom (first, last)
    'iron': (0.0, 0.4),
    'wood': (0.4, 1.4),
    'sheet': (1.4, 3.0),     # tarred or rusted roof sheet; broken = roof boards
    'tile': (3.0, 5.0),      # clay roof tiles; broken = battens
    'room': (5.0, 8.6),
    'rust': (8.6, 12.3),     # ground floor plaster with cut joints
    'plaster': (12.3, 16.0),
}
PERIOD = {'iron': 0.3, 'wood': 0.88, 'sheet': 1.5, 'tile': 1.9, 'room': STOREY, 'rust': STOREY, 'plaster': STOREY}    # wall metres one band covers
ROOMS = (0.0, 3.6, 8.2, 11.9, 16.0)     # room borders along U in the 'room' band


def band_v(band, f):
    v0, v1 = BANDS[band]
    return (v0 + PAD + (v1 - v0 - 2 * PAD) * f) / 4.0
