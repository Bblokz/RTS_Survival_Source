"""Saved/Paris/ruins2/look/inspection.md from the two engine measurements (uv/before.json, uv/after.json if there) and notes.json (what the pictures show)."""
import json
import os
W = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/'
dress = json.load(open('D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/gen_r8b/Coop_Paris_dress.json'))
count = {}
for q in dress['ruins']:
    k = 'SM_ParisHaus_' + q['piece'].replace('H_', '')
    count[k] = count.get(k, 0) + 1
for q in dress['fills'] + dress['belt']:
    if isinstance(q[0], str):
        k = q[0].rsplit('/', 1)[1]
        count[k] = count.get(k, 0) + 1


def load(tag):
    by = {}
    if os.path.exists(W + 'uv/%s.json' % tag):
        for r in json.load(open(W + 'uv/%s.json' % tag)):
            by.setdefault(r['mesh'], {})[r['lod']] = r
    return by


def tile(r):
    m = ','.join(r['material'])
    return None if 'FarCity' in m else 800 / 2048 if any(k in m for k in ('ParisRuin', 'ParisStone', 'PSeine')) else 400 / 2048 if 'ParisLmk' in m else None


old, new = load('before'), load('after')
notes = json.load(open(W + 'notes.json')) if os.path.exists(W + 'notes.json') else []
rows, good = [], []
for n, l in old.items():
    if 'ParisRoad' in n or not tile(l[0]):
        continue
    worst = max(r['over15'] for r in l.values())
    (rows if worst > 1.5 else good).append((l[0]['over15'] * max(1, count.get(n, 1)) ** 0.5 * l[0]['m2'] ** 0.5, n, l))
rows.sort(key=lambda t: -t[0])
out = ['# What is wrong with the ruins of Coop_Paris (ruins-look)', '',
       'Measured in the engine on every triangle and LOD of 276 meshes. Stretch = how much longer the picture is in one direction than in the other; 1.0 is right.',
       'Order: stretched share x how much of it is on the map. cm per texel is the average of the piece.', '']
out += ['## What the pictures show', ''] + ['- ' + t for t in notes] + ['', '## Stretched pieces', '',
        '| Piece | On the map | m2 | Area over 1.5 / over 3 (%) | LOD1, LOD2 over 1.5 (%) | cm per texel | Now: over 1.5 (%) LOD0, 1, 2 |', '|---|---|---|---|---|---|---|']
for _, n, l in rows:
    a = l[0]
    now = ' '.join('%.0f' % new[n][i]['over15'] for i in sorted(new[n])) if n in new else ''
    out.append('| %s | %s | %.0f | %.0f / %.0f | %s | %.2f | %s |' % (n.replace('SM_', ''), count.get(n, ''), a['m2'], a['over15'], a['over3'],
               ', '.join('%.0f' % l[i]['over15'] for i in sorted(l) if i) or '-', tile(a) / a['scale'], now))
out += ['', '## Right (under 1.5 % of the area stretched)', '', ', '.join(sorted(n.replace('SM_', '') for _, n, _ in good))]
open(W + 'inspection.md', 'w', encoding='utf-8').write('\n'.join(out) + '\n')
print(len(rows), 'stretched', len(good), 'right')
