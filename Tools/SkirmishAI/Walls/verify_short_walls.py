"""Independent check of the short Soviet wall straights from their exported FBX (plain Python 3 + numpy; Blender converts).

    python Source/Tools/SkirmishAI/Walls/verify_short_walls.py [--cache DIR] [--blender EXE]

Compares SM_RustedRefinery_WalkableWallHalf / _Quarter with SM_RustedRefinery_WalkableWall (all from
Saved/SkirmishAI/Walls/fbx, LOD0, Unreal cm, Y un-mirrored):
  inner face   Y extent of the inner face (X = 0) vertices: must be -L..0
  end planes   vertices within 0.5 cm of Y = 0 and Y = -L vs the straight's at 0 and -1181.16 (two-sided nearest)
  end zones    all vertices of the front end zone (Y -50..+39, wire overhang included) and the rear end zone
               (Y -L..-L+46) vs the straight's same zones (rear moved by 1181.16 - L)
  end slices   cross-section 0.5 cm inside each end vs the straight's (segment samples, two-sided nearest)
  seams        shell cross-section 0.05 cm either side of each shell seam (z < 560: shell only)
  collision    UCX bounds and overhang past both ends vs the straight's
Writes the numbers into Saved/SkirmishAI/Walls/short_walls.json under "verify".
"""
import json
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..'))
FBX = os.path.join(REPO, 'Saved', 'SkirmishAI', 'Walls', 'fbx')
OUT_JSON = os.path.join(REPO, 'Saved', 'SkirmishAI', 'Walls', 'short_walls.json')
PITCH = 1181.16
NAMES = {'SM_RustedRefinery_WalkableWallHalf': PITCH / 2.0, 'SM_RustedRefinery_WalkableWallQuarter': PITCH / 4.0}
STRAIGHT = 'SM_RustedRefinery_WalkableWall'


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def convert(cache, blender):
    os.makedirs(cache, exist_ok=True)
    stage = os.path.join(cache, 'fbx')
    os.makedirs(stage, exist_ok=True)
    for name in [STRAIGHT] + list(NAMES):
        src = os.path.join(FBX, name + '.fbx')
        dst = os.path.join(stage, name + '.fbx')
        with open(src, 'rb') as a, open(dst, 'wb') as b:
            b.write(a.read())
    subprocess.run([blender, '-b', '--factory-startup', '-P', os.path.join(HERE, 'check_wall_ring.py'), '--', '--export', stage, cache],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def load(cache, name):
    d = np.load(os.path.join(cache, name + '.npz'))
    out = {}
    for key in ('LOD0', 'UCX'):
        v = d[key + '_v'].copy()
        v[:, 1] *= -1.0
        out[key] = (v, d[key + '_t'])
    out['lods'] = sorted(k[:-2] for k in d.files if k.startswith('LOD') and k.endswith('_v'))
    return out


def nearest(a, b):
    """Worst two-sided nearest-point distance between point sets a and b (cm)."""
    if len(a) == 0 or len(b) == 0:
        return None if len(a) == len(b) else float('inf')
    worst = 0.0
    for p, q in ((a, b), (b, a)):
        for chunk in np.array_split(p, max(1, len(p) // 200)):
            dist = np.sqrt(((chunk[:, None, :] - q[None, :, :]) ** 2).sum(-1)).min(1)
            worst = max(worst, float(dist.max()))
    return worst


def slice_points(v, t, y, step=0.05, zmax=None):
    """Cross-section of the triangles at plane Y = y, sampled every step cm (so identical sections read up to ~step/2 apart), as (x, z) points."""
    p = v[t]
    s = p[:, :, 1] - y
    pts = []
    for i in range(3):
        a, b = p[:, i], p[:, (i + 1) % 3]
        sa, sb = s[:, i], s[:, (i + 1) % 3]
        cross = (sa < 0) != (sb < 0)
        u = (sa[cross] / (sa[cross] - sb[cross]))[:, None]
        pts.append((a[cross] + u * (b[cross] - a[cross]))[:, [0, 2]])
    q = np.concatenate(pts)
    tri_of = np.concatenate([np.where((s[:, i] < 0) != (s[:, (i + 1) % 3] < 0))[0] for i in range(3)])
    samples = []
    for tri in np.unique(tri_of):
        seg = q[tri_of == tri]
        if len(seg) != 2:
            continue
        n = max(2, int(np.linalg.norm(seg[1] - seg[0]) / step) + 2)
        samples.append(seg[0] + np.linspace(0, 1, n)[:, None] * (seg[1] - seg[0]))
    out = np.concatenate(samples) if samples else np.zeros((0, 2))
    if zmax is not None:
        out = out[out[:, 1] < zmax]
    return out


def zone(v, lo, hi):
    return v[(v[:, 1] >= lo) & (v[:, 1] <= hi)]


def check(piece, straight, length, cuts):
    shift = PITCH - length
    v, t = piece['LOD0']
    sv, st = straight['LOD0']
    inner = v[(np.abs(v[:, 0]) < 0.5) & (v[:, 2] < 600)][:, 1]
    res = {'inner_face_y': [float(inner.min()), float(inner.max())], 'length_measured': float(inner.max() - inner.min()),
           'bounds': [v.min(0).tolist(), v.max(0).tolist()], 'lods_in_fbx': piece['lods']}
    front_plane = nearest(v[np.abs(v[:, 1]) < 0.5], sv[np.abs(sv[:, 1]) < 0.5])
    rear_plane = nearest(v[np.abs(v[:, 1] + length) < 0.5] - [0, shift, 0], sv[np.abs(sv[:, 1] + PITCH) < 0.5])
    res['end_plane_vertices_worst_cm'] = {'front_y0': front_plane, 'rear_y-L': rear_plane,
                                          'counts': [int((np.abs(v[:, 1]) < 0.5).sum()), int((np.abs(v[:, 1] + length) < 0.5).sum())],
                                          'straight_counts': [int((np.abs(sv[:, 1]) < 0.5).sum()), int((np.abs(sv[:, 1] + PITCH) < 0.5).sum())]}
    res['end_zone_vertices_worst_cm'] = {
        'front_-50..+39': nearest(zone(v, -50.0, 39.0), zone(sv, -50.0, 39.0)),
        'rear_-L..-L+46': nearest(zone(v, -length, -length + 46.0) - [0, shift, 0], zone(sv, -PITCH, -PITCH + 46.0))}
    res['end_slices_worst_cm'] = {
        'front_y-0.5': nearest(slice_points(v, t, -0.5), slice_points(sv, st, -0.5)),
        'rear_y-L+0.5': nearest(slice_points(v, t, -length + 0.5), slice_points(sv, st, -PITCH + 0.5))}
    seam = cuts['shell'][0]
    res['shell_seam_worst_cm'] = {'y': seam, 'gap': nearest(slice_points(v, t, seam + 0.05, zmax=560.0),
                                                           slice_points(v, t, seam - 0.05, zmax=560.0))}
    dseam = cuts['dressing'][0]
    res['dressing_seam_y'] = dseam
    u = piece['UCX'][0]
    su = straight['UCX'][0]
    res['collision'] = {'bounds': [u.min(0).tolist(), u.max(0).tolist()],
                        'overhang_rear': float(-length - u[:, 1].min()), 'overhang_front': float(u[:, 1].max()),
                        'straight_overhang_rear': float(-PITCH - su[:, 1].min()), 'straight_overhang_front': float(su[:, 1].max())}
    return res


def main():
    cache = opt('--cache', os.path.join(os.environ.get('TEMP', '.'), 'verify_short_walls_cache'))
    convert(cache, opt('--blender', 'D:/Blender/BlenderSoftware/4.0/blender.exe'))
    with open(OUT_JSON) as handle:
        report = json.load(handle)
    straight = load(cache, STRAIGHT)
    verify = {}
    for name, length in NAMES.items():
        verify[name] = check(load(cache, name), straight, length, report['pieces'][name]['cut_planes'])
        print(name, json.dumps(verify[name], indent=1))
    report['verify'] = verify
    with open(OUT_JSON, 'w') as handle:
        json.dump(report, handle, indent=1)


main()
