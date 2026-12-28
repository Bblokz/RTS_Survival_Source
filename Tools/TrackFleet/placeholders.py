"""copy_mesh_from_skeletal_mesh adds a flat square at the root joint that the real mesh does not have, sometimes with a material
number of its own, which moves the numbers after it up by one. find() tells which triangles those are and the real numbers."""


def find(points, tris, uvs, ids):
    """Returns (set of triangle indices to drop, {number in the copy: real slot})."""
    drop = set()
    for t, (tri, uv) in enumerate(zip(tris, uvs)):
        p = [points[v] for v in tri]
        flat = max(q[2] for q in p) - min(q[2] for q in p) < 0.01
        # Its texture places are the corners of the texture, or all zero.
        corner = all(abs(k - round(k)) < 1e-4 and -0.01 < k < 1.01 for q in uv for k in q)
        size = max(max(q[i] for q in p) - min(q[i] for q in p) for i in (0, 1))
        middle = all(abs(q[1]) < 12 for q in p)
        if flat and corner and middle and size < 30:
            drop.add(t)
    kept = {i for t, i in enumerate(ids) if t not in drop}
    own = sorted({i for t, i in enumerate(ids) if t in drop} - kept)
    return drop, {i: i - sum(1 for o in own if o < i) for i in kept}
