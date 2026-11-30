"""BeingHealed B (green hex): worn brown leather medic satchel lying face up, flap with two straps and brass
buckles, carry handle at the top, white canvas patch with a red cross on the flap. Slight front perspective.
Run: blender.exe -b --factory-startup --python behaviours/BeingHealed_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import _beh_helpers_a as H


def build():
    M = L.MATS
    leather = H.mat_leather("Leather", (0.28, 0.13, 0.045), (0.08, 0.035, 0.012))
    flapm = H.mat_leather("Flap", (0.34, 0.16, 0.06), (0.1, 0.045, 0.016))
    strapm = H.mat_leather("Strap", (0.2, 0.11, 0.05), (0.07, 0.035, 0.015))
    canvas = H.mat_plastic("Canvas", (0.82, 0.8, 0.72), 0.7)
    red = H.mat_enamel("RedCross", (0.8, 0.03, 0.02), (0.45, 0.01, 0.01), rough=0.45, coat=0.3)
    W, D, T = 1.9, 1.3, 0.5
    L.bar("Bag", (W, D, T), (0, -0.05, T / 2), leather, bevel=0.2)
    # flap: covers the upper part of the face, rounded front edge
    fl = H.slab("Flap", [H.rounded_rect(W / 2 + 0.03, 0.5, 0.16)], 0.0, 0.07, 0.03, flapm)
    fl.location = (0, 0.16, T + 0.005)
    # straps with buckles
    for sx in (-0.58, 0.58):
        s = H.slab(f"Strap{sx}", [H.rounded_rect(0.08, 0.5, 0.03)], 0.0, 0.03, 0.01, strapm)
        s.location = (sx, -0.2, T + 0.07)
        b = H.slab(f"Buckle{sx}", [H.rounded_rect(0.12, 0.09, 0.03), H.rounded_rect(0.075, 0.05, 0.02)], 0.0, 0.035, 0.012, M["brass"])
        b.location = (sx, -0.3, T + 0.09)
        L.bar(f"Pin{sx}", (0.02, 0.1, 0.02), (sx, -0.3, T + 0.115), M["brass"], bevel=0.008)
    # carry handle on the top edge
    hd = L.torus("Handle", 0.3, 0.055, (0, D / 2 - 0.02, T * 0.7), strapm, rot=(math.radians(65), 0, 0))
    hd.scale = (1.0, 0.75, 1.0)
    for sx in (-0.3, 0.3):
        L.bar(f"HandleClip{sx}", (0.1, 0.1, 0.12), (sx, D / 2 - 0.05, T * 0.82), M["brass"], bevel=0.02)
    # canvas patch + red cross
    p = H.slab("Patch", [H.circle(0.4)], 0.0, 0.025, 0.01, canvas)
    p.location = (0, 0.12, T + 0.08)
    cr = H.slab("Cross", [H.cross(0.3, 0.1, 0.02)], 0.0, 0.03, 0.01, red)
    cr.location = (0, 0.12, T + 0.105)
    H.install_edge_fade()
    return L.make_camera("Cam", False, 105, (0, -2.6, 11.0), (0, 0.05, 0.3))


L.run("BeingHealed_B", build, rim=(0.45, 1.0, 0.6))
