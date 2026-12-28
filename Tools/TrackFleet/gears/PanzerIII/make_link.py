"""Fit the accepted Panzer IV Kgs 61/400/120 casting to the Panzer III chassis."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link, patch


spec = gear_path.load(HERE.name)
pitch = gear_path.rest(spec)[1]
half_pitch = pitch / 2
pin_end = spec["half_width"]
shoe_edge = pin_end - 0.9
half_thickness = spec["track_thickness"] / 2
edge = half_pitch - 0.30
deck = 0.10

ground = patch(0.753, 0.997, 0.05, 0.15, -half_pitch, half_pitch, -pin_end, pin_end)
inside = patch(0.503, 0.747, 0.05, 0.15, -half_pitch, half_pitch, -pin_end, pin_end)


def steel(along, z):
    return 0.293 + 0.0032 * z, 0.145 + 0.0036 * along


link = Link()
shoe_outline = [
    (-edge, -shoe_edge + 2.0), (-edge + 0.9, -shoe_edge),
    (edge - 0.9, -shoe_edge), (edge, -shoe_edge + 2.0),
    (edge, shoe_edge - 2.0), (edge - 0.9, shoe_edge),
    (-edge + 0.9, shoe_edge), (-edge, shoe_edge - 2.0),
]
top = [(x, y, deck) for x, y in shoe_outline]
bottom = [(x, y, -half_thickness) for x, y in shoe_outline]
link.face(top, [ground("top", *p) for p in top])
link.face(bottom[::-1], [inside("bottom", *p) for p in bottom[::-1]])
for index, low in enumerate(bottom):
    end = (index + 1) % len(bottom)
    wall = [low, bottom[end], top[end], top[index]]
    link.face(wall, [steel(x if index % 4 == 1 else y, z) for x, y, z in wall])


def grouser_uv(face, x, y, z):
    if face == "top":
        return ground(face, x, y, z)
    return steel(x if face in ("side0", "side2") else y, z)


bar_foot, bar_crown = shoe_edge - 0.4, shoe_edge - 0.9
link.hexa(
    [(-2.10, -bar_foot, deck), (2.00, -bar_foot, deck),
     (2.00, bar_foot, deck), (-2.10, bar_foot, deck)],
    [(-1.32, -bar_crown, half_thickness), (1.26, -bar_crown, half_thickness),
     (1.26, bar_crown, half_thickness), (-1.32, bar_crown, half_thickness)],
    grouser_uv, skip=("bottom",),
)

# The outer knuckles share a pin at +X. The middle knuckle of the next
# shoe rests between them, with enough overlap to cover the opening on a wrap.
def outer_knuckle_uv(face, x, y, z):
    if face in ("near", "far"):
        if abs(y) > shoe_edge:
            return (777.7 + 5.25 * (x - half_pitch)) / 1023, (109 + 7 * (z + 0.85)) / 1023
        return steel(x, z)
    if face == "side2":
        return ground(face, x, y, z)
    if face == "side0":
        return inside(face, x, y, z)
    return steel(y, z)


def middle_knuckle_uv(face, x, y, z):
    return outer_knuckle_uv({"side0": "side2", "side2": "side0"}.get(face, face), x, y, z)


heel = half_pitch - 1.65
lip = half_pitch + 1.18
hinge_outline = [(heel, -1.78), (lip - 0.52, -1.78), (lip, -0.10), (heel, 0.36)]
for y0, y1 in ((-pin_end, -4.4), (4.4, pin_end)):
    link.prism(hinge_outline, y0, y1, outer_knuckle_uv, skip=("side3",))
middle_outline = [(-x, z) for x, z in reversed(hinge_outline)]
link.prism(middle_outline, -4.30, 4.30, middle_knuckle_uv, skip=("side3",))


def horn_uv(face, x, y, z):
    if face == "bottom":
        return 0.29 + 0.0032 * x, 0.145 + 0.0040 * y
    return steel(x if face in ("side0", "side2") else y, z)


# The central guide remains low because the exported road-wheel discs are solid.
horn_base = [(-2.65, -2.35), (2.65, -2.35), (2.65, 2.35), (-2.65, 2.35)]
horn_tip = [(-0.88, -1.28), (1.15, -1.28), (1.15, 1.28), (-0.88, 1.28)]
link.hexa(
    [(x, y, -half_thickness - 2.0) for x, y in horn_tip],
    [(x, y, -half_thickness) for x, y in horn_base],
    horn_uv, skip=("top",),
)
link.save(HERE / "link.json")
