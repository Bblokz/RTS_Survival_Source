"""Sculpt of sketch A -> one reduced game mesh with fixed topology and per-vertex masks: base.npz. blender --background -t 5 --python prep.py"""
import os, sys, time
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "..", "03_stomach")); sys.path.insert(0, HERE)
from orgkit import *
import skeleton as K
from mathutils.bvhtree import BVHTree
T0 = time.time(); bpy.ops.wm.read_factory_settings(use_empty=True); S = K.build()
b = L.Body((-7.5, -7.5, -.35), (7.5, 7.5, 9.5), .052)
thin = ("feeler", "branch", "fork")
for s in sorted(S, key=lambda s: s.kind in thin):                                                  # the noise only touches the thick parts
    if s.kind in thin and not getattr(b, "done", 0): b.mould(.035, L.Noise(3, .9)); b.done = 1
    k = dict(cord=.16, fork=.10, helix=.18, ring=.3, feeler=.12, branch=.05, stalk=.2, tie=.12)[s.kind]
    b.tube(s.P[::2] if len(s.P) % 2 else np.vstack([s.P[:-1:2], s.P[-1]]), s.r[::2] if len(s.P) % 2 else np.append(s.r[:-1:2], s.r[-1]), k)
    if s.kind == "cord": b.ellipsoid(s.P[-1] + [0, 0, .05], (.35, .35, .27), .14)                 # knot at the fork
    if s.kind == "helix" and s.d > 0:                                                             # crossings swell a little
        for m in range(1, 5): b.ellipsoid(np.array([np.interp((m - .5) * .2417 * 52, range(53), s.P[:, c]) for c in range(3)]), (.31 - .02 * m,) * 3, .16)
b.ellipsoid((0, 0, K.H - .1), (1.1, 1.1, .3), .3); sculpt("body", b, plain((0, 0, 0)))
o = bpy.data.objects["body"]
def grab(o):
    me = o.data; me.calc_loop_triangles(); f = np.zeros(len(me.loop_triangles) * 3, np.int32); me.loop_triangles.foreach_get("vertices", f); return L.coords(o).astype(float).copy(), f.reshape(-1, 3)
hv, hf = grab(o); print("HIGH", len(hv), round(time.time() - T0)); high = BVHTree.FromPolygons(hv.tolist(), hf.tolist())
L.reduce_to(o, 18600); v, f = grab(o)
keep = v[:, 2] > -.09; f = f[keep[f].all(1)]; used = np.unique(f); m = np.full(len(v), -1); m[used] = np.arange(len(used)); v, f = v[used], m[f]
def normals(v, f):
    n = np.zeros_like(v); fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    for k in range(3): np.add.at(n, f[:, k], fn)
    return n / (np.linalg.norm(n, axis=1)[:, None] + 1e-9)
V_, F_, M_, G_ = [v], [f], [np.zeros(len(f), int)], [np.full(len(v), -1)]                          # G_: which rigid part (strand index of the ball, -2 glass, -3 thread)
def add(p, q, mat, tag):
    F_.append(np.asarray(q) + sum(map(len, V_))); V_.append(np.asarray(p, float)); M_.append(np.full(len(q), mat)); G_.append(np.full(len(p), tag))
def ico(sub):
    bpy.ops.mesh.primitive_ico_sphere_add(radius=1, subdivisions=sub); x = bpy.context.object; r = grab(x); bpy.data.objects.remove(x); return r
bv, bf = ico(2); gv, gf = ico(4)
for i, s in enumerate(S):
    if s.kind == "branch":                                                                         # pale spore heads: a little egg-shaped, tilted along the feeler
        d, u, w = (np.array(q) for q in frame(s.T[-1])); q = bv[:, [2]] * d * .175 + bv[:, [0]] * u * .165 + bv[:, [1]] * w * .165; add(s.P[-1] + d * .09 + q, bf, 1, i)
add(K.KNOT + gv * K.KNOT_R * (1 + .035 * np.sin(gv[:, [0]] * 5 + 1) * np.sin(gv[:, [1]] * 4) + .03 * np.sin(gv[:, [2]] * 6)), gf, 2, -2)
P = K.thread(); n, sides = len(P), 5; tv, tf = [], []
for i in range(n):
    d = P[(i + 1) % n] - P[i - 1]; d /= np.linalg.norm(d); c = P[i] - K.KNOT; u = c - d * (c @ d); u /= np.linalg.norm(u); w = np.cross(d, u); r = .115 * (1 + .25 * math.sin(i * .9))
    tv += [P[i] + r * (u * math.cos(a) + w * math.sin(a)) for a in [k / sides * TAU for k in range(sides)]]
    for k in range(sides): q = (i * sides + k, i * sides + (k + 1) % sides, (i + 1) % n * sides + (k + 1) % sides, (i + 1) % n * sides + k); tf += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
add(tv, tf, 3, -3)
v, f, mat, tag = np.vstack(V_), np.vstack(F_), np.concatenate(M_), np.concatenate(G_); n = normals(v, f)
rng = np.random.default_rng(1); d = rng.normal(size=(56, 3)); d /= np.linalg.norm(d, axis=1)[:, None]; occ = np.ones(len(v))
for i in np.nonzero(tag >= -1)[0]:                                                                 # open sky and side light, from the full sculpt
    p = Vector(v[i] + n[i] * .05); k = h = 0
    for q in d:
        c = q @ n[i]
        if c < .1: continue
        k += c; w = high.ray_cast(p, Vector(q), 1.6); h += c * (min(1, w[3] / 1.6) * .8 if w[0] is not None else 1)
    occ[i] = h / k
np.savez_compressed(os.path.join(HERE, "base.npz"), v=v, f=f, n=n, mat=mat, tag=tag, occ=occ)
print("BASE verts", len(v), "tris", len(f), "flesh", (tag == -1).sum(), "balls", (tag >= 0).sum(), "glass", (tag == -2).sum(), "thread", (tag == -3).sum(), "occ", np.quantile(occ, (.05, .5, .95)), round(time.time() - T0), "s")
