"""Points on the visible walls of every ruin section, one in each 50 cm cube the wall passes through: tells which wall a thing hangs on.

  D:/Blender/BlenderSoftware/4.0/blender.exe --background --factory-startup --python wall_points.py
Reads FBX_Sections/ and sections.json, writes wall_points.json beside them ({mesh: [[x, y, z], ...]}, whole cm, space of the house in Unreal).
Then: ruinfall_cmd.sh ruin_fall_build.py points -nullrhi STEPS=points. Test: RTS.RuinFall.Holder."""
import json

import bpy
import numpy as np

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/'
STEP = 50.


def points_of(corners, faces):
    a, b, c = (corners[faces[:, i]] for i in range(3))
    area = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
    count = max(200, int(area.sum() / STEP ** 2 * 6))
    dice = np.random.default_rng(1226)           # the same points at every run
    face = dice.choice(len(faces), count, p=area / area.sum())
    u, v = dice.random((2, count))
    turn = u + v > 1
    u[turn], v[turn] = 1 - u[turn], 1 - v[turn]
    places = a[face] + u[:, None] * (b - a)[face] + v[:, None] * (c - a)[face]
    _, first = np.unique(np.floor(places / STEP).astype(int), axis=0, return_index=True)
    return np.round(places[np.sort(first)]).astype(int).tolist()


out = {}
for house in json.load(open(MODEL + 'sections.json')).values():
    for row in house['sections']:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=MODEL + 'FBX_Sections/' + row['mesh'] + '.FBX')
        mesh = next(o for o in bpy.data.objects if o.type == 'MESH' and not o.name.startswith('UCX'))
        mesh.data.calc_loop_triangles()
        corners = np.array([mesh.matrix_world @ v.co for v in mesh.data.vertices]) * [100, -100, 100]     # Unreal: cm, Y the other way
        got = np.r_[corners.min(0), corners.max(0)]
        assert np.abs(got - row['bounds']).max() < 1.5, (row['mesh'], got, row['bounds'])
        out[row['mesh']] = points_of(corners, np.array([t.vertices[:] for t in mesh.data.loop_triangles]))
json.dump(out, open(MODEL + 'wall_points.json', 'w'))
print('WALL POINTS sections %d, points %d, most in one %d' % (len(out), sum(map(len, out.values())), max(map(len, out.values()))))
