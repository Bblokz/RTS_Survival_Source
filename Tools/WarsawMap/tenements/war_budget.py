"""Draw calls and triangles of the whole plan and of the fullest camera window. Pure Python: python war_budget.py [place script]"""
import collections
import importlib.util
import json
import os
import sys

SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/'
path = sys.argv[1] if len(sys.argv) > 1 else SAVED + ('place.py' if os.path.exists(SAVED + 'place.py') else 'place_draft.py')
spec = importlib.util.spec_from_file_location('p', path)
pl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pl)
INFO = json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawTenements/build_info.json'))
city = pl.plan()
rows = []                                                                    # kind, place, draw calls, triangles
batch = collections.defaultdict(int)


def info(mesh):
    i = INFO[mesh.rsplit('/', 1)[-1]]
    return sum(1 for n in i['per_slot'] if n), i['tris']


def add(kind, mesh, at):
    d, t = info(mesh)
    rows.append((kind, at, d, t))


def inst(mesh, at):
    batch[(mesh, int(at[0] // 16000), int(at[1] // 16000))] += info(mesh)[1]


for h in city.houses:
    k = city.kit['houses'][h['key']]
    add('house', k['mesh'], h['at'])
    inst(k['foot'], h['at'])
for h in city.heaps:
    add('heap', city.kit['heaps'][h['key']]['mesh'], h['at'])
for h in city.fields:
    inst(city.kit['fields'][h['key']]['mesh'], h['at'])
for h in city.instances:
    inst(h['mesh'], h['at'])
for h in city.props:
    m = city.street.get(h['key'], {}).get('mesh')
    if m and m.rsplit('/', 1)[-1] in INFO:
        add('prop', m, h['at'])
    else:
        rows.append(('paris car', h['at'], 2, 1500))                            # assumed, not measured
for kind in ('house', 'heap', 'prop', 'paris car'):
    r = [q for q in rows if q[0] == kind]
    print('%-10s %4d actors %5d draw calls %8d triangles LOD0' % (kind, len(r), sum(q[2] for q in r), sum(q[3] for q in r)))
print('instanced  %4d batches %5d draw calls %8d triangles' % (len(batch), sum(info(m)[0] for m, _, _ in batch), sum(batch.values())))
print('whole map  %d draw calls, %d triangles' % (sum(q[2] for q in rows) + sum(info(m)[0] for m, _, _ in batch), sum(q[3] for q in rows) + sum(batch.values())))
print('decals     %4d (tram tracks), one draw call each' % len(getattr(city, 'decals', [])))
best = (0, 0, None)
for h in city.houses:
    near = [q for q in rows + [('decal', d['at'], 1, 0) for d in city.decals] if abs(q[1][0] - h['at'][0]) < 4500 and abs(q[1][1] - h['at'][1]) < 5500]
    best = max(best, (sum(q[2] for q in near), sum(q[3] for q in near), h['at']), key=lambda b: b[0])
print('fullest 90 x 110 m window: %d draw calls, %d triangles LOD0, at %s (instanced batches extra, x2-3 with shadow cascades)' % (best[0], best[1], [round(v) for v in best[2]]))
