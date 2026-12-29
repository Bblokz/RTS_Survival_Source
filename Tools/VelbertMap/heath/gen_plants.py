"""Heath plants, step 3 (Blender 4.0, background): meshes on the shared atlas, with the card builder of the Kursk steppe set (read only).
    blender -b --factory-startup -P gen_plants.py -> V:/RR_Velbert/heath/fbx/SM_VEL_Veg_*.fbx, plants.json, V:/RR_Velbert/blender/heath/plants.blend"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_walls as gw  # noqa: E402

Mesh, ring = gw.PL.ns['Mesh'], gw.PL.ns['ring']


def heather(m, h, at=(0, 0), old=0.25):
    c = 'HeatherOld' if m.r.random() < old else 'Heather'
    m.star(c, h, 5, (34, 50), at, spread=0.06)
    m.star(c, h * 0.9, 3, (8, 22), at, spread=0.02)
    m.dome('HeatherTop', h * 1.9, h * 0.35, at, wind=0.35, z=h * 0.42, ao=0.95)


def tuft(m, h, at=(0, 0)):
    m.star('Tussock', h, 5, (40, 52), at, bend=26, segs=2, spread=0.03)
    m.star('Tussock', h * 0.85, 3, (14, 28), at, spread=0.01)
    m.dome('TussockTop', h * 1.25, h * 0.42, at, wind=0.5, z=h * 0.16, ao=0.95)


def seats(m, n, rx, ry, sizes, gap=0.5, curve=0.0):
    out = []
    for _ in range(500):
        if len(out) == n:
            break
        u, v = m.r.gauss(0, 0.5), m.r.gauss(0, 0.5)
        if u * u + v * v > 1:
            continue
        h = sizes[0] + (sizes[1] - sizes[0]) * m.r.random() ** 1.5
        x, y = u * rx, v * ry + curve * (u * u - 0.3)
        if all(math.hypot(x - a, y - b) > gap * (h + q) for a, b, q in out):
            out.append((x, y, h))
    return out


def heather_drift(rx, ry, n, curve=0.0):
    def fn(m):
        for x, y, h in seats(m, n, rx, ry, (0.38, 0.72), 0.62, curve):
            heather(m, h, (x, y))
    return fn


def tussock_drift(rx, ry, n, curve=0.0):
    def fn(m):
        for x, y, h in seats(m, n, rx, ry, (0.4, 0.95), 0.6, curve):
            tuft(m, h, (x, y))
    return fn


def bracken(m, h, at=(0, 0), n=6, dead=0.4):
    y0 = m.r.uniform(0, 6.28)
    for i in range(n):                                               # fronds arch outwards: the camera sees their faces
        yaw = y0 + 2 * math.pi * i / n + m.r.uniform(-0.3, 0.3)
        front = Vector((-math.sin(yaw), math.cos(yaw), 0))
        m.card('Bracken', Vector((at[0], at[1], 0)) + front * 0.05, yaw, h * m.r.uniform(0.8, 1.2), m.r.uniform(22, 38), m.r.uniform(48, 72), 3, 1.1, wind=0.7, centre=(at[0], at[1], 0), flip=m.r.random() < 0.5)
    if m.r.random() < dead:
        m.star('BrackenDead', h * 0.55, 3, (44, 58), at, spread=0.1, wind=0.3)


def bracken_drift(n, rx, ry, lo=0.7, hi=1.15):
    def fn(m):
        for x, y, h in seats(m, n, rx, ry, (lo, hi), 0.42):
            bracken(m, h, (x, y))
    return fn


def bracken_flat(m):
    for x, y, h in seats(m, 6, 1.2, 0.9, (0.55, 0.85), 0.4):
        m.star('BrackenDead', h, 3, (58, 74), (x, y), spread=0.05, wind=0.2)


def bilberry(m):
    m.dome('BilberryTop', 1.0, 0.16, z=0.10, wind=0.2)
    for x, y in ring(m, 6, 0.5):
        m.star('Bilberry', m.r.uniform(0.24, 0.34), 3, (22, 40), (x, y), spread=0.03, wind=0.4)
        m.dome('BilberryTop', m.r.uniform(0.6, 0.9), 0.12, (x, y), z=0.09, wind=0.2)


def moss(m):
    m.dome('Moss', 1.0, 0.10, wind=0.0, z=0.02)
    for x, y in ring(m, 2, 0.6):
        m.dome('Moss', m.r.uniform(0.6, 0.85), 0.08, (x, y), wind=0.0, z=0.02)


def litter(m):
    m.dome('Litter', 1.6, 0.04, wind=0.0)
    m.dome('Litter', 1.2, 0.05, (0.7, 0.4), wind=0.0, z=0.02)


def broom(m, h=1.6, at=(0, 0), n=5):
    m.star('Broom', h, n, (14, 28), at, spread=0.08, bend=10, segs=2, wind=0.5)
    m.star('Broom', h * 0.75, 4, (36, 50), at, spread=0.14, wind=0.4)


def thorn(m, h=1.7):
    m.star('Thorn', h, 5, (10, 24), spread=0.12, bend=10, segs=2, wind=0.3)
    m.star('Thorn', h * 0.72, 5, (36, 50), spread=0.2, wind=0.25)
    m.dome('Litter', 1.5, 0.05, wind=0.0)


def bramble(m, h=1.0):
    m.star('Bramble', h, 5, (30, 50), spread=0.15, bend=40, segs=3, wind=0.4)
    for x, y in ring(m, 3, 0.6):
        m.star('Bramble', h * m.r.uniform(0.6, 0.85), 4, (34, 54), (x, y), spread=0.08, bend=34, segs=2, wind=0.4)


def hang(m):                                                            # turf over an edge, 2.4 m along X, hangs to -Y (Unreal +Y)
    for i in range(4):
        m.card('Fringe', (-0.9 + 0.6 * i + m.r.uniform(-0.1, 0.1), 0.05, 0.03), math.pi + m.r.uniform(-0.25, 0.25), m.r.uniform(0.45, 0.7), m.r.uniform(30, 60), 105, 3, wind=0.5, flip=m.r.random() < 0.5)


def crushed(cell, n, length, width, litter_=1.3):
    def fn(m):
        m.dome('Litter', litter_, 0.045, yaw=m.r.uniform(-0.15, 0.15), wind=0.0, stretch=1.15)
        for i in range(n):
            y = (i / max(1, n - 1) - 0.5) * 2 * width
            m.lying(cell, (-length * m.r.uniform(0.15, 0.85), y + m.r.uniform(-0.12, 0.12), 0.03 + 0.012 * i), m.r.uniform(-0.65, 0.65), length * m.r.uniform(0.75, 1.1), m.r.uniform(2, 6))
        m.c = [[(0.0, 0.62, c[2], 1.0) for c in f] for f in m.c]
    return fn


FOLIAGE = dict(Heather_A=lambda m: heather(m, 0.55), HeatherOld_A=lambda m: heather(m, 0.6, old=1.0), Heather_Drift=heather_drift(1.6, 1.1, 9), Heather_DriftB=heather_drift(2.1, 0.7, 8, 0.8), Heather_DriftC=heather_drift(1.2, 1.2, 6),
               Tussock_A=lambda m: tuft(m, 0.8), Tussock_Drift=tussock_drift(1.5, 1.1, 7), Tussock_DriftB=tussock_drift(1.9, 0.7, 6, -0.7), Bracken_A=lambda m: bracken(m, 1.0), Bracken_Drift=bracken_drift(6, 1.5, 1.2), Bracken_Flat=bracken_flat,
               Bilberry_Mat=bilberry, Moss_A=moss, Litter_A=litter, Broom_Young=lambda m: broom(m, 0.9, n=4), Bramble_Low=lambda m: bramble(m, 0.7), Turf_Hang=hang)
CRUSHABLE = dict(Broom_A=lambda m: broom(m, 1.7), Broom_B=lambda m: broom(m, 1.35, n=4), Thorn_A=thorn, Bramble_A=bramble, Bracken_Tall=lambda m: bracken(m, 1.3, n=8, dead=1), Heather_Tall=lambda m: heather(m, 0.85, old=0.5))
CRUSHED = dict(Broom_Crushed=crushed('Broom', 4, 1.4, 0.5), Thorn_Crushed=crushed('Thorn', 4, 1.35, 0.6, 1.7), Bramble_Crushed=crushed('Bramble', 4, 0.95, 0.5), Bracken_Crushed=crushed('Bracken', 6, 1.15, 0.6), Heather_Crushed=crushed('Heather', 4, 0.65, 0.35))


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.data.materials.new('MI_VEL_Plants').use_fake_user = True
    out = {}
    for role, group in (('foliage', FOLIAGE), ('crushable', CRUSHABLE), ('crushed', CRUSHED)):
        for name, fn in group.items():
            m = Mesh(sum(ord(c) * (i + 3) for i, c in enumerate(name)))
            fn(m)
            me = m.to_mesh('SM_VEL_Veg_' + name)
            me.use_fake_user = True
            out[me.name] = dict(gw.info(me, []), role=role, fringe=True, tris=m.tris())
            gw.export(me.name, me, [])
            print('PLANT', name, role, m.tris(), out[me.name]['min'], out[me.name]['max'], flush=True)
    json.dump(out, open(gw.OUT + 'plants.json', 'w'), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/plants.blend')


main()
