"""Texture layout of the Velbert village, shared by the texture generator and the Blender generators (pure Python).

House set: one tile is 16 x 16 m (2048 px, 128 px/m). Props set: 8 x 8 m (256 px/m). Both repeat freely along U; along V they are split
into bands. Camp set (tents, nets, sacks): 4 x 4 m, 1024 px. Wood set (crates and
battens, painted and bare; no metal in it): 2 x 2 m, 1024 px. A face stays inside one band. `span` = metres of surface that the band shows (pads left out); it repeats every `span` metres.
"""
PAD = 0.05
HOUSE_TILE, PROPS_TILE, CAMP_TILE, WOOD_TILE = 16.0, 8.0, 4.0, 2.0
_HOUSE = [('zinc', .4), ('iron', .4), ('white', .4), ('green', .8), ('timber', .8), ('brick', .8), ('stone', 1.2), ('boards', 1.6), ('room', 1.2),
          ('plaster', 1.6), ('pattern', 1.6), ('roof', 2.8), ('slate', 2.4)]
_PROPS = [('signs', 1.5), ('plank', .5), ('log', .5), ('hay', .6), ('dry', 1.2), ('concrete', .7), ('sheet', .5), ('steel', .5), ('red', .3), ('pale', .3),
          ('olive', .3), ('porcelain', .15), ('glaze', .15), ('glass', .2), ('rope', .15), ('felt', .45)]

_CAMP = [('canvas', 1.0), ('fieldgrey', .7), ('splinter', .7), ('sod', .5), ('sack', .3), ('net', .2), ('blanket', .2), ('can', .4)]
_WOOD = [('woodpale', .6), ('woodolive', .6), ('oak', .4), ('bare', .4)]


def _bands(rows):
    out, v = {}, 0.0
    for name, h in rows:
        out[name] = (v, v + h)
        v += h
    return out, v


HOUSE, _h = _bands(_HOUSE)
PROPS, _p = _bands(_PROPS)
CAMP, _c = _bands(_CAMP)
WOOD, _w = _bands(_WOOD)
assert abs(_w - WOOD_TILE) < 1e-6
assert abs(_c - CAMP_TILE) < 1e-6 and abs(_h - HOUSE_TILE) < 1e-6 and abs(_p - PROPS_TILE) < 1e-6, (_h, _p)
THIN = {'porcelain': .015, 'glaze': .015, 'rope': .015, 'glass': .02, 'red': .02, 'pale': .02, 'olive': .02}


def pad(name):
    return .012 if name in CAMP else .008 if name in WOOD else THIN.get(name, .03 if name in PROPS else PAD)


def table(name):
    return (HOUSE, HOUSE_TILE) if name in HOUSE else (CAMP, CAMP_TILE) if name in CAMP else (WOOD, WOOD_TILE) if name in WOOD else (PROPS, PROPS_TILE)


def span(name):
    a, b = table(name)[0][name]
    return b - a - 2 * pad(name)


# courses per span, so that seams between repeats fall on a joint
COURSES = {'slate': 12, 'roof': 12, 'pattern': 8, 'brick': 10, 'timber': 4, 'plank': 4, 'woodpale': 4, 'woodolive': 4, 'oak': 2, 'bare': 3}
# signs: cells (u0, v0, u1, v1) in metres of the Props tile, v from the bottom of the band
SIGNS = {'velbert': (0, 1.0, 2, 1.5), 'langenberg': (2, 1.0, 4, 1.5), 'kupferdreh': (4, 1.0, 6, 1.5), 'inn': (6, 1.0, 8, 1.5),
         'stop': (0, 0, 1, 1), 'voltage': (1, 0, 2, 1), 'mile': (2, 0, 3, 1), 'timetable': (3, 0, 4, 1), 'sender': (4, 0, 5, 1), 'cross': (5, 0, 6, 1),
         'street': (6, 0, 7, 1), 'back': (7, 0, 8, 1)}
ROOMS = 4      # looks along U in the 'room' band, 4 m each
