"""Kgs 64/660/150 cast shoe, shared by the Panther G and D."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link


def write_link(gear, chevrons):
    spec = gear_path.load(gear)
    _, pitch = gear_path.rest(spec)
    h, w, t = pitch / 2, spec["half_width"], spec["track_thickness"] / 2
    edge = h - 0.30
    deck = -0.45
    link = Link()

    # Pixel rectangles on the 1024-square Panzer IV atlas. Sample the casting
    # and wear surfaces separately so the atlas's single bar and stamped
    # windows do not appear in the near model.
    plate_rect = (835, 34, 862, 55)
    wheel_rect = (581, 59, 715, 78)
    bar_rect = (853, 92, 973, 108)
    cleat_rect = (851, 87, 971, 95)

    def skin(rect, along, across):
        x0, y0, x1, y1 = rect
        return (x0 + (x1 - x0) * across) / 1024, (y0 + (y1 - y0) * along) / 1024

    def steel(run, z):
        # Sidewall grain runs along the face and the height of the casting.
        return (908 + 1.65 * run) / 1024, (101 + 1.6 * z) / 1024

    # The leading corners are clipped back to leave a notch at each pin.
    outline = [
        (-edge, -w + 3.7), (-edge + 1.6, -w), (edge, -w),
        (edge, w), (-edge + 1.6, w), (-edge, w - 3.7),
    ]
    top = [(x, y, deck) for x, y in outline]
    bottom = [(x, y, -t) for x, y in outline]
    for face, rect in ((top, plate_rect), (bottom[::-1], wheel_rect)):
        link.face(face, [skin(rect, (x + h) / pitch, (y + w) / (2 * w)) for x, y, _ in face])
    for i, low in enumerate(bottom):
        j = (i + 1) % len(bottom)
        wall = [low, bottom[j], top[j], top[i]]
        across = abs(low[1] - bottom[j][1]) > abs(low[0] - bottom[j][0])
        link.face(wall, [steel(y if across else x, z) for x, y, z in wall])

    # The rounded-off hinge land projects behind the seam. The visible shoe
    # still ends short of the joint, but the overlap backs it on the bend.
    hinge = [(edge - 1.0, -t + 0.28), (h + 1.37, deck - 0.20), (edge - 0.48, deck - 0.06)]

    def hinge_uv(face, x, y, z):
        return steel(x if face in ("near", "far") else y, z + 0.25 * (x - edge))

    link.prism(hinge, -w + 3.8, w - 3.8, hinge_uv, skip=("side2",))

    rise = t - 1.45 if chevrons else t
    for center in (-0.235 * pitch, 0.235 * pitch):
        low_dx, high_dx = 0.174 * pitch, 0.106 * pitch
        low_y, high_y = w - 1.4, w - 2.8
        low = [(center + dx, y, deck) for dx, y in
               ((-low_dx, -low_y), (low_dx, -low_y), (low_dx, low_y), (-low_dx, low_y))]
        high = [(center + dx, y, rise) for dx, y in
                ((-high_dx, -high_y), (high_dx, -high_y), (high_dx, high_y), (-high_dx, high_y))]

        def bar_uv(face, x, y, z):
            if face == "top":
                return skin(bar_rect, (x - center + high_dx) / (2 * high_dx), (y + w) / (2 * w))
            return steel(x if face in ("side0", "side2") else y, z)

        link.hexa(low, high, bar_uv, skip=("bottom",))

        if chevrons:
            # Three raised V cleats on each bar. Both arms taper into the bar,
            # keeping a readable ridge without separate blocks or buried faces.
            for y in (-0.63 * w, 0, 0.63 * w):
                tail_a = (center - 1.20, y - 0.17 * w, rise)
                tail_b = (center - 1.20, y + 0.17 * w, rise)
                root = (center - 0.55, y, rise)
                nose = (center + 1.43, y, rise)
                ridge = (center + 0.80, y, t)
                faces = ((tail_a, ridge, root), (tail_a, nose, ridge),
                         (tail_b, root, ridge), (tail_b, ridge, nose))
                for face in faces:
                    link.face(face, [skin(cleat_rect, (z - rise) / (t - rise), (v + w) / (2 * w))
                                     for _, v, z in face])

    # The inner castings carry a pair of tapered guides. Both chassis exports
    # simplify the real interleaved wheels, limiting the available depth.
    inset, depth = (0.264 * w, 2.15) if chevrons else (0.38 * w, 2.5)
    for y in (-inset, inset):
        base = [(-3.1, y - 1.65, -t), (2.9, y - 1.65, -t),
                (2.9, y + 1.65, -t), (-3.1, y + 1.65, -t)]
        tip = [(-1.25, y - 0.65, -t - depth), (0.9, y - 0.65, -t - depth),
               (0.9, y + 0.65, -t - depth), (-1.25, y + 0.65, -t - depth)]

        def horn_uv(face, x, v, z):
            run = x if face in ("side0", "side2", "bottom") else v - y
            return steel(run, v - y if face == "bottom" else z)

        link.hexa(tip, base, horn_uv, skip=("top",))

    link.save(str(HERE.parent / gear / "link.json"))


if __name__ == "__main__":
    write_link("PantherG", chevrons=True)
