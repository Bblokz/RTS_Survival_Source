"""TargetGround B: a disc of churned earth with a fresh shell crater in the middle and a few stones, the glowing
orange reticle laid on the ground round the crater: "fire on this spot". 3/4 view.
Run: blender.exe -b --factory-startup --python designs/cmd/TargetGround_B.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def build():
    soil = P.mat_soil(scorch_r=0.5)
    P.earth_disc("Clod", 1.15, 0.16, soil, seed=7, crater=0.16, crater_r=0.36, wobble=0.12)
    rock = L.mat_metal("Rock", (0.3, 0.29, 0.27), 0.7, 0.9, 0.1)
    rock.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 0.0
    P.stones("Clod", 14, 1.1, 0.04, 0.09, soil, seed=19, z=0.05, avoid=0.45)
    L.reticle("Ret", (0, 0, 0.17), 0.74, L.MATS["emit_orange"], 0.036)
    return P.orbit_camera(58, -90, 11.0, 60, (0, 0, 0.05))


L.run("TargetGround_B", build, rim=P.RIM)
