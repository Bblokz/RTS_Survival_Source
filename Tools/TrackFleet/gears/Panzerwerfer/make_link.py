"""Cast Kgs 67/280/90 shoe for the Opel Maultier running gear."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

import gear_path
from link_shapes import Link, patch


def flat(y0, y1, x0, x1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


def steel(along, z):
    # Blue-gray steel on the unbroken vertical strip of the existing atlas.
    return 0.282 + 0.0045 * z, 0.120 + 0.0053 * along


def hinge(link, outline, direction, spans, inside):
    last_wall = len(outline) - 1
    floor, crown = (0, last_wall - 1) if direction > 0 else (last_wall - 1, 0)
    if direction < 0:
        outline = [(-x, z) for x, z in reversed(outline)]

    def uv(face, x, y, z):
        if face == f"side{floor}":
            return inside(face, x, y, z)
        if face == f"side{crown}":
            return 0.283 + 0.0017 * x, 0.120 + 0.005 * y
        if face in ("near", "far"):
            return steel(x, z)
        return steel(y, z)

    for y0, y1 in spans:
        link.prism(outline, y0, y1, uv, skip=(f"side{last_wall}",))


def outer_eye(link, outline, width, pin_x, inside):
    """Blend the casting shoulder into the smaller pin boss at either edge."""
    for side in (-1, 1):
        shoulder = [(x, side * 10, z) for x, z in outline]
        boss = [(pin_x + 0.63 * (x - pin_x), side * width, -0.85 + 0.63 * (z + 0.85))
                for x, z in outline]
        near, far = (boss, shoulder) if side < 0 else (shoulder, boss)
        link.face(shoulder[::side], [steel(x, z) for x, _, z in shoulder[::side]])
        cap = boss[::-side]
        link.face(cap, [(0.767 + 0.009 * (x - pin_x), 0.110 + 0.010 * (z + 0.85))
                        for x, _, z in cap])
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            wall = [near[j], near[i], far[i], far[j]]
            if i == 0:
                uv = [inside("bottom", *p) for p in wall]
            elif i == len(outline) - 2:
                uv = [(0.283 + 0.0017 * x, 0.120 + 0.005 * y) for x, y, _ in wall]
            else:
                uv = [steel(y, z) for _, y, z in wall]
            link.face(wall, uv)


def raised_tread(link, cap, deck, ground):
    """Two low chevron arms cast into the transverse beam."""
    for side in (-1, 1):
        root = [(-1.48, 0), (0.55, 0), (0.18, 14), (-1.32, 14)]
        top = [(-1.16, 0), (0.17, 0), (-0.56, 13.85)]
        root = [(x - y * 0.093, y * side, deck) for x, y in root]
        top = [(x - y * 0.093, y * side, cap) for x, y in top]
        crown = top[::side]
        link.face(crown, [ground("top", x + abs(y) * 0.093, y, z) for x, y, z in crown])
        for face, across in (([root[1], root[2], top[2], top[1]], True),
                             ([root[2], root[3], top[2]], False),
                             ([root[3], root[0], top[0], top[2]], True)):
            face = face[::side]
            link.face(face, [steel(y if across else x, z) for x, y, z in face])


def main():
    spec = gear_path.load(HERE.name)
    _, pitch = gear_path.rest(spec)
    half_pitch, width = pitch / 2, spec["half_width"]
    cap, deck = spec["track_thickness"] / 2, 0.25
    rim = -cap
    ground = patch(0.792, 0.960, 0.101, 0.114, -1.5, 0.5, -width, width)
    inside = patch(0.503, 0.747, 0.05, 0.15, -half_pitch, half_pitch, -width, width)

    def beam_uv(face, x, y, z):
        if face == "top":
            return 0.283 + 0.0017 * x, 0.120 + 0.005 * y
        if face == "bottom":
            return inside(face, x, y, z)
        return steel(x if face in ("side0", "side2") else y, z)

    link = Link()
    link.hexa(flat(-14.65, 14.65, -2.80, 1.05, rim),
              flat(-14.25, 14.25, -2.80, 1.05, deck), beam_uv)

    # Round off the visible outer eyes. The three recessed fingers use a
    # simpler wedge and leave two openings in the joint for the sprocket.
    lip = half_pitch + 1.10
    eyes = [(1.04, rim), (lip - 0.66, rim), (lip, -1.18), (lip - 0.34, -0.35), (1.04, deck)]
    middle = [(1.04, rim), (lip, -1.06), (1.04, deck)]
    back = [(2.79, rim), (lip, -1.06), (2.79, deck)]
    outer_eye(link, eyes, width, half_pitch - 0.18, inside)
    hinge(link, middle, 1, ((-4.2, 4.2),), inside)
    hinge(link, back, -1, ((-9.85, -4.35), (4.35, 9.85)), inside)
    raised_tread(link, cap, deck, ground)

    # The road wheels are a single row. Two horns straddle the full wheel and roller envelope.
    def tooth_uv(face, x, y, z):
        if face == "bottom":
            return 0.282 + 0.005 * x, 0.120 + 0.004 * y
        return steel(x if face in ("side0", "side2") else y, z)

    for y in (-11.6, 11.6):
        link.hexa(flat(y - 0.60, y + 0.60, -1.20, 0.55, rim - 2.25),
                  flat(y - 1.10, y + 1.10, -2.30, 0.92, rim), tooth_uv, skip=("top",))
    link.save(HERE / "link.json")


if __name__ == "__main__":
    main()
