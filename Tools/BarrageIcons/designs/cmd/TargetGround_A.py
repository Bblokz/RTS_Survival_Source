"""TargetGround A: the old icon in metal: a field-grey HE shell on a dashed glowing orange arc from the upper left,
diving onto an orange ground reticle that lies on a small clod of earth (lower right). Top-down 3/4 view.
Run: blender.exe -b --factory-startup --python designs/cmd/TargetGround_A.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def build():
    soil = P.mat_soil(scorch_r=0.25)
    tgt = Vector((0.7, -0.62, 0.0))
    disc = P.earth_disc("Clod", 0.78, 0.07, soil, seed=4)
    disc.location = tgt
    L.reticle("Ret", (tgt.x, tgt.y, 0.09), 0.5, L.MATS["emit_orange"], 0.034)
    p0, p1, p2 = (-1.45, -0.35, 0.35), (-0.55, 1.75, 2.3), (tgt.x, tgt.y, 0.12)
    dash = L.mat_emit("Dash", (1.0, 0.5, 0.12), 1.4)
    at = 0.66
    P.dashed_arc("Dash", p0, p1, p2, 15, dash, skip=lambda t: abs(t - at) < 0.15 or t > 0.93, r=0.05, half=0.09)
    sh = L.shell("Shell", "fieldgrey", "yellow", case=False, scale=1.5)
    pos = L.quad_point(p0, p1, p2, at)
    tan = L.quad_tangent(p0, p1, p2, at)
    P.place(sh, pos - tan * 0.5 * 1.5, tan, 0.4)
    return P.orbit_camera(74, -90, 11.0, 60, (0.0, 0.0, 0.5))


L.run("TargetGround_A", build, rim=P.RIM)
