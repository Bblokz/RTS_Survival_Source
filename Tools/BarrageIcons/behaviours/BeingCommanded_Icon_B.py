"""BeingCommanded_Icon B (cyan hex): free-standing brushed-steel faceted star with emissive cyan lines along every
ridge, valley and the outline (no bezel), over a slightly larger dark gunmetal backing star.
Run: blender.exe -b --factory-startup --python behaviours/BeingCommanded_Icon_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import _beh_helpers_a as H


def build():
    M = L.MATS
    steel = L.mat_metal("StarSteel", (0.66, 0.67, 0.7), 0.22, 0.36, 0.02)
    cyan = L.mat_emit("CyanLine", (0.03, 0.85, 1.0), 1.4)
    st = H.star(1.0, 0.4, cy=-0.02)
    z0, wall, apex_h = 0.12, 0.07, 0.3
    H.faceted("StarBack", H.offset(st, -0.07), 0.0, 0.1, 0.0, M["gunmetal"], bevel=0.015)
    H.faceted("Star", st, z0, wall, apex_h, steel, bevel=0.0)
    ccwst = H.ccw(st)
    apex = (0.0, 0.0, z0 + wall + apex_h)
    for i, (x, y) in enumerate(ccwst):
        r = 0.028 if i % 2 == 0 else 0.02
        H.tube_curve(f"Ridge{i}", [apex, (x, y, z0 + wall)], r, cyan, res=3)
    H.tube_curve("Edge", [(x, y, z0 + wall) for x, y in ccwst], 0.026, cyan, res=3, cyclic=True)
    H.install_edge_fade()
    return H.ortho_cam(3.0)


L.run("BeingCommanded_Icon_B", build, rim=(0.4, 1.0, 1.0))
