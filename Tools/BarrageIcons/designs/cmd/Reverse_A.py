"""Reverse A: a steel arrow that bends back on itself (hook pointing left), on a red enamel border like the
other A plates, with a raised brass 'R' (reverse gear, as on the old icon) inside the bend. Ortho, tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    cx, cy = 0.3, 0.0
    R = 0.58
    path = [(-1.0, R), (cx, R)] + P.arc(cx, cy, R, math.pi / 2, -math.pi / 2, 40)[1:] + [(-0.55, -R)]
    loop = P.ribbon(path, 0.42, 1.05, 0.62)
    P.bordered_plate("Hook", loop, 0.0, M["enamel_red"], M["satin"], border=0.09, base_d=0.16, top_d=0.2, bevel=0.045)
    P.text("R", "R", 0.78, (cx - 0.02, cy - 0.01, 0.02), M["brass"], extrude=0.12, bevel=0.018)
    return P.tilted_top_camera(3.2, 22)


L.run("Reverse_A", build, rim=P.RIM_BLUE)
