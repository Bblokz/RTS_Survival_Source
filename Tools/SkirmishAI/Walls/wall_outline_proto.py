"""Prototype (and closure test) of the stepped skirmish wall outline that SkirmishWallLayout.cpp implements.

The outline is the boundary of a set of square cells, one straight pitch (1181.16 cm) wide, on a lattice fixed per
ring. The walls' inner faces run 553.42 cm outside the cell boundary. Every boundary unit edge is one slot:
- a straight or a gate fills it;
- the slot that ends at an inward (concave) corner holds the inner corner piece's long arm;
- the slot that starts at one is covered by that piece's short arm.
Outward (convex) corners hold the corner piece. Closure is exact for every cell set, so no piece is ever stretched.

python wall_outline_proto.py            runs the closure test on an L, a notch, a staircase and a plus
python wall_outline_proto.py --json F   writes the pieces of the test shapes for the Blender joint render
"""
import json
import math
import sys

PITCH = 1181.16
CONVEX_OUT_ARM = 1340.2 - PITCH          # 159.04: corner point to the stub's end face
CONVEX_IN_ARM = 951.4 - 3.6              # 947.8: last straight's end to the corner point
CORNER_TO_INNER = 951.4                  # corner piece pivot to its inner corner point
OFFSET = (CONVEX_IN_ARM + CONVEX_OUT_ARM) / 2.0   # 553.42: inner faces outside the cell boundary
SLOT_SHIFT = OFFSET - CONVEX_OUT_ARM     # 394.38: slots start this far before each lattice point
CONCAVE_IN_ARM = PITCH - CONVEX_OUT_ARM  # 1022.12
CONCAVE_OUT_ARM = PITCH - CONVEX_IN_ARM  # 233.36
WALL_THICKNESS = 260.0
GATE_SCALE = 1.25
GIANT_SCALE = 2.0 * GATE_SCALE
GATE_CENTRE_X = -535.0                   # gate C frame: opening centre along its local X
GATE_DEPTH_CENTRE_Y = 10.0               # tower shaft centre across (local Y; outside is -Y)


def walk_outline(cells):
    """Boundary of the cell set as a CCW list of lattice points and corner kinds ('convex' / 'concave')."""
    edges = {}
    for (i, j) in cells:
        # CCW around each cell; edges shared by two cells cancel.
        for a, b in (((i, j), (i + 1, j)), ((i + 1, j), (i + 1, j + 1)), ((i + 1, j + 1), (i, j + 1)), ((i, j + 1), (i, j))):
            if (b, a) in edges:
                del edges[(b, a)]
            else:
                edges[(a, b)] = True
    nxt = {}
    for a, b in edges:
        assert a not in nxt, "pinch point at %s: cells touch only at a corner" % (a,)
        nxt[a] = b
    start = min(nxt)
    points = [start]
    while True:
        b = nxt[points[-1]]
        if b == start:
            break
        points.append(b)
    # Merge collinear unit edges into runs.
    verts = []
    n = len(points)
    for k in range(n):
        p0, p1, p2 = points[k - 1], points[k], points[(k + 1) % n]
        d0 = (p1[0] - p0[0], p1[1] - p0[1])
        d1 = (p2[0] - p1[0], p2[1] - p1[1])
        cross = d0[0] * d1[1] - d0[1] * d1[0]
        if cross != 0:
            verts.append((p1, 'convex' if cross > 0 else 'concave'))
    return verts


def layout(cells, origin=(0.0, 0.0), gates=()):
    """Pieces of the ring around the cells: kind, pivot (x, y), yaw (deg), scale.

    gates: (run, slot) pairs for gates, or a dict (run, slot) -> 'Gate' / 'GiantGate' (the giant spans slot and slot+1).
    """
    gates = gates if isinstance(gates, dict) else {key: 'Gate' for key in gates}
    verts = walk_outline(cells)
    pieces = []
    count = len(verts)
    for k in range(count):
        (p0, kind0), (p1, kind1) = verts[k], verts[(k + 1) % count]
        d = (math.copysign(1, p1[0] - p0[0]) if p1[0] != p0[0] else 0, math.copysign(1, p1[1] - p0[1]) if p1[1] != p0[1] else 0)
        o = (d[1], -d[0])  # outward: right of the CCW walk
        n = abs(p1[0] - p0[0]) + abs(p1[1] - p0[1])
        base = (origin[0] + p0[0] * PITCH, origin[1] + p0[1] * PITCH)
        yaw = math.degrees(math.atan2(o[1], o[0]))

        def inner(t):
            return (base[0] + d[0] * t + o[0] * OFFSET, base[1] + d[1] * t + o[1] * OFFSET)

        if kind0 == 'concave' and kind1 == 'concave':
            assert n >= 2, "concave to concave run of %d cells" % n
        skip = set()
        for m in range(n):
            slot_end = (m + 1) * PITCH - SLOT_SHIFT
            if m in skip or (m == 0 and kind0 == 'concave'):
                continue
            if m == n - 1 and kind1 == 'concave':
                pieces.append({'kind': 'InnerCorner', 'pivot': inner(slot_end), 'yaw': yaw, 'scale': 1.0, 'run': k, 'slot': m})
                continue
            if (k, m) in gates:
                giant = gates[(k, m)] == 'GiantGate'
                span = 2 if giant else 1
                if giant:
                    skip.add(m + 1)
                centre = inner((m + span) * PITCH - SLOT_SHIFT - span * PITCH / 2.0)
                centre = (centre[0] + o[0] * WALL_THICKNESS / 2.0, centre[1] + o[1] * WALL_THICKNESS / 2.0)
                s = GIANT_SCALE if giant else GATE_SCALE
                pivot = (centre[0] - d[0] * GATE_CENTRE_X * s + o[0] * GATE_DEPTH_CENTRE_Y * s,
                         centre[1] - d[1] * GATE_CENTRE_X * s + o[1] * GATE_DEPTH_CENTRE_Y * s)
                pieces.append({'kind': gates[(k, m)], 'pivot': pivot, 'yaw': math.degrees(math.atan2(d[1], d[0])), 'scale': s, 'run': k, 'slot': m})
                continue
            pieces.append({'kind': 'Straight', 'pivot': inner(slot_end), 'yaw': yaw, 'scale': 1.0, 'run': k, 'slot': m})
        if kind1 == 'convex':
            q = n * PITCH + OFFSET
            pieces.append({'kind': 'Corner', 'pivot': inner(q - CORNER_TO_INNER), 'yaw': yaw, 'scale': 1.0, 'run': k, 'slot': n})
    return verts, pieces


def piece_ends(piece):
    """World start and end of a piece's inner face, from its own pose only (as the meshes define them)."""
    yaw = math.radians(piece['yaw'])
    if piece['kind'] in ('Gate', 'GiantGate'):
        walk = (math.cos(yaw), math.sin(yaw))
        out = (walk[1], -walk[0])
        s = piece['scale']
        centre = (piece['pivot'][0] + walk[0] * GATE_CENTRE_X * s - out[0] * GATE_DEPTH_CENTRE_Y * s,
                  piece['pivot'][1] + walk[1] * GATE_CENTRE_X * s - out[1] * GATE_DEPTH_CENTRE_Y * s)
        face = (centre[0] - out[0] * WALL_THICKNESS / 2.0, centre[1] - out[1] * WALL_THICKNESS / 2.0)
        half = PITCH if piece['kind'] == 'GiantGate' else PITCH / 2.0
        return (face[0] - walk[0] * half, face[1] - walk[1] * half), (face[0] + walk[0] * half, face[1] + walk[1] * half)
    out = (math.cos(yaw), math.sin(yaw))
    walk = (-out[1], out[0])
    px, py = piece['pivot']
    if piece['kind'] == 'Straight':
        return (px - walk[0] * PITCH, py - walk[1] * PITCH), (px, py)
    if piece['kind'] == 'Corner':
        # Convex: walk turns left (inward); the stub's end face lies on the next side's inner line.
        q = (px + walk[0] * CORNER_TO_INNER, py + walk[1] * CORNER_TO_INNER)
        nxt = (-out[0], -out[1])
        return (px + walk[0] * 3.6, py + walk[1] * 3.6), (q[0] + nxt[0] * CONVEX_OUT_ARM, q[1] + nxt[1] * CONVEX_OUT_ARM)
    q = (px - walk[0] * (PITCH - CONCAVE_IN_ARM), py - walk[1] * (PITCH - CONCAVE_IN_ARM))
    return (px - walk[0] * PITCH, py - walk[1] * PITCH), (q[0] + out[0] * CONCAVE_OUT_ARM, q[1] + out[1] * CONCAVE_OUT_ARM)


def check_joints(cells, gates=None):
    """Every piece must end exactly where the next one starts, round the whole ring (0.1 mm)."""
    _, pieces = layout(cells, gates=gates if gates is not None else {(0, 1)})
    worst = 0.0
    for index, piece in enumerate(pieces):
        end = piece_ends(piece)[1]
        start = piece_ends(pieces[(index + 1) % len(pieces)])[0]
        gap = math.hypot(end[0] - start[0], end[1] - start[1])
        worst = max(worst, gap)
        assert gap < 0.01, (index, piece['kind'], pieces[(index + 1) % len(pieces)]['kind'], gap)
    return worst


def check_closure(cells):
    """Walks the pieces' inner faces and asserts every joint meets the next piece within 0.1 mm."""
    verts, pieces = layout(cells)
    count = len(verts)
    for k in range(count):
        (p0, kind0), (p1, kind1) = verts[k], verts[(k + 1) % count]
        n = abs(p1[0] - p0[0]) + abs(p1[1] - p0[1])
        start = CONVEX_OUT_ARM if kind0 == 'convex' else CONCAVE_OUT_ARM
        end = CONVEX_IN_ARM if kind1 == 'convex' else CONCAVE_IN_ARM
        straights = n - (1 if kind0 == 'concave' else 0) - (1 if kind1 == 'concave' else 0)
        inner_len = n * PITCH + (OFFSET if kind0 == 'convex' else -OFFSET) + (OFFSET if kind1 == 'convex' else -OFFSET)
        walked = start + straights * PITCH + end
        assert abs(walked - inner_len) < 0.01, (k, walked, inner_len)
    return len(pieces)


SHAPES = {
    'L': {(i, j) for i in range(4) for j in range(3)} - {(3, 2), (2, 2)},
    'notch': {(i, j) for i in range(6) for j in range(3)} - {(2, 2), (3, 2)},
    'stairs': {(i, j) for i in range(5) for j in range(5) if i + j <= 5},
    'plus': {(1, 0), (1, 1), (1, 2), (1, 3), (0, 1), (0, 2), (2, 1), (2, 2), (3, 1), (3, 2), (2, 0), (2, 3)},
}


def main():
    if '--json' in sys.argv:
        out = {}
        for name, cells in SHAPES.items():
            verts, pieces = layout(cells, gates={(0, 1)})
            out[name] = pieces
        with open(sys.argv[sys.argv.index('--json') + 1], 'w') as handle:
            json.dump(out, handle, indent=1)
        return
    for name, cells in SHAPES.items():
        print(name, 'pieces', check_closure(cells), 'worst joint cm %.6f' % check_joints(cells),
              'giant %.6f' % check_joints(cells, {(0, 1): 'GiantGate'}), 'corners', [k for _, k in walk_outline(cells)])
    print('closure OK')


if __name__ == '__main__':
    main()
