"""BackToBase A: modelled fighter (grey paint, chrome spinner) banking over a thick bevelled brass return arc
(U-turn around the right, head pointing back left) - the old icon made physical."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P


def build():
    M = P.extra_mats()
    out = P.curved_arrow(0.42, -0.05, 0.92, 0.26, math.radians(96), math.radians(-118), 0.5, 0.62)
    P.slab("Arrow", [out], 0.16, 0.05, M["brass"], z0=0.0)
    pl = P.plane("Plane")
    P.parent_all("PlaneRoot", pl, loc=(-0.5, 0.4, 0.85), rot=(math.radians(-14), math.radians(18), math.radians(40)), scale=0.9)
    return L.make_camera("Cam", False, 55, (0.0, -1.6, 12.0), (0.0, 0.0, 0.3))


L.run("BackToBase_A", build, rim=P.RIM_BLUE)
