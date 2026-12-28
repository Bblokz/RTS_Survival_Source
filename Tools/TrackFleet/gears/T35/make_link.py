"""Generate the T-35A's interlocking cast track shoe."""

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

    def deck(x0, x1, y0, y1, z):
        return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]

    ground_web = patch(0.793, 0.966, 0.128, 0.187, -half_pitch, half_pitch, -width, width)
    wheel_web = patch(*spec["far_uv"]["inner"], -half_pitch, half_pitch, -width, width)

    def web_uv(face, x, y, z):
        if face == "top":
            return ground_web(face, x, y, z)
        if face == "bottom":
            return wheel_web(face, x, y, z)
        across = (0.898 + 0.0029 * x) if face in ("side0", "side2") else (0.888 + 0.0019 * y)
        return across, 0.203 + 0.0035 * z

    link.hexa(deck(-half_pitch + 0.34, half_pitch - 0.34, -width + 2.0, width - 2.0, -half_thickness),
              deck(-half_pitch + 0.34, half_pitch - 0.34, -width + 0.85, width - 0.85, 0.10), web_uv)

    # The twin outer bosses project from the back of the shoe and the wider
    # tongue from the front. Flattened pin ends keep the outer edge legible.
    tongue = [(half_pitch - 2.65, -2.28), (half_pitch + 1.48, -2.28),
              (half_pitch + 1.25, 0.24), (half_pitch - 2.65, 0.42)]

    def pin_uv(face, x, y, z):
        end_distance = abs(x) - half_pitch
        if face in ("near", "far"):
            if abs(y) == width:
                return 0.977 + 0.0068 * (end_distance + 0.58), 0.201 + 0.0080 * (z + 0.96)
            return 0.920 + 0.0065 * end_distance, 0.208 + 0.0040 * z
        along = z if face in ("side1", "side3") else end_distance
        return 0.884 + 0.0021 * y, 0.202 + 0.0038 * along

    link.prism(tongue, -15.0, 15.0, pin_uv, skip=("side3",))
    reverse_tongue = [(-x, z) for x, z in reversed(tongue)]
    for y0, y1 in ((-width, -15.10), (15.10, width)):
        link.prism(reverse_tongue, y0, y1, pin_uv)

    # Low, swept traction shoulders flank a recessed center. Each crest sits
    # over the wear strip, with plain steel on the sloped casting faces.
    sweep = 0.12

    def shoulder(x0, x1, y0, y1, z, sign):
        near, far = sorted((sign * y0, sign * y1))
        return [(x + sweep * abs(y), y, z) for x, y, z in deck(x0, x1, near, far, z)]

    def shoulder_uv(face, x, y, z):
        along = x - sweep * abs(y)
        u = 0.884 + 0.0023 * y
        if face == "top":
            return u, 0.201 + 0.0036 * (along + 2.65)
        if face in ("side0", "side2"):
            u = 0.908 + 0.0048 * along
        return u, 0.192 + 0.0032 * z

    for sign in (-1, 1):
        link.hexa(shoulder(-5.4, 0.2, 4.0, width - 1.05, 0.0, sign),
                  shoulder(-4.05, -1.25, 6.3, width - 3.3, half_thickness, sign),
                  shoulder_uv, skip=("bottom",))

    def horn_uv(face, x, y, z):
        if face == "bottom":
            return 0.895 + 0.006 * y, 0.202 + 0.003 * x
        across = x if face in ("side0", "side2") else y
        return 0.895 + 0.004 * across, 0.214 + 0.003 * z

    # Keep one centered guide horn, shortened for the solid legacy disks.
    link.hexa(deck(-0.15, 2.1, -0.7, 0.7, -half_thickness - 2.15),
              deck(-4.15, 4.6, -2.6, 2.6, -half_thickness), horn_uv, skip=("top",))
    return link


if __name__ == "__main__":
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    build_link(spec, pitch).save(HERE / "link.json")
