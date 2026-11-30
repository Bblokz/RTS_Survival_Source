"""Move A: thick machined steel arrow plate on a red enamel border (the old red/white arrow as an emblem relief),
two dome rivets on the shaft. Ortho top-down, slightly tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    arrow = P.straight_arrow(2.5, 0.66, 1.5, 1.05)
    P.bordered_plate("Arrow", arrow, 0.0, M["enamel_red"], M["satin"], border=0.09, base_d=0.16, top_d=0.2, bevel=0.045)
    for i, x in enumerate((-1.0, -0.45)):
        P.dome_rivet(f"Rivet{i}", x, 0.0, 0.36, 0.075, M["gunmetal"])
    return P.tilted_top_camera(3.2, 22)


L.run("Move_A", build, rim=P.RIM_BLUE)
