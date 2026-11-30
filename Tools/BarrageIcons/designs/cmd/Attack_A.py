"""Attack A: a machined gun-sight reticle: knurled steel bezel round a gunmetal ring with a glowing orange groove,
four tapered steel crosshair posts that run in over the ring with orange-lit tips, and a small orange centre ring
(the old icon's ring + crosshair, as hardware). Near top-down.
Run: blender.exe -b --factory-startup --python designs/cmd/Attack_A.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def post(i, r_out, r_in, w_out, w_in):
    pts = [(r_out, -w_out / 2), (r_out, w_out / 2), (r_in + w_in, w_in / 2), (r_in, 0.0), (r_in + w_in, -w_in / 2)]
    return P.rot2(pts, 90 * i)


def build():
    og = L.MATS["emit_orange"]
    P.slab("Knurl", [P.knurled(1.08, 0.025, 140), P.circle(0.95)], 0.0, 0.13, 0.008, L.MATS["steel"], res=2)
    P.slab("Ring", [P.circle(0.98), P.circle(0.76)], 0.0, 0.2, 0.035, L.MATS["gunmetal"], res=4)
    L.torus("Groove", 0.87, 0.026, (0, 0, 0.19), og)
    L.torus("Lip", 0.765, 0.028, (0, 0, 0.17), L.MATS["chrome"])
    for i in range(4):
        P.slab(f"Post{i}", [post(i, 1.3, 0.2, 0.2, 0.05)], 0.12, 0.13, 0.03, L.MATS["steel"], res=3)
        P.slab(f"Tip{i}", [post(i, 0.42, 0.22, 0.075, 0.035)], 0.24, 0.03, 0.008, og, res=2)
    L.torus("Centre", 0.075, 0.018, (0, 0, 0.2), og)
    return P.orbit_camera(76, -90, 11.0, 62, (0, 0, 0.1))


L.run("Attack_A", build, rim=P.RIM)
