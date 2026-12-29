"""Pictures of the pieces. Blender5.0.exe -b --factory-startup --python preview.py -- NAME KEYS [view=game|near|front|back] [light=night|day] [gap=22] [per=3] [arm=40] [yaw=..]
KEYS: houses.py / props.py names with commas. Several pictures: NAME and options may repeat after a '@'."""
import importlib
import math
import sys

import bpy
from mathutils import Vector

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village', 'V:/RR_Velbert/terrain']
import light_rig as LR  # noqa: E402
import vellib as L  # noqa: E402

PLACE = ('LineRepair', 'StoveCart', 'HandLamp', 'Shrine', 'Kiln', 'HayWaggon', 'HayBarn', 'Trough', 'ShepherdHut', 'LogPile', 'SawPlace', 'BurntLorry', 'LorryLoad', 'HeadFrame', 'Flags')
argv = sys.argv[sys.argv.index('--') + 1:]
jobs = [j.split() for j in ' '.join(argv).split('@')]
sc = bpy.context.scene
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o)
engines = bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items.keys()
sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in engines else 'BLENDER_EEVEE_NEXT'
sc.eevee.taa_render_samples = 24
for k, v in (('use_gtao', True), ('use_raytracing', True)):
    if hasattr(sc.eevee, k):
        setattr(sc.eevee, k, v)
sc.render.resolution_x, sc.render.resolution_y = 1280, 720
g = bpy.data.materials.new('ground')
g.use_nodes = True
t = g.node_tree
n, r = t.nodes.new('ShaderNodeTexNoise'), t.nodes.new('ShaderNodeValToRGB')
n.inputs['Scale'].default_value, n.inputs['Detail'].default_value = .5, 8
co = t.nodes.new('ShaderNodeTexCoord')
t.links.new(co.outputs['Object'], n.inputs['Vector'])
r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (.045, .042, .026, 1), (.13, .118, .072, 1)
r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .35, .68
t.links.new(n.outputs[0], r.inputs[0]), t.links.new(r.outputs[0], t.nodes['Principled BSDF'].inputs['Base Color'])
t.nodes['Principled BSDF'].inputs['Roughness'].default_value = .95
bpy.ops.mesh.primitive_plane_add(size=400)
floor = bpy.context.object
floor.data.materials.append(g)
tk = bpy.data.materials.new('tank')
tk.use_nodes = True
tk.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.10, .095, .06, 1)
cache = {}


def get(key):
    if key not in cache:
        import houses
        mod = houses
        if key not in houses.HOUSES and not key.startswith('Remnant_'):
            mod = importlib.import_module('tall' if key.startswith('Tall') or key == 'Signpost_Camp' else 'camp' if key.startswith('Camp') else 'mast' if key.startswith('Mast') else 'places' if key.split('_')[0] in PLACE else 'props')
        m = mod.make(key)
        ob, _h, info = L.finish(m, cm=False)
        print('PIECE', key, info['tris'], 'tris', info['hulls'], 'hulls', info['slots'], info['bounds'], flush=True)
        bpy.context.scene.collection.objects.unlink(ob)
        cache[key] = ob.data
    return cache[key]


def tank(at, yaw):
    for size, z in (((5.9, 2.9, 1.2), .75), ((2.3, 1.9, .8), 1.75)):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(at[0], at[1], z))
        o = bpy.context.object
        o.scale, o.rotation_euler[2] = size, yaw
        o.data.materials.append(tk)
        o.name = 'item'


for name, keys, *opt in jobs:
    for o in [o for o in bpy.data.objects if o.name.startswith('item')]:
        bpy.data.objects.remove(o)
    op = dict(q.split('=') for q in opt)
    keys = keys.split(',')
    per, gap = int(op.get('per', 3)), float(op.get('gap', 22))
    for i, k in enumerate(keys):
        o = bpy.data.objects.new('item_' + k, get(k))
        bpy.context.scene.collection.objects.link(o)
        o.location = ((i // per) * gap * .95, (i % per - (min(per, len(keys)) - 1) / 2) * gap, 0)
        o.rotation_euler[2] = math.radians(float(op.get('rot', 180)))
    if op.get('tank', '1') == '1':
        tank((-gap * .45 - 3, -gap * .3, 0), 1.3)
    (LR.night if op.get('light', 'night') == 'night' else LR.daylight)()
    rows = (len(keys) - 1) // per
    view, arm = op.get('view', 'game'), float(op.get('arm', 40))
    yaw, pitch = float(op.get('yaw', 0)), float(op.get('pitch', {'game': 55, 'near': 32, 'front': 14}.get(view, 55)))
    LR.camera((rows * gap * .475 + float(op.get('dx', 0)), float(op.get('dy', 0)), float(op.get('z', 2))), arm, pitch, yaw, float(op.get('fov', 60)))
    sc.render.filepath = 'V:/RR_Velbert/village/preview/%s.png' % name
    bpy.ops.render.render(write_still=True)
    print('SAVED', sc.render.filepath, flush=True)
