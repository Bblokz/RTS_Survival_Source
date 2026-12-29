"""EEVEE preview of the wall kit on the real line and the real ground (Blender 4.0, background; run through the queue as `preview`).
    blender -b V:/RR_Velbert/blender/heath/walls.blend -P preview_walls.py -- <out prefix> <view[,view]> [night|day|both]"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

sys.path.insert(0, 'V:/RR_Velbert/terrain')
import light_rig  # noqa: E402

OUT = 'V:/RR_Velbert/heath/'
VIEWS = {  # target (m, Unreal), arm, pitch, camera yaw (Unreal, 0 = north, the player's view)
    'hill': ((33, -320, 4), 52, 57, 0), 'hillclose': ((34, -310, 5), 17, 25, 0), 'hill2': ((-40, 78, 4), 52, 57, 0), 'far': ((36, -290, 0), 75, 45, 0),
    'spike': ((66, -18, 9), 9, 50, 0), 'ravine': ((80, 12, -3), 52, 57, 0), 'ravine2': ((140, 222, -3), 40, 45, 10), 'mound': ((62, -12, 5), 45, 50, 0), 'rim': ((139, 100, 9), 30, 58, 0), 'rim2': ((20, 80, 9), 24, 58, 0),
}


def img(path, data=False):
    im = bpy.data.images.load(path, check_existing=True)
    im.alpha_mode = 'CHANNEL_PACKED' if 'RadCrust' in path else im.alpha_mode
    im.colorspace_settings.name = 'Non-Color' if data else 'sRGB'
    return im


def rock_material(m, name):
    m.use_nodes = True
    m.use_backface_culling = True             # as Unreal: a face seen from behind is not there
    nt = m.node_tree
    N, L = nt.nodes, nt.links
    N.clear()
    out, bs = N.new('ShaderNodeOutputMaterial'), N.new('ShaderNodeBsdfPrincipled')
    L.new(bs.outputs[0], out.inputs[0])
    tex = {}
    for s in ('BC', 'N', 'ORM'):
        t = tex[s] = N.new('ShaderNodeTexImage')
        t.image = img(OUT + 'tex/T_VEL_Heath_%s_%s.png' % (name, s), s != 'BC')
    col = N.new('ShaderNodeVertexColor')
    col.layer_name = 'Col'
    sep = N.new('ShaderNodeSeparateColor')
    L.new(col.outputs[0], sep.inputs[0])
    orm = N.new('ShaderNodeSeparateColor')
    L.new(tex['ORM'].outputs[0], orm.inputs[0])

    def math_(op, a, b):
        n = N.new('ShaderNodeMath')
        n.operation = op
        n.use_clamp = True
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L.new(v, n.inputs[i])
        return n.outputs[0]

    def mix(a, b, f, mode='MIX'):
        n = N.new('ShaderNodeMix')
        n.data_type, n.blend_type = 'RGBA', mode
        for i, v in ((6, a), (7, b), (0, f)):
            if isinstance(v, (tuple, int, float)):
                n.inputs[i].default_value = v
            else:
                L.new(v, n.inputs[i])
        return n.outputs[2]

    noise = N.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 1.6
    noise.inputs['Detail'].default_value = 8
    geo = N.new('ShaderNodeNewGeometry')
    L.new(geo.outputs['Position'], noise.inputs['Vector'])
    big = N.new('ShaderNodeTexNoise')
    big.inputs['Scale'].default_value = 0.07
    L.new(geo.outputs['Position'], big.inputs['Vector'])
    base = mix(tex['BC'].outputs[0], (0.78, 0.80, 0.84, 1), math_('MULTIPLY', math_('SUBTRACT', big.outputs[0], 0.35), 1.6), 'MULTIPLY')
    moss = math_('MULTIPLY', math_('SUBTRACT', math_('MULTIPLY', math_('ADD', math_('MULTIPLY', sep.outputs[1], 0.5), math_('MULTIPLY', noise.outputs[0], 0.5)), 1.0), 0.40), 6.0)
    base = mix(base, (0.045, 0.058, 0.018, 1), moss)
    streak = N.new('ShaderNodeTexNoise')
    streak.inputs['Detail'].default_value = 6
    mp = N.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (3.2, 3.2, 0.25)
    L.new(geo.outputs['Position'], mp.inputs['Vector'])
    L.new(mp.outputs[0], streak.inputs['Vector'])
    seep = math_('MULTIPLY', sep.outputs[2], math_('MULTIPLY', math_('SUBTRACT', streak.outputs[0], 0.36), 4.0))
    base = mix(base, (0.17, 0.045, 0.010, 1), seep)
    ground_ = mix((0.075, 0.066, 0.030, 1), (0.035, 0.040, 0.016, 1), noise.outputs[0])
    turf = math_('SUBTRACT', math_('ADD', math_('MULTIPLY', math_('SUBTRACT', 1.0, col.outputs[1]), 0.999), math_('MULTIPLY', noise.outputs[0], 0.0)), 0.0)
    base = mix(base, ground_, turf)
    ao = math_('MULTIPLY', math_('ADD', orm.outputs[0], turf), math_('ADD', math_('MULTIPLY', sep.outputs[0], 0.8), 0.2))
    a3 = N.new('ShaderNodeCombineColor')
    for i in range(3):
        L.new(ao, a3.inputs[i])
    base = mix(base, a3.outputs[0], 1.0, 'MULTIPLY')
    L.new(base, bs.inputs['Base Color'])
    L.new(math_('SUBTRACT', orm.outputs[1], math_('MULTIPLY', seep, 0.35)), bs.inputs['Roughness'])
    L.new(orm.outputs[2], bs.inputs['Metallic'])
    inv = N.new('ShaderNodeSeparateColor')
    L.new(tex['N'].outputs[0], inv.inputs[0])
    cb = N.new('ShaderNodeCombineColor')
    L.new(inv.outputs[0], cb.inputs[0])
    L.new(math_('SUBTRACT', 1.0, inv.outputs[1]), cb.inputs[1])
    L.new(inv.outputs[2], cb.inputs[2])
    nm = N.new('ShaderNodeNormalMap')
    L.new(math_('SUBTRACT', 1.0, turf), nm.inputs['Strength'])
    L.new(cb.outputs[0], nm.inputs['Color'])
    L.new(nm.outputs[0], bs.inputs['Normal'])


def plant_material(m):
    m.use_nodes = True
    N, L = m.node_tree.nodes, m.node_tree.links
    b, t, o, up, gt = N['Principled BSDF'], N.new('ShaderNodeTexImage'), N.new('ShaderNodeTexImage'), N.new('ShaderNodeCombineXYZ'), N.new('ShaderNodeMath')
    t.image, o.image = img(OUT + 'tex/T_VEL_Heath_Plants_BC.png'), img(OUT + 'tex/T_VEL_Heath_Plants_ORM.png', True)
    gt.operation, gt.inputs[1].default_value = 'GREATER_THAN', 0.4
    up.inputs[2].default_value = 1
    s = N.new('ShaderNodeSeparateColor')
    L.new(o.outputs[0], s.inputs[0])
    L.new(t.outputs[0], b.inputs['Base Color'])
    L.new(t.outputs[1], gt.inputs[0])
    L.new(gt.outputs[0], b.inputs['Alpha'])
    L.new(s.outputs[1], b.inputs['Roughness'])
    L.new(up.outputs[0], b.inputs['Normal'])
    m.blend_method, m.shadow_method, m.use_backface_culling = 'CLIP', 'CLIP', False


def ground(cx, cy, half=110):
    h = np.load('V:/RR_Velbert/terrain/gen/height.npy').astype(np.float32)
    n = h.shape[0]
    r0, c0 = int((50400 - cx * 100) / 100), int((cy * 100 + 50400) / 100)
    rr, cc = np.arange(max(0, r0 - half), min(n, r0 + half)), np.arange(max(0, c0 - half), min(n, c0 + half))
    v = [(504.0 - r, -(c - 504.0), float(h[r, c]) / 100) for r in rr for c in cc]
    w = len(cc)
    f = [(i * w + j, (i + 1) * w + j, (i + 1) * w + j + 1, i * w + j + 1) for i in range(len(rr) - 1) for j in range(w - 1)]
    me = bpy.data.meshes.new('ground')
    me.from_pydata(v, [], f)
    m = bpy.data.materials.new('ground')
    m.use_nodes = True
    N, L = m.node_tree.nodes, m.node_tree.links
    a, b = N.new('ShaderNodeTexNoise'), N.new('ShaderNodeValToRGB')
    a.inputs['Scale'].default_value, a.inputs['Detail'].default_value = 0.9, 12
    g = N.new('ShaderNodeNewGeometry')
    L.new(g.outputs['Position'], a.inputs['Vector'])
    L.new(a.outputs[0], b.inputs[0])
    b.color_ramp.elements[0].color, b.color_ramp.elements[1].color = (0.028, 0.032, 0.013, 1), (0.105, 0.085, 0.045, 1)
    b.color_ramp.elements[0].position, b.color_ramp.elements[1].position = 0.35, 0.68
    p = N['Principled BSDF']
    L.new(b.outputs[0], p.inputs['Base Color'])
    p.inputs['Roughness'].default_value = 0.95
    me.materials.append(m)
    o = bpy.data.objects.new('ground', me)
    bpy.context.scene.collection.objects.link(o)
    if me.polygons[0].normal.z < 0:
        me.flip_normals()


def main():
    prefix, views, light = (sys.argv[sys.argv.index('--') + 1:] + ['both'])[:3]
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    for s in ('StrataA', 'StrataB', 'Scree'):
        m = bpy.data.materials.get('MI_VEL_' + s)
        if m:
            rock_material(m, s)
    if bpy.data.materials.get('MI_VEL_Plants'):
        plant_material(bpy.data.materials['MI_VEL_Plants'])
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE'
    sc.eevee.taa_render_samples = 24
    sc.eevee.use_gtao = True
    sc.eevee.gtao_distance = 1.5
    sc.eevee.shadow_cascade_size = '4096'
    sc.eevee.use_soft_shadows = True
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720
    sc.render.image_settings.file_format = 'JPEG'
    places = json.load(open(OUT + 'wall_places.json'))
    extra = OUT + 'extra_places.json'
    if os.path.exists(extra):
        places += json.load(open(extra))
    for v in views.split(','):
        t, arm, pitch, yaw = VIEWS[v]
        for o in list(sc.collection.objects):
            bpy.data.objects.remove(o)
        ground(t[0], t[1])
        k = 0
        for p in places:
            if math.hypot(p['at'][0] / 100 - t[0], p['at'][1] / 100 - t[1]) > 110 or p['mesh'] not in bpy.data.meshes:
                continue
            o = bpy.data.objects.new('w', bpy.data.meshes[p['mesh']])
            s, g = p.get('sx', 1.0), p.get('s', 1.0)
            o.matrix_world = Matrix.Translation((p['at'][0] / 100, -p['at'][1] / 100, p['at'][2] / 100)) @ Matrix.Rotation(-math.radians(p['yaw']), 4, 'Z') @ Matrix.Diagonal((s * g, g, g, 1))
            sc.collection.objects.link(o)
            k += 1
            f = bpy.data.meshes.get(p['mesh'].replace('_Wall_', '_Fringe_'))
            if f and f.name != p['mesh']:
                q = bpy.data.objects.new('f', f)
                q.matrix_world = o.matrix_world
                sc.collection.objects.link(q)
        for li in (('night', 'day') if light == 'both' else (light,)):
            light_rig.night() if li == 'night' else light_rig.daylight()
            for s in [o for o in sc.objects if o.type == 'LIGHT']:
                s.data.shadow_cascade_max_distance = 160
                s.data.use_contact_shadow = True
            light_rig.camera((t[0], -t[1], t[2]), arm_m=arm, pitch=pitch, yaw=-yaw)
            sc.render.filepath = '%spics/%s_%s_%s.jpg' % (OUT, prefix, v, li)
            bpy.ops.render.render(write_still=True)
            print('PREVIEW', v, li, k, flush=True)


main()
