"""RotateTowards B: a field-grey tank turret seen from above (angular cast turret, cupola, mantlet, long gun) on a
toothed steel turret ring, a glowing orange traverse arrow sweeping round the ring toward the gun's heading.
Ortho top-down, tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    head = math.radians(40)
    P.slab("Ring", [P.gear(1.0, 0.075, 52), P.circle(0.74, 96)], 0.0, 0.12, 0.015, M["steel"])
    P.slab("RingBed", [P.circle(0.8, 96)], 0.0, 0.07, 0.02, M["gunmetal"])
    # turret outline in local coords: front (+x) narrow face, rounded bustle at the back
    tur = [(0.5, 0.34), (-0.25, 0.6), (-0.6, 0.48), (-0.72, 0.2), (-0.72, -0.2), (-0.6, -0.48), (-0.25, -0.6), (0.5, -0.34)]
    tur = P.xform(tur, rot=head)
    P.slab("TurretLow", [tur], 0.06, 0.26, 0.06, M["fieldgrey"])
    P.slab("TurretTop", [P.offset(tur, 0.09)], 0.2, 0.2, 0.07, M["fieldgrey"])
    cx, cy = P.xform([(-0.3, 0.22)], rot=head)[0]
    cup = L.lathe("Cupola", [(0.0, 0.56), (0.13, 0.555), (0.17, 0.52), (0.18, 0.42), (0.19, 0.38), (0.0, 0.38)], M["fieldgrey"], segs=48)
    cup.location = (cx, cy, 0.0)
    hx, hy = P.xform([(-0.25, -0.25)], rot=head)[0]
    P.slab("Hatch", [P.circle(0.14, 40, hx, hy)], 0.38, 0.06, 0.02, M["fieldgrey"])
    d = (math.cos(head), math.sin(head), 0.0)
    mant = L.lathe("Mantlet", [(0.0, 0.26), (0.12, 0.25), (0.17, 0.16), (0.18, 0.0), (0.0, 0.0)], M["fieldgrey"], segs=48)
    L.aim(mant, (d[0] * 0.42, d[1] * 0.42, 0.26), d)
    gun = L.lathe("Gun", [(0.0, 0.95), (0.075, 0.95), (0.08, 0.84), (0.068, 0.76), (0.062, 0.0), (0.0, 0.0)], M["gunmetal"], segs=32)
    L.aim(gun, (d[0] * 0.6, d[1] * 0.6, 0.26), d)
    # traverse arrow: sweeps counter-clockwise round the back of the ring and ends pointing at the gun
    path = P.arc(0, 0, 1.2, math.radians(160), math.radians(335), 56)
    P.slab("Traverse", [P.ribbon(path, 0.2, 0.5, 0.34, notch=0.08)], 0.0, 0.06, 0.02, M["glow"])
    return P.tilted_top_camera(3.3, 22)


L.run("RotateTowards_B", build, rim=P.RIM_BLUE)
