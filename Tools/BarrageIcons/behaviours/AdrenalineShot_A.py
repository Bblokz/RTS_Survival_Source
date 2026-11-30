"""AdrenalineShot A (blue hex): chunky brass-and-glass syringe lying diagonally (needle to the lower left), thick
glass barrel full of glowing green stimulant, brass end caps, finger flange and thumb pad, steel plunger and needle.
Run: blender.exe -b --factory-startup --python behaviours/AdrenalineShot_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy
from mathutils import Vector
import pbr_icon_lib as L
import _beh_helpers_a as H


def syringe():
    M = L.MATS
    glass = H.mat_glass("Glass", (0.9, 0.97, 1.0), rough=0.03, ior=1.45)
    fluid = H.mat_glow("Stim", (0.1, 1.0, 0.05), 1.5)
    rubber = H.mat_plastic("Rubber", (0.025, 0.025, 0.025), 0.45)
    Rb = 0.3
    parts = []
    # needle + hub
    parts.append(L.lathe("Needle", [(0.0, 2.25), (0.012, 2.2), (0.026, 2.05), (0.026, 1.5), (0.0, 1.5)], M["chrome"]))
    parts.append(L.lathe("Hub", [(0.0, 1.68), (0.045, 1.68), (0.07, 1.62), (0.1, 1.45), (0.12, 1.42), (0.12, 1.36), (0.0, 1.36)], M["brass"]))
    # front cap
    parts.append(L.lathe("CapF", [(0.0, 1.42), (0.14, 1.42), (0.24, 1.36), (Rb + 0.03, 1.28), (Rb + 0.035, 1.12), (Rb - 0.02, 1.1), (0.0, 1.1)], M["brass"]))
    # glass barrel (hollow tube) + fluid
    tube = [(Rb, 1.18), (Rb, 0.06), (Rb - 0.035, 0.06), (Rb - 0.035, 1.18), (Rb, 1.18)]
    parts.append(L.lathe("Barrel", tube, glass, smooth=80))
    parts.append(L.lathe("Fluid", [(0.0, 1.16), (Rb - 0.04, 1.16), (Rb - 0.04, 0.34), (0.0, 0.34)], fluid))
    parts.append(L.lathe("Stopper", [(0.0, 0.36), (Rb - 0.04, 0.36), (Rb - 0.035, 0.3), (Rb - 0.04, 0.25), (Rb - 0.035, 0.2), (Rb - 0.04, 0.16), (0.0, 0.16)], rubber))
    # graduation rings
    for i, z in enumerate((0.5, 0.66, 0.82, 0.98)):
        parts.append(L.lathe(f"Grad{i}", [(Rb + 0.004, z + 0.012), (Rb + 0.004, z - 0.012), (Rb - 0.01, z - 0.012), (Rb - 0.01, z + 0.012)], M["gunmetal"], smooth=80))
    # back cap + finger flange
    parts.append(L.lathe("CapB", [(0.0, 0.12), (Rb - 0.02, 0.12), (Rb + 0.035, 0.1), (Rb + 0.035, -0.04), (0.1, -0.06), (0.0, -0.06)], M["brass"]))
    fl = L.bar("Flange", (1.05, 0.26, 0.09), (0, 0, -0.06), M["brass"], bevel=0.04)
    parts.append(fl)
    # plunger rod + thumb pad
    parts.append(L.lathe("Rod", [(0.0, 0.2), (0.075, 0.2), (0.075, -0.68), (0.0, -0.68)], M["steel"]))
    parts.append(L.lathe("Thumb", [(0.0, -0.64), (0.1, -0.64), (0.26, -0.68), (0.27, -0.76), (0.24, -0.8), (0.0, -0.8)], M["brass"]))
    return H.parent_all("Syringe", parts)


def build():
    bpy.context.scene.cycles.film_transparent_glass = True
    s = syringe()
    # lay it down diagonally: needle to the lower left, flange broadside to the camera, a little tilt toward the viewer
    d = Vector((-1.0, -0.82, -0.12)).normalized()
    L.aim(s, (0.55, 0.45, 0.58), d, roll=0.0)  # origin sits 0.72 behind the middle of the syringe
    H.install_edge_fade()
    return H.ortho_cam(3.6)


L.run("AdrenalineShot_A", build, rim=(0.45, 0.7, 1.0))
