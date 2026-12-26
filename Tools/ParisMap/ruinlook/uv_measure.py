"""python uv_measure.py TAG [name part]   stretch of every dumped mesh, LOD and slot (uv_dump.py). Writes uv/TAG.json, prints the worst first."""
import json, sys
import numpy as np
from stretch import stretch, table
W = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/uv/'
tag, part = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else ''
index, rows = json.load(open(W + tag + '/index.json')), []
for name, st in index.items():
    if part not in st['path'] or 'skipped' in st:
        continue
    for lod, L in enumerate(st['lods']):
        A, Rr, S, bend = [], [], [], 0
        for f in L['sections']:
            b = open(W + tag + '/' + f, 'rb').read()
            nv, nt = np.frombuffer(b, 'i4', 2)
            o = 8
            v = np.frombuffer(b, 'f4', nv * 3, o).reshape(-1, 3) / 100; o += nv * 12
            t = np.frombuffer(b, 'f4', nv * 2, o).reshape(-1, 2) * 4; o += nv * 20
            i = np.frombuffer(b, 'i4', nt, o).reshape(-1, 3)
            if len(i):
                a, r, s = stretch(v[i].astype('d'), t[i].astype('d')); A.append(a); Rr.append(r); S.append(s)
        a, r, s = map(np.concatenate, (A, Rr, S))
        _, m2, p15, p3, med, worst = table(a, r, np.full(len(a), 'all'))[0]
        rows.append(dict(mesh=name, path=st['path'], lod=lod, tris=int(len(a)), m2=m2, over15=p15, over3=p3, median=med, worst=worst, screen=st['screen'][lod],
                         scale=float((s * a).sum() / a.sum()), material=[(m or '-').rsplit('.', 1)[-1] for m in st['materials']]))
json.dump(rows, open(W + tag + '.json', 'w'), indent=0)
print('%-34s %3s %6s %6s %7s %6s %6s %5s %6s %5s' % ('mesh', 'lod', 'screen', 'tris', 'm2', '>1.5%', '>3%', 'med', 'worst', 'scale'))
for r in sorted(rows, key=lambda r: -r['over15']):
    print('%-34s %3d %6.2f %6d %7.0f %6.1f %6.1f %5.2f %6.0f %5.2f  %s' % (r['mesh'], r['lod'], r['screen'], r['tris'], r['m2'], r['over15'], r['over3'], r['median'], r['worst'], r['scale'], ','.join(r['material'])[:70]))
