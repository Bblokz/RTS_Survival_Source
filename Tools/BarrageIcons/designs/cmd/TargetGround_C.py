"""TargetGround C: an artillery aiming stake (red/white painted steel Richtlatte with a pointed foot and a steel cap)
planted in a small mound of earth, the glowing orange reticle on the ground round its foot. 3/4 view.
Run: blender.exe -b --factory-startup --python designs/cmd/TargetGround_C.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def stake(prefix, length, r, mat):
    pole = L.lathe(prefix, [(0.0, length), (r * 0.9, length - 0.01), (r, length - 0.03), (r, 0.12), (r * 0.6, 0.05),
                            (0.0, -0.08)], mat, segs=40, smooth=50)
    cap = L.lathe(prefix + "_Cap", [(0.0, length + 0.07), (r * 0.8, length + 0.06), (r * 1.15, length + 0.02),
                                    (r * 1.15, length - 0.08), (r * 1.05, length - 0.1), (0.0, length - 0.1)], L.MATS["steel"], segs=40)
    cap.parent = pole
    return pole


def build():
    soil = P.mat_soil()
    stripes = P.mat_stripes("Stripes", (0.48, 0.03, 0.02), (0.78, 0.76, 0.7), period=0.45)
    P.earth_disc("Mound", 0.5, 0.2, soil, seed=2)
    L.reticle("Ret", (0, 0, 0.03), 0.9, L.MATS["emit_orange"], 0.04)
    s1 = stake("Stake", 1.8, 0.12, stripes)
    s1.location = (0, 0, 0.02)
    s1.rotation_euler = (math.radians(-6), math.radians(7), 0)
    return P.orbit_camera(52, -90, 11.0, 58, (0, 0, 0.7))


L.run("TargetGround_C", build, rim=P.RIM)
