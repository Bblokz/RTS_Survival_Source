"""Reverse C: a pair of tank track runs (steel links with grousers) receding into the picture, a thick red enamel
arrow on a steel base between them pointing back toward the viewer: the tank backs up. 3/4 perspective."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    for side in (-1, 1):
        x = side * 0.88
        for i in range(18):
            y = -1.25 + i * 0.19
            P.slab(f"Link{side}_{i}", [P.ccw([(x - 0.27, y - 0.08), (x + 0.27, y - 0.08), (x + 0.27, y + 0.08), (x - 0.27, y + 0.08)])],
                   0.0, 0.07, 0.015, M["gunmetal"])
            L.bar(f"Grouser{side}_{i}", (0.5, 0.05, 0.05), (x, y - 0.02, 0.09), M["satin"], bevel=0.012)
            L.bar(f"Pin{side}_{i}", (0.6, 0.035, 0.035), (x, y + 0.095, 0.035), M["gunmetal"], bevel=0.008)
    arrow = P.straight_arrow(2.1, 0.5, 1.12, 0.78, cx=0.0, cy=0.05, rot=-math.pi / 2)
    P.bordered_plate("Arrow", arrow, 0.0, M["satin"], M["enamel_red"], border=0.07, base_d=0.12, top_d=0.16, bevel=0.04)
    return P.persp_camera(40, 30, 10.5, target=(0.0, 0.3, 0.0))


L.run("Reverse_C", build, rim=P.RIM_BLUE)
