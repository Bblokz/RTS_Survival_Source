"""Generate the T-26's cast steel shoe with two sprocket windows and one guide horn."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent))

import gear_path
from link_shapes import Link


spec = gear_path.load("T26")
pitch = gear_path.rest(spec)[1]
half_pitch = pitch / 2
half_width = spec["half_width"]
half_thickness = spec["track_thickness"] / 2
link = Link()

# The diagonal shoulders leave an edge seam. The longer hinge land inboard of
# each shoulder carries that seam across the bend at the sprocket and idler.
outline = [
    (-half_pitch + 0.38, -half_width),
    (half_pitch - 0.50, -half_width),
    (half_pitch + 0.50, -10.9),
    (half_pitch + 0.50, 10.9),
    (half_pitch - 0.50, half_width),
    (-half_pitch + 0.38, half_width),
    (-half_pitch + 0.54, 10.9),
    (-half_pitch + 0.54, -10.9),
]
windows = [
    [(-1.85, -9.3), (1.15, -9.3), (1.15, -5.0), (-1.85, -5.0)],
    [(-1.85, 5.0), (1.15, 5.0), (1.15, 9.3), (-1.85, 9.3)],
]
plan = outline + windows[0] + windows[1]
# Ramp up to a low transverse ridge along the hinge land. The two windows
# interrupt the cast profile while the centre web supports the horn.
tread_heights = (0.46, 1.25, half_thickness, half_thickness, 1.25, 0.46,
                 0.46, 0.46, 0.52, 0.68, 0.68, 0.52, 0.52, 0.68, 0.68, 0.52)
tread = [(x, y, z) for (x, y), z in zip(plan, tread_heights)]
wheel_face = [(x, y, -half_thickness) for x, y in plan]


def atlas(u, v):
    """Convert measured pixel boundaries on the original 2048-square atlas."""
    return u / 2048, v / 2048


def skin_uv(point, first_v, last_v):
    x, y, _ = point
    along = (x + half_pitch) / pitch
    across = (y + half_width) / (2 * half_width)
    return atlas(343 + 28 * along, first_v + (last_v - first_v) * across)


# Two shoulder pads, the central web, and the two ends of the plate. The
# shared corners around the windows keep the plate skin and walls aligned.
panels = (
    (0, 1, 2, 7), (7, 2, 9, 8),
    (6, 15, 14, 3), (5, 6, 3, 4),
    (11, 10, 13, 12),
    (7, 8, 11, 12, 15, 6), (2, 3, 14, 13, 10, 9),
)
for panel in panels:
    # Triangulate the tread explicitly so its sloped faces get their own normals.
    for i in range(1, len(panel) - 1):
        face = [tread[j] for j in (panel[0], panel[i], panel[i + 1])]
        link.face(face, [skin_uv(p, 1646, 1792) for p in face])
    face = [wheel_face[j] for j in (panel[0], *reversed(panel[1:]))]
    link.face(face, [skin_uv(p, 1835, 1965) for p in face])


def add_wall(start, end, window=False):
    a, b = plan[start], plan[end]
    across = abs(b[1] - a[1]) > abs(b[0] - a[0])
    corners = [wheel_face[start], wheel_face[end], tread[end], tread[start]]
    if window:
        uvs = [atlas(444 + 3.2 * (y if across else x), 1151 + 4.0 * z) for x, y, z in corners]
    elif across:
        uvs = [atlas(356 + 3.0 * z, 1719 + 4.3 * y) for _, y, z in corners]
    else:
        uvs = [atlas(343 + 28 * (x + half_pitch) / pitch, 1804 + 3.7 * z) for x, _, z in corners]
    link.face(corners, uvs)


for boundary in (range(8), (11, 10, 9, 8), (15, 14, 13, 12)):
    for start, end in zip(boundary, (*boundary[1:], boundary[0])):
        add_wall(start, end, window=start >= 8)


def horn_uv(face, x, y, z):
    if face == "bottom":
        return atlas(874 + 3.8 * x, 1044 + 4.0 * y)
    return atlas(874 + 3.8 * (x if face in ("side0", "side2") else y), 1044 + 4.0 * z)


# The twin road wheels have a shallow central channel. Taper the horn before
# it reaches the floor of that channel or the narrow gap in the return rollers.
horn_base = [(-2.40, -1.95), (2.40, -1.95), (2.40, 2.23), (-2.40, 2.23)]
horn_tip = [(-0.75, -0.75), (0.96, -0.75), (0.96, 1.03), (-0.75, 1.03)]
link.hexa([(x, y, -half_thickness - 1.80) for x, y in horn_tip],
          [(x, y, -half_thickness) for x, y in horn_base], horn_uv, skip=("top",))

link.save(str(HERE / "link.json"))
