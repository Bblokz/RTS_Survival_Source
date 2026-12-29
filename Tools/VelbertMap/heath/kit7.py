"""Adds the round 7 pieces to kit.json (sizes from walls7.json and extra7.json). python -B kit7.py"""
import json
D = 'V:/RR_Velbert/heath/'
H = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/'
k = json.load(open(D + 'kit.json'))
P = k['pieces']
for n in [n for n in P if P[n].get('round') == 7]:
    del P[n]
used = {p['mesh'] for p in json.load(open(D + 'wall_places7.json'))}
for src in ('walls7.json', 'extra7.json'):
    for n, w in json.load(open(D + src)).items():
        if n.endswith('_n7') and n.replace('_Fringe_', '_Wall_') not in used:
            continue
        P[n] = dict(mesh=H + 'Meshes/' + n, size_cm=[round(b - a) for a, b in zip(w['min'], w['max'])], min=w['min'], max=w['max'], triangles=w['real'], hulls=w['hulls'], round=7)
        if '_Fringe_' not in n:
            P[n]['blueprint'] = H + n.replace('SM_', 'BP_', 1)
        P[n]['use'] = ('dead oak for empty open ground, 12 m off wires, 14 m off lanes' if 'Oak' in n else 'torn paving for one hole in the road, z 0, fits only there' if 'Break' in n else
                       'wall whose drop faces away or sideways; same frame as the piece without _n7')
        P[n]['density'] = 'placement_r7.json; do not scatter'
k['round7'] = 'pieces with "round": 7 replace the _n6 walls and add oaks and torn paving; the list of what goes and comes is round7_changes.json'
json.dump(k, open(D + 'kit.json', 'w'), indent=1)
print(sum(p.get('round') == 7 for p in P.values()), 'pieces of round 7')
