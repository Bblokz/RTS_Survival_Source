"""RotateTowards C: a brass field compass (knurled bezel, dark dial, cardinal ticks, lanyard ring) whose big
red/steel needle swings toward a new heading, a glowing orange arc on the dial showing the swing. Ortho, tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    L.lathe("Case", [(0.0, 0.2), (0.86, 0.2), (0.98, 0.18), (1.02, 0.12), (1.02, 0.03), (0.98, 0.0), (0.0, 0.0)], M["brass"], segs=96)
    P.slab("Bezel", [P.knurled(1.04, 0.035, 90), P.circle(0.84, 96)], 0.18, 0.1, 0.012, M["brass"])
    P.slab("Dial", [P.circle(0.86, 96)], 0.16, 0.06, 0.01, M["dial"])
    for i in range(4):
        a = math.pi / 2 * i
        tri = P.xform([(0.0, 0.08), (-0.06, -0.06), (0.06, -0.06)], rot=a - math.pi / 2, tx=0.72 * math.cos(a), ty=0.72 * math.sin(a))
        P.slab(f"Tick{i}", [P.ccw(tri)], 0.21, 0.025, 0.006, M["satin"])
    L.torus("Lanyard", 0.17, 0.045, (0.0, 1.17, 0.1), M["brass"], rot=(0.0, math.radians(90), math.radians(90)))
    L.lathe("Lug", [(0.0, 0.16), (0.07, 0.16), (0.07, 0.0), (0.0, 0.0)], M["brass"], segs=24).location = (0.0, 1.02, 0.0)
    # heading swing on the dial
    path = P.arc(0, 0, 0.56, math.radians(165), math.radians(70), 40)
    P.slab("Swing", [P.ribbon(path, 0.1, 0.26, 0.18)], 0.21, 0.03, 0.01, M["glow"])
    head = math.radians(45)
    north = P.ccw(P.xform([(0.0, 0.15), (0.78, 0.0), (0.0, -0.15)], rot=head))
    south = P.ccw(P.xform([(0.0, 0.15), (-0.62, 0.0), (0.0, -0.15)], rot=head))
    P.slab("North", [north], 0.24, 0.07, 0.02, M["enamel_red"])
    P.slab("South", [south], 0.24, 0.07, 0.02, M["satin"])
    P.slab("Pivot", [P.circle(0.09, 32)], 0.24, 0.12, 0.03, M["brass"])
    return P.tilted_top_camera(2.9, 22)


L.run("RotateTowards_C", build, rim=P.RIM_BLUE)
