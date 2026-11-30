"""Stop C: a red steel X barrier: a Czech hedgehog anti-tank obstacle of three riveted I-beams painted signal red
with worn edges, turned so two beams form a big X toward the camera (the third points at the viewer).
Run: blender.exe -b --factory-startup --python designs/cmd/Stop_C.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def ibeam(prefix, length, h, w, tf, tw, mat):
    """I-beam along +Z from -length/2 to +length/2, web in the local XZ plane."""
    parts = [L.bar(prefix + "_Web", (tw, h - 2 * tf, length), (0, 0, 0), mat, bevel=0.008)]
    for sgn in (-1, 1):
        parts.append(L.bar(f"{prefix}_Fl{sgn}", (w, tf, length), (0, sgn * (h - tf) / 2, 0), mat, bevel=0.01))
    return P.group(prefix, parts)


def build():
    red = P.mat_worn_enamel("SignalRed", (0.5, 0.025, 0.018), wear=0.45, edge=(0.53, 0.6))
    e = math.radians(64)
    az = math.radians(-90)
    d = Vector((math.cos(e) * math.cos(az), math.cos(e) * math.sin(az), math.sin(e)))   # a little right of the camera
    u1 = Vector((0, 0, 1)).cross(d).normalized()
    u2 = d.cross(u1).normalized()
    centre = Vector((0, 0, 1.4))
    Lb = 2.3
    for i, (ax, roll) in enumerate((((u1 + u2).normalized(), 0.3), ((u1 - u2).normalized(), -0.3), (d, 0.0))):
        b = ibeam(f"Beam{i}", Lb if i < 2 else 1.6, 0.42, 0.34, 0.055, 0.05, red)
        off = (0.2, 0.0, -0.5)[i]
        P.place(b, centre + d * off, ax, roll + (0 if i < 2 else 0.6))
    # gusset plate + rivets at the crossing
    g = P.slab("Gusset", [P.circle(0.27, 8, rot=math.pi / 8)], 0.0, 0.04, 0.012, L.MATS["gunmetal"], res=2)
    P.place(g, centre + d * 0.4, d)
    for i in range(6):
        a = 2 * math.pi * i / 6
        r = L.lathe(f"Rivet{i}", [(0.0, 0.035), (0.025, 0.03), (0.035, 0.012), (0.036, 0.0), (0.0, 0.0)], L.MATS["steel"], segs=24)
        loc = centre + d * 0.44 + u1 * (0.18 * math.cos(a)) + u2 * (0.18 * math.sin(a))
        P.place(r, loc, d)
    return P.orbit_camera(56, -90, 11.0, 60, (0, 0, 1.2))


L.run("Stop_C", build, rim=P.RIM)
