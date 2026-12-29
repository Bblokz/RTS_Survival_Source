"""Where a fire in the ruins can be seen by the game camera (north up, 45 to 58 degrees), how high the rubble is there, and which beams lie aslant.
    sh bl.sh fire_places.py        -> V:/RR_Velbert/workshop/fire_places.json and a map in letters: height of the floor in half metres where open, '#' under a roof, '.' outside"""
import json
import math

import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vel_lib as L
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import mill1
import mill2
import mill3

OUT, out = "V:/RR_Velbert/workshop/fire_places.json", {}
beams = []
old = L.Model.beam if hasattr(L, "Model") else None


def note(self, p0, p1, w=.2, h=.24, tag="T:tar", keep=False, slice=0.0):
    p0, p1 = Vector(p0), Vector(p1)
    if min(p0.z, p1.z) < .7 and 1.0 < abs(p0.z - p1.z) < 5.6 and (p1 - p0).length > 3 and math.hypot(p1.x - p0.x, p1.y - p0.y) > 1.5:
        beams.append([round(v, 2) for v in (*p0, *p1)] + [tag])
    return self._beam(p0, p1, w, h, tag, keep, slice)


for cls in {c for c in vars(L).values() if isinstance(c, type) and "beam" in vars(c)}:
    cls._beam, cls.beam = cls.beam, note
for n, mod in ((1, mill1), (2, mill2), (3, mill3)):
    L.C.reset()
    beams.clear()
    ruin = None
    for m in mod.build(True).all():
        if m.name.endswith("Ruin"):
            ruin = L.finish(m)[0]
    dg = bpy.context.evaluated_depsgraph_get()
    tree = BVHTree.FromObject(ruin, dg)
    M = ruin.matrix_world.inverted()
    print("MILL", n, "size", [round(v, 1) for v in ruin.dimensions])

    def ray(p, d):
        return tree.ray_cast(M @ Vector(p), (M.to_3x3() @ Vector(d)).normalized(), 200)

    def floor(x, y):                                                          # mill space: Blender's y is turned round
        z = 60.0
        best = None
        for _ in range(12):
            hit = ray((x, -y, z), (0, 0, -1))[0]
            if hit is None:
                break
            best = (ruin.matrix_world @ hit).z
            z = best - .02
            if best < 0.35:
                break
        return best

    def seen(x, y, z):
        k = 0
        for pitch in (45, 50, 55):
            a = math.radians(pitch)
            for side in (-.25, 0, .25):
                k += ray((x, -y, z), (-math.cos(a), side, math.sin(a)))[0] is None
        return k
    rows = []
    for i in range(24):
        x = 11.5 - i
        line = ""
        for j in range(42):
            y = -20.5 + j
            z = floor(x, y)
            if z is None or z > 40:
                line += "."
                continue
            # the highest thing under head height is the floor or a heap
            top = None
            q = ray((x, -y, 3.2), (0, 0, -1))[0]
            top = 0 if q is None else (ruin.matrix_world @ q).z
            s = seen(x, y, top + 1.5)
            line += "#" if s < 6 else str(min(9, max(0, int(top * 2 + .5))))
        rows.append(line)
        print("%6.1f %s" % (x, line))
    print("        y from -20.5 to 20.5, one letter a metre")
    for b in beams:
        mid = [(b[k] + b[k + 3]) / 2 for k in range(3)]
        print("BEAM", b, "seen", seen(mid[0], mid[1], mid[2] + 1.0))
    out[n] = dict(rows=rows, beams=list(beams))
json.dump(out, open(OUT, "w"), indent=1)
