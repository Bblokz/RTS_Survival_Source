"""Bollwerk barrage, option B: one heavy HE shell slamming nose-first into the crosshair: emissive impact burst (spiky
flash + hot core), glowing ground cracks radiating out, flame plume behind the shell.
Run: blender.exe -b --factory-startup --python behaviours/BollwerkBarrage_B.py -- <out_dir> [samples] [res]"""
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def build():
    rnd = random.Random(5)
    hot = L.mat_emit("Flash", (1.0, 0.5, 0.1), 1.8)
    core = L.mat_emit("Core", (1.0, 0.78, 0.38), 1.7)
    crack = L.mat_emit("Crack", (1.0, 0.24, 0.02), 1.7)
    cx, cy = -0.5, -0.5
    L.reticle("Ret", (cx, cy, 0.03), 0.82, L.MATS["emit_orange"], 0.03)
    fl = H.faceted("Burst", H.star(0.72, 0.13, n=8, rot=22.5), 0.03, 0.015, 0.16, hot, bevel=0.0)
    fl.location = (cx, cy, 0)
    fl2 = H.faceted("Burst2", H.star(0.46, 0.12, n=8, rot=0), 0.05, 0.015, 0.18, core, bevel=0.0)
    fl2.location = (cx, cy, 0)
    dome = H.sphere("Dome", 0.27, (cx, cy, 0.0), core)
    dome.scale.z = 0.75
    # ground fissures: tapering jagged segments radiating out, flattened onto the ground
    for k in range(7):
        a = 2 * math.pi * (k + 0.35) / 7 + rnd.uniform(-0.25, 0.25)
        r, ang, rad = 0.3, a, 0.04
        prev = (cx + r * math.cos(ang), cy + r * math.sin(ang), 0.0)
        i = 0
        end = rnd.uniform(1.0, 1.25)
        while r < end:
            r += rnd.uniform(0.12, 0.2)
            ang = a + rnd.uniform(-0.16, 0.16)
            p = (cx + r * math.cos(ang), cy + r * math.sin(ang), 0.0)
            seg = H.tube(f"Crack{k}_{i}", [prev, p], rad, crack)
            seg.scale.z = 0.4
            seg.visible_shadow = False
            prev, rad, i = p, rad * 0.8, i + 1
    d = L.Vector((-0.55, -0.55, -0.62))
    sh = L.shell("R0", "fieldgrey", "yellow", case=False, scale=1.8)
    nose = L.Vector((cx, cy, 0.3))
    L.aim(sh, nose - d.normalized() * 1.7, d, roll=0.4)
    tr = L.trail("Trail0", 1.5, L.SHELL_R * 1.0, L.MATS["trail"])
    tr.parent = sh
    return L.make_camera("Cam", False, 72, (0.0, -0.6, 11.0), (-0.1, 0.0, 0.6))


L.run("BollwerkBarrage_B", build)
