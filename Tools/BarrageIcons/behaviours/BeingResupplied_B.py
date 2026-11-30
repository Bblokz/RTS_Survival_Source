"""Being resupplied, option B: an open olive-painted wooden ammo crate (plank walls, steel corner brackets, lid propped
open at the back) with three brass-cased rounds lying inside. Elevated 3/4 view.
Run: blender.exe -b --factory-startup --python behaviours/BeingResupplied_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def build():
    H.key_light((-5.0, -5.0, 7.0), 240, 2.5, target=(0, 0, 0.3))
    H.exposure(-0.2)
    paint = L.mat_paint("CratePaint", (0.15, 0.17, 0.08), 0.5, 0.7, wear_metal=(0.42, 0.26, 0.12))
    wood = H.mat_wood("CrateWood", (0.42, 0.25, 0.11), (0.2, 0.1, 0.04))
    root = H.empty("Crate", (0, 0, 0), (0, 0, math.radians(-14)))
    parts = []
    LX, LY, HZ, T = 1.0, 0.66, 0.4, 0.07     # half length, half width, wall height, plank thickness
    parts.append(H.box("Floor", (2 * LX, 2 * LY, 0.06), (0, 0, 0.03), wood, bevel=0.01))
    for k, zc in enumerate([0.115, 0.305]):     # two planks per wall with a small gap
        h = 0.19
        parts.append(H.box(f"Front{k}", (2 * LX, T, h), (0, -LY + T / 2, zc), paint, bevel=0.015))
        parts.append(H.box(f"Back{k}", (2 * LX, T, h), (0, LY - T / 2, zc), paint, bevel=0.015))
        parts.append(H.box(f"Left{k}", (T, 2 * LY - 2 * T, h), (-LX + T / 2, 0, zc), paint, bevel=0.015))
        parts.append(H.box(f"Right{k}", (T, 2 * LY - 2 * T, h), (LX - T / 2, 0, zc), paint, bevel=0.015))
    for i, (sx, sy) in enumerate([(-1, -1), (1, -1), (1, 1), (-1, 1)]):
        parts.append(H.box(f"BrkA{i}", (0.2, 0.02, HZ + 0.02), (sx * (LX - 0.09), sy * (LY + 0.006), HZ / 2), L.MATS["gunmetal"], bevel=0.006))
        parts.append(H.box(f"BrkB{i}", (0.02, 0.2, HZ + 0.02), (sx * (LX + 0.006), sy * (LY - 0.09), HZ / 2), L.MATS["gunmetal"], bevel=0.006))
    for sx in (-1, 1):
        parts.append(H.box(f"Cleat{sx}", (0.06, 0.4, 0.07), (sx * (LX + 0.035), 0, 0.3), wood, bevel=0.015))
    H.parent_all(root, parts)
    # lid hinged at the back edge, swung open past vertical
    hinge = H.empty("Hinge", (0, LY, HZ), (math.radians(-112), 0, 0))
    hinge.parent = root
    lid = [H.box("LidTop", (2 * LX, 2 * LY, 0.07), (0, -LY, 0.035), paint, bevel=0.015),
           H.box("LidIn", (2 * LX - 0.2, 2 * LY - 0.2, 0.03), (0, -LY, 0.085), wood, bevel=0.008)]
    for sx in (-1, 1):
        lid.append(H.box(f"LidBand{sx}", (0.1, 2 * LY + 0.01, 0.075), (sx * (LX - 0.2), -LY, 0.035), L.MATS["gunmetal"], bevel=0.006))
    H.parent_all(hinge, lid)
    # three rounds lying in the crate, noses toward +X
    for i, y in enumerate([-0.4, 0.0, 0.4]):
        sh = L.shell(f"R{i}", "fieldgrey", "yellow", case=True, scale=1.12)
        sh.parent = root
        sh.location = (-0.24 + 0.04 * (i % 2), y, 0.06 + 0.2)
        sh.rotation_euler = (0.4 * i, math.radians(90), 0)
    return L.make_camera("Cam", False, 55, (0.5, -4.2, 7.4), (0.0, 0.2, 0.25))


L.run("BeingResupplied_B", build, rim=(1.0, 0.75, 0.4))
