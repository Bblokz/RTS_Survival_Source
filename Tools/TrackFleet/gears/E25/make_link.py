"""Model a wide late-war E-25 shoe with two straight grousers."""

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link, patch


def steel(along, height):
    # Plain, subtly worn steel in the sheet's vertical strip.
    return 0.286 + 0.0026 * height, 0.124 + 0.0022 * along


def rectangle(x0, x1, width, z):
    return [(x0, -width, z), (x1, -width, z), (x1, width, z), (x0, width, z)]


def plate(link, edge, width, rim, deck, inside):
    outline = [
        (-edge, -width + 2.8), (-edge + 1.05, -width),
        (edge - 1.05, -width), (edge, -width + 2.8),
        (edge, width - 2.8), (edge - 1.05, width),
        (-edge + 1.05, width), (-edge, width - 2.8),
    ]
    top = [(x, y, deck) for x, y in outline]
    bottom = [(x, y, rim) for x, y in outline]
    link.face(top, [(0.369 + 0.00155 * x, 0.124 + 0.0022 * y) for x, y, _ in top])
    link.face(bottom[::-1], [inside("bottom", *p) for p in bottom[::-1]])
    for i, a in enumerate(bottom):
        j = (i + 1) % len(bottom)
        b = bottom[j]
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dx, dy)
        wall = [a, b, top[j], top[i]]
        link.face(wall, [steel(((x - a[0]) * dx + (y - a[1]) * dy) / length - length / 2, z)
                         for x, y, z in wall])


def crossbar(link, centre, base_half, top_half, width, deck, crown):
    # Sample the worn middle of a steel grouser, away from the donor's bolt holes.
    tread = patch(0.819, 0.961, 0.095, 0.106,
                  centre - top_half, centre + top_half, -width + 0.9, width - 0.9)

    def uv(face, x, y, z):
        if face == "top":
            return tread(face, x, y, z)
        return steel(x if face in ("side0", "side2") else y, z)

    link.hexa(rectangle(centre - base_half, centre + base_half, width, deck - 0.12),
              rectangle(centre - top_half, centre + top_half, width - 0.9, crown),
              uv, skip=("bottom",))


def knuckle(link, flank, y0, y1, half_pitch, rim, deck):
    # The long knuckle nests between the two short ones on the next shoe.
    root = half_pitch - 1.92
    tip = half_pitch + 1.20
    section = [(root, rim + 0.18), (tip - 0.55, rim + 0.18),
               (tip, deck - 0.28), (root, deck - 0.04)]
    if flank < 0:
        section = [(-x, z) for x, z in reversed(section)]

    def uv(face, x, y, z):
        if face in ("near", "far"):
            return steel(x, z)
        return steel(y, z + 0.30 * (abs(x) - half_pitch))

    link.prism(section, y0, y1, uv, skip=("side3",))


def main():
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    half_pitch = pitch / 2
    width = spec["half_width"]
    crown = spec["track_thickness"] / 2
    rim, deck = -crown, 0.54
    inside = patch(0.562, 0.714, 0.043, 0.085, -half_pitch, half_pitch, -width, width)
    shoe = Link()

    plate(shoe, half_pitch - 0.30, width - 0.55, rim, deck, inside)
    crossbar(shoe, -2.56, 1.68, 0.94, width, deck, crown)
    crossbar(shoe, 2.44, 1.51, 0.82, width, deck, crown)
    for y0, y1 in ((-width + 2.0, -9.0), (9.0, width - 2.0)):
        knuckle(shoe, 1, y0, y1, half_pitch, rim, deck)
    knuckle(shoe, -1, -8.80, 8.80, half_pitch, rim, deck)

    # The wheel discs overlap at the shoe centre. Guide just inboard of the inner row.
    horn_base = [(x, y - 16.4, z) for x, y, z in rectangle(-3.55, 3.15, 1.50, rim)]
    horn_tip = [(x, y - 16.4, z) for x, y, z in rectangle(-1.88, 1.05, 0.65, rim - 3.6)]

    def horn_uv(face, x, y, z):
        if face == "bottom":
            return steel(x, y + 16.4)
        return steel(x if face in ("side0", "side2") else y + 16.4, z)

    shoe.hexa(horn_tip, horn_base, horn_uv, skip=("top",))
    shoe.save(HERE / "link.json")


if __name__ == "__main__":
    main()
