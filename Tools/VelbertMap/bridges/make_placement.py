"""Placement of the package Bridges from brg_plan.py: one actor per crossing, stair and ramp at its layout centre, the loose pieces in the ravines.

    python make_placement.py            writes placement_draft.json
    python make_placement.py publish    writes placement.json. Terrain places every package that has this file: only after brg_test.py passed
"""
import json
import math
import os
import sys

import brg_plan as plan

HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Bridges/'
OUT = 'V:/RR_Velbert/bridges/placement_draft.json'
WALLS = json.load(open('V:/RR_Velbert/heath/wall_line.json'))
BED = -800
NAMES = dict(hb1='HighBridge', hb2='BrokenBridge', nb1='NorthBridge1', nb2='NorthBridge2', f1='Footbridge1', f2='Footbridge2')


def lips(n, x):
    """(west, east) y of ravine n at world x, from heath's wall line; None inside a crossing."""
    ys = []
    for r in WALLS['runs']:
        if r['kind'] == 'ravine' and r['id'].startswith('ravine%d' % n):
            for a, b in zip(r['lip'], r['lip'][1:]):
                if (a[0] - x) * (b[0] - x) <= 0 and a[0] != b[0]:
                    ys.append(a[1] + (x - a[0]) / (b[0] - a[0]) * (b[1] - a[1]))
    return (min(ys), max(ys)) if len(ys) >= 2 else None


def slope(n, x, side):
    a, b = lips(n, x - 500), lips(n, x + 500)
    return math.degrees(math.atan2(b[side] - a[side], 1000)) if a and b else 0.0


def actor(label, bp, at, yaw=0.0, tags=()):
    return {'label': 'VEL_BRG_' + label, 'class': HOME + '%s.%s_C' % (bp, bp), 'at': [round(q, 1) for q in at], 'yaw': round(yaw, 2), 'scale': 1, 'ground': False, 'tags': list(tags), 'props': {}}


def rows():
    out = []
    for i, n in NAMES.items():
        c = plan.frame(i)[0]
        out.append(actor(n, 'BP_VEL_' + n, (c[0], c[1], 0), tags=['VEL_BrokenBridge'] if i == 'hb2' else []))
    for i in plan.STAIRS:
        c = plan.frame(i)[0]
        out.append(actor('Stair%s' % i[1], 'BP_VEL_Stair%s' % i[1], (c[0], c[1], 0)))
    for i in plan.RAMPS:
        c = plan.frame(i)[0]
        out.append(actor('RampWalls%s' % i[1], 'BP_VEL_RampWalls%s' % i[1], (c[0], c[1], 0)))
    # weir: local +y points down the ravine (south), so +x lies across it
    w, e = lips(1, -5000)
    out.append(actor('Weir', 'BP_VEL_Weir', (-5000, (w + e) / 2, BED), 90 + (slope(1, -5000, 0) + slope(1, -5000, 1)) / 2))
    # east walls look west and catch the moon; +y of a piece points out of the rock. off: metres in front of the lip
    for k, (n, x, turn) in enumerate(((2, 12500, 22), (1, 12500, 22), (2, -13500, 18))):
        y = lips(n, x)[1]
        out.append(actor('Culvert%d' % (k + 1), 'BP_VEL_Culvert', (x, y - 430, BED), 180 + slope(n, x, 1) - turn))
    side = {0: 1, 1: -1}
    for k, (kind, n, x, s) in enumerate((('Stone', 1, -6400, 1), ('Rails', 1, -3600, 1), ('Stone', 1, 2300, 1), ('Rails', 2, -5200, 1), ('Stone', 2, -10200, 1), ('Stone', 2, 10800, 1), ('Rails', 2, 14300, 1),
                                         ('Rails', 1, 10700, 1), ('Stone', 1, 14300, 1), ('Stone', 1, -11300, 0), ('Rails', 2, -10600, 0), ('Stone', 2, 4900, 0))):
        got = lips(n, x)
        if not got:
            print('no lip', kind, n, x)
            continue
        yaw = slope(n, x, s) + (180 if s else 0)
        out.append(actor('Revetment%02d' % (k + 1), 'BP_VEL_Revetment' + kind, (x, got[s] - (360 if s else -360), BED), yaw))
    # round 7: timber beside the rails of ring 2 over stair s2 (origin from gen_trestle.py), and the map layer that only scene captures see
    # only what is installed: one class in the list that does not load, and terrain's import leaves the whole package out
    for label, bp, at in (('TrestleTimber', 'BP_VEL_TrestleTimber', (4100, 4961.7, 900)), ('MapLayer', 'BP_VEL_MapLayer', (0, 0, 20000))):
        if os.path.exists('D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Bridges/%s.uasset' % bp):
            out.append(actor(label, bp, at))
    return out


if __name__ == '__main__':
    r = rows()
    json.dump({'package': 'Bridges', 'prefix': 'VEL_BRG_', 'actors': r}, open(OUT.replace('_draft', '') if 'publish' in sys.argv else OUT, 'w'), indent=1)
    for a in r:
        print(a['label'], a['at'], a['yaw'])
