"""Engine overclocking, option B: a round tachometer gauge seen from slightly off-axis: knurled chrome bezel, black
enamel dial with cream tick marks, a glowing red zone at the top of the sweep, a cream needle pinned deep in the red
zone, chrome centre cap, thin glass dome. No text.
Run: blender.exe -b --factory-startup --python behaviours/EngineOverclocking_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H

A_START, A_END = math.radians(225), math.radians(-45)   # sweep, clockwise
RED_FROM = math.radians(20)


def sector(r0, r1, a0, a1, n=40):
    outer = [(r1 * math.cos(a0 + (a1 - a0) * i / n), r1 * math.sin(a0 + (a1 - a0) * i / n)) for i in range(n + 1)]
    inner = [(r0 * math.cos(a1 + (a0 - a1) * i / n), r0 * math.sin(a1 + (a0 - a1) * i / n)) for i in range(n + 1)]
    return H.ccw(outer + inner)


def build():
    cream = H.mat_enamel("Cream", (0.95, 0.92, 0.82), (0.78, 0.74, 0.64), rough=0.3)
    black = H.mat_enamel("BlackDial", (0.035, 0.035, 0.04), (0.012, 0.012, 0.014), rough=0.35)
    red = L.mat_emit("RedZone", (1.0, 0.06, 0.02), 1.5)
    tipm = L.mat_emit("NeedleTip", (1.0, 0.4, 0.08), 2.2)
    glass = H.mat_glass("Glass", alpha=0.08)
    H.cyl("Housing", 1.0, 0.12, (0, 0, 0.06), L.MATS["gunmetal"], verts=96, bevel=0.02)
    H.slab("Bezel", [H.knurled(1.06, 0.025, 90), H.circle(0.86)], 0.04, 0.2, 0.03, L.MATS["chrome"])
    H.slab("Dial", [H.circle(0.88)], 0.04, 0.08, 0.004, black)
    H.slab("Red", [sector(0.56, 0.82, A_END, RED_FROM)], 0.12, 0.012, 0.002, red)
    n = 10
    for i in range(n + 1):
        a = A_START + (A_END - A_START) * i / n
        for major, (r0, r1, w) in ((True, (0.58, 0.8, 0.03)), (False, (0.7, 0.8, 0.014))):
            if not major and i == n:
                continue
            aa = a if major else a + (A_END - A_START) / n / 2
            c, s = math.cos(aa), math.sin(aa)
            px, py = -s * w, c * w
            loop = [(r0 * c - px, r0 * s - py), (r1 * c - px, r1 * s - py), (r1 * c + px, r1 * s + py), (r0 * c + px, r0 * s + py)]
            H.slab(f"Tick{i}{'M' if major else 'm'}", [loop], 0.12, 0.02, 0.003, cream)
    na = math.radians(-12)
    c, s = math.cos(na), math.sin(na)
    def rot(x, y):
        return (x * c - y * s, x * s + y * c)
    needle = [rot(-0.22, -0.045), rot(0.0, -0.035), rot(0.76, -0.008), rot(0.78, 0.0), rot(0.76, 0.008), rot(0.0, 0.035), rot(-0.22, 0.045)]
    H.slab("Needle", [needle], 0.15, 0.03, 0.006, cream)
    tip = [rot(0.56, -0.016), rot(0.76, -0.008), rot(0.78, 0.0), rot(0.76, 0.008), rot(0.56, 0.016)]
    H.slab("NeedleTip", [tip], 0.175, 0.008, 0.002, tipm)
    cap = H.sphere("Cap", 0.11, (0, 0, 0.18), L.MATS["chrome"])
    cap.scale.z = 0.5
    dome = L.lathe("Glass", [(0.0, 0.3), (0.4, 0.28), (0.7, 0.24), (0.87, 0.2), (0.87, 0.19), (0.0, 0.19)], glass, segs=96)
    dome.visible_shadow = False
    for i, a in enumerate([90, 210, 330]):
        r = H.sphere(f"Screw{i}", 0.045, (0.97 * math.cos(math.radians(a)), 0.97 * math.sin(math.radians(a)), 0.24), L.MATS["steel"], segs=16)
        r.scale.z = 0.5
    return L.make_camera("Cam", False, 75, (0.9, -3.2, 8.6), (0.0, 0.0, 0.1))


L.run("EngineOverclocking_B", build)
