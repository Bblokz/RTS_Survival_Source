"""BeingCommanded_Icon A (cyan hex): cut-crystal five-point star glowing cyan, set in a knurled chrome bezel on a dark
gunmetal backplate (star fully contained, unlike BeingCommanded A whose star breaks past its disc).
Run: blender.exe -b --factory-startup --python behaviours/BeingCommanded_Icon_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import _beh_helpers_a as H


def build():
    M = L.MATS
    cyan = H.mat_gem("GemCyan", (0.03, 0.8, 1.0), emit=0.85, transmission=0.45)
    glow = L.mat_emit("CyanGlow", (0.02, 0.8, 1.0), 1.2)
    R = 0.95
    H.slab("Bezel", [H.knurled(R, 0.025, 96), H.circle(R - 0.17)], 0.0, 0.2, 0.05, M["chrome"])
    H.slab("Plate", [H.circle(R - 0.12)], 0.0, 0.1, 0.01, M["gunmetal"])
    st = H.star(0.74, 0.3, cy=-0.01)
    H.slab("Glow", [H.offset(st, -0.035)], 0.08, 0.03, 0.005, glow)
    H.gem("Star", st, 0.1, 0.06, 0.16, 0.12, cyan)
    H.install_edge_fade()
    return H.ortho_cam(2.9)


L.run("BeingCommanded_Icon_A", build, rim=(0.4, 1.0, 1.0))
