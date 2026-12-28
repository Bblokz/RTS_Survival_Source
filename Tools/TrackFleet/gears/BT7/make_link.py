"""Build a late short-pitch BT-7 shoe at the width of the shared chassis."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
import gear_path
from link_shapes import Link, patch


def rectangle(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def build_link(spec, pitch, toothed):
    half_pitch, width, half_thickness = pitch / 2, spec["half_width"], spec["track_thickness"] / 2
    tread_z = -0.05
    ground = patch(0.813, 0.853, 0.032, 0.043, -half_pitch, half_pitch, -width, width)
    inside = patch(*spec["far_uv"]["inner"], -half_pitch, half_pitch, -width, width)

    def tread_uv(face, x, y, z):
        if face == "top":
            return ground(face, x, y, z)
        if face == "bottom":
            return inside(face, x, y, z)
        across = x * 0.005 if face in ("side0", "side2") else y * 0.0032
        return 0.887 + across, 0.098 + 0.005 * z

    def hinge_uv(face, x, y, z):
        local_x = abs(x) - half_pitch
        if face in ("near", "far"):
            return 0.905 + 0.007 * local_x, 0.102 + 0.005 * z
        return 0.887 + 0.003 * y, 0.099 + 0.004 * (local_x + z)

    def guide_uv(face, x, y, z):
        if face in ("near", "far"):
            return 0.908 + 0.004 * x, 0.101 + 0.004 * (z + half_thickness)
        return 0.908 + 0.004 * y, 0.101 + 0.003 * (z + half_thickness + x)

    shoe = Link()
    shoe.hexa(rectangle(-half_pitch + 0.48, half_pitch - 0.48, -width + 2.35, width - 2.35, -half_thickness),
              rectangle(-half_pitch + 0.32, half_pitch - 0.32, -width + 1.6, width - 1.6, tread_z),
              tread_uv)

    # Three hinge eyes interleave with four on the neighbouring shoe. The
    # raised shoulders of the eyes form the short-pitch track's grousers.
    pin_bottom = -half_thickness + 0.18
    finger = [(half_pitch - 2.1, pin_bottom), (half_pitch + 1.37, pin_bottom + 0.27),
              (half_pitch + 0.93, half_thickness - 0.55), (half_pitch - 0.80, half_thickness)]
    for low_y, high_y in ((-16.45, -11.55), (-3.95, 3.95), (11.55, 16.45)):
        shoe.prism(finger, low_y, high_y, hinge_uv)
    reverse = [(-x, z) for x, z in reversed(finger)]
    for low_y, high_y in ((-width, -16.50), (-11.50, -4.00), (4.00, 11.50), (16.50, width)):
        shoe.prism(reverse, low_y, high_y, hinge_uv)

    if toothed:
        # The legacy tyres have no centre slot for a full-height horn.
        shoe.prism([(-2.9, -half_thickness), (-1.10, -half_thickness - 1.65),
                    (0.95, -half_thickness - 1.65), (2.65, -half_thickness)],
                   -1.5, 1.5, guide_uv, skip=("side3",))
    return shoe


if __name__ == "__main__":
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    build_link(spec, pitch, toothed=True).save(HERE / "link.json")
    build_link(spec, pitch, toothed=False).save(HERE / spec["alternate_link"])
