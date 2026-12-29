"""Does the camera see the open back of a wall piece? (Blender 4.0, background; main's question of 29 December.)
Every placed wall of placement_r6.json as in walls6.blend, terrain's round 6 ground, 4 headings, pitch PITCH. For each back face: rays from its middle towards the camera; it shows when no FRONT face
and no ground is in the way (Unreal does not draw backs, so a back hides nothing). Cards (Fringe) are two-sided and left out. -> backs6.json: m2 of visible back per piece and heading, as seen on the picture"""
import json, math, sys
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
OUT = 'V:/RR_Velbert/heath/'
PITCH = float(sys.argv[sys.argv.index('--') + 1]) if '--' in sys.argv else 58.0
H = np.load('V:/RR_Velbert/terrain/gen_r6/height.npy') / 100
A = [a for a in json.load(open(OUT + 'placement_r6.json'))['actors'] if '_Wall_' in a['class']]
geo = {}


print('BACKS open', len(bpy.data.meshes), flush=True)


def mesh(n):
    if n not in geo:
        me = bpy.data.meshes['SM_VEL_Wall_' + n]
        v = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get('co', v)
        t = np.empty(len(me.loops), np.int32)
        me.loops.foreach_get('vertex_index', t)
        s = np.empty(len(me.polygons), np.int32)
        me.polygons.foreach_get('material_index', s)
        assert len(t) == 3 * len(s), n
        geo[n] = v.reshape(-1, 3).astype(float), t.reshape(-1, 3).astype(int), s
    return geo[n]


P = []
for a in A:
    n = a['class'].split('.')[-1][len('BP_VEL_Wall_'):-2]
    v, t, s = mesh(n)
    k = 100.0 if abs(v).max() > 100 else 1.0                       # metres
    q = v / k * [a['scale'][0], 1, 1]
    q = q * [1, -1, 1]                                                # Blender y -> Unreal y (left-handed); the winding turns with it, see below
    c, z = math.cos(math.radians(a['yaw'])), math.sin(math.radians(a['yaw']))
    w = np.stack([q[:, 0] * c - q[:, 1] * z, q[:, 0] * z + q[:, 1] * c, q[:, 2]], 1) + np.array(a['at']) / 100
    P.append((a['label'][10:], n, w, t, s, np.array(a['at'][:2]) / 100))
print('BACKS pieces', len(P), flush=True)
res = {}
for lab, n, w, t, s, at in P:
    near = [p for p in P if np.hypot(*(p[5] - at)) < 45]
    vs, ts, o = [], [], 0
    for p in near:
        vs.append(p[2]); ts.append(p[3] + o); o += len(p[2])
    V, T = np.concatenate(vs), np.concatenate(ts)
    N = -np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])   # minus: mirrored in y
    i0, j0 = int(504 - at[0]), int(at[1] + 504)
    r = 45
    ii, jj = np.mgrid[max(0, i0 - r):min(1009, i0 + r), max(0, j0 - r):min(1009, j0 + r)]
    G = np.stack([504.0 - ii, jj - 504.0, H[ii, jj]], -1)
    h, l = ii.shape
    id_ = np.arange(h * l).reshape(h, l)
    GT = np.concatenate([np.stack([id_[:-1, :-1], id_[1:, :-1], id_[1:, 1:]], -1).reshape(-1, 3), np.stack([id_[:-1, :-1], id_[1:, 1:], id_[:-1, 1:]], -1).reshape(-1, 3)])
    own = w[t]
    nn = -np.cross(own[:, 1] - own[:, 0], own[:, 2] - own[:, 0])
    out = {}
    for yaw in (0, 90, 180, 270):
        y, p = math.radians(yaw), math.radians(PITCH)
        look = np.array([math.cos(y) * math.cos(p), math.sin(y) * math.cos(p), -math.sin(p)])
        front = T[(N @ look) < 0]
        tree = BVHTree.FromPolygons(np.concatenate([V, G.reshape(-1, 3)]).tolist(), np.concatenate([front, GT + len(V)]).tolist(), epsilon=0)
        back = np.where((nn @ look) > 1e-6)[0]
        seen, slot = 0.0, [0.0] * 4
        for b in back:
            c = own[b].mean(0)
            if tree.ray_cast(Vector((c - look * 0.02).tolist()), Vector((-look).tolist()), 60)[0] is None:
                ar = float(nn[b] @ look) / 2
                seen += ar
                slot[s[b]] += ar
                out.setdefault('where', []).append([round(float(q), 2) for q in (*c, ar)])
        out[yaw] = [round(seen, 2)] + [round(q, 2) for q in slot]
    res[lab] = {'mesh': n, 'at': [round(float(q) * 100) for q in at], **out}
json.dump(res, open(OUT + 'backs6.json', 'w'))
tot = {y: sum(q[y][0] for q in res.values()) for y in (0, 90, 180, 270)}
print('BACKS visible back faces, m2 in the picture plane, all walls:', {k: round(v, 1) for k, v in tot.items()})
print('BACKS by slot (StrataA, StrataB, Cap, Lip):', {y: [round(sum(q[y][1 + i] for q in res.values()), 1) for i in range(4)] for y in tot})
for lab, q in sorted(res.items(), key=lambda q: -max(q[1][y][0] for y in tot))[:14]:
    print('BACKS', lab, q['at'], {y: q[y] for y in tot})
