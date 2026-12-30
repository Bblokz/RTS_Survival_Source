"""Writes Meshes/CloudBody.json: the plain ball that weapons hit on the three clouds. It is never drawn. Plain Python: python cloud_body.py"""
import json
import math
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import ROOT

R, AROUND, UP = 200.0, 16, 8
n = [(0, 0, 1)] + [(math.sin(math.pi * k / UP) * math.cos(2 * math.pi * j / AROUND), math.sin(math.pi * k / UP) * math.sin(2 * math.pi * j / AROUND), math.cos(math.pi * k / UP)) for k in range(1, UP) for j in range(AROUND)] + [(0, 0, -1)]
at = lambda k, j: 1 + (k - 1) * AROUND + j % AROUND
t = [[0, at(1, j), at(1, j + 1)] for j in range(AROUND)] + [[len(n) - 1, at(UP - 1, j + 1), at(UP - 1, j)] for j in range(AROUND)]
for k in range(1, UP - 1):
    for j in range(AROUND):
        t += [[at(k, j), at(k + 1, j), at(k + 1, j + 1)], [at(k, j), at(k + 1, j + 1), at(k, j + 1)]]
n = [[round(x, 5), round(-y, 5), round(z, 5)] for x, y, z in n]                  # y as in Unreal; the import turns the triangles
level = dict(p=[[round(R * x, 4), round(R * y, 4), round(R + R * z, 4)] for x, y, z in n], n=n, uv=[[math.atan2(y, x) / 6.2832 + .5, z * .5 + .5] for x, y, z in n], c=[[0, 0, 0, 1]] * len(n), w=[[[0, 1.0]]] * len(n), t=t, s=[0] * len(t))
json.dump(dict(name="CloudBody", slots=["Hidden"], bones=[dict(name="root", parent="", at=[0, 0, 0])], sockets=[], legs=[], texture=None, lods=[level]), open(ROOT + "Meshes/CloudBody.json", "w"))
print("CloudBody", len(n), "corners", len(t), "triangles")
