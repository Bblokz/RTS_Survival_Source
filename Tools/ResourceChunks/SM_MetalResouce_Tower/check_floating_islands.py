"""Floating check per mesh island. Mirrors preview_depletion's order (stump 15%, jitter 8%) over several jitter seeds.
Args: <chunked.fbx> [seeds=7,0,1,...] [tol=0.004] [jitter_h=0.08] [thr_jitter=1.0] [verbose=1] [render=<stage> renderdir=<dir>]
An island is a connected piece of one chunk. Islands touch if their triangles overlap or come within tol.
Grounded = connected through visible islands to an island whose bottom is in the lowest 5%."""
import json
import os
import random
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

OUTSIDE = 127
args = sys.argv[sys.argv.index('--') + 1:]
path = args[0]
opts = dict(a.split('=') for a in args[1:])
seeds = [int(s) for s in opts.get('seeds', '7,0,1,2,3,4,5,6').split(',')]
verbose = int(opts.get('verbose', '0'))
stages = list(range(5, 100, 5))
TOL_FRAC = float(opts.get('tol', '0.004'))
GROUND_FRAC = 0.03
JITTER_H = float(opts.get('jitter_h', '0.08'))  # game: OrderHeightJitter
THR_JITTER = float(opts.get('thr_jitter', '1.0'))  # game: ThresholdJitter


def load(p):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=p)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH' and not o.name.startswith('UCX_')]
    for o in list(bpy.context.scene.objects):
        if o.name.startswith('UCX_'):
            bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.object.select_all(action='DESELECT')
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return obj


def build_order(obj, ids, generator):
    mesh = obj.data
    chunks = {}
    for polygon, chunk in zip(mesh.polygons, ids):
        if chunk == OUTSIDE:
            continue
        entry = chunks.setdefault(chunk, {'area': 0.0, 'centre': Vector((0, 0, 0)), 'weight_sum': 0.0})
        world = obj.matrix_world @ polygon.center
        entry['area'] += polygon.area
        entry['centre'] += world * polygon.area
        entry['weight_sum'] += polygon.area
    for entry in chunks.values():
        entry['centre'] /= max(entry['weight_sum'], 1e-9)
    heights = [e['centre'].z for e in chunks.values()]
    span = (max(heights) - min(heights)) if heights else 0.0
    order_height = {c: e['centre'].z + generator.uniform(-1, 1) * span * JITTER_H for c, e in chunks.items()}
    ordered = sorted(chunks, key=lambda c: order_height[c])
    total = sum(e['area'] for e in chunks.values())
    stump, stump_weight, first = set(), 0.0, 0
    while first < len(ordered) - 1 and stump_weight + chunks[ordered[first]]['area'] <= total * 0.15:
        stump.add(ordered[first])
        stump_weight += chunks[ordered[first]]['area']
        first += 1
    breakable = max(total - stump_weight, 1e-9)
    thresholds, above = {}, 0.0
    for chunk in reversed(ordered[first:]):
        share = chunks[chunk]['area'] / breakable
        middle = (above + chunks[chunk]['area'] * 0.5) / breakable
        thresholds[chunk] = min(max(middle + generator.uniform(-0.5, 0.5) * share * THR_JITTER, 0.002), 0.998)
        above += chunks[chunk]['area']
    for chunk in stump:
        thresholds[chunk] = 2.0
    return thresholds, stump


obj = load(path)
mesh = obj.data
layer = mesh.uv_layers.get('ChunkId')
ids = [int(round(layer.data[p.loop_indices[0]].uv[0])) for p in mesh.polygons]
mw = obj.matrix_world
verts = [mw @ v.co for v in mesh.vertices]
zmin = min(v.z for v in verts)
height = max(v.z for v in verts) - zmin
tol = height * TOL_FRAC

# islands: union-find over vertex positions within each chunk
parent = {}


def find(x):
    while parent[x] != x:
        parent[x] = parent[parent[x]]
        x = parent[x]
    return x


def key(i):
    v = verts[i]
    return (round(v.x, 4), round(v.y, 4), round(v.z, 4))


poly_island_key = []
for p, c in zip(mesh.polygons, ids):
    ks = [(c, key(i)) for i in p.vertices]
    for k in ks:
        parent.setdefault(k, k)
    r0 = find(ks[0])
    for k in ks[1:]:
        r = find(k)
        if r != r0:
            parent[r] = r0
    poly_island_key.append(ks[0])
islands = {}
for p, c, k in zip(mesh.polygons, ids, poly_island_key):
    islands.setdefault(find(k), {'chunk': c, 'polys': []})['polys'].append(p)
isl = []
for entry in islands.values():
    if entry['chunk'] == OUTSIDE:
        continue
    vi = sorted({i for p in entry['polys'] for i in p.vertices})
    remap = {i: n for n, i in enumerate(vi)}
    pts = [verts[i] for i in vi]
    bvh = BVHTree.FromPolygons(pts, [[remap[i] for i in p.vertices] for p in entry['polys']])
    lo = Vector((min(q.x for q in pts), min(q.y for q in pts), min(q.z for q in pts)))
    hi = Vector((max(q.x for q in pts), max(q.y for q in pts), max(q.z for q in pts)))
    isl.append({'chunk': entry['chunk'], 'bvh': bvh, 'pts': pts, 'lo': lo, 'hi': hi,
                'area': sum(p.area for p in entry['polys'])})
total_area = sum(i['area'] for i in isl)
n = len(isl)
adj = [set() for _ in range(n)]
order = sorted(range(n), key=lambda i: isl[i]['lo'].x)
for oi, a in enumerate(order):
    A = isl[a]
    for b in order[oi + 1:]:
        B = isl[b]
        if B['lo'].x - tol > A['hi'].x:
            break
        if any(A['lo'][k] - tol > B['hi'][k] or B['lo'][k] - tol > A['hi'][k] for k in (1, 2)):
            continue
        touch = bool(A['bvh'].overlap(B['bvh']))
        if not touch:
            small, big = (A, B) if len(A['pts']) < len(B['pts']) else (B, A)
            for q in small['pts']:
                if big['bvh'].find_nearest(q, tol)[0] is not None:
                    touch = True
                    break
        if touch:
            adj[a].add(b)
            adj[b].add(a)
ground_z = max(zmin, float(opts.get('ground_z', '0')))
ground = {i for i in range(n) if isl[i]['lo'].z <= ground_z + height * GROUND_FRAC}
print('GROUND', ground_z, 'zmin', zmin, 'grounded islands', len(ground))


def floating(visible):
    seen = set(i for i in visible if i in ground)
    stack = list(seen)
    while stack:
        c = stack.pop()
        for m in adj[c]:
            if m in visible and m not in seen:
                seen.add(m)
                stack.append(m)
    return visible - seen


baseline = floating(set(range(n)))
summary = {'islands': n, 'baseline_floating_islands': len(baseline),
           'baseline_floating_area_pct': round(100 * sum(isl[i]['area'] for i in baseline) / total_area, 2)}
mid_area = late_area = mid_count = late_count = 0.0
for seed in seeds:
    thresholds, stump = build_order(obj, ids, random.Random(seed))
    for stage in stages:
        h = stage / 100.0
        visible = {i for i in range(n) if thresholds[isl[i]['chunk']] > h}
        fl = floating(visible) - baseline
        area = 100 * sum(isl[i]['area'] for i in fl) / total_area
        if stage <= 80:
            mid_area += area
            mid_count += len(fl)
        else:
            late_area += area
            late_count += len(fl)
        if verbose and fl:
            print('SEED', seed, 'STAGE', stage, 'float_islands', len(fl), 'area_pct', round(area, 2),
                  [(isl[i]['chunk'], round((isl[i]['lo'].z - zmin) / height, 2), round(isl[i]['area'] / total_area * 100, 2)) for i in fl][:12])
k = len(seeds)
summary.update({'mid_float_area_pct_sum_per_seed': round(mid_area / k, 2), 'mid_float_islands_per_seed': round(mid_count / k, 1),
                'late_float_area_pct_sum_per_seed': round(late_area / k, 2), 'late_float_islands_per_seed': round(late_count / k, 1)})
print('CHECK_DONE', json.dumps(summary))

# optional debug render: render=<stage> renderdir=<dir> (first seed); floating faces red, hidden faces removed
if 'render' in opts:
    import math
    import bmesh
    stage = int(opts['render'])
    thresholds, stump = build_order(obj, ids, random.Random(seeds[0]))
    h = stage / 100.0
    visible = {i for i in range(n) if thresholds[isl[i]['chunk']] > h}
    fl = floating(visible) - (set() if opts.get('showbase') else baseline)
    # map polygons to islands again
    poly_isl = {}
    idx_of = {id(e): k for k, e in enumerate(islands.values())}
    keys_list = list(islands.keys())
    k2i = {}
    j = 0
    for kk, entry in islands.items():
        if entry['chunk'] == OUTSIDE:
            continue
        k2i[kk] = j
        j += 1
    red = bpy.data.materials.new('Red'); red.diffuse_color = (1, 0, 0, 1)
    grey = bpy.data.materials.new('Grey'); grey.diffuse_color = (0.55, 0.57, 0.6, 1)
    mesh.materials.clear(); mesh.materials.append(grey); mesh.materials.append(red)
    bm = bmesh.new(); bm.from_mesh(mesh); bm.faces.ensure_lookup_table()
    remove = []
    for f, c, kk in zip(bm.faces, ids, poly_island_key):
        r = find(kk)
        if c == OUTSIDE:
            f.material_index = 0
            continue
        i = k2i[r]
        if i not in visible:
            remove.append(f)
        else:
            f.material_index = 1 if i in fl else 0
    bmesh.ops.delete(bm, geom=remove, context='FACES'); bm.to_mesh(mesh); bm.free()
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'; scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_backface_culling = False
    scene.render.resolution_x, scene.render.resolution_y = 900, 700
    w = bpy.data.worlds.new('W'); w.color = (0.32, 0.30, 0.26); scene.world = w
    lo = Vector((min(v.x for v in verts), min(v.y for v in verts), zmin))
    hi = Vector((max(v.x for v in verts), max(v.y for v in verts), zmin + height))
    centre, radius = (lo + hi) * 0.5, (hi - lo).length * 0.5
    cd = bpy.data.cameras.new('Cam'); cd.lens = 50
    cam = bpy.data.objects.new('Cam', cd); scene.collection.objects.link(cam); scene.camera = cam
    for tag, pitch, yaw in (('rts', 55, 45), ('side', 8, 0), ('side90', 8, 90)):
        d = radius * 3.2
        p, y = math.radians(pitch), math.radians(yaw)
        cam.location = centre + Vector((math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p))) * d
        cam.rotation_euler = (centre - cam.location).to_track_quat('-Z', 'Y').to_euler()
        cd.clip_end = d * 4
        scene.render.filepath = os.path.join(opts['renderdir'], f'float_s{seeds[0]}_{stage:03d}_{tag}.png')
        bpy.ops.render.render(write_still=True)
