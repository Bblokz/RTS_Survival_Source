"""Narrow Pz. 38(t) cast shoe with a transverse grouser and three pin knuckles."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent))

import gear_path
from link_shapes import Link, patch


spec = gear_path.load(HERE.name)
pitch = gear_path.rest(spec)[1]
half_pitch = pitch / 2
half_width = spec["half_width"]
half_thickness = spec["track_thickness"] / 2
plate_top = 0.30

# Use solid steel around the baked Panzer IV openings. The actual grouser
# gets the polished strip, and the wheel face gets the dark inner web.
inner = patch(0.579, 0.707, 0.053, 0.077,
              -half_pitch, half_pitch, -half_width, half_width)
rib = patch(0.806, 0.947, 0.088, 0.106, 0.75, 2.44,
            -half_width, half_width)
link = Link()


def ground_uv(x, y, z):
    # Rotate a strip of worn steel beside the cast opening onto the plate.
    along = (x + half_pitch) / pitch
    across = (y + half_width) / (2 * half_width)
    return 0.790 + 0.034 * along, 0.023 + 0.051 * across


def steel(span, height):
    return 0.874 + 0.0040 * span, 0.098 + 0.0024 * height


def hinge_uv(face, x, y, z):
    if face == "bottom":
        return inner(face, x, y, z)
    if face == "top":
        return 0.874 + 0.0040 * y, 0.098 + 0.0016 * x
    return steel(x if face in ("side0", "side2") else y, z)


rear, front = -half_pitch + 0.30, half_pitch - 0.30
outline = [
    (rear + 0.70, -half_width), (front - 0.80, -half_width),
    (front, -half_width + 1.45), (front, half_width - 1.45),
    (front - 0.80, half_width), (rear + 0.70, half_width),
    (rear, half_width - 1.45), (rear, -half_width + 1.45),
]
top = [(x, y, plate_top) for x, y in outline]
bottom = [(x, y, -half_thickness) for x, y in outline]
link.face(top, [ground_uv(*p) for p in top])
link.face(bottom[::-1], [inner("bottom", *p) for p in reversed(bottom)])
for i, a in enumerate(outline):
    j = (i + 1) % len(outline)
    b = outline[j]
    wall = [bottom[i], bottom[j], top[j], top[i]]
    along = 0 if abs(b[0] - a[0]) > abs(b[1] - a[1]) else 1
    link.face(wall, [steel(p[along], p[2]) for p in wall])


def rib_uv(face, x, y, z):
    if face == "side2":
        return rib(face, x, y, z)
    return steel(x if face in ("near", "far") else y, z)


link.prism([(0.02, plate_top), (3.10, plate_top),
            (2.44, half_thickness), (0.75, half_thickness)],
           -half_width + 0.45, half_width - 0.45, rib_uv, skip=("side0",))

# The centre knuckle keys between the two opposite knuckles of its neighbour.
# Their inner edges continue across the joint when the ground-side gap opens.
for direction, y0, y1 in [(1, -4.15, 4.15), (-1, -10.95, -4.3), (-1, 4.3, 10.95)]:
    root = direction * (half_pitch - 0.98)
    end = direction * (half_pitch + 0.67)
    lo, hi = sorted((root, end))
    # Sink the roots into the deck and keep the overlapping faces at
    # different heights so they cannot flicker at the pin seam.
    bottom_z = -half_thickness + 0.15
    low = [(lo, y0, bottom_z), (hi, y0, bottom_z),
           (hi, y1, bottom_z), (lo, y1, bottom_z)]
    high = [(x, y, 0.10 if x == root else -0.43) for x, y, _ in low]
    buried = "side3" if direction > 0 else "side1"
    link.hexa(low, high, hinge_uv, skip=(buried,))

# The shared game mesh has solid rims across Y=0. Keep the requested
# centre guide shallow so its intersection stays inside the wheel mesh.
horn_base = [(-2.8, -1.7), (0.65, -1.7), (0.65, 1.7), (-2.8, 1.7)]
horn_tip = [(-1.92, -0.62), (-0.56, -0.62), (-0.56, 0.62), (-1.92, 0.62)]


def horn_uv(face, x, y, z):
    if face == "bottom":
        return 0.856 + 0.0042 * x, 0.097 + 0.0042 * y
    return steel(x if face in ("side0", "side2") else y, z)


link.hexa([(x, y, -half_thickness - 2.0) for x, y in horn_tip],
          [(x, y, -half_thickness) for x, y in horn_base],
          horn_uv, skip=("top",))
link.save(str(HERE / "link.json"))
