"""Engine overclocking, option A: an engine piston (ring grooves, chrome wrist pin) on its connecting rod, the crown and
ring belt glowing red-hot to yellow-white, the skirt and rod cold steel. 3/4 view, assembly tilted.
Run: blender.exe -b --factory-startup --python behaviours/EngineOverclocking_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def rod_outline(r_small=0.21, r_big=0.42, length=1.55, n=28):
    """Connecting rod side outline (small end at origin, big end at -length) as one loop."""
    pts = []
    a0, a1 = math.radians(-35), math.radians(215)
    for i in range(n + 1):
        a = a0 + (a1 - a0) * i / n
        pts.append((r_small * math.cos(a), r_small * math.sin(a)))
    b0, b1 = math.radians(140), math.radians(400)
    for i in range(n + 1):
        a = b0 + (b1 - b0) * i / n
        pts.append((r_big * math.cos(a), -length + r_big * math.sin(a)))
    return H.ccw(pts)


def build():
    H.key_light((-5.0, -5.0, 6.5), 220, 2.5, target=(0, 0, 0.6))
    H.exposure(-0.3)
    hot = H.mat_hot_metal("HotPiston", "Z", lo=0.4, hi=1.0, base=(0.38, 0.39, 0.41), hot=(1.0, 0.16, 0.02), white=(1.0, 0.55, 0.12), strength=1.3)
    root = H.empty("Engine", (0.0, 0.0, 1.95), (math.radians(-6), math.radians(28), math.radians(-10)))
    g = [(0.0, 0.84), (0.4, 0.84), (0.47, 0.82), (0.5, 0.78)]
    z = 0.72
    for k in range(3):
        g += [(0.5, z), (0.465, z), (0.465, z - 0.035), (0.5, z - 0.035)]
        z -= 0.075
    g += [(0.5, -0.02), (0.47, -0.05), (0.0, -0.05)]
    piston = L.lathe("Piston", g, hot, segs=96, smooth=40)
    pin = H.cyl("Pin", 0.12, 1.06, (0, 0, 0.28), L.MATS["chrome"], rot=(0, math.radians(90), 0), verts=40, bevel=0.01)
    rod = H.slab("Rod", [rod_outline(), H.circle(0.24, 64, 0.0, -1.55)], 0.0, 0.2, 0.03, L.MATS["steel"])
    rod.rotation_euler = (math.radians(90), 0, 0)
    rod.location = (0, 0.1, 0.28)
    rib = H.slab("RodRib", [[(-0.07, -0.25), (0.07, -0.25), (0.1, -1.15), (-0.1, -1.15)]], 0.0, 0.26, 0.02, L.MATS["gunmetal"])
    rib.rotation_euler = (math.radians(90), 0, 0)
    rib.location = (0, 0.13, 0.28)
    crank = H.cyl("CrankPin", 0.24, 0.34, (0, 0, 0.28 - 1.55), L.MATS["chrome"], rot=(math.radians(90), 0, 0), verts=48, bevel=0.01)
    bolts = [H.cyl(f"Bolt{s}", 0.055, 0.22, (s * 0.3, -0.13, 0.28 - 1.55 - 0.22), L.MATS["chrome"], verts=6, bevel=0.008)
             for s in (-1, 1)]
    H.parent_all(root, [piston, pin, rod, rib, crank] + bolts)
    return L.make_camera("Cam", False, 55, (0.0, -7.8, 3.8), (0.0, 0.0, 1.2))


L.run("EngineOverclocking_A", build)
