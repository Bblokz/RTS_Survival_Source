"""BackToBase B: fighter on final approach over a concrete runway threshold (cream piano-key bars, orange
approach lights), seen from behind; the runway recedes toward the top - "return and land"."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P


def build():
    M = P.extra_mats()
    parts = [P.slab("Runway", [P.rect(-0.6, -1.2, 0.6, 3.2)], 0.05, 0.015, M["concrete"])]
    for i in range(6):
        x = -0.48 + i * 0.192
        if abs(x) < 0.05:
            continue
        parts.append(P.slab(f"Key{i}", [P.rect(x - 0.055, -0.95, x + 0.055, -0.35)], 0.012, 0.004, M["white"], z0=0.05))
    for j in range(4):
        y = 0.0 + j * 0.7
        parts.append(P.slab(f"Dash{j}", [P.rect(-0.04, y, 0.04, y + 0.38)], 0.012, 0.004, M["white"], z0=0.05))
    for k in range(7):
        x = -0.6 + k * 0.2
        parts.append(P.sphere(f"Lamp{k}", 0.045, (x, -1.12, 0.07), M["emit_orange2"]))
    for k in range(5):
        y = -0.85 + k * 0.85
        for sx in (-0.66, 0.66):
            parts.append(P.sphere(f"Edge{k}_{sx}", 0.035, (sx, y, 0.06), M["emit_orange2"]))
    P.parent_all("Field", parts, rot=(0, 0, math.radians(-18)))
    pl = P.plane("Plane")
    P.parent_all("PlaneRoot", pl, loc=(-0.05, -1.25, 1.15), rot=(math.radians(8), math.radians(-12), math.radians(-18)), scale=0.95)
    return L.make_camera("Cam", False, 42, (-1.2, -7.6, 6.2), (0.15, 0.2, 0.4))


L.run("BackToBase_B", build, rim=P.RIM_BLUE)
