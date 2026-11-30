"""Stop B: an enamel stop plate: red octagon in a raised steel border with four corner bolts, a raised cream
enamel X with steel edging on the field (keeps the old X). Emblem relief, near top-down.
Run: blender.exe -b --factory-startup --python designs/cmd/Stop_B.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def build():
    red = P.mat_enamel("RedEnamel", (0.40, 0.012, 0.01), rough=0.3, coat=0.45)
    cream = P.mat_enamel("Cream", (0.72, 0.68, 0.56), rough=0.3, coat=0.4)
    oct_ = lambda R: P.circle(R, 8, rot=math.pi / 8)
    P.slab("Border", [oct_(1.3), oct_(1.12)], 0.0, 0.22, 0.04, L.MATS["steel"], res=4)
    P.slab("Field", [oct_(1.16)], 0.0, 0.12, 0.02, red, res=3)
    P.slab("XEdge", [P.x_shape(0.86, 0.2, 0.04)], 0.1, 0.12, 0.03, L.MATS["steel"], res=4)
    P.slab("X", [P.x_shape(0.8, 0.145, 0.03)], 0.15, 0.1, 0.03, cream, res=4)
    for i in range(4):
        a = math.radians(90 * i)
        b = L.lathe(f"Bolt{i}", [(0.0, 0.05), (0.035, 0.046), (0.055, 0.025), (0.06, 0.0), (0.0, 0.0)], L.MATS["brass"], segs=6, smooth=10)
        b.location = (1.21 * math.cos(a), 1.21 * math.sin(a), 0.22)
    return P.orbit_camera(78, -90, 11.0, 62, (0, 0, 0.1))


L.run("Stop_B", build, rim=P.RIM)
