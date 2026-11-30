"""BackToBase C: corrugated olive arch hangar with its door open (dark inside) and a glowing orange U-turn arrow
sweeping round on the apron and into the door."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P


def build():
    M = P.extra_mats()
    R, T, LEN = 1.0, 0.06, 1.8
    half = P.arc(0, 0, R, 0, math.pi, 64) + P.arc(0, 0, R - T, math.pi, 0, 64)
    shell = P.slab("Arch", [half], LEN, 0.02, M["corrugated"], z0=-LEN / 2)
    shell.rotation_euler = (math.pi / 2, 0, 0)
    dw, dh = 0.56, 0.66
    front = P.arc(0, 0, R - 0.01, 0, math.pi, 64) + [(-dw, 0.0), (-dw, dh), (dw, dh), (dw, 0.0)]
    wall = P.slab("Front", [front], 0.05, 0.015, M["olive2"], z0=0.0)
    wall.rotation_euler = (math.pi / 2, 0, 0)
    wall.location = (0, -LEN / 2 + 0.03, 0)
    frame = [(-dw - 0.07, 0.0), (-dw - 0.07, dh + 0.07), (dw + 0.07, dh + 0.07), (dw + 0.07, 0.0), (dw, 0.0), (dw, dh), (-dw, dh), (-dw, 0.0)]
    fr = P.slab("Frame", [frame], 0.08, 0.015, M["gunmetal"], z0=0.0)
    fr.rotation_euler = (math.pi / 2, 0, 0)
    fr.location = (0, -LEN / 2 - 0.02, 0)
    inner = L.bar("Inside", (1.2, LEN - 0.2, 0.66), (0, 0.05, 0.33), M["dark"], bevel=0.0)
    # sliding door leaf pushed aside
    leaf = L.bar("Leaf", (0.42, 0.04, 0.6), (dw + 0.3, -LEN / 2 - 0.08, 0.31), M["darkgrey"], bevel=0.012)
    hangar = P.parent_all("Hangar", [shell, wall, fr, inner, leaf], rot=(0, 0, math.radians(-22)), loc=(0.15, 0.55, 0))
    # U-turn arrow on the apron, ending at the door heading in
    rr = 0.52
    door = hangar.matrix_world  # not evaluated yet; place in hangar-local coords instead
    arr = P.slab("Arrow", [P.curved_arrow(rr, -1.05, rr, 0.2, math.radians(355), math.radians(196), 0.36, 0.48)], 0.09, 0.03, M["emit_orange"], z0=0.005)
    arr.parent = hangar
    return L.make_camera("Cam", False, 46, (2.2, -7.2, 5.4), (0.2, -0.3, 0.45))


L.run("BackToBase_C", build, rim=P.RIM_BLUE)
