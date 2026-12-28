"""Lorraine 37L cast shoe with staggered cleats and an offset guide lug."""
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
plate_top = -0.12

inner = patch(0.577, 0.710, 0.052, 0.076, -half_pitch, half_pitch,
              -half_width, half_width)
link = Link()


def steel(span, height):
    return 0.869 + 0.0043 * span, 0.098 + 0.0023 * height


def hinge_uv(face, x, y, z):
    if face == "top":
        return 0.865 + 0.0038 * y, 0.098 + 0.0014 * x
    if face == "bottom":
        return inner(face, x, y, z)
    return steel(x if face in ("side0", "side2") else y, z)


def ground_uv(x, y, z):
    along = (x + half_pitch) / pitch
    across = (y + half_width) / (2 * half_width)
    return 0.954 + 0.023 * along, 0.019 + 0.057 * across


# The cast shoulders are clipped at the leading corners. Two pin ears
# and a wide opposing tongue carry the shoe through the bend.
rear, front = -half_pitch + 0.32, half_pitch - 0.32
outline = [(rear, -half_width), (front - 0.85, -half_width),
           (front, -half_width + 1.25), (front, half_width - 1.25),
           (front - 0.85, half_width), (rear, half_width)]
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

for direction, y0, y1 in [(-1, -5.40, 5.40), (1, -10.90, -5.55), (1, 5.55, 10.90)]:
    root = direction * (half_pitch - 1.30)
    end = direction * (half_pitch + 0.70)
    lo, hi = sorted((root, end))
    bottom_z = -half_thickness + 0.16
    low = [(lo, y0, bottom_z), (hi, y0, bottom_z),
           (hi, y1, bottom_z), (lo, y1, bottom_z)]
    high = [(x, y, plate_top - 0.12 if x == root else -0.63) for x, y, _ in low]
    buried = "side3" if direction > 0 else "side1"
    link.hexa(low, high, hinge_uv, skip=(buried,))


def add_cleat(x, y0, y1, outer_at_start):
    """A low cast rib that slopes down into the centre of the shoe."""
    base = [(x - 1.18, y0, plate_top), (x + 1.28, y0, plate_top),
            (x + 0.94, y1, plate_top), (x - 1.52, y1, plate_top)]
    top = list(base)
    a, b = (0, 1) if outer_at_start else (2, 3)
    inset_y = 0.36 if outer_at_start else -0.36
    top[a] = (base[a][0] * 0.74 + base[b][0] * 0.26, base[a][1] + inset_y, half_thickness)
    top[b] = (base[b][0] * 0.74 + base[a][0] * 0.26, base[b][1] + inset_y, half_thickness)

    cleat_uv = patch(0.806, 0.945, 0.091, 0.106, x - 1.52, x + 1.28, y0, y1)
    link.face(top, [cleat_uv("top", *p) for p in top])
    for i in range(4):
        j = (i + 1) % 4
        # At the inboard edge the rib and deck share the same two corners.
        wall = list(dict.fromkeys((base[i], base[j], top[j], top[i])))
        if len(wall) >= 3:
            axis = 0 if i in (0, 2) else 1
            link.face(wall, [steel(p[axis], p[2]) for p in wall])


add_cleat(-0.62, -half_width + 0.65, -0.80, outer_at_start=True)
add_cleat(0.32, 0.80, half_width - 0.65, outer_at_start=False)

# The exported Lorraine rims carry the inner part of the shoe. The narrow
# shoulder outside the rims gives the guide room past both end wheels.
guide_base = [(-2.72, 8.82), (1.36, 8.82), (1.36, 11.18), (-2.72, 11.18)]
guide_tip = [(-1.46, 9.35), (-0.28, 9.35), (-0.28, 10.48), (-1.46, 10.48)]
link.hexa([(x, y, -half_thickness - 2.85) for x, y in guide_tip],
          [(x, y, -half_thickness) for x, y in guide_base],
          hinge_uv, skip=("top",))
link.save(str(HERE / "link.json"))
