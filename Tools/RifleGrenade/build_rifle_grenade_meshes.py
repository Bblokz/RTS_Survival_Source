"""Builds the Schiessbecher kit meshes in Blender (run: Blender5.0.exe -b --factory-startup --python <this>).

- SM_Ger_InfWeapon_Kar_Schiessbecher: the Kar98k (SM_Ger_InfWeapon_Kar, exported by inspect_kar98.py) with the
  30 mm Gewehrgranatgeraet cup launcher clamped over its muzzle.
- SM_Ger_GewehrSprengGranate: the anti-personnel rifle grenade (pre-rifled base, ogive body, nose fuse).
- SM_Ger_GewehrPanzerGranate: the large shaped-charge rifle grenade (wide head on the same base).
All parts use the rifle's one material (the German weapon atlas): their UVs sit on the steel at the rifle's muzzle.
The grenades are built in centimetres with the origin where the grenade enters the cup and the nose along +X, so they
seat in the cup when attached to the muzzle socket. Writes Saved/RifleGrenade/final/*.fbx, meta.json and previews.
"""
import json
import math
import os

import bmesh
import bpy
from mathutils import Vector

SOURCE = 'D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/source/SM_Ger_InfWeapon_Kar.fbx'
KIT_NAME = 'SM_Ger_InfWeapon_Kar_Schiessbecher'
# The Kar98k mesh is 150 units (cm) long; one unit imports as 1 cm.
METRES_PER_UNIT = 0.01
OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/final'
SEGMENTS = 32
# Profiles (x from the muzzle tip along the barrel, radius), in rifle mesh units (cm on a 150 cm rifle, which the game
# shows about 110 cm long). The real cup is ~15 cm long and 4.6 cm across; drawn 1.25x so it reads from the RTS camera.
# Radii are added to the measured barrel radius (BARREL), so the clamp ring always sits on the barrel.
BARREL = 'barrel'
CUP_PROFILE = [(-7.0, 0.0), (-7.0, (BARREL, 0.9)), (-2.0, (BARREL, 0.9)), (-2.0, (BARREL, 0.45)),
               (1.0, (BARREL, 0.45)), (3.5, 3.9), (24.0, 3.9), (24.0, 3.2), (6.0, 3.0), (6.0, 0.0)]
CUP_MOUTH_BEYOND_MUZZLE = 24.0
# Grenade profiles in centimetres: x from the cup mouth (tail inside the cup) to the nose.
SPRENG_PROFILE = [(-5.0, 0.0), (-5.0, 1.3), (-4.4, 1.45), (-1.0, 1.45), (-1.0, 1.28), (-0.6, 1.28), (-0.6, 1.45),
                  (0.6, 1.45), (1.6, 2.05), (7.2, 2.05), (10.5, 1.45), (12.5, 0.85), (13.5, 0.5), (14.2, 0.0)]
PANZER_PROFILE = [(-5.0, 0.0), (-5.0, 1.3), (-4.4, 1.45), (0.8, 1.45), (2.6, 3.05), (9.2, 3.05), (9.6, 2.85),
                  (12.6, 1.9), (16.0, 0.6), (16.8, 0.0)]


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    return bpy.context.scene


def import_rifle():
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=SOURCE)
    imported = [obj for obj in bpy.data.objects if obj not in before]
    rifle = next(obj for obj in imported if obj.type == 'MESH')
    for obj in imported:
        if obj is not rifle:
            bpy.data.objects.remove(obj)
    bpy.ops.object.select_all(action='DESELECT')
    rifle.select_set(True)
    bpy.context.view_layer.objects.active = rifle
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return rifle


def muzzle_facts(rifle):
    """Muzzle tip, bore centre and barrel radius there, and the mean UV of the muzzle steel."""
    xs = [v.co.x for v in rifle.data.vertices]
    tip = max(xs)
    near = [v for v in rifle.data.vertices if v.co.x > tip - 0.003]
    centre_y = sum(v.co.y for v in near) / len(near)
    centre_z = sum(v.co.z for v in near) / len(near)
    radius = max(math.hypot(v.co.y - centre_y, v.co.z - centre_z) for v in near)
    near_ids = {v.index for v in near}
    uv_layer = rifle.data.uv_layers[0].data
    uvs = [uv_layer[loop.index].uv for loop in rifle.data.loops if loop.vertex_index in near_ids]
    uv = (sum(u.x for u in uvs) / len(uvs), sum(u.y for u in uvs) / len(uvs))
    return {'tip': tip, 'centre': (centre_y, centre_z), 'radius': radius, 'uv': uv, 'span': (min(xs), tip)}


def resolve(profile, barrel_radius):
    return [(x, barrel_radius + r[1] if isinstance(r, tuple) else r) for x, r in profile]


def lathe(name, profile, origin, scale, uv):
    """Revolves (x, r) points round the X axis through origin; r = 0 points close the ends."""
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new('UVMap')
    rings = []
    for x, r in profile:
        if r <= 0.0:
            rings.append([bm.verts.new(origin + Vector((x * scale, 0.0, 0.0)))])
            continue
        rings.append([bm.verts.new(origin + Vector((x * scale, r * scale * math.cos(a), r * scale * math.sin(a))))
                      for a in (2.0 * math.pi * s / SEGMENTS for s in range(SEGMENTS))])
    for a_ring, b_ring in zip(rings, rings[1:]):
        for s in range(SEGMENTS):
            n = (s + 1) % SEGMENTS
            if len(a_ring) == 1:
                verts = (a_ring[0], b_ring[n], b_ring[s])
            elif len(b_ring) == 1:
                verts = (a_ring[s], a_ring[n], b_ring[0])
            else:
                verts = (a_ring[s], a_ring[n], b_ring[n], b_ring[s])
            face = bm.faces.new(verts)
            for loop in face.loops:
                loop[uv_layer].uv = uv
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    return obj


def box(name, centre, size, uv):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=centre)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    if not obj.data.uv_layers:
        obj.data.uv_layers.new(name='UVMap')
    for loop_uv in obj.data.uv_layers[0].data:
        loop_uv.uv = uv
    return obj


def join(objects, name):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    return joined


def export_fbx(obj, path):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    # Same settings as the Zeiss pipeline: metres to centimetres, the game meshes came in the same way.
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, global_scale=100.0,
                             apply_scale_options='FBX_SCALE_NONE', axis_forward='-Z', axis_up='Y',
                             mesh_smooth_type='FACE', use_tspace=True, add_leaf_bones=False, bake_anim=False)


def build_rifle(meta):
    reset()
    rifle = import_rifle()
    facts = muzzle_facts(rifle)
    unit = METRES_PER_UNIT
    uv_name = rifle.data.uv_layers[0].name
    origin = Vector((facts['tip'], facts['centre'][0], facts['centre'][1]))
    barrel = facts['radius'] / unit
    cup = lathe('Schiessbecher', resolve(CUP_PROFILE, barrel), origin, unit, facts['uv'])
    # Clamp bolt and lever on the right of the clamp ring.
    ring = barrel + 0.9
    bolt = box('ClampBolt', origin + Vector((-4.5 * unit, (ring + 0.6) * unit, 0.0)), (2.4 * unit, 1.4 * unit, 1.4 * unit),
               facts['uv'])
    lever = box('ClampLever', origin + Vector((-3.0 * unit, (ring + 1.4) * unit, -1.0 * unit)),
                (6.0 * unit, 0.5 * unit, 0.8 * unit), facts['uv'])
    for obj in (cup, bolt, lever):
        obj.data.uv_layers[0].name = uv_name
        obj.data.materials.append(rifle.data.materials[0])
    final = join([rifle, cup, bolt, lever], KIT_NAME)
    export_fbx(final, '%s/%s.fbx' % (OUT_DIR, KIT_NAME))
    meta['rifle'] = {'kit_name': KIT_NAME, 'metres_per_unit': unit, 'muzzle_tip_units': facts['tip'] / unit,
                     'bore_centre_units': [c / unit for c in facts['centre']], 'barrel_radius_units': barrel,
                     'cup_mouth_beyond_muzzle_units': CUP_MOUTH_BEYOND_MUZZLE,
                     'uv': list(facts['uv']), 'span_m': [facts['span'][0], facts['span'][1]],
                     'material': rifle.data.materials[0].name if rifle.data.materials else None}
    preview(final, OUT_DIR + '/preview_rifle.png', Vector((facts['tip'] - 0.25, 0.0, facts['centre'][1])), 1.1)
    return facts['uv']


def build_grenade(name, profile, uv, meta):
    reset()
    grenade = lathe(name, profile, Vector((0.0, 0.0, 0.0)), 0.01, uv)
    grenade.data.uv_layers[0].name = 'UVMap'
    material = bpy.data.materials.new('WeaponAtlas')
    grenade.data.materials.append(material)
    export_fbx(grenade, '%s/%s.fbx' % (OUT_DIR, name))
    meta[name] = {'length_cm': profile[-1][0] - profile[0][0], 'max_radius_cm': max(r for _, r in profile)}
    preview(grenade, '%s/preview_%s.png' % (OUT_DIR, name), Vector((0.05, 0.0, 0.0)), 0.3)


def preview(obj, path, target, distance):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'SINGLE'
    scene.render.resolution_x, scene.render.resolution_y = 1200, 600
    camera_data = bpy.data.cameras.new('Camera')
    camera_data.lens = 50.0
    camera = bpy.data.objects.new('Camera', camera_data)
    scene.collection.objects.link(camera)
    camera.location = target + Vector((-distance * 0.35, -distance, distance * 0.35))
    direction = target - camera.location
    camera.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    scene.camera = camera
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    meta = {}
    uv = build_rifle(meta)
    build_grenade('SM_Ger_GewehrSprengGranate', SPRENG_PROFILE, uv, meta)
    build_grenade('SM_Ger_GewehrPanzerGranate', PANZER_PROFILE, uv, meta)
    with open(OUT_DIR + '/meta.json', 'w') as handle:
        json.dump(meta, handle, indent=1)
    print('RIFLE_GRENADE_MESHES ' + json.dumps(meta))


main()
