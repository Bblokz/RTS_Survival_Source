"""Kgs 61/400/120 cast shoe sized for the Panzer IV chassis mesh."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
import gear_path
from link_shapes import Link, patch


spec = gear_path.load(HERE.name)
pitch = gear_path.rest(spec)[1]
half_pitch = pitch / 2
half_width = spec["half_width"]
half_thickness = spec["track_thickness"] / 2
edge = half_pitch - 0.30
deck = 0.10

# The 1024 px Panzer IV sheet repeats the shoe every 0.1 in V.
ground = patch(0.753, 0.997, 0.05, 0.15, -half_pitch, half_pitch, -half_width, half_width)
inside = patch(0.503, 0.747, 0.05, 0.15, -half_pitch, half_pitch, -half_width, half_width)


def steel(along, across, z):
    # Plain steel from the vertical strip on the sheet. Use Z as a texture axis
    # on walls so the UVs have area and the grain continues over the casting.
    return 0.293 + 0.0012 * across + 0.0032 * z, 0.145 + 0.0040 * along


link = Link()
shoe_outline = [
    (-edge, -half_width + 2.5), (-edge + 1.0, -half_width),
    (edge - 1.0, -half_width), (edge, -half_width + 2.5),
    (edge, half_width - 2.5), (edge - 1.0, half_width),
    (-edge + 1.0, half_width), (-edge, half_width - 2.5),
]
top = [(x, y, deck) for x, y in shoe_outline]
bottom = [(x, y, -half_thickness) for x, y in shoe_outline]
link.face(top, [ground("top", *p) for p in top])
link.face(bottom[::-1], [inside("bottom", *p) for p in bottom[::-1]])
for index, low in enumerate(bottom):
    end = (index + 1) % len(bottom)
    wall = [low, bottom[end], top[end], top[index]]
    link.face(wall, [steel(x if index % 4 == 1 else y, 0, z) for x, y, z in wall])

# The tapered transverse grouser follows the polished bar on the ground strip.
def grouser_uv(face, x, y, z):
    if face == "top":
        return ground(face, x, y, z)
    return steel(x if face in ("side0", "side2") else y, 0, z)


link.hexa(
    [(-2.20, -24.1, deck), (2.10, -24.1, deck), (2.10, 24.1, deck), (-2.20, 24.1, deck)],
    [(-1.38, -23.6, half_thickness), (1.32, -23.6, half_thickness),
     (1.32, 23.6, half_thickness), (-1.38, 23.6, half_thickness)],
    grouser_uv, skip=("bottom",),
)

# Outboard knuckles at one end and a central knuckle at the other. The
# projections cover the joint when the shoes turn around the sprocket.
def knuckle_uv(face, x, y, z):
    if face in ("near", "far"):
        if abs(y) > 20:
            # The exposed pin ends use the pin painted at the edge of the atlas.
            return (777.7 + 5.25 * (x - half_pitch)) / 1023, (109 + 7 * (z + 0.85)) / 1023
        return steel(x, 0, z)
    if face == "side2":
        return ground(face, x, y, z)
    if face == "side0":
        return inside(face, x, y, z)
    return steel(y, x * 0.6, z)


heel = half_pitch - 1.65
lip = half_pitch + 0.92
hinge_outline = [(heel, -1.78), (lip - 0.40, -1.78), (lip, -0.22), (heel, 0.36)]
for y0, y1 in ((-23.4, -5.0), (5.0, 23.4)):
    link.prism(hinge_outline, y0, y1, knuckle_uv, skip=("side3",))
center_outline = [(-x, z) for x, z in reversed(hinge_outline)]
link.prism(center_outline, -4.85, 4.85, knuckle_uv, skip=("side3",))

# One central horn. The legacy road wheels and rollers are solid in the
# export, so only 2 cm projects below the running face.
def horn_uv(face, x, y, z):
    if face == "bottom":
        return 0.29 + 0.0032 * x, 0.145 + 0.004 * y
    return steel(x if face in ("side0", "side2") else y, 0, z)


horn_base = [(-2.85, -2.80), (2.85, -2.80), (2.85, 2.80), (-2.85, 2.80)]
horn_tip = [(-0.88, -1.48), (1.22, -1.48), (1.22, 1.48), (-0.88, 1.48)]
link.hexa(
    [(x, y, -half_thickness - 2.0) for x, y in horn_tip],
    [(x, y, -half_thickness) for x, y in horn_base],
    horn_uv, skip=("top",),
)
link.save(str(HERE / "link.json"))
