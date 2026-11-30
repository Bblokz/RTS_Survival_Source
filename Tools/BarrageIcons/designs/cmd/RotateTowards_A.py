"""RotateTowards A: two curved steel arrows chasing each other clockwise around a brass hex pivot nut,
on red enamel borders (the old icon's two red arrows as an emblem relief). Ortho, tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    R = 0.92
    for i, (a0, a1) in enumerate([(200, 38), (20, -142)]):
        path = P.arc(0, 0, R, math.radians(a0), math.radians(a1), 48)
        P.bordered_plate(f"Arc{i}", P.ribbon(path, 0.36, 0.9, 0.5), 0.0, M["enamel_red"], M["satin"],
                         border=0.08, base_d=0.15, top_d=0.18, bevel=0.04)
    P.slab("Washer", [P.circle(0.3, 64), P.circle(0.11, 32)], 0.0, 0.08, 0.02, M["steel"])
    P.slab("Nut", [P.xform(P.circle(0.22, 6), rot=math.radians(30)), P.circle(0.1, 32)], 0.08, 0.17, 0.025, M["brass"])
    P.slab("Bolt", [P.circle(0.1, 32)], 0.08, 0.22, 0.03, M["steel"])
    return P.tilted_top_camera(3.0, 22)


L.run("RotateTowards_A", build, rim=P.RIM_BLUE)
