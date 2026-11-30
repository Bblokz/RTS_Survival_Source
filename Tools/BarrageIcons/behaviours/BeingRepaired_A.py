"""BeingRepaired A (green hex): two crossed forged-steel double open-end wrenches (today's icon, in PBR).
Crossed flat (~32 deg from horizontal) so the jaws stay clear of the hex corners; crowned edges catch the key light.
Run: blender.exe -b --factory-startup --python behaviours/BeingRepaired_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy
from mathutils import Vector
import pbr_icon_lib as L
import _beh_helpers_a as H


def wrench(name, rot, z, mat, tilt=0.0):
    loops = H.wrench_outline(1.12, 0.35, 0.165, 0.125, 0.15, 0.03, math.radians(18))
    o = H.slab(name, loops, 0.0, 0.13, 0.05, mat, res=5)
    rib = H.slab(name + "_Rib", [H.rounded_rect(0.6, 0.045, 0.04)], 0.0, 0.03, 0.012, L.MATS["gunmetal"])
    rib.parent = o
    rib.location = (0, 0, 0.05)
    o.location.z = z
    o.rotation_euler = (tilt, 0, rot)
    return o


def build():
    forged = L.mat_metal("Forged", (0.72, 0.73, 0.76), 0.3, 0.46, 0.035)
    wrench("WrenchA", math.radians(32), 0.09, forged, math.radians(7))
    wrench("WrenchB", math.radians(180 - 32), 0.25, forged, math.radians(-7))
    H.install_edge_fade()
    return H.ortho_cam(3.4)


L.run("BeingRepaired_A", build, rim=(0.45, 1.0, 0.6))
