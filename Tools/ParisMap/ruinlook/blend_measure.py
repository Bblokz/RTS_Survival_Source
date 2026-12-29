"""blender -b FILE.blend --python blend_measure.py -- OUT.json   stretch per face kind of every ruin mesh in a kit blend (LOD 0)."""
import json, sys, os
import bpy
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stretch import stretch, table
NAMES = {1: 'wall', 2: 'trim', 15: 'party', 11: 'zinc', 12: 'iron', 13: 'wood', 21: 'wood', 22: 'wood', 23: 'wood', 14: 'brick', 16: 'board', 17: 'stone', 5: 'rubble', 18: 'break'}
out = {}
for ob in bpy.data.objects:
    if ob.type != 'MESH' or ob.name.startswith('UCX'):
        continue
    me = ob.data
    me.calc_loop_triangles()
    n = len(me.loop_triangles)
    co = np.empty(len(me.vertices) * 3, 'f'); me.vertices.foreach_get('co', co); co = co.reshape(-1, 3) / 100
    tv = np.empty(n * 3, 'i'); me.loop_triangles.foreach_get('vertices', tv)
    tl = np.empty(n * 3, 'i'); me.loop_triangles.foreach_get('loops', tl)
    tp = np.empty(n, 'i'); me.loop_triangles.foreach_get('polygon_index', tp)
    uv = np.empty(len(me.loops) * 2, 'f'); me.uv_layers['UVMap'].data.foreach_get('uv', uv); uv = uv.reshape(-1, 2) * 4
    a, r, s = stretch(co[tv].reshape(-1, 3, 3).astype('d'), uv[tl].reshape(-1, 3, 2).astype('d'))
    if 'kind' not in me.attributes:                            # other packages: by material
        mi = np.empty(len(me.polygons), 'i'); me.polygons.foreach_get('material_index', mi)
        g = np.array([me.materials[m].name for m in mi[tp]])
        out[ob.name] = dict(all=table(a, r, np.full(n, 'all'))[0][1:], kinds=table(a, r, g))
        continue
    k = np.empty(len(me.polygons), 'i'); me.attributes['kind'].data.foreach_get('value', k)
    c = np.empty(len(me.polygons), 'i'); me.attributes['cls'].data.foreach_get('value', c)
    g = np.array(['%s/%d' % (NAMES.get(x, x), y) for x, y in zip(k[tp], c[tp])])
    out[ob.name] = dict(all=table(a, r, np.full(n, 'all'))[0][1:], kinds=table(a, r, g))
json.dump(out, open(sys.argv[sys.argv.index('--') + 1], 'w'), indent=0)
print('MEASURED', len(out))
