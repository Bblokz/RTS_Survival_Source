"""FallBackToHQ B: a field direction sign - weathered wooden post carrying an arrow-shaped cream enamel sign board
with a steel border, black "HQ" stencil and bolts, pointing right (the old arrow-to-HQ as a period road sign). 3/4 view."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P


def build():
    M = P.extra_mats()
    wood = L.mat_wood()
    post = L.bar("Post", (0.16, 0.16, 2.3), (-0.75, 0.0, 1.15), wood, bevel=0.025)
    cap = L.bar("Cap", (0.22, 0.22, 0.05), (-0.75, 0.0, 2.32), M["gunmetal"], bevel=0.012)
    # sign board in the XY plane, stood up into XZ facing the camera (-Y)
    W, H, T = 1.95, 0.78, 0.3
    board = [(-1.05, -H / 2), (W - 1.05 - T * 1.3, -H / 2), (W - 1.05, 0.0), (W - 1.05 - T * 1.3, H / 2), (-1.05, H / 2)]
    border = P.slab("Border", [board], 0.07, 0.02, M["steel"], z0=-0.035)
    inner = [(-0.98, -H / 2 + 0.07), (W - 1.05 - T * 1.3 - 0.03, -H / 2 + 0.07), (W - 1.05 - 0.1, 0.0),
             (W - 1.05 - T * 1.3 - 0.03, H / 2 - 0.07), (-0.98, H / 2 - 0.07)]
    face = P.slab("Face", [inner], 0.09, 0.012, M["cream"], z0=-0.045)
    txt = P.text("HQ", "HQ", 0.64, 0.05, 0.006, M["black"], loc=(-0.05, 0.0, 0.03))
    bolts = [P.sphere(f"Bolt{i}", 0.035, (x, 0.0, 0.05), M["steel"], scale=(1, 1, 0.6)) for i, x in enumerate((-0.85, 0.9))]
    sign = P.parent_all("Sign", [border, face, txt] + bolts, rot=(math.pi / 2, 0, 0), loc=(0.15, -0.12, 1.55))
    small = [(-1.0, -0.2), (0.15, -0.2), (0.15, 0.2), (-1.0, 0.2)]
    sm = P.slab("Plank", [P.rect(-0.95, -0.17, 0.05, 0.17)], 0.06, 0.012, M["olive2"], z0=-0.03)
    smroot = P.parent_all("SignLow", [sm], rot=(math.pi / 2, 0, math.radians(8)), loc=(-0.75, -0.12, 0.85))
    sm.hide_render = True
    root = P.parent_all("All", [post, cap, sign], rot=(0, 0, math.radians(-16)))
    return L.make_camera("Cam", False, 44, (-1.6, -7.4, 3.6), (0.0, 0.0, 1.25))


L.run("FallBackToHQ_B", build, rim=P.RIM_BLUE)
