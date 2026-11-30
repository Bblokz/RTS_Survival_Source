"""Pickup B: an open wooden weapon crate (olive painted planks, steel corner straps, rope handles) with a Kar98k
being lifted out of it, butt still in the crate, muzzle up and to the right, plus a brass up-arrow. 3/4 top view.
Run: blender.exe -b --factory-startup --python designs/cmd/Pickup_B.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def plank_box(prefix, w, d, h, t, wood, strap):
    parts = []
    parts.append(L.bar(prefix + "_Floor", (w, d, t), (0, 0, t / 2), wood, bevel=0.01))
    for nm, sz, loc in (("Front", (w, t, h), (0, -d / 2 + t / 2, h / 2)), ("Back", (w, t, h), (0, d / 2 - t / 2, h / 2)),
                        ("Left", (t, d - 2 * t, h), (-w / 2 + t / 2, 0, h / 2)), ("Right", (t, d - 2 * t, h), (w / 2 - t / 2, 0, h / 2))):
        parts.append(L.bar(prefix + "_" + nm, sz, loc, wood, bevel=0.012))
    # plank seams: thin dark grooves along the long walls
    for k in (1, 2):
        z = h * k / 3
        for sgn in (-1, 1):
            parts.append(L.bar(f"{prefix}_Seam{k}{sgn}", (w * 0.99, 0.006, 0.012), (0, sgn * (d / 2 + 0.001), z), L.MATS["black"], bevel=0.002))
    # steel corner straps
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(L.bar(f"{prefix}_Strap{sx}{sy}", (0.1, 0.1, h + 0.01), (sx * (w / 2 - 0.04), sy * (d / 2 - 0.04), h / 2), strap, bevel=0.01))
    # rope handles on the short ends
    for sx in (-1, 1):
        r = L.torus(f"{prefix}_Rope{sx}", 0.09, 0.02, (sx * (w / 2 + 0.01), 0, h * 0.6), P.mat_leather(prefix + f"Rope{sx}", (0.35, 0.26, 0.15)), rot=(0, math.pi / 2, 0))
        parts.append(r)
    return P.group(prefix, parts)


def build():
    wood = L.mat_paint("CrateOlive", (0.17, 0.16, 0.075), 0.5, 0.65, wear_metal=(0.32, 0.2, 0.1))
    box = plank_box("Crate", 1.45, 0.78, 0.46, 0.06, wood, L.MATS["gunmetal"])
    box.location = (-0.55, -0.55, 0)
    box.rotation_euler = (0, 0, math.radians(14))
    rif = P.kar98k("Kar", 1.0, sling=True)
    yaw, lift = math.radians(36), math.radians(24)
    rif.rotation_euler = (0, -lift, yaw)
    # butt plate heel area sits low in the crate, the rifle rises out of it to the upper right
    rif.location = Vector((-1.05, -0.62, 0.38)) - rif.rotation_euler.to_matrix() @ Vector((0.0, -0.09, 0.0))
    arrow = P.slab("Arrow", [P.up_arrow(0.85, 0.24, 0.6, 0.38, -0.425)], 0.0, 0.13, 0.032, L.MATS["brass"], res=4)
    arrow.location = (-0.75, 0.62, 0.5)
    return P.orbit_camera(64, -90, 11.0, 58, (0.0, 0.0, 0.4))


L.run("Pickup_B", build, rim=P.RIM)
