"""Terrain's own views of the start and the forward base, from the placement of the package camps, in Blender under the night light (before a turn of the graphics card is spent).
Blender5.0.exe -b --factory-startup --python camp_view.py -- [draft|live] [view,view]   -> V:/RR_Velbert/village/preview/view_<name>.png. The ground is a plain stand-in, the tracks are flat strips."""
import importlib
import json
import math
import sys

import bpy
from mathutils import Vector

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village', 'V:/RR_Velbert/terrain']
sys.argv = sys.argv[:sys.argv.index('--') + 1] + ['none', 'CampTent_A'] + sys.argv[sys.argv.index('--') + 1:]
opts = sys.argv[-2:]
src = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village/preview.py', encoding='utf-8').read()
src = src[:src.index('for name, keys, *opt in jobs:')]
sys.argv = [sys.argv[0], '--', 'x', 'CampTent_A']
exec(compile(src, 'preview.py', 'exec'))
drop = json.load(open('V:/RR_Velbert/camps/%splacement.json' % ('draft_' if opts[0] == 'draft' else '')))['actors']
drop += [a for a in json.load(open('V:/RR_Velbert/village/%splacement.json' % ('draft_' if opts[0] == 'draft' else '')))['actors'] if 'StoveCart' in a['label'] or 'LorryLoad_02' in a['label']]
tracks = json.load(open('V:/RR_Velbert/camps/tracks.json'))['tracks']
L_ = json.load(open('V:/RR_Velbert/terrain/gen/Ger_Velbert_layout.json'))
BASE = {'hq': (-21000, -29600), 'fob': (-16800, 12000)}
VIEWS = {'first': ('hq', 30.46, 70), 'start': ('hq', 30.46, 70, 8, -16), 'start_usual': ('hq', 30, 58), 'form_camp': ('hq', 52, 58), 'fob': ('fob', 52, 58), 'yard': ('fob', 34, 52, 36, -8)}
earth = bpy.data.materials.new('earth')
earth.use_nodes = True
earth.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.17, .145, .10, 1)
earth.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = .95
for name in (opts[1].split(',') if opts[1] != 'all' else VIEWS):
    base, arm, pitch, *mid = VIEWS[name]
    bx, by = BASE[base]
    for o in [o for o in bpy.data.objects if o.name.startswith('item')]:
        bpy.data.objects.remove(o)
    for a in drop:
        n, e = (a['at'][0] - bx) / 100, (a['at'][1] - by) / 100
        if abs(n) > 90 or abs(e) > 90 or 'CampGround' in a['class']:                     # ground decals exist only in Unreal
            continue
        key = a['class'].rsplit('BP_VEL_', 1)[-1][:-2]
        o = bpy.data.objects.new('item_' + key, get(key))
        bpy.context.scene.collection.objects.link(o)
        o.location, o.rotation_euler[2], o.scale = (n, -e, 0), -math.radians(a['yaw']), (a['scale'],) * 3
    for w, pts in [(t['width'], t['points']) for t in tracks] + [(200, p) for p in L_['ways']]:
        for p, q in zip(pts, pts[1:]):
            p, q = [Vector(((c[0] - bx) / 100, -(c[1] - by) / 100, .02)) for c in (p, q)]
            if min(p.length, q.length) > 95 or (q - p).length < .1:
                continue
            for sg in (-1, 1):                                                       # two wheel ruts
                s = Vector((-(q - p).y, (q - p).x, 0)).normalized()
                r = [p + s * (sg * .75 + k * .28) for k in (-1, 1)] + [q + s * (sg * .75 + k * .28) for k in (1, -1)]
                me = bpy.data.meshes.new('t')
                me.from_pydata([tuple(v) for v in r], [], [(0, 1, 2, 3)])
                me.materials.append(earth)
                bpy.context.scene.collection.objects.link(bpy.data.objects.new('item_t', me))
    if base == 'hq':
        for at, yaw in (((3, 5.2), 0), ((4, -5), 1.0), ((-3, -4.5), 2.0), ((6, 0), 0)):              # the first units, as in terrain's picture
            tank(at, yaw)
    LR.night()
    n, e = mid or (0, 0)
    LR.camera((n, -e, 0), arm, pitch, 0, 90)
    sc.render.resolution_x, sc.render.resolution_y = 1600, 900
    sc.render.filepath = 'V:/RR_Velbert/village/preview/view_%s.png' % name
    bpy.ops.render.render(write_still=True)
    print('SAVED', sc.render.filepath, flush=True)
