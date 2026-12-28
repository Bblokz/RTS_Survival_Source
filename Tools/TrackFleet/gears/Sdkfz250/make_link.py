"""Build the narrow Zpw 51/240/160 half-track shoe and W 102 rubber pad."""

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link


def steel_uv(face, x, y, z):
    # Keep the baked holes off the steel where the casting already has real openings.
    if face == "top":
        return 0.860 + 0.0026 * y, 0.100 + 0.0004 * x
    if face == "bottom":
        return 0.673 + 0.0030 * y, 0.051 + 0.0012 * x
    if face in ("side0", "side2"):
        return 0.853 + 0.0032 * x, 0.103 + 0.0022 * z
    return 0.855 + 0.0033 * y, 0.103 + 0.0022 * z


def rectangle(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def pad_outline(half_length, half_width, corner, z):
    return [
        (-half_length, -half_width + corner, z),
        (-half_length + corner, -half_width, z),
        (half_length - corner, -half_width, z),
        (half_length, -half_width + corner, z),
        (half_length, half_width - corner, z),
        (half_length - corner, half_width, z),
        (-half_length + corner, half_width, z),
        (-half_length, half_width - corner, z),
    ]


def rubber_pad(link, tread):
    base = pad_outline(4.72, 6.85, 0.82, 0.12)
    crown = pad_outline(4.09, 6.34, 0.92, tread)
    # The unpainted tyre strip on the shared sheet supplies both rubber surfaces.
    link.face(crown, [(0.284 + 0.003 * x, 0.163 + 0.010 * y) for x, y, _ in crown])
    for i, a in enumerate(base):
        j = (i + 1) % len(base)
        b = base[j]
        corners = [a, b, crown[j], crown[i]]
        dx, dy = b[0] - a[0], b[1] - a[1]
        length = math.hypot(dx, dy)
        along = [((x - a[0]) * dx + (y - a[1]) * dy) / length for x, y, _ in corners]
        link.face(corners, [(0.322 + 0.004 * z, 0.163 + 0.010 * (s - length / 2))
                            for (_, _, z), s in zip(corners, along)])


def knuckle(link, root, tip, y0, y1, rim):
    direction = 1 if tip > root else -1
    # The two outer knuckles share a pin line with the broad knuckle on the next shoe.
    section = [(root, rim), (tip - direction * 0.15, rim + 0.50),
               (tip - direction * 0.50, -0.15), (root, 0.34)]
    outline = section if direction > 0 else section[::-1]
    bottom, top = ("side0", "side2") if direction > 0 else ("side2", "side0")
    uv_faces = {bottom: "bottom", top: "top", "near": "side0", "far": "side2"}

    def knuckle_uv(face, x, y, z):
        if direction < 0 and ((face == "far" and y > 0) or (face == "near" and y < 0)):
            # Use the atlas's pin end on the exposed outer face of each end knuckle.
            return 0.762 + 0.0045 * (x - tip), 0.106 - 0.008 * (z + 0.7)
        return steel_uv(uv_faces.get(face, face), x, y, z)

    link.prism(outline, y0, y1, knuckle_uv, skip=("side3",))


def main():
    spec = gear_path.load("Sdkfz250")
    _, pitch = gear_path.rest(spec)
    half_pitch = pitch / 2
    width = spec["half_width"]
    tread = spec["track_thickness"] / 2
    rim = -tread
    shoulder = half_pitch - 1.65
    window = 4.65
    link = Link()

    # Taper the crossmembers and webs toward the ground face. The steel saddle
    # holds the rubber pad and leaves an open window on either side.
    for x0, x1 in ((-shoulder, -window), (window, shoulder)):
        link.hexa(rectangle(x0, x1, -width, width, rim),
                  rectangle(x0, x1, -width + 0.58, width - 0.58, 0.34), steel_uv)
    for y0, y1 in ((-width + 0.52, -width + 2.85), (width - 2.85, width - 0.52)):
        link.hexa(rectangle(-window, window, y0, y1, rim),
                  rectangle(-window, window, y0 + 0.28, y1 - 0.28, -0.30),
                  steel_uv, skip=("side1", "side3"))
    link.box((-window, -6.92, rim), (window, 6.92, 0.12), steel_uv, skip=("side1", "side3"))

    tip = half_pitch + 1.10
    knuckle(link, -shoulder, -tip, -width + 0.50, -7.76, rim)
    knuckle(link, -shoulder, -tip, 7.76, width - 0.50, rim)
    knuckle(link, shoulder, tip, -7.42, 7.42, rim)
    rubber_pad(link, tread)

    # The source mesh has solid wheel drums; retain a shallow centre guide for the silhouette.
    link.hexa(rectangle(-1.25, 1.25, -0.63, 0.63, rim - 1.85),
              rectangle(-2.70, 2.70, -1.35, 1.35, rim), steel_uv, skip=("top",))
    link.save(HERE / "link.json")


if __name__ == "__main__":
    main()
