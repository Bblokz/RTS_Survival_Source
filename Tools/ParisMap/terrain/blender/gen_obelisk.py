"""Broken obelisk of the Place de la Concorde: stepped base, pedestal, a stump of the shaft and the fallen upper part along +X.
Blender 5 headless, uses the stone builder of the Arc/Invalides package read only.  -> Saved/Paris/terrain/obelisk/FBX"""
import math
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisArcInvalides")
import pai_common as C  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/obelisk"
os.makedirs(OUT, exist_ok=True)


def taper(length, a, b, tip=0.0):
    """A square shaft along +Z, half widths a -> b, with a pyramid tip."""
    pts = [(sx * a, sy * a, 0.0) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))] + [(sx * b, sy * b, length) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    faces = [(3, 2, 1, 0)] + [(i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i) for i in range(4)]
    if tip:
        pts.append((0.0, 0.0, length + tip))
        faces += [(4 + i, 4 + (i + 1) % 4, 8) for i in range(4)]
    else:
        faces.append((4, 5, 6, 7))
    return C._bm(pts, faces)


C.reset()
m = C.Model("SM_Paris_ObeliskBroken", 1836)
m.monolith = True
m.add(C.box((-2.9, -2.9, -0.4), (2.9, 2.9, 0.35)), "STONE", 1.5)
m.add(C.box((-2.3, -2.3, 0.35), (2.3, 2.3, 0.8)), "STONE", 1.5)
m.add(C.box((-1.75, -1.75, 0.8), (1.75, 1.75, 1.5)), "STONE", 1.5)
m.add(C.box((-1.45, -1.45, 1.5), (1.45, 1.45, 4.1)), "CARVED", 1.4)
m.add(C.box((-1.75, -1.75, 4.1), (1.75, 1.75, 4.6)), "STONE", 1.5)
shaft = taper(7.4, 1.17, 1.02)
shaft.transform(Matrix.Translation((0, 0, 4.6)))
m.add(shaft, "CARVED", 1.3)
cut = C.cbox((0.9, 0.0, 12.9), (6.0, 5.0, 4.4), 0.35, 0.62, 0.25)                    # the oblique break
m.damage(cut, (0.3, 0.0, 11.0), 1.6, 0.6)
m.damage(C.blob((1.1, 0.9, 10.2), (0.8, 0.7, 1.0), 4, 0.3, 2, 2.0), (1.0, 0.8, 10.0), 1.2, 0.5)
m.bite((2.9, 2.7, 0.4), (1.3, 1.2, 0.6), 7, 0.4)
m.bite((1.7, 1.6, 4.4), (0.7, 0.6, 0.5), 9, 0.4)
for start, length, a, b, tip, yaw, y, drop in ((4.2, 5.2, 1.02, 0.92, 0.0, 0.10, 0.5, 0.75), (10.0, 4.3, 0.90, 0.80, 1.5, -0.22, 1.2, 0.55)):    # it fell along +X and broke in two
    piece = taper(length, a, b, tip)
    piece.transform(Matrix.Translation((start, y, drop)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(math.radians(91.5), 4, "Y") @ Matrix.Rotation(0.12, 4, "Z"))
    m.add(piece, "CARVED", 1.3)
m.damage(C.cbox((3.9, 0.5, 1.0), (1.3, 3.2, 3.2), 0.3, 0.45, 0.2), (4.4, 0.5, 0.8), 1.0, 0.4)
m.damage(C.cbox((9.6, 1.05, 1.0), (0.7, 3.0, 3.4), -0.25, -0.3, 0.3), (9.7, 1.0, 0.8), 1.0, 0.4)
m.heap(3.2, 0.6, 2.2, 2.0, 0.6, 31, 0.3, 7, 1.0, (0.7, 0.5, 0.4))
m.heap(9.8, 1.1, 1.6, 1.6, 0.45, 37, 0.0, 7, 1.0, (0.6, 0.45, 0.35))
m.strew(14, (-4.0, -4.2, 13.0, 4.6), 5, (0.6, 0.4, 0.35), avoid=((-3.0, -3.0, 3.0, 3.0),))
m.hull_box((-2.9, -2.9, -0.4), (2.9, 2.9, 0.8))
m.hull_box((-1.75, -1.75, 0.8), (1.75, 1.75, 4.6))
m.hull_box((-1.15, -1.15, 4.6), (1.15, 1.15, 10.4))
m.hull([(4.3 + dx, 0.5 + dy, z) for dx, w in ((0.0, 1.0), (5.0, 0.95)) for dy in (-w + 0.1 * dx, w + 0.1 * dx) for z in (-0.3, 1.75)])
m.hull([(10.1 + dx, 1.2 + dy, z) for dx, w in ((0.0, 0.9), (4.2, 0.8), (5.6, 0.15)) for dy in (-w - 0.21 * dx, w - 0.21 * dx) for z in (-0.3, 1.45)])


def paint(p, n, tag, ao, soot, loss):
    """Granite: darker than the limestone round it, soot runs down from the break, dust at the foot."""
    up = C.clamp(n.z)
    if tag == "BROKEN":
        return 0.10 + 0.3 * ao, 0.75, 0.15 * up
    if tag == "RUBBLE":
        return 0.15 + 0.4 * ao, 0.5, 0.35
    run = C.nz((p.x * 2.2, p.y * 2.2, p.z * 0.25), 0.9, 3)
    return (C.clamp(0.16 + 0.45 * run ** 2 + 0.5 * ao + 0.7 * soot), C.clamp(0.02 + 0.25 * C.nz(p, 0.8, 8) ** 2.2 + 0.4 * loss), C.clamp(1 - (p.z + 0.1) / 0.9) ** 1.3 * 0.6)


built = [C.finish(m, paint)]
C.export(built, OUT, "obelisk_kit.json")
print("OBELISK_DONE")
