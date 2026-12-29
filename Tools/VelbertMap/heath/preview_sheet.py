"""Sheet of loose meshes under the light rig: blender -b <file.blend> -P preview_sheet.py -- <prefix> <columns,spacing m,arm> <night|day|both>"""
import os
import sys

import bpy

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), 'V:/RR_Velbert/terrain']
import light_rig  # noqa: E402

src = open(os.path.dirname(os.path.abspath(__file__)) + '/preview_walls.py').read()
ns = {'__name__': 'pv', '__file__': __file__}
exec(src[:src.rindex('main()')], ns)
prefix, grid, light = (sys.argv[sys.argv.index('--') + 1:] + ['both'])[:3]
cols, gap, arm = [float(q) for q in grid.split(',')]
cols = int(cols)
sc = bpy.context.scene
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o)
for s in ('StrataA', 'StrataB', 'Scree', 'Wood', 'RadCrust'):
    if bpy.data.materials.get('MI_VEL_' + s):
        ns['rock_material'](bpy.data.materials['MI_VEL_' + s], s)
if bpy.data.materials.get('MI_VEL_Plants'):
    ns['plant_material'](bpy.data.materials['MI_VEL_Plants'])
names = [m.name for m in bpy.data.meshes if m.name.startswith('SM_VEL_') and not m.name.startswith('SM_VEL_Fringe_Bank')]
rows = (len(names) + cols - 1) // cols
import numpy as np  # noqa: E402
_load = np.load
np.load = lambda p: np.zeros((1009, 1009), np.float32) if 'height' in p else _load(p)
ns['ground'](0, 0, 90)
for i, n in enumerate(names):
    o = bpy.data.objects.new(n, bpy.data.meshes[n])
    o.location = ((rows / 2 - i // cols - 0.5) * gap, (cols / 2 - i % cols - 0.5) * gap, 0)
    sc.collection.objects.link(o)
    f = bpy.data.meshes.get(n.replace('SM_VEL_Bank', 'SM_VEL_Fringe_Bank'))
    if 'Bank' in n and f:
        q = bpy.data.objects.new(f.name, f)
        q.location = o.location
        sc.collection.objects.link(q)
print('ORDER', names)
sc.render.engine = 'BLENDER_EEVEE'
sc.eevee.taa_render_samples = 24
sc.eevee.use_gtao = True
sc.eevee.shadow_cascade_size = '4096'
sc.render.resolution_x, sc.render.resolution_y = 1280, 720
sc.render.image_settings.file_format = 'JPEG'
for li in (('night', 'day') if light == 'both' else (light,)):
    light_rig.night() if li == 'night' else light_rig.daylight()
    for s in [o for o in sc.objects if o.type == 'LIGHT']:
        s.data.shadow_cascade_max_distance = 120
    light_rig.camera((0, 0, 0.5), arm_m=arm, pitch=50)
    sc.render.filepath = 'V:/RR_Velbert/heath/pics/%s_%s.jpg' % (prefix, li)
    bpy.ops.render.render(write_still=True)
    print('PREVIEW', prefix, li, flush=True)
