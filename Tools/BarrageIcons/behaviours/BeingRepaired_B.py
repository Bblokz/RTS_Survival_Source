"""BeingRepaired B (green hex): chrome combination wrench and a steel ball-pein hammer with a wood handle,
crossed over a bronze spur gear (10 teeth, lightening holes, raised hub).
Run: blender.exe -b --factory-startup --python behaviours/BeingRepaired_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy
from mathutils import Vector
import pbr_icon_lib as L
import _beh_helpers_a as H


def hammer(z):
    M = L.MATS
    wood = H.mat_wood("Wood")
    parts = []
    # handle along +Z (lathe), head at the top
    prof = [(0.0, 0.95), (0.07, 0.95), (0.075, 0.6), (0.085, 0.0), (0.095, -0.7), (0.1, -0.85), (0.09, -0.9), (0.0, -0.9)]
    parts.append(L.lathe("HamHandle", prof, wood))
    parts.append(L.lathe("HamFerrule", [(0.0, 1.0), (0.09, 1.0), (0.09, 0.82), (0.0, 0.82)], M["brass"], smooth=60))
    head = L.bar("HamHead", (0.8, 0.27, 0.27), (0.05, 0, 1.0), M["steel"], bevel=0.05)
    parts.append(head)
    face = L.lathe("HamFace", [(0.0, 0.53), (0.12, 0.52), (0.155, 0.48), (0.16, 0.0), (0.0, 0.0)], M["chrome"])
    face.rotation_euler = (0, math.radians(90), 0)
    face.location = (0.0, 0, 1.0)
    parts.append(face)
    pein = L.lathe("HamPein", [(0.0, 0.62), (0.07, 0.6), (0.12, 0.52), (0.135, 0.0), (0.0, 0.0)], M["chrome"])
    pein.rotation_euler = (0, math.radians(-90), 0)
    pein.location = (0.0, 0, 1.0)
    parts.append(pein)
    root = H.parent_all("Hammer", parts)
    return root


def build():
    M = L.MATS
    dark = L.mat_metal("Bronze", (0.62, 0.42, 0.2), 0.28, 0.42, 0.04)
    chrome = L.mat_metal("WrenchChrome", (0.8, 0.81, 0.84), 0.2, 0.34, 0.02)
    holes = [H.circle(0.11, 32, 0.45 * math.cos(a), 0.45 * math.sin(a)) for a in [math.radians(90 + 72 * i) for i in range(5)]]
    H.slab("Gear", [H.gear(0.86, 0.16, 10, 0.36, 0.5)] + holes, 0.0, 0.16, 0.035, dark)
    H.slab("Hub", [H.circle(0.3), H.circle(0.13, 6)], 0.1, 0.12, 0.03, M["steel"])
    # wrench: open jaw upper left, ring end lower right
    loops = H.wrench_outline(0.95, 0.3, 0.145, 0.11, 0.135, 0.03, math.radians(15), left="ring", R_left=0.27)
    w = H.slab("Wrench", loops, 0.0, 0.12, 0.045, chrome, res=5)
    w.location.z = 0.3
    w.rotation_euler = (math.radians(-4), 0, math.radians(180 - 40))
    # hammer: head upper right, handle to lower left
    hm = hammer(0.0)
    hm.rotation_euler = (math.radians(90), 0, math.radians(140))
    hm.location = (0.0, 0.0, 0.56)
    H.install_edge_fade()
    return H.ortho_cam(3.4)


L.run("BeingRepaired_B", build, rim=(0.45, 1.0, 0.6))
