"""FallBackToHQ A: emblem relief - a heavy curved steel arrow with a glowing orange inlay swings up from the lower
left onto a riveted dark-steel plate with raised cream-enamel "HQ" letters (the old arrow-to-HQ, made physical)."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P


def build():
    M = P.extra_mats()
    x0, x1, y0, y1 = 0.02, 1.62, -0.56, 0.56
    P.slab("Plate", [P.rounded_rect(x0, y0, x1, y1, 0.1)], 0.14, 0.03, M["darkgrey"])
    P.slab("PlateRim", [P.rounded_rect(x0, y0, x1, y1, 0.1), list(reversed(P.rounded_rect(x0 + 0.08, y0 + 0.08, x1 - 0.08, y1 - 0.08, 0.05)))],
           0.06, 0.015, M["steel"], z0=0.14)
    for cx in (x0 + 0.04, x1 - 0.04):
        for cy in (y0 + 0.04, y1 - 0.04):
            P.sphere(f"Rivet{cx}{cy}", 0.032, (cx, cy, 0.2), M["steel"], scale=(1, 1, 0.6))
    P.text("HQ", "HQ", 0.82, 0.12, 0.014, M["cream"], loc=((x0 + x1) / 2, 0.0, 0.14), spacing=1.05)
    cx, cy, R = -0.28, -0.58, 0.74
    a0, a1 = math.radians(205), math.radians(98)
    P.slab("Arrow", [P.curved_arrow(cx, cy, R, 0.3, a0, a1, 0.36, 0.66)], 0.18, 0.06, M["steel"])
    P.slab("Inlay", [P.curved_arrow(cx, cy, R, 0.1, a0 - 0.12, a1, 0.2, 0.3)], 0.04, 0.012, M["emit_orange"], z0=0.17)
    return L.make_camera("Cam", False, 60, (0.4, -1.4, 12.0), (0.4, 0.0, 0.1))


L.run("FallBackToHQ_A", build, rim=P.RIM_BLUE)
