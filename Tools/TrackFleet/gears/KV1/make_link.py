"""KV-1 700 mm split-link track. Even link indices use the full, toothed casting."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
import gear_path
from link_shapes import Link, patch


def build_link(spec, pitch, toothed):
    h, w, t = pitch / 2, spec["half_width"], spec["track_thickness"] / 2
    ground = patch(*spec["far_uv"]["outer"], -h, h, -w, w)
    inside = patch(*spec["far_uv"]["inner"], -h, h, -w, w)

    def steel(face, x, y, z):
        # Sample the worn strip in the atlas. Project across the actual facet,
        # so the pin ends and the sides of the raised casting have UV area.
        if face in ("near", "far", "side0", "side2"):
            return 0.875 + 0.003 * x, 0.101 + 0.003 * z
        if face in ("side1", "side3"):
            return 0.875 + 0.0014 * y, 0.101 + 0.003 * z
        return 0.875 + 0.0014 * y, 0.101 + 0.0018 * x

    def plate_uv(face, x, y, z):
        if face == "top":
            return ground(face, x, y, z)
        if face == "bottom":
            return inside(face, x, y, z)
        return steel(face, x, y, z)

    def horn_uv(face, x, y, z):
        if face == "bottom":
            return 0.610 + 0.002 * y, 0.073 + 0.003 * x
        across = y if face in ("side1", "side3") else x
        return 0.610 + 0.002 * across, 0.073 + 0.003 * z

    def rectangle(x0, x1, y0, y1, z):
        return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]

    link = Link()
    if toothed:
        plate_sections = ((-w + 1.55, w - 1.55, -w + 0.75, w - 0.75),)
    else:
        # A shallow V joint reads as separate castings while the two halves
        # meet at the wheel face and preserve coverage through the bend.
        plate_sections = ((-w + 1.55, 0.0, -w + 0.75, -0.22),
                          (0.0, w - 1.55, 0.22, w - 0.75))
    for y0, y1, top_y0, top_y1 in plate_sections:
        link.hexa(rectangle(-h + 0.45, h - 0.45, y0, y1, -t),
                  rectangle(-h + 0.30, h - 0.30, top_y0, top_y1, 0.0), plate_uv)

    # A wide tongue and two outer knuckles cover successive joints. Their
    # rounded noses continue past the pitch line on the ground side of the pin.
    knuckle = [(h - 2.4, -1.7), (h + 0.75, -1.7), (h + 1.38, 0.10),
               (h - 0.55, 0.88), (h - 2.4, -0.10)]

    def hinge_uv(face, x, y, z):
        if face in ("near", "far"):
            return 0.912 + 0.003 * (abs(x) - h), 0.103 + 0.003 * z
        return 0.875 + 0.0014 * y, 0.104 + 0.002 * (abs(x) - h + z)

    link.prism(knuckle, -12.2, 12.2, hinge_uv, skip=("side4",))
    reverse = [(-x, z) for x, z in reversed(knuckle)]
    for y0, y1 in ((-w, -12.25), (12.25, w)):
        link.prism(reverse, y0, y1, hinge_uv)

    # The low, broad transverse grouser follows the polished strip in the
    # existing material. The split casting leaves a break along the centreline.
    edge = w - 0.85
    shoulders = ((-edge, edge, -edge + 2.6, edge - 2.6),) if toothed else (
        (-edge, -0.25, -edge + 2.6, -1.05),
        (0.25, edge, 1.05, edge - 2.6),
    )
    for y0, y1, top_y0, top_y1 in shoulders:
        link.hexa(rectangle(-3.2, 3.2, y0, y1, -0.10),
                  rectangle(-1.65, 1.65, top_y0, top_y1, t),
                  plate_uv, skip=("bottom",))

    if toothed:
        # The legacy wheel mesh has solid running faces at the centreline.
        # Preserve the single central horn silhouette with a shortened tip.
        link.hexa(rectangle(-1.2, 1.05, -0.78, 0.78, -t - 2.5),
                  rectangle(-4.05, 3.6, -2.15, 2.15, -t),
                  horn_uv, skip=("top",))
    else:
        def bump_uv(face, x, y, z):
            if face in ("near", "far"):
                return 0.610 + 0.002 * x, 0.073 + 0.003 * z
            return 0.610 + 0.002 * y, 0.073 + 0.003 * x

        link.prism([(-0.2, -t - 0.65), (2.8, -t), (-3.1, -t)],
                   -1.65, 1.65, bump_uv, skip=("side1",))
    return link


if __name__ == "__main__":
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    build_link(spec, pitch, toothed=True).save(HERE / "link.json")
    build_link(spec, pitch, toothed=False).save(HERE / spec["alternate_link"])
