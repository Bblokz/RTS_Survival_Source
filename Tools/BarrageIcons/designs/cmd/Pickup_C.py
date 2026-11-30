"""Pickup C: a Kar98k lifted off the ground by its leather sling: the strap runs up in a V from the two swivels to
a steel D-ring, two glowing orange chevrons above point up, and the rifle's shadow on the ground below, offset,
says it has left the ground. Top-down view.
Run: blender.exe -b --factory-startup --python designs/cmd/Pickup_C.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def strap(name, a, b, w, z0, t, mat):
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    n = Vector((-d.y, d.x)) * (w / 2)
    pts = [tuple(a - n), tuple(b - n), tuple(b + n), tuple(a + n)]
    return P.slab(name, [pts], z0, t, t * 0.35, mat, res=2)


def build():
    s = P.MM
    rif = P.kar98k("Kar", 1.0, sling=False)
    leather = P.mat_leather("Sling", (0.07, 0.045, 0.028))
    ring_pt = (430 * s, 330 * s)
    zt = 0.09
    st1 = strap("StrapA", (180 * s, -122 * s), ring_pt, 26 * s, zt, 8 * s, leather)
    st2 = strap("StrapB", (650 * s, -30 * s), ring_pt, 26 * s, zt, 8 * s, leather)
    ring = L.torus("DRing", 32 * s, 9 * s, (ring_pt[0], ring_pt[1] + 18 * s, zt + 4 * s), L.MATS["steel"])
    for o in (st1, st2, ring):
        o.parent = rif
    rif.rotation_euler = (0, 0, math.radians(-24))
    c = Vector((560 * s, 90 * s, 0))
    rif.location = Vector((0.0, -0.3, 0.75)) - rif.rotation_euler.to_matrix() @ c
    chev = L.MATS["emit_orange"]
    for i in range(2):
        ch = P.slab(f"Chev{i}", [P.chevron(0.62, 0.34, 0.12, 0.0)], 0.0, 0.07, 0.02, chev, res=3)
        ch.location = (-0.15, 0.62 + 0.3 * i, 0.8)
        ch.visible_shadow = False
    return P.orbit_camera(78, -90, 11.0, 62, (0.0, 0.1, 0.5))


L.run("Pickup_C", build, rim=P.RIM)
