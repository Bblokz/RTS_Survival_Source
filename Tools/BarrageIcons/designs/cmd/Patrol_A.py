"""Patrol A: the old icon as an emblem relief: two steel down-arrow markers on red enamel borders joined by a
wavy route of small steel dash plates on red enamel. Ortho, tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    for i, x in enumerate((-1.08, 1.08)):
        arr = P.straight_arrow(0.95, 0.32, 0.8, 0.44, cx=x, cy=0.08, rot=-math.pi / 2)
        P.bordered_plate(f"Mark{i}", arr, 0.0, M["enamel_red"], M["satin"], border=0.07, base_d=0.14, top_d=0.18, bevel=0.035)
    path = [(-0.72 + 1.44 * t / 40, -0.05 + 0.13 * math.sin(t / 40 * 2 * math.pi)) for t in range(41)]
    samples, _ = P.resample(path, 0.205)
    for i, (p, t) in enumerate(samples):
        ang = math.atan2(t.y, t.x)
        P.bordered_plate(f"Dash{i}", P.pill(p.x, p.y, 0.15, 0.1, ang), 0.0, M["enamel_red"], M["satin"],
                         border=0.03, base_d=0.08, top_d=0.1, bevel=0.018)
    return P.tilted_top_camera(3.3, 22)


L.run("Patrol_A", build, rim=P.RIM_BLUE)
