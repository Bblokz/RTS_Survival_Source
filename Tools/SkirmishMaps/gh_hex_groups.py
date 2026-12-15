"""SK_Greenhouse round 2d: cover walls laid out on the sides of hexagons (plain Python, no Unreal, no Blender).

The pieces come from gen_gh_r2.py: SM_GH_Cover_Hex_A / _B are one 4 m side, SM_GH_Cover_HexCorner_A / _B turn 60
degrees (two 2 m legs at 120). Pieces of one group are walked end to end, 15 cm apart, the way
gh_terrain_gen.chain joins a straight run; a corner walked backwards turns the other way.

    zig   corners turning left, right, left ...: the zigzag edge of a honeycomb
    arc   two or three corners turning the same way: a third or a half of one hexagon, 7 m open at the most closed
    wye   three straight sides meeting in one point at 120 degrees: a honeycomb's node

Nothing here closes a cell: an arc stops at three corners (half a hexagon), so no group can fence ground in.
kit: gh_r2_kit.json["meshes"]. All results are [(name without SM_GH_, x, y, yaw)] in cm and degrees.
"""
import math

GAP = 15.0
WYE_START = 18.0          # a wye's sides start this far from the node: their end faces touch, nothing fits between


def _ends(kit, name, rev):
    path = kit["SM_GH_" + name]["path_cm"]
    p = list(reversed(path)) if rev else path
    h_in = math.atan2(p[1][1] - p[0][1], p[1][0] - p[0][0])
    h_out = math.atan2(p[-1][1] - p[-2][1], p[-1][0] - p[-2][0])
    return p[0], h_in, p[-1], h_out


def walk(kit, x, y, a, seq, gap=GAP):
    """seq: [(name, reversed)]. The first piece's wall line starts at (x, y) heading a (degrees). Returns the placed
    pieces and where the line ends: (x, y, heading)."""
    out = []
    head = math.radians(a)
    for i, (name, rev) in enumerate(seq):
        if i:
            x, y = x + math.cos(head) * gap, y + math.sin(head) * gap
        e, h_in, q, h_out = _ends(kit, name, rev)
        yaw = head - h_in
        c, s = math.cos(yaw), math.sin(yaw)
        px, py = x - (e[0] * c - e[1] * s), y - (e[0] * s + e[1] * c)
        out.append((name, px, py, math.degrees(yaw) % 360.0))
        x, y = px + q[0] * c - q[1] * s, py + q[0] * s + q[1] * c
        head = yaw + h_out
    return out, (x, y, math.degrees(head))


def line_points(kit, pieces):
    """World points of the wall lines of placed pieces."""
    pts = []
    for name, x, y, yaw in pieces:
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        pts += [(x + lx * c - ly * s, y + lx * s + ly * c) for lx, ly in kit["SM_GH_" + name]["path_cm"]]
    return pts


def centred(kit, pieces, x, y):
    """The pieces shifted so the middle of their wall lines' bounding box is (x, y)."""
    pts = line_points(kit, pieces)
    dx = x - (min(p[0] for p in pts) + max(p[0] for p in pts)) / 2.0
    dy = y - (min(p[1] for p in pts) + max(p[1] for p in pts)) / 2.0
    return [(n, px + dx, py + dy, yaw) for n, px, py, yaw in pieces]


def zig(kit, x, y, a, corners):
    """corners: corner piece names. Left, right, left ... along bearing a."""
    seq = [(n, i % 2 == 0) for i, n in enumerate(corners)]
    return centred(kit, walk(kit, 0.0, 0.0, a - 30.0, seq)[0], x, y)


def arc(kit, x, y, a, corners, left=True):
    """corners: two or three corner pieces, all turning the same way."""
    assert 2 <= len(corners) <= 3, "an arc of four corners would leave one side of the hexagon open: too closed"
    return centred(kit, walk(kit, 0.0, 0.0, a, [(n, left) for n in corners])[0], x, y)


def wye(kit, x, y, a, sides):
    """sides: three straight pieces leaving the node (x, y) at a, a + 120 and a + 240."""
    assert len(sides) == 3
    out = []
    for i, n in enumerate(sides):
        b = math.radians(a + 120.0 * i)
        out += walk(kit, x + math.cos(b) * WYE_START, y + math.sin(b) * WYE_START, math.degrees(b), [(n, False)])[0]
    return out


def corners_of(kit, pieces):
    """(pier x, pier y, bearing into the 120 degree angle) of every corner piece among the placed pieces."""
    out = []
    for name, x, y, yaw in pieces:
        path = kit["SM_GH_" + name]["path_cm"]
        if len(path) != 3:
            continue
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        w = [(x + lx * c - ly * s, y + lx * s + ly * c) for lx, ly in path]
        bx = by = 0.0
        for q in (w[0], w[2]):
            d = math.hypot(q[0] - w[1][0], q[1] - w[1][1])
            bx, by = bx + (q[0] - w[1][0]) / d, by + (q[1] - w[1][1]) / d
        out.append((w[1][0], w[1][1], math.degrees(math.atan2(by, bx))))
    return out


def arc_centre(kit, pieces):
    """Centre of the hexagon an arc lies on: every pier is one of its corners, the bearings into the corners meet
    there. The hexagon's side is the distance between two piers."""
    cs = corners_of(kit, pieces)
    side = math.hypot(cs[1][0] - cs[0][0], cs[1][1] - cs[0][1])
    return (sum(c[0] + math.cos(math.radians(c[2])) * side for c in cs) / len(cs),
            sum(c[1] + math.sin(math.radians(c[2])) * side for c in cs) / len(cs))
