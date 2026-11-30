"""Stop A: the old red X, as a chunky enamel cross: deep red vitreous enamel set into a raised, polished steel
frame of the same shape, a steel boss with a brass rivet at the crossing. Emblem relief, near top-down.
Run: blender.exe -b --factory-startup --python designs/cmd/Stop_A.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def build():
    red = P.mat_enamel("RedEnamel", (0.40, 0.012, 0.01), rough=0.28, coat=0.45)
    P.slab("Frame", [P.x_shape(1.32, 0.34, 0.06)], 0.0, 0.2, 0.05, L.MATS["steel"], res=5)
    P.slab("Enamel", [P.x_shape(1.2, 0.235, 0.04)], 0.12, 0.13, 0.04, red, res=5)
    for i in range(4):
        a = math.radians(45 + 90 * i)
        r = L.lathe(f"Rivet{i}", [(0.0, 0.05), (0.03, 0.045), (0.05, 0.025), (0.055, 0.0), (0.0, 0.0)], L.MATS["steel"], segs=32)
        r.location = (1.08 * math.cos(a), 1.08 * math.sin(a), 0.245)
    return P.orbit_camera(80, -90, 11.0, 62, (0, 0, 0.1))


L.run("Stop_A", build, rim=P.RIM)
