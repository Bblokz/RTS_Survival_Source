"""Tiger II combat track with alternating double-bar shoes and flat connectors."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
import gear_path
from link_shapes import Link, patch


def rectangle(x0, x1, half_width, z):
    return [(x0, -half_width, z), (x1, -half_width, z),
            (x1, half_width, z), (x0, half_width, z)]


def build_links(spec, pitch, tread_width, guides):
    h = pitch / 2
    w = spec["half_width"]
    t = spec["track_thickness"] / 2
    tread = tread_width / 2

    ground = patch(0.790, 0.966, 0.021, 0.055, -h, h, -tread, tread)
    inside = patch(0.510, 0.740, 0.019, 0.083, -h, h, -w, w)
    # Stay inside the dark recessed steel swatch. Crossing its polished rim
    # would stretch a bright streak the full length of this flat casting.
    connector_top = patch(0.832, 0.947, 0.062, 0.080,
                          -h + 0.75, h - 0.75, -tread, tread)
    connector_inside = patch(0.520, 0.739, 0.085, 0.112, -h, h, -tread, tread)

    def steel(face, x, y, z):
        across = x * 0.0026 if face in ("near", "far", "side0", "side2") else y * 0.0011
        return 0.630 + across, 0.068 + 0.0024 * z

    def plate_uv(face, x, y, z):
        if face == "top":
            return ground(face, x, y, z)
        if face == "bottom":
            return inside(face, x, y, z)
        return steel(face, x, y, z)

    shoe = Link()
    shoe.hexa(rectangle(-h + 0.30, h - 0.30, w, -t),
              rectangle(-h + 0.38, h - 0.38, tread, 0.18), plate_uv)

    # Two substantial grousers form the raised silhouette of the main shoe.
    for center, crest_width in ((-0.228 * pitch, 1.65), (0.228 * pitch, 2.0)):
        heel = 0.126 * pitch
        crest = patch(0.810, 0.960, 0.094, 0.106,
                      center - crest_width / 2, center + crest_width / 2,
                      -tread + 2.1, tread - 2.1)

        def bar_uv(face, x, y, z):
            return crest(face, x, y, z) if face == "top" else steel(face, x, y, z)

        shoe.hexa(rectangle(center - heel, center + heel, tread, 0.16),
                  rectangle(center - crest_width / 2, center + crest_width / 2,
                            tread - 2.1, t), bar_uv, skip=("bottom",))

    def guide_uv(face, x, y, z):
        if face == "bottom":
            return 0.633 + 0.0018 * y, 0.069 + 0.0025 * x
        across = y if face in ("side1", "side3") else x
        return 0.633 + 0.0018 * across, 0.069 + 0.0025 * z

    for y, depth in guides:
        base = [(-3.65, -1.85), (3.65, -1.85), (3.65, 1.85), (-3.65, 1.85)]
        tip = [(-1.55, -0.75), (1.25, -0.75), (1.25, 0.75), (-1.55, 0.75)]
        shoe.hexa([(x, y + dy, -t - depth) for x, dy in tip],
                  [(x, y + dy, -t) for x, dy in base], guide_uv, skip=("top",))

    connector = Link()
    # Keep the web flat. Its low noses overlap the next main shoe through
    # the end-wheel wrap without carrying the grousers across the joint.
    web = [(-h - 1.45, -0.50), (-h - 0.35, -t), (h + 0.35, -t),
           (h + 1.45, -0.50), (h - 0.75, 0.43), (-h + 0.75, 0.43)]
    neck = tread - 2.0

    def web_uv(face, x, y, z):
        if face == "side4":
            return connector_top(face, x, y, z)
        if face == "side1":
            return connector_inside(face, x, y, z)
        if face in ("near", "far"):
            return steel(face, x, y, z)
        return 0.630 + 0.0011 * y, 0.068 + 0.0019 * z + 0.0007 * x

    connector.prism(web, -neck, neck, web_uv)

    # Only the cast pin housings at the outer edges reach the bar height.
    # The inset begins above the wheel-side web so the two faces cannot flicker.
    cheek = [(-h - 0.78, -t + 0.14), (h + 0.78, -t + 0.14),
             (h + 1.45, -0.50), (h - 1.68, t), (-h + 1.68, t), (-h - 1.45, -0.50)]

    def cheek_uv(face, x, y, z):
        if face in ("near", "far"):
            return 0.544 + 0.0031 * x, 0.099 + 0.0030 * z
        return 0.826 + 0.0025 * (abs(y) - w), 0.101 + 0.0010 * x + 0.0017 * z

    connector.prism(cheek, -w, -neck + 0.28, cheek_uv)
    connector.prism(cheek, neck - 0.28, w, cheek_uv)
    return shoe, connector


def save_links(directory, tread_width, guides):
    spec = gear_path.load(directory.name)
    _, pitch = gear_path.rest(spec)
    shoe, connector = build_links(spec, pitch, tread_width, guides)
    shoe.save(directory / "link.json")
    connector.save(directory / spec["alternate_link"])


if __name__ == "__main__":
    save_links(HERE, tread_width=80, guides=((-13.7, 2.0), (15.8, 2.7)))
