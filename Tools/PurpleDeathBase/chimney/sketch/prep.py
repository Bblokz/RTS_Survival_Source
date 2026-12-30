"""Foot of sketch C (same sculpt, stalks included) -> reduced foot.npz with baked shade. blender --background -t 5 --python prep.py"""
import os, sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "06_glass_kiln"))
from common import *
from mathutils.bvhtree import BVHTree
bpy.ops.wm.read_factory_settings(use_empty=True)
S = [(0, .7, 11.3, 0, .35, 1.02), (-1.7, .2, 9.6, -1.5, .3, .92), (1.7, .3, 9.0, 1.5, .4, .92), (-.8, -1.5, 8.2, -.7, -1.1, .86), (1.1, -1.5, 7.3, 1.1, -1.2, .84),
     (-2.8, -1.0, 6.6, -2.2, -.9, .78), (2.9, -.9, 6.0, 2.1, -.8, .76)]
b = L.Body((-6.5, -6, -.5), (6.5, 6, 4.5), .11)
b.ellipsoid((0, 0, .3), (3.4, 3.0, 1.3), .5); foot(b, 3.3, 12, 1.55, .6, .25, 7)
for x, y, H, dx, dy, r in S:
    b.tube([(x * .8, y * .8, .4), (x, y, 1.6), (x + dx * .16, y + dy * .16, 2.7)], [.85, .55, .36], .35)
b.mould(.05, L.Noise(3, .7)); sculpt("body", b, skin())
o = bpy.data.objects["body"] if "body" in bpy.data.objects else bpy.context.collection.objects[0]
def grab(o):
    me = o.data; me.calc_loop_triangles(); f = np.zeros(len(me.loop_triangles) * 3, np.int32); me.loop_triangles.foreach_get("vertices", f)
    return L.coords(o).astype(float).copy(), f.reshape(-1, 3)
hv, hf = grab(o); high = BVHTree.FromPolygons(hv.tolist(), hf.tolist())
for tri in (7600,): L.reduce_to(o, tri)
v, f = grab(o)
keep = v[:, 2] > -.10; f = f[keep[f].all(1)]; used = np.unique(f); m = np.full(len(v), -1); m[used] = np.arange(len(used)); v, f = v[used], m[f]
n = np.zeros_like(v); fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
for k in range(3): np.add.at(n, f[:, k], fn)
n /= np.linalg.norm(n, axis=1)[:, None] + 1e-9
rng = np.random.default_rng(1); d = rng.normal(size=(64, 3)); d /= np.linalg.norm(d, axis=1)[:, None]; occ = np.zeros(len(v))
for i in range(len(v)):
    p = Vector(v[i] + n[i] * .06); k = 0; h = 0
    for q in d:
        c = q @ n[i]
        if c < .1: continue
        k += c; w = high.ray_cast(p, Vector(q), 2.2); g = v[i][2] + q[2] * 2 > 0
        if w[0] is None and g: h += c
        elif w[0] is not None: h += c * min(1, w[3] / 2.2) * .8
    occ[i] = h / k
np.savez_compressed(os.path.join(HERE, "foot.npz"), v=v, f=f, n=n, occ=occ)
print("FOOT", len(v), len(f), "occ", np.quantile(occ, (.05, .5, .95)))
