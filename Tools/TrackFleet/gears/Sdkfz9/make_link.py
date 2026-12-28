"""Sd.Kfz. 9 FAMO shoe with two rubber blocks and a window in the steel casting."""

from math import hypot
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link, patch


def main():
    spec = gear_path.load("Sdkfz9")
    _, pitch = gear_path.rest(spec)
    half_pitch = pitch / 2
    half_width = spec["half_width"]
    half_thickness = spec["track_thickness"] / 2
    plate_end = half_pitch - 0.30
    plate_top = -0.65
    plate_bottom = -half_thickness
    link = Link()

    # The plain steel beside the wheel islands avoids the sheet's baked tank cleats.
    def plate_face(x, y):
        return 0.304 + 0.00135 * x, 0.075 + 0.00165 * y

    wheel_face = patch(0.555, 0.705, 0.052, 0.082,
                       -plate_end, plate_end, -half_width, half_width)

    def steel_edge(along, z):
        return 0.308 + 0.0019 * z, 0.125 + 0.00152 * along

    outer = [(-plate_end, -half_width + 2.3), (-plate_end + 2.6, -half_width),
             (plate_end - 2.6, -half_width), (plate_end, -half_width + 2.3),
             (plate_end, half_width - 2.3), (plate_end - 2.6, half_width),
             (-plate_end + 2.6, half_width), (-plate_end, half_width - 2.3)]
    window = [(-5.4, -4.3), (4.4, -3.4), (4.4, 3.4), (-5.4, 4.3)]
    # Four convex panels meet at the window corners. Only their exposed walls are emitted.
    rim_panels = ((0, 1, 2, 3), (3, 4), (4, 5, 6, 7), (7, 0))
    for i, panel in enumerate(rim_panels):
        rim = [outer[j] for j in panel]
        xy = rim + [window[(i + 1) % 4], window[i]]
        top = [(x, y, plate_top) for x, y in xy]
        bottom = [(x, y, plate_bottom) for x, y in reversed(xy)]
        link.face(top, [plate_face(x, y) for x, y, _ in top])
        link.face(bottom, [wheel_face("bottom", *p) for p in bottom])

    for boundary in (outer, window[::-1]):
        for i, (x0, y0) in enumerate(boundary):
            x1, y1 = boundary[(i + 1) % len(boundary)]
            corners = [(x0, y0, plate_bottom), (x1, y1, plate_bottom),
                       (x1, y1, plate_top), (x0, y0, plate_top)]
            length = hypot(x1 - x0, y1 - y0)
            distances = (0, length, length, 0)
            link.face(corners, [steel_edge(distance, p[2])
                                for distance, p in zip(distances, corners)])

    def hinge_uv(face, x, y, z):
        if face in ("top", "bottom"):
            return 0.295 + 0.0016 * (abs(x) - half_pitch), 0.080 + 0.0017 * y
        return steel_edge(x if face in ("side0", "side2") else y, z)

    # A central knuckle at one end and two shoulders at the other interleave across the joint.
    reach = half_pitch + 1.15
    link.box((plate_end - 1.8, -5.3, -1.95), (reach, 5.3, 0.50),
             hinge_uv, skip=("side3",))
    for y0, y1 in ((-18.2, -5.5), (5.5, 18.2)):
        link.box((-reach, y0, -1.95), (-plate_end + 1.8, y1, 0.50),
                 hinge_uv, skip=("side1",))

    def pad_outline(y, half_span, x0, x1, z):
        near, far = y - half_span, y + half_span
        near_inset = 0.063 * (abs(near) - abs(y))
        far_inset = 0.063 * (abs(far) - abs(y))
        return [(x0 + near_inset, near, z), (x1 - near_inset, near, z),
                (x1 - far_inset, far, z), (x0 + far_inset, far, z)]

    for y in (-11.55, 11.55):
        # A low-contrast swatch on the wheel-side strip gives the rubber a worn face.
        rubber = patch(0.579, 0.703, 0.052, 0.077, -6.3, 6.15, y - 5.55, y + 5.55)

        def rubber_uv(face, x, across, z):
            if face == "top":
                return rubber(face, x, across, z)
            along = x if face in ("side0", "side2") else across - y
            return 0.631 + 0.007 * along, 0.057 + 0.006 * z

        # Narrow the pad toward the shoulder. Both profiles have the same flank angle.
        base = pad_outline(y, 6.35, -6.9, 6.6, plate_top)
        tread = pad_outline(y, 5.55, -6.0, 5.85, half_thickness)
        link.hexa(base, tread, rubber_uv, skip=("bottom",))

    # Both sides have a narrow continuous lane between the inner and outer rims.
    def guide_uv(face, x, y, z):
        if face == "bottom":
            return plate_face(x, y)
        return steel_edge(x if face in ("side0", "side2") else 8 * (y - 8.9), z)

    guide_base = [(-4.3, 8.51), (4.2, 8.51), (4.2, 9.35), (-4.3, 9.35)]
    guide_tip = [(-2.2, 8.67), (2.0, 8.67), (2.0, 9.20), (-2.2, 9.20)]
    link.hexa([(x, y, plate_bottom - 2.5) for x, y in guide_tip],
              [(x, y, plate_bottom) for x, y in guide_base], guide_uv, skip=("top",))
    link.save(str(HERE / "link.json"))


if __name__ == "__main__":
    main()
