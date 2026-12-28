"""Build the Sd.Kfz. 7's rubber-padded, open-frame Zgw 50/360/180 shoe."""

import math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link


def rectangle(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def steel_uv(face, x, y, z):
    # Pixel coordinates on the 2048-square T-26 atlas.
    if face == "top":
        return (1404 + 1.65 * x) / 2048, (1013 + 1.75 * y) / 2048
    if face == "bottom":
        return (1103 + 1.6 * x) / 2048, (1325 + 1.8 * y) / 2048
    along = x if face in ("side0", "side2") else y
    return steel_wall_uv(along, z)


def steel_wall_uv(along, z):
    return (1072 + 3.1 * z) / 2048, (988 + 1.75 * along) / 2048


def casting(link, end, width, rim, deck):
    # Two crossmembers, a pad saddle and two outer webs enclose the open windows.
    x0, x1 = -4.7, 3.1
    window_in, window_out = 10.1, width - 3.3
    panels = [(-end, x0, -width, width), (x1, end, -width, width),
              (x0, x1, -width, -window_out), (x0, x1, -window_in, window_in),
              (x0, x1, window_out, width)]

    def top_at(y):
        return math.copysign(width - 0.65, y) if abs(y) == width else y

    for front, back, near, far in panels:
        top = rectangle(front, back, top_at(near), top_at(far), deck)
        bottom = rectangle(front, back, near, far, rim)[::-1]
        link.face(top, [steel_uv("top", *p) for p in top])
        link.face(bottom, [steel_uv("bottom", *p) for p in bottom])

    boundaries = [rectangle(-end, end, -width, width, rim),
                  rectangle(x0, x1, -window_out, -window_in, rim)[::-1],
                  rectangle(x0, x1, window_in, window_out, rim)[::-1]]
    for boundary in boundaries:
        for a, b in zip(boundary, boundary[1:] + boundary[:1]):
            face = [a, b, (b[0], top_at(b[1]), deck), (a[0], top_at(a[1]), deck)]
            length = math.dist(a, b)
            along = (-length / 2, length / 2, length / 2, -length / 2)
            link.face(face, [steel_wall_uv(s, p[2]) for s, p in zip(along, face)])


def hinge(link, root, joint, y0, y1, rim, deck):
    # The long barrel overlaps the adjoining fork at the joint. The nose is relieved underneath.
    direction = math.copysign(1, joint - root)
    section = [(root, rim), (joint - 0.35 * direction, rim + 0.50),
               (joint, deck + 0.45), (root, deck)]
    outline = section if direction > 0 else section[::-1]

    def uv(face, x, y, z):
        if face in ("near", "far"):
            return steel_wall_uv(x - root, z)
        return steel_wall_uv(y, z)

    link.prism(outline, y0, y1, uv, skip=("side3",))


def rubber_pad(link, deck, crown):
    def outline(x0, x1, width, corner, z):
        return [(x0, -width + corner, z), (x0 + corner, -width, z),
                (x1 - corner, -width, z), (x1, -width + corner, z),
                (x1, width - corner, z), (x1 - corner, width, z),
                (x0 + corner, width, z), (x0, width - corner, z)]

    base = outline(-5.3, 4.6, 10.25, 1.65, deck)
    top = outline(-4.65, 3.8, 9.55, 1.55, crown)
    # The unpainted strip below the track islands keeps baked metal highlights off the rubber.
    link.face(top, [((1076 + 2.8 * x) / 2048, (1999 + 2.6 * y) / 2048) for x, y, _ in top])
    for i, start in enumerate(base):
        j = (i + 1) % len(base)
        face = [start, base[j], top[j], top[i]]
        length = math.dist(start, base[j])
        offsets = (-length / 2, length / 2, length / 2, -length / 2)
        link.face(face, [((1069 + 3.3 * z) / 2048, (1999 + 2.6 * s) / 2048)
                         for s, (_, _, z) in zip(offsets, face)])


def main():
    spec = gear_path.load("Sdkfz7")
    _, pitch = gear_path.rest(spec)
    width = spec["half_width"]
    crown = spec["track_thickness"] / 2
    rim, deck = -crown, 0.05
    end = pitch / 2 - 0.30
    joint = pitch / 2 + 1.30
    link = Link()

    casting(link, end, width, rim, deck)
    for near, far in ((-width + 1.55, -8.7), (8.7, width - 1.55)):
        hinge(link, -end, -joint, near, far, rim, deck)
    hinge(link, end, joint, -8.35, 8.35, rim, deck)
    rubber_pad(link, deck, crown)

    # Keep the guide in the common lane between the left sprocket and right road-wheel rims.
    link.hexa(rectangle(-2.2, 1.0, -3.85, -2.90, rim - 2.45),
              rectangle(-4.15, 2.45, -4.25, -2.45, rim), steel_uv, skip=("top",))
    link.save(HERE / "link.json")


if __name__ == "__main__":
    main()
