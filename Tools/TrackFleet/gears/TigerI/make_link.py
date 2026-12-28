"""Tiger I combat track (Kgs 63/725/130): flat plate, one cross bar over the full width, two guide teeth."""
import os
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
import gear_path
from link_shapes import Link, patch

HERE = os.path.dirname(os.path.abspath(__file__))
spec = gear_path.load("TigerI")
pitch = gear_path.rest(spec)[1]
h, w, t = pitch / 2, spec["half_width"], spec["track_thickness"] / 2
# The sheet of MI_PanzerIVTracks: u 0.75-1.0 shows a link from the ground side, u 0.5-0.75 from the wheel side.
ground = patch(0.753, 0.997, 0.05, 0.15, -h, h, -w, w)
inside = patch(0.503, 0.747, 0.05, 0.15, -h, h, -w, w)


def uv(face, x, y, z):
    return (inside if face == "bottom" else ground)(face, x, y, z)


link = Link()
# The plate ends a little short of the next one, so the joints can be seen.
link.box((-h + 0.25, -w + 1.5, -t), (h - 0.25, w - 1.5, 0.7), uv)
link.box((-0.15 * pitch, -w, -0.5), (0.17 * pitch, w, t), uv, skip=("bottom",))
steel = lambda face, x, y, z: (0.61 + 0.002 * x, 0.06 + 0.002 * z)
for y in (-13.0, 13.0):
    base, tip = [(-4.2, -1.6), (4.2, -1.6), (4.2, 1.6), (-4.2, 1.6)], [(-1.4, -0.7), (1.4, -0.7), (1.4, 0.7), (-1.4, 0.7)]
    link.hexa([(a, y + b, -t - 7.0) for a, b in tip], [(a, y + b, -t) for a, b in base], steel, skip=("top",))
link.save(HERE + "/link.json")
