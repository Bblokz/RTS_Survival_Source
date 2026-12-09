"""Outward-normal check: split each mesh into connected parts and take the signed volume of every closed part.
A closed part with negative volume is inside out. Open parts are listed separately."""
import os
import sys
from collections import Counter

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for name in ('SM_RusColdMortar', 'SM_RusColdMortar_Wreck', 'SM_RusColdMortar_Col'):
    d = np.load(os.path.join(HERE, '_geo_%s.npz' % name))
    V, T, mat, slots = d['verts'], d['tris'], d['mat'], [str(s) for s in d['slots']]
    par = list(range(len(V)))

    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]
            a = par[a]
        return a
    for t in T:
        a, b, c = (find(int(i)) for i in t)
        par[b] = a
        par[c] = a
    comp = np.array([find(int(t[0])) for t in T])
    neg, opn, closed = [], [], 0
    for cid in np.unique(comp):
        sel = comp == cid
        tt = T[sel]
        edges = Counter()
        for t in tt:
            for i in range(3):
                edges[(int(t[i]), int(t[(i + 1) % 3]))] += 1
        is_closed = all(edges.get((b, a), 0) == n for (a, b), n in edges.items())
        P = V[tt]
        c = P.reshape(-1, 3).mean(0)
        Q = P - c
        vol = float((Q[:, 0] * np.cross(Q[:, 1], Q[:, 2])).sum() / 6.0)
        rec = (slots[int(mat[sel][0])], int(sel.sum()), [round(float(x)) for x in c], round(vol))
        if not is_closed:
            opn.append(rec)
            if vol <= 0:
                print('   open part, negative volume about own centre', rec)
        else:
            closed += 1
            if vol <= 0:
                neg.append(rec)
    print(name, 'parts', len(np.unique(comp)), 'closed', closed, 'inside-out closed parts', len(neg), 'open parts', len(opn))
    for r in neg:
        print('   INSIDE OUT', r)
    if '-v' in sys.argv:
        for r in opn:
            print('   open', r)
