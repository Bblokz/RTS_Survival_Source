"""Move B: three stamped steel chevrons '>>>' growing toward the front, each with a glowing orange inlay
(lit like a march indicator); the trailing ones darker and dimmer. Ortho top-down, tilted."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import math
import pbr_icon_lib as L
import movement_parts as P


def build():
    M = P.mats()
    specs = [(-0.95, 0.5, M["dark_steel"], M["glow_dim"]), (-0.2, 0.66, M["steel"], M["glow_dim"]),
             (0.65, 0.84, M["satin"], M["glow"])]
    for i, (cx, H, body, glow) in enumerate(specs):
        ch = P.chevron(0.62 + H * 0.35, H, 0.42 + H * 0.12, cx=cx)
        P.slab(f"Chev{i}", [ch], 0.0, 0.2 + 0.06 * i, 0.04, body)
        P.slab(f"Glow{i}", [P.offset(ch, 0.11)], 0.12 + 0.06 * i, 0.1, 0.025, glow)
    return P.tilted_top_camera(3.2, 22)


L.run("Move_B", build, rim=P.RIM_BLUE)
