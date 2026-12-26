"""The torn stretch of the first track in the Soviet yard: 10 m between two slabs.  Bent rails, scattered sleepers, lumps of the slab, a low mound of ballast.
Blender 5 headless, with the stone builder of the Arc/Invalides package (read only).  Local X along the track, metres.  -> Saved/Paris/terrain/rail_wreck/FBX"""
import math
import os
import random
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisArcInvalides")
import pai_common as C  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/rail_wreck"
os.makedirs(OUT, exist_ok=True)
C.reset()
m = C.Model("SM_Paris_RailWreck", 1943)
r = random.Random(1943)
rails = [
    [(-5.3, -0.78, 0.36), (-3.9, -0.80, 0.34), (-2.7, -0.95, 0.42), (-1.8, -1.35, 0.72), (-1.2, -1.95, 1.05)],
    [(-5.3, 0.78, 0.36), (-4.2, 0.78, 0.34), (-3.2, 0.95, 0.30), (-2.0, 1.45, 0.24), (-0.9, 2.30, 0.20), (0.2, 2.75, 0.18)],
    [(5.3, -0.78, 0.36), (4.0, -0.76, 0.35), (3.0, -0.55, 0.50), (2.2, -0.05, 0.85), (1.7, 0.60, 1.10)],
    [(5.3, 0.78, 0.36), (4.4, 0.80, 0.34), (3.6, 1.05, 0.26), (2.9, 1.65, 0.20)],
    [(-0.6, -2.9, 0.12), (1.1, -2.2, 0.16), (2.6, -2.0, 0.14)],
]
for line in rails:
    m.add(C.tube(line, 0.095, 4), "BRONZE")
for k in range(15):                                                                  # sleepers: near the slabs almost in place, in the middle thrown about
    x = -4.7 + 9.4 * k / 14.0
    wild = max(0.0, 1.0 - abs(x) / 4.6)
    if wild > 0.55 and r.random() < 0.3:
        continue
    m.add(C.cbox((x + r.uniform(-0.5, 0.5) * wild, r.uniform(-1.9, 1.9) * wild, 0.16 + 0.12 * wild * r.random()), (0.25, 2.5 if wild < 0.6 else r.choice((1.1, 1.7, 2.4)), 0.17),
                 r.uniform(-1.3, 1.3) * wild, r.uniform(-0.12, 0.12) * wild, r.uniform(-0.16, 0.16) * wild), "WOOD")
for side in (-1.0, 1.0):                                                              # the broken edge of each slab
    for k in range(9):
        y = -3.5 + 7.0 * k / 8.0
        m.add(C.cbox((side * (4.95 + r.uniform(-0.45, 0.15)), y + r.uniform(-0.2, 0.2), 0.12), (r.uniform(0.7, 1.5), r.uniform(0.6, 1.1), r.uniform(0.32, 0.5)), r.uniform(-0.5, 0.5),
                     r.uniform(-0.16, 0.16), r.uniform(-0.16, 0.16)), "RUBBLE")
    m.heap(side * 4.1, 0.0, 1.3, 3.1, 0.30, 11 + int(side), 0.0, 10, 1.0, (0.5, 0.4, 0.25))
m.heap(-0.4, -2.8, 1.7, 1.0, 0.45, 21, 0.2, 9, 1.0, (0.6, 0.45, 0.3))
m.heap(0.9, 3.0, 1.9, 0.9, 0.40, 23, -0.2, 9, 1.0, (0.6, 0.45, 0.3))
m.strew(26, (-4.6, -4.2, 4.6, 4.4), 9, (0.45, 0.35, 0.22))


def paint(p, n, tag, ao, soot, loss):
    near = C.clamp(1.0 - math.hypot(p.x, p.y) / 4.5)                                   # burnt towards the middle of the hit
    if tag == "WOOD":
        return 0.45 + 0.4 * near, 0.6, 0.15
    if tag == "BRONZE":
        return 0.35 + 0.3 * near, 0.5, 0.05
    return 0.30 + 0.35 * ao + 0.35 * near, 0.6, 0.25


C.export([C.finish(m, paint)], OUT, "rail_wreck_kit.json")
print("RAIL_WRECK_DONE")
