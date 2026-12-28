"""Model the HK 101's Zpw 51/170/120 link and replaceable W02 rubber pad."""

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link


def rectangle(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def steel_uv(face, x, y, z):
    if face == "top":
        return 0.286 + 0.0015 * x, 0.125 + 0.008 * y
    if face == "bottom":
        return 0.368 + 0.0013 * x, 0.125 + 0.008 * y
    along = x if face in ("side0", "side2") else y
    return 0.290 + 0.0043 * z, 0.125 + 0.008 * along


def bearing(link, direction, y0, y1, half_pitch, rim, deck):
    root, pin = half_pitch - 1.35, half_pitch + 1.18
    section = [(root, rim), (pin - 0.45, rim + 0.24),
               (pin, deck - 0.23), (root, deck + 0.46)]
    if direction < 0:
        section = [(-x, z) for x, z in reversed(section)]

    def uv(face, x, y, z):
        if face in ("near", "far"):
            return 0.293 + 0.005 * z, 0.113 + 0.014 * x
        return 0.291 + 0.004 * (z + 0.4 * (abs(x) - half_pitch)), 0.127 + 0.007 * y

    link.prism(section, y0, y1, uv, skip=("side3",))


def pad_outline(half_length, half_width, corner_x, corner_y, offset, z):
    return [(offset + x, y, z) for x, y in [
        (-half_length, -half_width + corner_y), (-half_length + corner_x, -half_width),
        (half_length - corner_x, -half_width), (half_length, -half_width + corner_y),
        (half_length, half_width - corner_y), (half_length - corner_x, half_width),
        (-half_length + corner_x, half_width), (-half_length, half_width - corner_y),
    ]]


def rubber_pad(link, deck, crown):
    # One low beveled block. The tire's dark shoulder gives it a rubber color and grain.
    base = pad_outline(3.42, 6.42, 0.68, 1.08, -0.15, deck)
    top = pad_outline(2.84, 5.94, 0.76, 1.15, -0.15, crown)
    link.face(top, [(0.321 + 0.0032 * x, 0.124 + 0.013 * y) for x, y, _ in top])
    for i, a in enumerate(base):
        j = (i + 1) % len(base)
        b = base[j]
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dx, dy)
        wall = [a, b, top[j], top[i]]
        link.face(wall, [(0.319 + 0.0032 * z, 0.124 + 0.014 * (
            ((x - a[0]) * dx + (y - a[1]) * dy) / length - length / 2))
                         for x, y, z in wall])


def main():
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    half_pitch = pitch / 2
    width = spec["half_width"]
    crown = spec["track_thickness"] / 2
    rim, deck = -crown, -0.35
    shoulder = half_pitch - 1.35
    link = Link()

    # Two crossmembers and the recessed webs leave open windows beside the pad saddle.
    for x0, x1, bridge_width in ((-shoulder, -2.35, width - 0.55), (2.35, shoulder, width)):
        link.hexa(rectangle(x0, x1, -bridge_width, bridge_width, rim),
                  rectangle(x0, x1, -bridge_width + 0.65, bridge_width - 0.65, deck + 0.35),
                  steel_uv)
    for y0, y1 in ((-width + 0.75, -width + 3.38), (width - 3.38, width - 0.75)):
        link.hexa(rectangle(-2.39, 2.39, y0, y1, rim),
                  rectangle(-2.39, 2.39, y0 + 0.22, y1 - 0.22, deck - 0.35),
                  steel_uv, skip=("side1", "side3"))
    link.box((-2.39, -6.50, rim), (2.39, 6.50, deck + 0.04),
             steel_uv, skip=("side1", "side3"))

    for y0, y1 in ((-width + 0.52, -6.86), (6.86, width - 0.52)):
        bearing(link, 1, y0, y1, half_pitch, rim, deck)
    bearing(link, -1, -6.68, 6.68, half_pitch, rim, deck)
    rubber_pad(link, deck, crown)

    # The double road rims leave a narrow groove at Y=0.
    link.hexa(rectangle(-1.22, 1.40, -0.62, 0.67, rim - 2.25),
              rectangle(-2.10, 2.25, -0.91, 0.95, rim), steel_uv, skip=("top",))
    link.save(HERE / "link.json")


if __name__ == "__main__":
    main()
