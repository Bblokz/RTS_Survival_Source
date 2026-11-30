"""Move C: an RTS move order made physical: red enamel waypoint pin standing on a machined steel target ring,
a thick steel arrow sweeping in along the ground toward it. 3/4 perspective."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    px, py = 0.8, 0.45
    P.slab("Ring", [P.circle(0.7, 96, px, py), P.circle(0.5, 96, px, py)], 0.0, 0.08, 0.025, M["steel"])
    P.slab("RingCore", [P.circle(0.16, 48, px, py)], 0.0, 0.05, 0.02, M["gunmetal"])
    P.teardrop_pin("Pin", px, py, 1.55, 0.55, M["enamel_red"], M["satin"])
    path = P.quad_bez((-1.45, -0.05), (-0.6, -1.05), (0.02, 0.05), 32)
    P.slab("Arrow", [P.ribbon(path, 0.5, 1.0, 0.55, notch=0.16)], 0.0, 0.2, 0.04, M["satin"])
    return P.persp_camera(50, 48, 10.0, target=(-0.1, 0.1, 0.55))


L.run("Move_C", build, rim=P.RIM_BLUE)
