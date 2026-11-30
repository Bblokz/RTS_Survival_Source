"""BeingCommanded A (blue hex): faceted chrome five-point star breaking past a small blue-enamel medallion
(objective-emblem style: gunmetal body, chrome ring, enamel, gunmetal star backing, chrome star).
Run: blender.exe -b --factory-startup --python behaviours/BeingCommanded_A.py -- <out_dir> [samples] [res]"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import _beh_helpers_a as H


def build():
    blue = H.mat_enamel("EnamelBlue", (0.07, 0.26, 0.72), (0.01, 0.05, 0.2))
    M = L.MATS
    R = 0.78
    H.slab("Body", [H.circle(R)], 0.0, 0.14, 0.05, M["gunmetal"])
    H.slab("Ring", [H.circle(R), H.circle(R - 0.12)], 0.1, 0.1, 0.035, M["chrome"])
    H.slab("Enamel", [H.circle(R - 0.1)], 0.1, 0.06, 0.008, blue)
    st = H.star(1.08, 0.42, cy=-0.02)
    H.faceted("StarBack", H.offset(st, -0.05), 0.15, 0.04, 0.0, M["gunmetal"], bevel=0.01)
    H.faceted("Star", st, 0.19, 0.06, 0.3, M["chrome"])
    H.install_edge_fade()
    return H.ortho_cam(3.2)


L.run("BeingCommanded_A", build, rim=(0.45, 0.7, 1.0))
