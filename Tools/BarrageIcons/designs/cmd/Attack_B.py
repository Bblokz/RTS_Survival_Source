"""Attack B: crossed arms: an S84/98 bayonet (polished blade with a fuller, steel guard and pommel, walnut grip)
crossed over a cased 7.5 cm HE round (field grey, yellow band, brass case) - the cartographic battle sign, in metal.
Top-down 3/4 view.
Run: blender.exe -b --factory-startup --python designs/cmd/Attack_B.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def bayonet(prefix, s):
    wood = P.mat_wood_x(prefix + "Grip", (0.24, 0.11, 0.045))
    parts = []
    blade = [(0, -14), (185, -14), (222, -8), (252, 8), (120, 12), (0, 13)]
    parts.append(P.slab(prefix + "_Blade", [P.xform(blade, s)], -3 * s, 6 * s, 2.5 * s, L.mat_metal(prefix + "BladeSteel", (0.7, 0.71, 0.73), 0.14, 0.24, 0.0), res=3))
    fuller = [(12, -3), (165, -3), (172, 3), (12, 4)]
    parts.append(P.slab(prefix + "_Fuller", [P.xform(fuller, s)], 2.2 * s, 1.2 * s, 0.5 * s, L.MATS["gunmetal"], res=1))
    guard = [(-9, -20), (2, -20), (2, 24), (-9, 24)]
    parts.append(P.slab(prefix + "_Guard", [P.xform(guard, s)], -8 * s, 16 * s, 3 * s, L.MATS["steel"], res=2))
    grip = [(-122, -15), (-9, -16), (-9, 14), (-122, 13)]
    parts.append(P.slab(prefix + "_Grip", [P.xform(grip, s)], -12 * s, 24 * s, 7 * s, wood, res=4))
    pom = [(-140, -18), (-122, -18), (-122, 15), (-130, 18), (-140, 14)]
    parts.append(P.slab(prefix + "_Pommel", [P.xform(pom, s)], -11 * s, 22 * s, 4 * s, L.MATS["steel"], res=2))
    for i, x in enumerate((-95, -38)):
        sc = L.lathe(f"{prefix}_Screw{i}", [(0.0, 3 * s), (6 * s, 2 * s), (7 * s, 0.0), (0.0, 0.0)], L.MATS["steel"], segs=24)
        sc.location = (x * s, 0, 12 * s)
        parts.append(sc)
    return P.group(prefix, parts)


def build():
    sc = 1.05
    sh = L.shell("Shell", "fieldgrey", "yellow", case=True, scale=sc)
    d = Vector((-1, 1, 0)).normalized()
    P.place(sh, Vector((0.0, 0.0, 0.18 * sc)) - d * 0.2 * sc, d)
    s = 0.0044
    bay = bayonet("Bay", s)
    bay.rotation_euler = (0, 0, math.radians(45))
    mid = Vector((56 * s, 0, 0))
    bay.location = Vector((0.0, 0.0, 0.42)) - bay.rotation_euler.to_matrix() @ mid
    return P.orbit_camera(76, -90, 11.0, 62, (0, 0, 0.2))


L.run("Attack_B", build, rim=P.RIM)
