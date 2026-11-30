"""BeingHealed A (green hex): medic plate - thick raised red enamel cross on a white enamel disc in a steel bezel with
four chrome screw heads.
Run: blender.exe -b --factory-startup --python behaviours/BeingHealed_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import _beh_helpers_a as H


def build():
    M = L.MATS
    white = H.mat_enamel("EnamelWhite", (0.86, 0.87, 0.84), (0.55, 0.57, 0.55), rough=0.3)
    red = H.mat_enamel("EnamelRed", (0.85, 0.04, 0.02), (0.32, 0.0, 0.0), rough=0.3, coat=1.0)
    R = 0.95
    H.slab("Bezel", [H.circle(R), H.circle(R - 0.16)], 0.0, 0.2, 0.06, M["steel"])
    H.slab("Body", [H.circle(R - 0.1)], 0.0, 0.1, 0.01, M["gunmetal"])
    H.slab("Disc", [H.circle(R - 0.14)], 0.06, 0.08, 0.02, white)
    H.slab("CrossBack", [H.cross(0.66, 0.24, 0.1)], 0.1, 0.06, 0.012, M["chrome"])
    H.slab("Cross", [H.cross(0.62, 0.2, 0.1)], 0.12, 0.12, 0.04, red, res=5)
    for i in range(4):
        a = math.radians(45 + 90 * i)
        rr = R - 0.08
        H.dome(f"Screw{i}", rr * math.cos(a), rr * math.sin(a), 0.19, 0.045, M["chrome"])
    H.install_edge_fade()
    return H.ortho_cam(2.9)


L.run("BeingHealed_A", build, rim=(0.45, 1.0, 0.6))
