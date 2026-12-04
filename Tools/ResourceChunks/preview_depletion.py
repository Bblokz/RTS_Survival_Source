"""Renders depletion stages of a chunked resource mesh, the way UResourceDepletionComponent breaks it in game.

Run headless (Blender 4.0):
  D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P preview_depletion.py -- \
      <chunked.fbx> <out folder> [stump=0.15] [jitter_h=0.08] [stages=0,25,50,75,90,100]

Reads the ChunkId UV layer (chunk index in U, 127 = no chunk), groups faces into chunks, then mirrors the C++ order:
  - weight = chunk surface area (the layout's Area);
  - the lowest chunks (by centre height + noise of jitter_h x height span) up to `stump` of the weight are the stump;
  - the rest break top down: threshold = cumulative weight share from the top (chunk middle) +- half its own share.
For each harvested percentage in `stages` it hides the chunks whose threshold is passed and renders two views:
an RTS view (camera pitched 55 degrees down, yaw 45) and a side view. Writes <out>/stage_<pct>_rts.png and
<out>/stage_<pct>_side.png plus <out>/stages.json (chunks, stump chunks, hidden chunks per stage).
"""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Vector

OUTSIDE_CHUNK = 127


def parse():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    options = {'stump': 0.15, 'jitter_h': 0.08, 'stages': '0,25,50,75,90,100'}
    for extra in arguments[2:]:
        key, value = extra.split('=')
        options[key] = value if key == 'stages' else float(value)
    options['stages'] = [int(s) for s in str(options['stages']).split(',')]
    return arguments[0], arguments[1], options


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH' and not o.name.startswith('UCX_')]
    for o in bpy.context.scene.objects:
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


def chunk_of_faces(obj):
    mesh = obj.data
    layer = mesh.uv_layers.get('ChunkId')
    if layer is None:
        raise RuntimeError('no ChunkId UV layer: ' + str([l.name for l in mesh.uv_layers]))
    ids = []
    for polygon in mesh.polygons:
        ids.append(int(round(layer.data[polygon.loop_indices[0]].uv[0])))
    return ids


def build_order(obj, ids, options, generator):
    mesh = obj.data
    chunks = {}
    for polygon, chunk in zip(mesh.polygons, ids):
        if chunk == OUTSIDE_CHUNK:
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
    order_height = {c: e['centre'].z + generator.uniform(-1, 1) * span * options['jitter_h'] for c, e in chunks.items()}
    ordered = sorted(chunks, key=lambda c: order_height[c])
    total = sum(e['area'] for e in chunks.values())
    stump, stump_weight, first = set(), 0.0, 0
    while first < len(ordered) - 1 and stump_weight + chunks[ordered[first]]['area'] <= total * options['stump']:
        stump.add(ordered[first])
        stump_weight += chunks[ordered[first]]['area']
        first += 1
    breakable = max(total - stump_weight, 1e-9)
    thresholds, above = {}, 0.0
    for chunk in reversed(ordered[first:]):
        share = chunks[chunk]['area'] / breakable
        middle = (above + chunks[chunk]['area'] * 0.5) / breakable
        thresholds[chunk] = min(max(middle + generator.uniform(-0.5, 0.5) * share, 0.002), 0.998)
        above += chunks[chunk]['area']
    for chunk in stump:
        thresholds[chunk] = 2.0
    return chunks, stump, thresholds


def setup_scene(obj):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_cavity = True
    scene.display.shading.show_backface_culling = False
    scene.render.resolution_x = 900
    scene.render.resolution_y = 700
    scene.render.film_transparent = False
    world = bpy.data.worlds.new('W')
    world.color = (0.32, 0.30, 0.26)
    scene.world = world
    # Fracture faces in orange so the caps read; everything else a neutral grey.
    for slot in obj.material_slots:
        if slot.material is None:
            continue
        is_cap = slot.material.name.lower().startswith('fracture')
        slot.material.diffuse_color = (1.0, 0.45, 0.1, 1) if is_cap else (0.55, 0.57, 0.6, 1)
    corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    low = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
    high = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
    centre, radius = (low + high) * 0.5, (high - low).length * 0.5
    camera_data = bpy.data.cameras.new('Cam')
    camera_data.lens = 50
    camera = bpy.data.objects.new('Cam', camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    return camera, centre, radius


def aim(camera, centre, radius, pitch_deg, yaw_deg):
    distance = radius * 3.2
    pitch, yaw = math.radians(pitch_deg), math.radians(yaw_deg)
    offset = Vector((math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))) * distance
    camera.location = centre + offset
    camera.rotation_euler = (centre - camera.location).to_track_quat('-Z', 'Y').to_euler()
    camera.data.clip_end = distance * 4


def main():
    path, out, options = parse()
    os.makedirs(out, exist_ok=True)
    obj = load(path)
    ids = chunk_of_faces(obj)
    chunks, stump, thresholds = build_order(obj, ids, options, random.Random(7))
    camera, centre, radius = setup_scene(obj)
    import bmesh
    base = obj.data.copy()
    report = {'chunks': len(chunks), 'stump_chunks': len(stump), 'stages': {}}
    for stage in options['stages']:
        harvested = stage / 100.0
        hidden = {c for c, t in thresholds.items() if harvested >= t}
        if stage >= 100:
            hidden = set(thresholds)  # the collapse throws the stump too
        bm = bmesh.new()
        bm.from_mesh(base)
        bm.faces.ensure_lookup_table()
        remove = [f for f, chunk in zip(bm.faces, ids) if chunk in hidden]
        bmesh.ops.delete(bm, geom=remove, context='FACES')
        bm.to_mesh(obj.data)
        bm.free()
        report['stages'][stage] = len(hidden)
        if stage >= 100:
            continue
        for tag, pitch, yaw in (('rts', 55, 45), ('side', 8, 0)):
            aim(camera, centre, radius, pitch, yaw)
            bpy.context.scene.render.filepath = os.path.join(out, f'stage_{stage:03d}_{tag}.png')
            bpy.ops.render.render(write_still=True)
    with open(os.path.join(out, 'stages.json'), 'w', encoding='utf-8') as handle:
        json.dump(report, handle, indent=1)
    print('PREVIEW_DEPLETION done', json.dumps(report))


main()
