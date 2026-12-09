"""Blender (background) step: read every FBX back and report what is really in the file.
Writes _verify.json and _rb_<name>.npz (triangles in metres, Blender frame, with corner normals, UVs, slot index)."""
import json
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import fbx_read

NAMES = ('SM_RusColdMortar', 'SM_RusColdMortar_Wreck', 'SM_RusColdMortar_Col')
out = {}


def raw_settings(path):
    """UnitScaleFactor, axes and the raw vertex bounds straight from the binary file (no importer in between)."""
    nodes = fbx_read.parse(path)
    res = {}
    gs = [n for n in nodes if n[0] == 'GlobalSettings'][0]
    for p in fbx_read.child(fbx_read.child(gs, 'Properties70')[0], 'P'):
        if p[1][0] in ('UnitScaleFactor', 'UpAxis', 'UpAxisSign', 'FrontAxis', 'FrontAxisSign', 'CoordAxis', 'CoordAxisSign'):
            res[p[1][0]] = float(p[1][-1])
    objs = [n for n in nodes if n[0] == 'Objects'][0]
    geo = fbx_read.child(objs, 'Geometry')[0]
    v = np.array(fbx_read.child(geo, 'Vertices')[0][1][0], float).reshape(-1, 3)
    res['raw_min'], res['raw_max'] = v.min(0).tolist(), v.max(0).tolist()
    res['models'] = [m[1][1].split('\x00')[0] for m in fbx_read.child(objs, 'Model')]
    res['materials'] = [m[1][1].split('\x00')[0] for m in fbx_read.child(objs, 'Material')]
    lcl = {}
    for m in fbx_read.child(objs, 'Model'):
        for p in fbx_read.child(fbx_read.child(m, 'Properties70')[0], 'P'):
            if p[1][0] in ('Lcl Translation', 'Lcl Rotation', 'Lcl Scaling'):
                lcl[p[1][0]] = [float(x) for x in p[1][-3:]]
    res['model_transform'] = lcl
    return res


for name in NAMES:
    path = os.path.join(HERE, name + '.fbx')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    obs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    assert len(obs) == 1, [o.name for o in bpy.context.scene.objects]
    ob = obs[0]
    me = ob.data
    me.calc_normals_split()
    assert all(len(p.vertices) == 3 for p in me.polygons)
    M = np.array(ob.matrix_world)
    co = np.array([v.co[:] for v in me.vertices]) @ M[:3, :3].T + M[:3, 3]
    idx = np.array([p.vertices[:] for p in me.polygons])
    V = co[idx]
    R = M[:3, :3] / np.linalg.norm(M[:3, :3], axis=0)
    N = (np.array([l.normal[:] for l in me.loops]) @ R.T).reshape(-1, 3, 3)
    UV = np.array([d.uv[:] for d in me.uv_layers.active.data]).reshape(-1, 3, 2)
    mat = np.array([p.material_index for p in me.polygons], np.int32)
    slots = [m.name for m in me.materials]
    gn = np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0])
    wrong = int(((gn * N.sum(1)).sum(-1) <= 0).sum())
    np.savez(os.path.join(HERE, '_rb_%s.npz' % name), V=V, N=N, UV=UV, mat=mat, slots=np.array(slots))
    raw = raw_settings(path)
    out[name] = dict(object=ob.name, triangles=int(len(idx)), vertices=int(len(co)), slots=slots,
                     slots_used=sorted(set(int(m) for m in mat)),
                     bounds_min_cm=(V.reshape(-1, 3).min(0) * 100).tolist(), bounds_max_cm=(V.reshape(-1, 3).max(0) * 100).tolist(),
                     import_scale=[float(s) for s in ob.scale], import_rotation=[float(a) for a in ob.rotation_euler],
                     winding_against_normal=wrong, has_custom_normals=bool(me.has_custom_normals),
                     unit_scale_factor=raw.get('UnitScaleFactor'), up_axis=raw.get('UpAxis'), raw=raw,
                     uv_min=UV.reshape(-1, 2).min(0).tolist(), uv_max=UV.reshape(-1, 2).max(0).tolist())
    print('VERIFY', name, json.dumps(out[name]))

json.dump(out, open(os.path.join(HERE, '_verify.json'), 'w'), indent=1)
