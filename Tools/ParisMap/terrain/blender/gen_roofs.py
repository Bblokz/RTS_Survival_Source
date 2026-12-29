"""Fallen zinc mansard pieces for closed courts and the ruined blocks outside, built from the Haussmann kit's own parts (parislook.py is imported, never changed).
    Blender5.0.exe -b --factory-startup --python gen_roofs.py     -> Saved/Paris/terrain/roofs/FBX/*.FBX, roofs.blend, roofs.json
Metres while building; finish() turns the front (-Y) to +X.  Import: paris_roofs_import.py.  Only seen, no collision."""
import json
import os
import random
import sys

import bpy
from mathutils import Vector

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann")
import parislook as P  # noqa: E402   (true-scale UVs, soft shade in the corners)

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/roofs"
os.makedirs(OUT + "/FBX", exist_ok=True)
R = P.R


def rafters(pc, m, length, low, high, seed, step=0.95):
    """Charred timbers under the sheet; some reach past its torn edge."""
    rng, s = random.Random(seed), 0.25
    while s < length:
        z1 = high + rng.uniform(-0.7, 1.1)
        if rng.random() > 0.14:
            c = m(s, 0.17, (low + z1) / 2)
            P.obox(pc, c, (m.dir, m.nn, m.up), (0.07, 0.09, (z1 - low) / 2), P.K_BOARD, seed, soot=0.45)
        s += step * rng.uniform(0.85, 1.15)


def torn(length, high, seed):
    """Upper outline of the sheet: whole at one end, eaten away towards the other."""
    rng, out, s = random.Random(seed), [], 0.0
    while s < length:
        out.append((s, high * (1.0 - 0.55 * (s / length) ** 2) + rng.uniform(-0.45, 0.25)))
        s += rng.uniform(0.6, 1.5)
    return out + [(length, high * 0.42)]


def fall_a():
    """Eight metres of mansard that slid down whole and lies tilted on its own rubble, two lucarnes still on it."""
    pc = R.Piece("SM_ParisHaus_R1_RoofFall")
    m = P.slope_map((-4.0, -1.9), (4.0, -1.5), 0.05, 3.3, 1.75)
    P.roof_plane(pc, m, torn(8.0, 3.5, 11), 811, hull=False, holes=0.05)
    rafters(pc, m, 8.0, 0.2, 3.4, 812)
    P.dormer(pc, m, 1.7, 813, h=1.1, up_at=1.0)
    P.dormer(pc, m, 4.5, 814, h=1.0, up_at=0.9, broken=True)
    flat = P.slope_map((-3.4, 1.3), (1.6, 1.9), 1.55, 2.4, -1.15)
    P.roof_plane(pc, flat, torn(5.0, 2.4, 15), 815, hull=False, holes=0.1)
    P.heap(pc, 0.4, 0.6, 3.3, 1.7, 1.15, 816, blocks=5, timbers=4, zinc=3, hull=False)
    return pc


def fall_b():
    """Two sheets folded against each other like a tent, burnt through."""
    pc = R.Piece("SM_ParisHaus_R2_RoofTent")
    a = P.slope_map((-2.8, -2.0), (2.9, -2.2), 0.0, 1.9, 1.7)
    P.roof_plane(pc, a, torn(5.7, 2.5, 21), 821, hull=False, holes=0.12, soot=0.1)
    rafters(pc, a, 5.6, 0.1, 2.3, 822)
    b = P.slope_map((2.4, 1.9), (-2.2, 2.2), 0.0, 2.2, 1.15)
    P.roof_plane(pc, b, torn(4.6, 2.4, 23), 823, hull=False, holes=0.05)
    P.heap(pc, 1.2, 0.2, 2.2, 1.5, 0.8, 824, blocks=4, timbers=3, zinc=2, hull=False)
    return pc


def fall_c():
    """One steep piece that leans against a wall behind it (+Y), with a chimney block at its foot."""
    pc = R.Piece("SM_ParisHaus_R3_RoofLean")
    m = P.slope_map((-3.2, -1.4), (3.2, -1.1), 0.0, 1.55, 2.5)
    P.roof_plane(pc, m, torn(6.4, 2.95, 31), 831, hull=False, holes=0.04)
    rafters(pc, m, 6.4, 0.1, 3.0, 832)
    P.dormer(pc, m, 2.0, 833, h=1.3, up_at=0.7, broken=True)
    ax = Vector((0.9, 0.35, 0.18)).normalized()
    sd = Vector((-0.35, 0.93, 0.0)).normalized()
    P.obox(pc, (1.6, -1.9, 0.35), (ax, sd, ax.cross(sd)), (0.9, 0.42, 0.33), P.K_BRICK, 834)
    P.heap(pc, -0.6, -1.0, 2.3, 1.1, 0.6, 835, blocks=5, timbers=2, zinc=2, hull=False)
    return pc


mats, info = P.reset_scene(), {}
for made in (fall_a(), fall_b(), fall_c()):
    ob, _, stats = P.finish(made, mats, collision=False, place=True)
    P.export_fbx([ob], "%s/FBX/%s.FBX" % (OUT, ob.name))
    info[ob.name] = dict(tris=stats["tris"], per_slot=stats["per_slot"], bounds=stats["bounds"], slots=[m.name for m in ob.data.materials])
    print("ROOF", ob.name, info[ob.name])
bpy.ops.wm.save_as_mainfile(filepath=OUT + "/roofs.blend")
json.dump(info, open(OUT + "/roofs.json", "w"), indent=1)
print("ROOFS_DONE")
