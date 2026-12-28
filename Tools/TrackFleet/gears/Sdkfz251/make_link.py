"""Build the Sd.Kfz. 251's cast Zgw 50/280/140 link with its rubber road pad."""

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link


def steel_uv(face, x, y, z):
    # Use the steel on the atlas crossbar instead of baking its painted holes into the casting.
    if face == "top":
        return 0.884 + 0.0025 * y, 0.0978 + 0.00043 * x
    if face == "bottom":
        return 0.683 + 0.0015 * y, 0.042 + 0.0014 * x
    if face in ("side0", "side2"):
        return 0.858 + 0.0040 * x, 0.101 + 0.0023 * z
    return 0.884 + 0.0028 * y, 0.101 + 0.0023 * z


def rectangle(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def pad_outline(half_length, half_width, corner, height):
    return [(-half_length, -half_width + corner, height),
            (-half_length + corner, -half_width, height),
            (half_length - corner, -half_width, height),
            (half_length, -half_width + corner, height),
            (half_length, half_width - corner, height),
            (half_length - corner, half_width, height),
            (-half_length + corner, half_width, height),
            (-half_length, half_width - corner, height)]


def rubber_pad(link, tread):
    # The dark edge of the tyre tread strip supplies unpainted rubber for the crown and walls.
    base = pad_outline(4.05, 9.72, 0.95, 0.10)
    crown = pad_outline(3.48, 9.10, 1.05, tread)
    link.face(crown, [(0.323 + 0.0015 * x, 0.181 + 0.0058 * y) for x, y, _ in crown])
    for i in range(len(base)):
        next_corner = (i + 1) % len(base)
        a, b = base[i], base[next_corner]
        face = [a, b, crown[next_corner], crown[i]]
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dx, dy)
        along = [((x - a[0]) * dx + (y - a[1]) * dy) / length for x, y, _ in face]
        link.face(face, [(0.317 + 0.0040 * z, 0.181 + 0.0058 * (s - length / 2))
                         for (_, _, z), s in zip(face, along)])


def hinge_ear(link, root, tip, y0, y1, rim):
    # The broad middle knuckle fits between the two outer knuckles on the next link.
    # The tips extend past the joint centre and taper on the rolling side for articulation.
    direction = 1 if tip > root else -1
    section = [(root, rim), (tip - direction * 0.20, rim + 0.40),
               (tip - direction * 0.43, -0.60), (root, 0.10)]
    outline = section if direction > 0 else section[::-1]
    bottom, top = ("side0", "side2") if direction > 0 else ("side2", "side0")
    uv_faces = {bottom: "bottom", top: "top", "near": "side0", "far": "side2"}

    def knuckle_uv(face, x, y, z):
        return steel_uv(uv_faces.get(face, face), x, y, z)

    link.prism(outline, y0, y1, knuckle_uv, skip=("side3",))


def guide_tooth(link, rim):
    # Between the inboard and outboard rows of interleaved road wheels.
    link.hexa(rectangle(-1.05, 1.05, 2.05, 3.15, rim - 1.9),
              rectangle(-2.55, 2.55, 1.45, 3.75, rim), steel_uv, skip=("top",))


def main():
    spec = gear_path.load("Sdkfz251")
    _, pitch = gear_path.rest(spec)
    width = spec["half_width"]
    crown = spec["track_thickness"] / 2
    rim = -crown
    shoulder = pitch / 2 - 1.35
    window = 3.40
    link = Link()

    # Crossmembers, outboard webs and pad saddle leave two genuine holes through the casting.
    for x0, x1 in ((-shoulder, -window), (window, shoulder)):
        link.hexa(rectangle(x0, x1, -width, width, rim),
                  rectangle(x0, x1, -width + 0.60, width - 0.60, 0.10), steel_uv)
    for y0, y1 in ((-width + 0.55, -width + 4.0), (width - 4.0, width - 0.55)):
        link.hexa(rectangle(-window, window, y0, y1, rim),
                  rectangle(-window, window, y0 + 0.40, y1 - 0.40, -0.25),
                  steel_uv, skip=("side1", "side3"))
    link.box((-window, -9.77, rim), (window, 9.77, 0.10), steel_uv, skip=("side1", "side3"))

    tip = pitch / 2 + 1.15
    for y0, y1 in ((-width + 0.65, -11.9), (11.9, width - 0.65)):
        hinge_ear(link, -shoulder, -tip, y0, y1, rim)
    hinge_ear(link, shoulder, tip, -11.45, 11.45, rim)
    rubber_pad(link, crown)
    guide_tooth(link, rim)
    link.save(HERE / "link.json")


if __name__ == "__main__":
    main()
