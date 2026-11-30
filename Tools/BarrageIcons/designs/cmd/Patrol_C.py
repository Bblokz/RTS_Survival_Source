"""Patrol C: field binoculars (gunmetal barrels, leather grips, dark coated lenses) watching over a glowing
orange dashed route that runs out to both sides with arrowheads at each end (back and forth). 3/4 perspective."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math, bpy
import pbr_icon_lib as L
import movement_parts as P


def barrel(name, M):
    root = bpy.data.objects.new(name, None)
    L.link(root)
    parts = [
        L.lathe(name + "_Eye", [(0.0, 0.0), (0.13, 0.0), (0.15, 0.02), (0.15, 0.2), (0.17, 0.24), (0.17, 0.3), (0.0, 0.3)], M["bakelite"], segs=48),
        L.lathe(name + "_Body", [(0.0, 0.3), (0.21, 0.3), (0.23, 0.33), (0.23, 0.82), (0.21, 0.85), (0.0, 0.85)], M["leather"], segs=48),
        L.lathe(name + "_Obj", [(0.0, 0.8), (0.22, 0.8), (0.27, 0.95), (0.28, 1.2), (0.25, 1.23), (0.2, 1.23), (0.2, 1.18), (0.0, 1.18)], M["gunmetal"], segs=48),
        L.lathe(name + "_Lens", [(0.0, 1.2), (0.2, 1.19), (0.205, 1.17), (0.0, 1.17)], M["lens"], segs=48),
    ]
    for p in parts:
        p.parent = root
    return root


def build():
    M = P.mats()
    for i, x in enumerate((-0.34, 0.34)):
        b = barrel(f"Barrel{i}", M)
        L.aim(b, (x, 0.75, 0.42), (x * 0.25, -1.0, -0.32))
    L.bar("Bridge", (0.5, 0.18, 0.08), (0.0, 0.55, 0.5), M["gunmetal"], bevel=0.02)
    L.bar("Bridge2", (0.5, 0.16, 0.07), (0.0, 0.05, 0.33), M["gunmetal"], bevel=0.02)
    hinge = L.lathe("Hinge", [(0.0, 0.6), (0.07, 0.6), (0.08, 0.55), (0.08, 0.0), (0.0, 0.0)], M["satin"], segs=32)
    L.aim(hinge, (0.0, 0.7, 0.42), (0.0, -1.0, -0.32))
    path = P.quad_bez((-1.4, 0.25), (0.0, -2.2), (1.4, 0.25), 48)
    samples, _ = P.resample(path, 0.24)
    n = len(samples)
    for i, (p, t) in enumerate(samples[1:-1], 1):
        P.slab(f"Dash{i}", [P.pill(p.x, p.y, 0.16, 0.11, math.atan2(t.y, t.x))], 0.0, 0.05, 0.015, M["glow"])
    for i, (k, sgn) in enumerate([(0, -1), (n - 1, 1)]):
        p, t = samples[k]
        ang = math.atan2(t.y * sgn, t.x * sgn)
        head = P.xform([(0.26, 0.0), (-0.12, 0.22), (-0.12, -0.22)], rot=ang, tx=p.x, ty=p.y)
        P.slab(f"Head{i}", [P.ccw(head)], 0.0, 0.05, 0.015, M["glow"])
    return P.persp_camera(48, 48, 10.0, target=(0.0, 0.0, 0.3))


L.run("Patrol_C", build, rim=P.RIM_BLUE)
