"""Patrol B: two red enamel waypoint pins with a glowing orange looping route running between them, two
orange chevrons on the loop showing the circuit. 3/4 perspective."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    rx, ry, cy = 1.15, 0.62, 0.1
    for i, x in enumerate((-rx, rx)):
        P.slab(f"Base{i}", [P.circle(0.36, 64, x, cy), P.circle(0.25, 64, x, cy)], 0.0, 0.06, 0.02, M["steel"])
        P.teardrop_pin(f"Pin{i}", x, cy, 1.25, 0.42, M["enamel_red"], M["satin"])
    loop = [(rx * math.cos(2 * math.pi * k / 160), cy + ry * math.sin(2 * math.pi * k / 160)) for k in range(161)]

    def skip(i, n):
        f = i / n
        return min(abs(f - 0.0), abs(f - 0.5), abs(f - 1.0)) < 0.06 or abs(f - 0.25) < 0.05 or abs(f - 0.75) < 0.05

    P.dashes(loop, 0.21, 0.15, 0.11, 0.0, 0.05, M["glow"], skip=skip, bevel=0.015)
    for i, (y, ang) in enumerate([(cy + ry, math.pi), (cy - ry, 0.0)]):
        P.slab(f"Chev{i}", [P.chevron(0.3, 0.26, 0.17, cx=0.0, cy=y, rot=ang)], 0.0, 0.06, 0.015, M["glow"])
    return P.persp_camera(48, 46, 10.0, target=(0.0, 0.1, 0.5))


L.run("Patrol_B", build, rim=P.RIM_BLUE)
