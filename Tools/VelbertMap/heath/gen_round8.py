"""Round 8 (Blender 4.0, background): broom with a closed crown, Radixite crust with a soft scorched rim. Same names as before, other folder.
    blender -b --factory-startup -P gen_round8.py -> V:/RR_Velbert/heath/fbx8/, round8.json, V:/RR_Velbert/blender/heath/round8.blend"""
import json
import math
import os
import sys

import bpy
from mathutils import Euler, Matrix, Vector

sys.dont_write_bytecode = True
HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/'
sys.path.insert(0, HERE)


def load(name, stop='\ndef main('):
    s = open(HERE + name, encoding='utf-8').read()
    g = {'__name__': name, '__file__': HERE + name}
    exec(compile(s[:s.index(stop)], name, 'exec'), g)
    return g


GP, GL = load('gen_plants.py'), load('gen_land.py')
gw, Mesh, Land, CRUST, SCREE = GP['gw'], GP['Mesh'], GL['Land'], GL['CRUST'], GL['SCREE']
ss = GL['ss']


def broom(m, h, n=5):
    """Outer switches fall outwards; three stand upright through the middle; a crown of flat sprays closes the top, so the camera never looks into a hole."""
    m.star('Broom', h * 0.92, n, (24, 38), spread=0.05, bend=16, segs=2, wind=0.5)
    m.star('Broom', h, 3, (0, 9), spread=0.0, wind=0.5)
    k0 = len(m.v)
    m.star('Broom', h * 0.60, 5, (58, 74), spread=0.02, bend=8, segs=1, wind=0.45)
    m.v[k0:] = [p + Vector((0, 0, h * 0.40)) for p in m.v[k0:]]
    m.c[-5:] = [[(c[0] + 0.12, 1.0, c[2], 1.0) for c in f] for f in m.c[-5:]]      # the crown stands in the light
    m.star('Broom', h * 0.70, 4, (46, 60), spread=0.12, wind=0.4)


def crust(L, W, H):
    """Baked ground: whole in the middle, breaks up into loose scales towards the rim, then a scorched ring that fades into the grass."""
    def fn(t):
        r = t.r
        t.mound(L * 1.12, W * 1.12, H, CRUST, 4.0, 0.05, 0.30, nx=max(10, round(L / 0.42)), ny=max(8, round(W / 0.36)), moss=-0.4)
        hx, hy = L * 0.56, W * 0.56
        q_ = lambda p: math.hypot(p.x / hx, p.y / hy)                        # noqa: E731   0 in the middle, 1 at the rim
        for f in range(len(t.f)):
            t.col[f] = [(1, c[1], c[2], c[3]) for c in t.col[f]]
        for i in range(12):
            p = t.on_top()
            for _ in range(80):
                if q_(p) < 0.62:
                    break
                p = t.on_top()
            far = ss(0.25, 0.62, q_(p))
            s = r.uniform(0.55, 1.1) * (1 - 0.6 * far)
            q, n = r.uniform(0, 6.28), r.choice([5, 6, 7])
            e = [Vector((math.cos(q + 6.283 * k / n) * s * r.uniform(0.7, 1), math.sin(q + 6.283 * k / n) * s * r.uniform(0.6, 0.9), 0)) for k in range(n)]
            M = Matrix.Translation(p + Vector((0, 0, 0.03))) @ Euler((r.uniform(-0.2, 0.2), r.uniform(-0.2, 0.2), 0)).to_matrix().to_4x4()
            up, dn = [M @ (v + Vector((0, 0, 0.07))) for v in e], [M @ (v * 1.05 - Vector((0, 0, 0.14))) for v in e]
            ou, ov = r.random(), r.random()
            a = 1 - 0.35 * far
            t.slot = CRUST
            t.quad(up, [(v.x / 4 + ou, v.y / 4 + ov) for v in e], [(1, 0, 0, a)] * n)
            for k in range(n):
                j = (k + 1) % n
                t.quad([dn[k], dn[j], up[j], up[k]], [(e[k].x / 4 + ou, e[k].y / 4 + ov + 0.05), (e[j].x / 4 + ou, e[j].y / 4 + ov + 0.05), (e[j].x / 4 + ou, e[j].y / 4 + ov), (e[k].x / 4 + ou, e[k].y / 4 + ov)], [(0.6, 0, 0, a * 0.8)] * 4)
        for _ in range(int(L * W * 0.5)):                                      # crumbs in the rim zone
            a, d, s = r.uniform(0, 6.283), r.uniform(0.6, 0.92), r.uniform(0.07, 0.20)
            gw.rock(t, Vector((math.cos(a) * d * hx, math.sin(a) * d * hy, 0.01)), (s * 1.4, s, s * 0.5), 0.3, moss=0.0, shade=0.8)
        t.shade()

        def scorch(p):                                                       # darkest where the crust ends, gone at the outer edge
            q = q_(p)
            return 1 - 0.95 * ss(0.28, 0.58, q) * (1 - ss(0.62, 0.88, q))
        for i, f in enumerate(t.f):
            t.col[i] = [(c[0] * scorch(t.v[k]), c[1], c[2], c[3]) for k, c in zip(f, t.col[i])]
    return fn


PLANTS = dict(Broom_A=lambda m: broom(m, 1.7), Broom_B=lambda m: broom(m, 1.35, 4), Broom_Young=lambda m: broom(m, 0.9, 4), Broom_Crushed=GP['CRUSHED']['Broom_Crushed'])
LAND = dict(RadCrust_a=crust(8, 6.5, 0.22), RadCrust_b=crust(5, 4.4, 0.16), RadCrust_c=crust(11, 5.0, 0.26))


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.data.materials.new('MI_VEL_Plants')
    mats = [bpy.data.materials.new(n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Scree', 'MI_VEL_RadCrust')]
    out, F = {}, gw.OUT + 'fbx8/'
    os.makedirs(F, exist_ok=True)
    for name, fn in PLANTS.items():
        m = Mesh(sum(ord(c) * (i + 3) for i, c in enumerate(name)))
        fn(m)
        me = m.to_mesh('SM_VEL_Veg_' + name)
        out[me.name] = dict(gw.info(me, []), real=m.tris(), kind='plant')
        gw.export(me.name, me, [], F)
    for name, fn in LAND.items():
        t = Land(name)
        fn(t)
        used = sorted(set(t.mi))
        me = gw.to_mesh('SM_VEL_' + name, t.v, t.f, t.uv, t.col, mi=[used.index(i) for i in t.mi], angle=45)
        for i in used:
            me.materials.append(mats[i])
        gw.check_facing(me)
        out[me.name] = dict(gw.info(me, t.hulls), real=sum(len(p.vertices) - 2 for p in me.polygons), kind='crust')
        gw.export(me.name, me, t.hulls, F)
    for me in bpy.data.meshes:
        me.use_fake_user = True
    for n, w in out.items():
        print('ROUND8', n, w['real'], w['hulls'], w['min'], w['max'], w['slots'], flush=True)
    json.dump(out, open(gw.OUT + 'round8.json', 'w'), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/round8.blend')


main()
