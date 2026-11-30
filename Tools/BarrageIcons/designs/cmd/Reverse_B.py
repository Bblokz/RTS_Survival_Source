"""Reverse B: a gear-shift gate (gunmetal plate, H gate grooves, corner rivets), chrome lever with a black
bakelite knob pulled into the reverse slot, and a big upright brass 'R' beside it (old icon's layout). 3/4 persp."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    hw, hh, ch = 0.66, 0.56, 0.13
    plate = P.xform([(-hw + ch, -hh), (hw - ch, -hh), (hw, -hh + ch), (hw, hh - ch), (hw - ch, hh), (-hw + ch, hh),
                   (-hw, hh - ch), (-hw, -hh + ch)], tx=0.3)
    P.slab("Plate", [plate], 0.0, 0.14, 0.035, M["gunmetal"])
    top = 0.14
    for i, x in enumerate((0.02, 0.3, 0.58)):
        P.slab(f"SlotV{i}", [P.pill(x, 0.0, 0.78, 0.1, math.pi / 2)], top - 0.01, 0.02, 0.008, M["bakelite"])
    P.slab("SlotH", [P.pill(0.3, 0.0, 0.66, 0.1, 0.0)], top - 0.01, 0.02, 0.008, M["bakelite"])
    for i, (x, y) in enumerate([(0.3 - hw + 0.12, -hh + 0.12), (0.3 + hw - 0.12, -hh + 0.12), (0.3 + hw - 0.12, hh - 0.12), (0.3 - hw + 0.12, hh - 0.12)]):
        P.dome_rivet(f"Rivet{i}", x, y, top, 0.05, M["steel"])
    # lever in the reverse slot (right column, toward the camera), leaning back
    base = (0.58, -0.34, top)
    tipp = (0.66, -0.66, 1.3)
    boot = L.lathe("Boot", [(0.0, 0.26), (0.09, 0.25), (0.15, 0.13), (0.19, 0.0), (0.0, 0.0)], M["leather"], segs=40)
    boot.location = base
    P.tube("Lever", [base, tipp], 0.065, M["chrome"])
    knob = L.lathe("Knob", [(0.0, 0.6), (0.16, 0.57), (0.27, 0.46), (0.31, 0.31), (0.27, 0.15), (0.15, 0.05), (0.08, 0.0), (0.0, 0.0)],
                   M["bakelite"], segs=64)
    knob.location = (tipp[0], tipp[1], tipp[2] - 0.08)
    P.text("R", "R", 1.25, (-0.72, 0.05, 0.5), M["brass"], extrude=0.1, bevel=0.022, rot=(math.radians(90), 0, 0))
    return P.persp_camera(50, 30, 10.0, target=(0.0, -0.1, 0.55), az_deg=-10)


L.run("Reverse_B", build, rim=P.RIM_BLUE)
