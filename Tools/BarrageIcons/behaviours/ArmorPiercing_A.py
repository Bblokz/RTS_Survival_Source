"""ArmorPiercing A (blue hex): three black-capped AP rounds with brass cases lying stacked, pointing right
(today's icon in PBR). Middle round pushed a little forward so the stack reads as a wedge.
Run: blender.exe -b --factory-startup --python behaviours/ArmorPiercing_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import _beh_helpers_a as H


def build():
    rr = H.AP_R * 1.15
    for i, (y, x) in enumerate(((0.4, -0.06), (0.0, 0.1), (-0.4, -0.06))):
        r = H.ap_round(f"AP{i}")
        L.aim(r, (x, y, rr + 0.005), (1, 0, 0), roll=0.9 * i)
    H.install_edge_fade()
    return H.ortho_cam(2.9)


L.run("ArmorPiercing_A", build, rim=(0.45, 0.7, 1.0))
