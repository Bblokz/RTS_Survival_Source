"""Generate the SMK's wide, one-piece cast shoe."""

from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link, patch


def build_link(spec, pitch):
    half_pitch = pitch / 2
    width = spec["half_width"]
    half_thickness = spec["track_thickness"] / 2
    link = Link()

    ground_web = patch(0.787, 0.964, 0.126, 0.186, -half_pitch, half_pitch, -width, width)
    wheel_web = patch(*spec["far_uv"]["inner"], -half_pitch, half_pitch, -width, width)

    # Chamfer the shoulders so the outer pin bosses break up the side silhouette.
    end = half_pitch - 0.32
    shoulder = width - 0.85
    outline = [(-end, -shoulder), (end - 1.7, -shoulder),
               (end, -shoulder + 4.0), (end, shoulder - 4.0),
               (end - 1.7, shoulder), (-end, shoulder)]
    wheel_face = [(x, y, -half_thickness) for x, y in outline]
    tread_face = [(x, y, 0.20) for x, y in outline]
    link.face(tread_face, [ground_web("top", *p) for p in tread_face])
    link.face(wheel_face[::-1], [wheel_web("bottom", *p) for p in reversed(wheel_face)])
    for i, a in enumerate(outline):
        j = (i + 1) % len(outline)
        b = outline[j]
        # Narrow, plain strip on the exposed steel edge, with UV area on the chamfers.
        across = abs(b[1] - a[1]) > abs(b[0] - a[0])
        wall = [wheel_face[i], wheel_face[j], tread_face[j], tread_face[i]]
        uv = [(0.885 + 0.0017 * y if across else 0.913 + 0.0030 * x,
               0.204 + 0.0038 * z) for x, y, z in wall]
        link.face(wall, uv)

    # A central knuckle interlocks with two outer knuckles on the next shoe.
    # Their overlap is near the pin axis so the seam closes on the sprocket bend.
    pin = [(half_pitch - 2.1, -2.05), (half_pitch + 1.37, -2.05),
           (half_pitch + 1.05, 0.25), (half_pitch - 2.1, 0.50)]

    def pin_uv(face, x, y, z):
        end_distance = abs(x) - half_pitch
        if face in ("near", "far"):
            if abs(y) == width:
                # The atlas already has a pin end. Keep it on the exposed cap.
                return 0.977 + 0.0080 * (end_distance + 0.40), 0.201 + 0.0080 * (z + 0.80)
            return 0.926 + 0.0065 * end_distance, 0.204 + 0.0040 * z
        along = z if face in ("side1", "side3") else end_distance
        return 0.887 + 0.0020 * y, 0.205 + 0.0034 * along

    link.prism(pin, -12.0, 12.0, pin_uv, skip=("side3",))
    reverse_pin = [(-x, z) for x, z in reversed(pin)]
    for y0, y1 in ((-width, -12.1), (12.1, width)):
        link.prism(reverse_pin, y0, y1, pin_uv)

    def rectangle(x0, x1, y0, y1, z):
        return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]

    # One broad transverse grouser on each full casting. The worn crest uses
    # the polished bar in the atlas, with a different projection on its flanks.
    crest = patch(0.807, 0.953, 0.197, 0.208, -1.65, 1.50, -width + 3.8, width - 3.8)

    def grouser_uv(face, x, y, z):
        if face == "top":
            return crest(face, x, y, z)
        across = (0.921 + 0.0045 * x) if face in ("side0", "side2") else (0.884 + 0.0021 * y)
        return across, 0.192 + 0.0033 * z

    link.hexa(rectangle(-3.9, 3.4, -width + 1.25, width - 1.25, 0.12),
              rectangle(-1.65, 1.50, -width + 3.8, width - 3.8, half_thickness),
              grouser_uv, skip=("bottom",))

    def horn_uv(face, x, y, z):
        if face == "bottom":
            return 0.883 + 0.006 * y, 0.203 + 0.004 * x
        across = x if face in ("side0", "side2") else y
        return 0.883 + 0.004 * across, 0.214 + 0.003 * z

    # The exported road wheels have a solid center at the running face.
    link.hexa(rectangle(-1.1, 1.65, -0.85, 0.85, -half_thickness - 2.3),
              rectangle(-3.8, 3.9, -2.55, 2.55, -half_thickness), horn_uv, skip=("top",))
    return link


if __name__ == "__main__":
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    build_link(spec, pitch).save(HERE / "link.json")
