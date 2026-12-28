"""Generate a Panzer I Kgs 67/280/90 shoe with twin outside guides."""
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
edge = half_pitch - 0.30
deck = 0.44
link = Link()

# Keep the wheel face and recessed tread on plain cast steel. The embossing
# on the atlas belongs to a different shoe, so the geometry carries the tread.
ground = patch(0.916, 0.959, 0.630, 0.645, -edge, edge, -half_width, half_width)
inside = patch(0.568, 0.697, 0.055, 0.082, -edge, edge, -half_width, half_width)


def steel(horizontal, height):
    return 0.299 + 0.00105 * horizontal, 0.151 + 0.0058 * height


outline = [
    (-edge, -half_width + 1.26), (-edge + 0.95, -half_width),
    (edge, -half_width), (edge, half_width),
    (-edge + 0.95, half_width), (-edge, half_width - 1.26),
]
top = [(x, y, deck) for x, y in outline]
bottom = [(x, y, -half_thickness) for x, y in outline]
link.face(top, [ground("top", *p) for p in top])
link.face(bottom[::-1], [inside("bottom", *p) for p in bottom[::-1]])
for index, corner in enumerate(bottom):
    end = (index + 1) % len(bottom)
    wall = [corner, bottom[end], top[end], top[index]]
    along_x = index in (1, 3)
    link.face(wall, [steel(x if along_x else y, z) for x, y, z in wall])


def hinge_uv(face, x, y, z):
    return steel(x if face in ("near", "far") else y, z + 0.12 * x)


# The split dry-pin joint leaves a narrow side seam and covers most of the
# opening across the shoe as the joint opens around an end wheel.
heel = edge - 0.80
lip = half_pitch + 0.88
knuckle = [(heel, -1.65), (lip, 0.18), (heel, deck)]
for low, high in ((-14.58, -5.85), (5.85, 14.58)):
    link.prism(knuckle, low, high, hinge_uv, skip=("side2",))
link.prism([(-x, z) for x, z in reversed(knuckle)], -5.72, 5.72,
           hinge_uv, skip=("side2",))


def rib_uv(face, x, y, z):
    if face == "top":
        return 0.891 + 0.0062 * x + 0.0007 * y, 0.097 + 0.0033 * (abs(y) - 6.5)
    return steel(x if face in ("side0", "side2") else y, z)


# Two short bevelled tread ribs on either side of the recessed centre.
for side in (-1, 1):
    root = [(-3.55, 6.05), (3.70, 5.85), (3.70, 9.40), (-3.55, 10.85)]
    crest = [(-2.84, 6.79), (2.87, 6.56), (2.87, 8.53), (-2.84, 9.76)]
    if side < 0:
        root = [(x, -y) for x, y in reversed(root)]
        crest = [(x, -y) for x, y in reversed(crest)]
    link.hexa([(x, across, deck) for x, across in root],
              [(x, across, half_thickness) for x, across in crest],
              rib_uv, skip=("bottom",))


def tooth_uv(face, x, y, z):
    if face == "bottom":
        return steel(x, y * 0.25)
    return steel(x if face in ("side0", "side2") else y, z)


# Wrap the narrow road wheels with the two guide teeth. The outside tip
# leans away from the exported sprocket, which sits further outboard.
for root_y, root_half_width, tip_y in ((-10.30, 1.0, -10.60), (9.80, 1.4, 12.35)):
    base = [(-2.95, root_y - root_half_width), (2.95, root_y - root_half_width),
            (2.95, root_y + root_half_width), (-2.95, root_y + root_half_width)]
    tip = [(-0.88, tip_y - 0.50), (0.96, tip_y - 0.50),
           (0.96, tip_y + 0.50), (-0.88, tip_y + 0.50)]
    link.hexa([(x, y, -half_thickness - 2.20) for x, y in tip],
              [(x, y, -half_thickness) for x, y in base], tooth_uv, skip=("top",))

link.save(str(HERE / "link.json"))
