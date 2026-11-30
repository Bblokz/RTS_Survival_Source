"""Command radius, option B: a field radio set (olive steel case, gunmetal front panel with chrome knobs and an amber
dial window) with a whip antenna sending concentric emissive radio waves to both sides. 3/4 view.
Run: blender.exe -b --factory-startup --python behaviours/CommandRadius_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def build():
    H.key_light((-5.0, -5.0, 6.0), 260, 2.5, target=(0, 0, 0.6))
    H.exposure(-0.2)
    olive = L.mat_paint("RadioOlive", (0.17, 0.19, 0.1), 0.4, 0.6)
    amber = L.mat_emit("Dial", (1.0, 0.7, 0.2), 1.6)
    wave = L.mat_emit("Wave", (0.92, 1.0, 0.5), 2.2)
    root = H.empty("Radio", (0, 0, 0), (0, 0, math.radians(-18)))
    W, D, Hh = 1.3, 0.75, 0.9
    parts = [H.box("Case", (W, D, Hh), (0, 0, Hh / 2), olive, bevel=0.05),
             H.box("Panel", (W - 0.16, 0.04, Hh - 0.18), (0, -D / 2 - 0.005, Hh / 2 + 0.02), L.MATS["gunmetal"], bevel=0.012),
             H.box("Window", (0.5, 0.03, 0.2), (-0.22, -D / 2 - 0.03, Hh * 0.68), amber, bevel=0.01)]
    for i, (x, z, r) in enumerate([(0.36, Hh * 0.68, 0.1), (-0.32, Hh * 0.3, 0.085), (0.0, Hh * 0.3, 0.085), (0.34, Hh * 0.3, 0.085)]):
        parts.append(H.cyl(f"Knob{i}", r, 0.09, (x, -D / 2 - 0.06, z), L.MATS["chrome"], rot=(math.radians(90), 0, 0), verts=24, bevel=0.012))
    for sx in (-1, 1):
        parts.append(H.box(f"Latch{sx}", (0.04, 0.12, 0.14), (sx * (W / 2 + 0.01), 0, Hh * 0.7), L.MATS["steel"], bevel=0.01))
    ax, ay = W / 2 - 0.16, D / 2 - 0.16
    parts.append(H.cyl("AntBase", 0.07, 0.12, (ax, ay, Hh + 0.06), L.MATS["chrome"], verts=24, bevel=0.01))
    parts.append(H.cyl("Whip", 0.022, 0.95, (ax, ay, Hh + 0.55), L.MATS["steel"], verts=12))
    parts.append(H.sphere("Tip", 0.05, (ax, ay, Hh + 1.04), L.MATS["chrome"], segs=24))
    H.parent_all(root, parts)
    # waves: arcs in a vertical plane facing the camera, centred near the antenna tip
    c = H.empty("WaveRoot", (ax, ay, Hh + 0.98), (math.radians(80), 0, math.radians(18)))
    c.parent = root
    for i, R in enumerate([0.2, 0.36, 0.52]):
        for s, (a0, a1) in enumerate([(-0.75, 0.75), (math.pi - 0.75, math.pi + 0.75)]):
            t = H.tube(f"Wave{i}_{s}", H.arc_pts(R, a0, a1, 32), 0.03, wave)
            t.parent = c
            t.visible_shadow = False
    return L.make_camera("Cam", False, 55, (0.6, -6.6, 4.4), (0.15, 0.0, 0.85))


L.run("CommandRadius_B", build, rim=(0.9, 1.0, 0.4))
