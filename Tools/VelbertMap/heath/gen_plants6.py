"""Round 6 plants (Blender 4.0, background) on the atlas of compose_mats.py: ragged joined mats, combed straw, fallen fern. No cell and no mesh is round, every kind has at least three shapes, +X = the way the wind leans them.
    blender -b --factory-startup -P gen_plants6.py  -> fbx6/SM_VEL_Veg_*.fbx, plants6.json, V:/RR_Velbert/blender/heath/plants6.blend"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'gen_walls6.py'), encoding='utf-8').read()
exec(compile(src[:src.index('class Wall6(gw.Wall):')], 'gen_walls6_top', 'exec'), globals())


def heath(parts, rows, dead=0.0):
    """parts: (cell, size, x, y, yaw degrees); rows: (x, y, yaw, height)."""
    def fn(m):
        for i, (c, s, x, y, a) in enumerate(parts):
            m.drape(c, s, m.r.uniform(0.17, 0.30), (x, y), z=0.02 + 0.03 * i, yaw=math.radians(a))
        for x, y, a, h in rows:
            low_row(m, 'HeathDeadRow' if m.r.random() < dead else 'HeathRow', x, y, math.radians(a), h, 2)
    return fn


def lean(m, cell, x, y, h, n, tilt=(20, 48), spread=0.12, width=1.0):
    """Cards that all lean more or less down the wind (+X)."""
    for _ in range(n):
        m.card(cell, Vector((x + m.r.gauss(0, spread), y + m.r.gauss(0, spread), 0)), -math.pi / 2 + m.r.gauss(0, 0.5), h * m.r.uniform(0.75, 1.15), m.r.uniform(*tilt), 22, 2, width, wind=0.8, centre=(x, y, 0), flip=m.r.random() < 0.5)


def straw(parts, tufts):
    def fn(m):
        for i, (c, s, x, y, a) in enumerate(parts):
            m.drape(c, s, m.r.uniform(0.10, 0.20), (x, y), z=0.02 + 0.02 * i, yaw=math.radians(a), wind=0.4)
        for x, y, h, n in tufts:
            lean(m, 'StrawLean', x, y, h, n)
    return fn


def fern(parts):
    """parts: (cell, size, x, y, yaw, height): each plant is one uneven fan, higher on one side."""
    def fn(m):
        for c, s, x, y, a, h in parts:
            m.drape(c, s, h * 0.55, (x, y), z=0.10 if c != 'FernMat' else 0.03, yaw=math.radians(a), wind=0.6, tip=h * 0.35 if c != 'FernMat' else 0.0, ao=0.6)
            if c != 'FernMat':                                           # what you see from the side
                m.drape('FernTopB' if c == 'FernTopA' else 'FernTopA', s * 0.62, h * 0.4, (x + m.r.uniform(-0.2, 0.2), y + m.r.uniform(-0.2, 0.2)), z=0.05, yaw=math.radians(a + m.r.uniform(80, 200)), wind=0.4, tip=h * 0.25, ao=0.5)
    return fn


A, B, C, T_, D = 'HeathTopA', 'HeathTopB', 'HeathTopC', 'HeathTorn', 'HeathDead'
SA, SB, SM = 'StrawTopA', 'StrawTopB', 'StrawMat'
PLANTS = dict(
    Heath_MatA=heath([(A, 2.9, -0.5, 0.1, 15), (C, 2.3, 1.2, -0.5, 130), (T_, 1.8, 0.9, 0.9, -40)], [(-0.7, 0.1, 25, 0.34), (1.1, -0.4, -30, 0.30)]),
    Heath_MatB=heath([(B, 3.0, 0.0, -0.3, -12), (A, 2.2, -1.6, 0.6, 200), (B, 2.1, 1.7, 0.4, 70)], [(0.4, -0.4, 5, 0.30), (-1.5, 0.5, 50, 0.36)]),
    Heath_MatC=heath([(C, 2.5, 0.2, 0.0, 40), (T_, 2.0, -1.1, -0.8, 100), (D, 1.7, 0.8, 1.2, 20)], [(0.1, 0.1, 80, 0.38), (-1.0, -0.6, 10, 0.27)], 0.3),
    Heath_TornA=heath([(T_, 1.9, 0, 0, 10), (T_, 1.1, 1.1, 0.5, 160)], [(-0.3, 0.0, 20, 0.28)]),
    Heath_TornB=heath([(C, 1.5, -0.2, 0.1, 75), (T_, 1.3, 0.7, -0.6, -60)], [(0.0, 0.0, -45, 0.33)]),
    Heath_DeadA=heath([(D, 2.0, 0, 0, 0), (D, 1.3, 1.0, 0.6, 140)], [(0.1, 0.0, 15, 0.34), (0.9, 0.5, -50, 0.27)], 1.0),
    Heath_DeadB=heath([(D, 1.6, 0.1, 0.1, 210), (SM, 1.7, -0.6, -0.5, 30)], [(0.0, 0.1, 60, 0.38)], 1.0),
    Straw_A=straw([(SA, 1.5, 0.1, 0, 4), (SB, 1.1, -0.4, 0.4, -20)], [(-0.3, 0.0, 0.55, 3)]),
    Straw_B=straw([(SB, 1.8, 0.2, 0, -8), (SA, 1.0, 0.5, -0.5, 25)], [(-0.2, 0.0, 0.42, 2), (0.5, -0.4, 0.34, 2)]),
    Straw_C=straw([(SM, 1.5, 0, 0, 50)], [(0.0, 0.1, 0.68, 4)]),
    Straw_DriftA=straw([(SM, 2.6, -0.4, 0, 10), (SB, 1.8, 1.0, 0.6, -15), (SA, 1.6, -1.4, -0.7, 12), (SA, 1.2, 0.9, -0.8, 30)], [(0.7, 0.5, 0.60, 3), (-1.5, -0.6, 0.45, 2), (-0.2, 0.1, 0.36, 2)]),
    Straw_DriftB=straw([(SB, 2.0, -1.2, 0.3, 5), (SB, 1.7, 0.3, -0.2, -25), (SM, 2.0, 1.6, 0.1, 160), (SA, 1.1, 0.4, 0.8, 0)], [(-1.4, 0.3, 0.50, 3), (0.2, -0.2, 0.70, 3), (1.6, 0.2, 0.38, 2)]),
    Fern_A=fern([('FernTopA', 1.7, 0, 0, 20, 0.62), ('FernMat', 1.4, -0.4, 0.4, 100, 0.10)]),
    Fern_B=fern([('FernTopB', 1.8, 0, 0, -35, 0.75)]),
    Fern_C=fern([('FernTopA', 1.3, 0.4, 0.2, 160, 0.45), ('FernTopB', 1.4, -0.4, -0.2, 40, 0.58)]),
    Fern_DriftA=fern([('FernMat', 2.4, 0, 0, 30, 0.12), ('FernTopA', 1.7, 0.9, 0.4, -10, 0.62), ('FernTopB', 1.9, -0.9, -0.3, 110, 0.78), ('FernTopB', 1.3, 0.2, -1.0, 250, 0.5)]),
    Fern_DriftB=fern([('FernTopB', 1.7, -1.4, 0.2, 15, 0.66), ('FernTopA', 1.9, 0.1, -0.3, 75, 0.72), ('FernTopB', 1.5, 1.4, 0.3, 200, 0.55), ('FernMat', 2.0, 0.6, 0.7, 140, 0.10)]),
    Fern_Dead=fern([('FernMat', 2.2, 0, 0, 0, 0.12), ('FernMat', 1.5, 1.0, 0.7, 130, 0.10)]),
)


def patch(seed, L, bend, kinds):
    """Overgrown strip L m long in one mesh: fern in the middle, heather and straw round it, thinning out; takes the place of single tall plants."""
    import random
    q = random.Random(seed)
    seats = []
    for _ in range(int(L * 2.6)):
        u = q.uniform(-1, 1)
        seats.append((u * L / 2, bend * (u * u - 0.4) + q.gauss(0, 0.9) * (1.15 - abs(u)), 1 - abs(u)))

    def fn(m):
        for x, y, w in sorted(seats, key=lambda t: t[2]):
            k = kinds[0] if q.random() < w * 0.9 else q.choice(kinds)
            a = q.uniform(0, 360)
            if k == 'fern':
                fern([(q.choice(('FernTopA', 'FernTopB', 'FernTopB')), q.uniform(1.4, 2.1), x, y, a, q.uniform(0.6, 1.05) * (0.6 + 0.4 * w))])(m)
            elif k == 'heath':
                heath([(q.choice((A, B, C, T_, D)), q.uniform(1.7, 2.8), x, y, a)], [(x, y, a, q.uniform(0.3, 0.5))], 0.25)(m)
            else:
                straw([(q.choice((SA, SB, SM)), q.uniform(1.3, 2.2), x, y, q.gauss(0, 30))], [(x, y, q.uniform(0.45, 0.8), 2)])(m)
    return fn


PATCHES = dict(Patch_A=patch(3, 9.0, 1.3, ('fern', 'heath', 'straw')), Patch_B=patch(8, 7.5, -0.9, ('heath', 'fern', 'heath', 'straw')), Patch_C=patch(21, 10.0, 0.6, ('fern', 'straw', 'heath', 'fern')))
SHADOW = ('Heath_Mat', 'Fern_Drift', 'Fern_B', 'Heath_Dead')


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.data.materials.new('MI_VEL_Mats').use_fake_user = True
    out, more = {}, {}
    for name, fn in dict(PLANTS, **PATCHES).items():
        m = Mesh(sum(ord(c) * (i + 3) for i, c in enumerate(name)))
        fn(m)
        me = m.to_mesh('SM_VEL_Veg_' + name)
        me.use_fake_user = True
        (more if name in PATCHES else out)[me.name] = dict(gw.info(me, []), tris=m.tris(), shadow=any(name.startswith(s) for s in SHADOW))
        gw.export(me.name, me, [], OUT + 'fbx6/')
        print('PLANT', name, m.tris(), flush=True)
    json.dump(out, open(OUT + 'plants6.json', 'w'), indent=1)
    json.dump(more, open(OUT + 'extra6.json', 'w'), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/plants6.blend')


main()
