"""Generate the low cast shoe of the 1930 MS-1."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link, patch


spec = gear_path.load(HERE.name)
half_pitch = gear_path.rest(spec)[1] / 2
half_width = spec["half_width"]
half_thickness = spec["track_thickness"] / 2
edge = half_pitch - 0.32
deck = 0.24
link = Link()

# Broad patches of cast steel leave the original atlas's stamped details
# out of the flat shoe. The top of the claw gets the polished edge.
ground = patch(0.813, 0.913, 0.793, 0.810, -edge, edge, -half_width, half_width)
inside = patch(0.568, 0.696, 0.056, 0.082, -edge, edge, -half_width, half_width)


def steel(horizontal, height):
    return 0.300 + 0.0009 * horizontal, 0.149 + 0.006 * height


outline = [
    (-edge, -half_width + 1.65), (-edge + 1.25, -half_width),
    (edge - 1.6, -half_width), (edge, -half_width + 2.2),
    (edge, half_width - 2.2), (edge - 1.6, half_width),
    (-edge + 1.25, half_width), (-edge, half_width - 1.65),
]
top = [(x, y, deck) for x, y in outline]
bottom = [(x, y, -half_thickness) for x, y in outline]
link.face(top, [ground("top", *p) for p in top])
link.face(bottom[::-1], [inside("bottom", *p) for p in bottom[::-1]])
for index, corner in enumerate(bottom):
    end = (index + 1) % len(bottom)
    wall = [corner, bottom[end], top[end], top[index]]
    along_x = index in (1, 5)
    link.face(wall, [steel(x if along_x else y, z) for x, y, z in wall])


def hinge_uv(face, x, y, z):
    return steel(x if face in ("near", "far") else y, z + 0.12 * x)


# Two outer knuckles share the pin with the next shoe's broad middle knuckle.
# The working faces overlap the projected seam as the loop bends.
heel = edge - 0.95
lip = half_pitch + 1.10
knuckle = [(heel, -1.72), (lip - 0.42, -1.30), (lip, -0.02), (heel, deck)]
for lo, hi in ((-13.25, -6.0), (6.0, 13.25)):
    link.prism(knuckle, lo, hi, hinge_uv, skip=("side3",))
link.prism([(-x, z) for x, z in reversed(knuckle)], -5.9, 5.9, hinge_uv,
           skip=("side3",))


def add_tread():
    # A swept, bevelled grouser rises out of the flat cast shoulders.
    # Cross-sections are (Y, trailing X, leading X) at the root and crown.
    root = [(-13.9, 0.65, 3.70), (-6.5, -0.75, 2.60),
            (6.5, -0.75, 2.60), (13.9, 0.65, 3.70)]
    crown = [(-13.25, 1.40, 3.04), (-6.45, 0.0, 1.92),
             (6.45, 0.0, 1.92), (13.25, 1.40, 3.04)]

    def panel(stations, z, index):
        y0, x0, x1 = stations[index]
        y1, x2, x3 = stations[index + 1]
        return [(x0, y0, z), (x1, y0, z), (x3, y1, z), (x2, y1, z)]

    def uv(face, x, y, z):
        if face == "top":
            sweep = max(0.0, abs(y) - 6.45) * (1.4 / 6.8)
            return 0.829 + 0.122 * (y + 13.25) / 26.5, 0.104 + 0.007 * (x - sweep)
        if face == "side1":
            return 0.829 + 0.122 * (y + 13.9) / 27.8, 0.097 + 0.005 * z
        return steel(x if face in ("side0", "side2") else y, z)

    for index in range(len(root) - 1):
        low = panel(root, deck, index)
        high = panel(crown, half_thickness, index)
        hidden = ["bottom"]
        if index > 0:
            hidden.append("side0")
        if index < len(root) - 2:
            hidden.append("side2")
        link.hexa(low, high, uv, skip=hidden)


add_tread()


def horn_uv(face, x, y, z):
    if face == "bottom":
        return steel(x, y)
    return steel(x if face in ("side0", "side2") else y, z)


# Centre the drive ridge in the front wheel's slot. The solid road wheels
# limit the projection of the ridge into the track loop.
horn_root = [(-3.9, -1.7), (3.45, -1.7), (3.45, 1.1), (-3.9, 1.1)]
tip = [(-1.72, -0.95), (1.52, -0.95), (1.52, 0.35), (-1.72, 0.35)]
link.hexa([(x, y, -half_thickness - 2.0) for x, y in tip],
          [(x, y, -half_thickness) for x, y in horn_root], horn_uv, skip=("top",))
link.save(str(HERE / "link.json"))
