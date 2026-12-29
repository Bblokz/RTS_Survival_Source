"""Winding of every part of a kit: closed parts need a positive volume, no part may have neighbours that face opposite ways, and flat
ground must look up. Canvas and felt are open sheets under the two-sided master, so for them only the neighbours count.
export.py refuses a mesh with faults. Alone: python winding.py (all meshes)."""
import collections

import numpy as np

import kitlib


def groups(faces, n):
    root = list(range(n))

    def find(i):
        while root[i] != i:
            root[i] = root[root[i]]
            i = root[i]
        return i
    for f in faces:
        for i in f[1:]:
            root[find(i)] = find(f[0])
    parts = collections.defaultdict(list)
    for q, f in enumerate(faces):
        parts[find(f[0])].append(q)
    return parts.values()


def edges_of(faces, part):
    return collections.Counter((f[i], f[(i + 1) % len(f)]) for q in part for f in (faces[q],) for i in range(len(f)))


def faults(k):
    P = np.array(k.v, float)
    weld = {}                                                                     # caps and sides of one board have their own points
    same = [weld.setdefault(tuple(np.round(p, 5)), i) for i, p in enumerate(k.v)]
    W = [tuple(same[i] for i in f) for f in k.f]
    out, count = [], collections.Counter()

    def note(text, part):
        out.append((text, kitlib.SLOTS[k.slot[part[0]]], [round(float(q), 2) for q in P[k.f[part[0]][0]]], len(part)))
    for part in groups(k.f, len(k.v)):
        if any(q > 1 for q in edges_of(k.f, part).values()):
            note("neighbours face opposite ways", part)
        if kitlib.SLOTS[k.slot[part[0]]] == "Ground" and sum(np.cross(P[f[1]] - P[f[0]], P[f[2]] - P[f[0]])[2] for q in part for f in (k.f[q],)) < 0:
            note("ground looks down", part)
    for part in groups(W, len(k.v)):
        edges = edges_of(W, part)
        if any(q > 1 for q in edges.values()) or not all((b, a) in edges for a, b in edges):
            count["open"] += 1
            continue
        count["closed"] += 1
        c = P[W[part[0]][0]]
        vol = sum(np.dot(P[f[0]] - c, np.cross(P[f[i]] - P[f[0]], P[f[i + 1]] - P[f[0]])) / 6 for q in part for f in (W[q],) for i in range(1, len(f) - 1))
        if vol < -1e-7:
            note("closed part inside out, %.5f m3" % vol, part)
    return out, count


if __name__ == "__main__":
    import os
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import decoy_kit as D
    import lie_kit as LK
    items = {"Dummy_%d%d_%s" % (a, b, s): D.dummy(a, b).build(s) for a in (1, 2, 3) for b in (1, 2, 3, 4) for s in ("Plot", "Stand", "Burnt")}
    for lie in (1, 2, 3):
        items.update({q: k for q, (k, _) in LK.parts(lie).items()})
    items.update({"Wagon_%d" % i: LK.wagon(i, 50 + i) for i in range(3)})
    pole, swing, _ = LK.opening_lamp()
    items.update(OpeningLamp=pole, OpeningLamp_Swing=swing)
    total, bad, kinds = collections.Counter(), 0, collections.Counter()
    for name, k in items.items():
        f, c = faults(k)
        total += c
        bad += len(f)
        kinds.update((q[0].split(",")[0], q[1]) for q in f)
        if f:
            print(name, len(f), f[:2])
    print("WINDING", len(items), "meshes", dict(total), "faults", bad, dict(kinds))
