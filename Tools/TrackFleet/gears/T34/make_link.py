"""Build a cast T-34 waffle shoe for the existing roller-drive chassis."""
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
    floor_z = -0.15
    # Keep baked bolt holes and bars off the new waffle floor and rib crowns.
    floor = patch(0.832, 0.864, 0.031, 0.043, -half_pitch, half_pitch, -width, width)
    wear = patch(0.823, 0.950, 0.095, 0.104, -half_pitch, half_pitch, -width, width)
    inside = patch(*spec["far_uv"]["inner"], -half_pitch, half_pitch, -width, width)

    def casting_uv(face, x, y, z):
        if face == "top":
            return floor(face, x, y, z)
        if face == "bottom":
            return inside(face, x, y, z)
        across = x * 0.004 if face in ("side0", "side2") else y * 0.002
        return 0.89 + across, 0.098 + 0.003 * z

    def rib_uv(face, x, y, z):
        if face == "top":
            return wear(face, x, y, z)
        across = x * 0.004 if face in ("side0", "side2") else y * 0.002
        return 0.89 + across, 0.101 + 0.004 * z

    def pin_uv(face, x, y, z):
        edge_x = abs(x) - half_pitch
        if face in ("near", "far"):
            return 0.912 + 0.006 * edge_x, 0.100 + 0.004 * z
        return 0.89 + 0.002 * y, 0.100 + 0.003 * (z + edge_x)

    def horn_uv(face, x, y, z):
        if face == "bottom":
            return 0.893 + 0.004 * y, 0.099 + 0.003 * x
        across = x if face in ("side0", "side2") else y
        return 0.893 + 0.004 * across, 0.101 + 0.002 * (z + half_thickness)

    shoe = Link()
    shoe.hexa(rectangle(-half_pitch + 0.45, half_pitch - 0.45, -width + 1.4, width - 1.4, -half_thickness),
              rectangle(-half_pitch + 0.32, half_pitch - 0.32, -width + 0.65, width - 0.65, floor_z),
              casting_uv)

    # The long centre knuckle alternates with the two outside knuckles at
    # each pin. Their low rounded crowns back the opening as the shoes bend.
    pin_bottom = -half_thickness + 0.20
    knuckle = [(half_pitch - 2.0, pin_bottom), (half_pitch + 0.82, pin_bottom),
               (half_pitch + 1.40, floor_z - 0.16), (half_pitch - 0.80, floor_z + 0.65)]
    shoe.prism(knuckle, -14.1, 14.1, pin_uv)
    reverse = [(-x, z) for x, z in reversed(knuckle)]
    for low_y, high_y in ((-width, -14.15), (14.15, width)):
        shoe.prism(reverse, low_y, high_y, pin_uv)

    # The crossbar divides the recessed waffle into two rows. The plain
    # casting has a centre rib where the guided casting has a broader pocket.
    bar_x = 0.0 if toothed else 0.45
    shoe.hexa(rectangle(bar_x - 2.2, bar_x + 2.2, -width + 0.60, width - 0.60, floor_z - 0.12),
              rectangle(bar_x - 1.25, bar_x + 1.25, -width + 1.75, width - 1.75, half_thickness),
              rib_uv, skip=("bottom",))
    ribs = (-width + 3.0, -8.0, 8.0, width - 3.0) if toothed else (-width + 3.0, -12.0, 0.0, 12.0, width - 3.0)
    for y in ribs:
        shoe.hexa(rectangle(-half_pitch + 1.35, half_pitch - 1.35, y - 1.80, y + 1.80, floor_z - 0.12),
                  rectangle(-half_pitch + 1.95, half_pitch - 1.95, y - 0.95, y + 0.95, half_thickness - 0.55),
                  rib_uv, skip=("bottom",))

    if toothed:
        # A low tip limits intrusion into the solid end wheels. The horn is
        # slightly inboard of the belt centre to clear the offset road rims.
        shoe.hexa(rectangle(-1.35, 1.05, -2.95, -1.05, -half_thickness - 3.2),
                  rectangle(-3.55, 3.40, -4.25, 0.20, -half_thickness),
                  horn_uv, skip=("top",))
    return shoe


if __name__ == "__main__":
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    build_link(spec, pitch, toothed=True).save(HERE / "link.json")
    build_link(spec, pitch, toothed=False).save(HERE / spec["alternate_link"])
