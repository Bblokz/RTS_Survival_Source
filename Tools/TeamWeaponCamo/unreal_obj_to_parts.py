"""Turns flak88_unreal.obj (Geometry Script dump: cm, Unreal UV with v down) into the triangle npz bake_flak88_maps.py
reads. Bone and material per triangle come from the nearest triangle of the Blender dump (same space, metres), which
has skin weights but wrong UVs.
Usage: python unreal_obj_to_parts.py <flak88_unreal.obj> <blender flak88_parts.npz> <out npz>"""
import sys

import numpy as np
from scipy.spatial import cKDTree

obj_path, blender_path, out_path = sys.argv[1:4]
P, T, F = [], [], []
for line in open(obj_path):
    p = line.split()
    if not p:
        continue
    if p[0] == "v":
        P.append([float(x) for x in p[1:4]])
    elif p[0] == "vt":
        T.append([float(x) for x in p[1:3]])
    elif p[0] == "f":
        F.append([[int(i) - 1 for i in q.split("/")] for q in p[1:4]])
P, T, F = np.array(P) / 100.0, np.array(T), np.array(F)
positions = P[F[:, :, 0]].astype(np.float32)
uvs = T[F[:, :, 1]].astype(np.float32)
uvs[..., 1] = 1 - uvs[..., 1]          # bake_flak88_maps.py expects Blender-style v (up)
normals = np.cross(positions[:, 1] - positions[:, 0], positions[:, 2] - positions[:, 0])
normals /= np.linalg.norm(normals, axis=1, keepdims=True) + 1e-9
blender = np.load(blender_path)
distance, nearest = cKDTree(blender["positions"].mean(1)).query(positions.mean(1))
print(f"triangles={len(F)} match distance median={np.median(distance):.4f} max={distance.max():.3f}")
np.savez(out_path, positions=positions, uvs=uvs, normals=normals.astype(np.float32),
         bones=blender["bones"][nearest], materials=blender["materials"][nearest],
         bone_names=blender["bone_names"], material_names=blender["material_names"])
