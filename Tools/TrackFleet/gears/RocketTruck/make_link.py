"""Build a Somua MCL-style steel carrier with a low rubber tread."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link


def steel_uv(face, x, y, z):
    # Use the neutral worn strip next to the tyre, clear of the baked crossbars.
    if face == "top":
        return (366 + 1.15 * x) / 1024, (83 + 3.15 * y) / 1024
    if face == "bottom":
        return (328 + 1.15 * x) / 1024, (69 + 3.15 * y) / 1024
    along = x if face in ("side0", "side2") else y
    return (328 + 2.1 * z) / 1024, (69 + 3.15 * along) / 1024


def rubber_uv(face, x, y, z):
    # A quiet, neutral tyre-edge swatch leaves the tread relief to the geometry.
    if face == "top":
        return (494 + 1.5 * x) / 1024, (523 + 3.1 * y) / 1024
    along = x if face in ("side0", "side2") else y
    return (490 + 2.1 * z) / 1024, (523 + 3.1 * along) / 1024


def rectangle(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def carrier(link, end, width, rim, deck):
    def outline(w, z):
        return [(-end, -w + 1.25, z), (-end + 1.05, -w, z), (end - 1.05, -w, z),
                (end, -w + 1.25, z), (end, w - 1.25, z), (end - 1.05, w, z),
                (-end + 1.05, w, z), (-end, w - 1.25, z)]

    bottom = outline(width, rim)
    top = outline(width - 0.55, deck)
    link.face(top, [steel_uv("top", *p) for p in top])
    link.face(bottom[::-1], [steel_uv("bottom", *p) for p in bottom[::-1]])
    for i, start in enumerate(bottom):
        j = (i + 1) % len(bottom)
        face = [start, bottom[j], top[j], top[i]]
        direction = "side0" if abs(start[1] - bottom[j][1]) < 2 else "side1"
        link.face(face, [steel_uv(direction, *p) for p in face])


def hinges(link, end, reach, width, rim, deck):
    link.hexa(rectangle(end, reach - 0.20, -8.25, 8.25, rim + 0.18),
              rectangle(end, reach, -8.25, 8.25, deck + 0.55), steel_uv, skip=("side3",))
    for y0, y1 in ((-width + 1.8, -8.55), (8.55, width - 1.8)):
        link.hexa(rectangle(-reach + 0.20, -end, y0, y1, rim + 0.18),
                  rectangle(-reach, -end, y0, y1, deck + 0.55), steel_uv, skip=("side1",))


def tread(link, end, width, deck, crown):
    # A shallow groove divides the broad moulded tread. Raked ends expose the steel shoulders.
    tread_width = width - 2.35
    def groove_uv(face, x, y, z):
        return (256 + 2.0 * x) / 1024, (225 + 3.1 * y) / 1024

    link.box((-0.95, -tread_width, deck), (0.95, tread_width, crown - 1.1),
             groove_uv, skip=("bottom", "side1", "side3"))
    for direction in (-1, 1):
        base_x = sorted((direction * 0.95, direction * (end - 0.24)))
        top_x = sorted((direction * 0.48, direction * (end - 1.10)))
        link.hexa(rectangle(*base_x, -tread_width, tread_width, deck),
                  rectangle(*top_x, -tread_width + 0.90, tread_width - 0.90, crown),
                  rubber_uv, skip=("bottom",))


def main():
    spec = gear_path.load("RocketTruck")
    _, pitch = gear_path.rest(spec)
    width = spec["half_width"]
    crown = spec["track_thickness"] / 2
    rim, deck = -crown, 0.15
    end = pitch / 2 - 0.3
    link = Link()

    carrier(link, end, width, rim, deck)
    hinges(link, end, pitch / 2 + 1.45, width, rim, deck)
    tread(link, end, width, deck, crown)

    # A low guide on the inboard side clears both the narrow outboard bogies and the idler.
    link.hexa(rectangle(-1.25, 1.25, -7.50, -6.68, rim - 2.3),
              rectangle(-2.75, 2.75, -8.25, -5.85, rim), steel_uv, skip=("top",))
    link.save(HERE / "link.json")


if __name__ == "__main__":
    main()
