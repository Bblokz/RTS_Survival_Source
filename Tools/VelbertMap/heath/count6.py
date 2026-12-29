"""How many single actors nobody can crush, and what they would be as instances. Reads the placement, changes nothing. -> instancing6.json"""
import collections, json, sys
OUT = 'V:/RR_Velbert/heath/'
A = json.load(open(OUT + (sys.argv[1] if len(sys.argv) > 1 else 'placement_r6.json')))['actors']
G = collections.OrderedDict((('walls', ('Wall',)), ('heaps, blocks, talus', ('Talus', 'Fall', 'Block')), ('boulders, slate, gravel', ('Boulder', 'Slate', 'Gravel')), ('trunks, stumps, fences (no crush)', ('Tree_',)), ('field walls, banks', ('FieldWall', 'Bank')), ('crust, crater rims, patches', ('RadCrust', 'CraterRim', 'Veg_Patch'))))
stay, res, comps, slots = collections.Counter(), collections.OrderedDict(), 0, 0
part = lambda e: (int(e['at'][0] > 0), min(2, max(0, int((e['at'][1] + 37500) // 25000))))      # six parts of the map, so far parts drop out
for e in A:
    n = e['class'].split('.')[-1][7:-2]
    if n.endswith('_Crush') or 'Survivor' in n or (n.startswith('Veg_') and 'Patch' not in n):
        stay[n.split('_')[0] + (' _Crush' if n.endswith('_Crush') else '')] += 1
        continue
    g = next((k for k, q in G.items() if any(n.startswith(s) for s in q)), 'other')
    r = res.setdefault(g, dict(actors=0, components=0, meshes=set(), groups=set()))
    two = 2 if n.startswith('Wall') else 1
    r['actors'] += 1; r['components'] += two; r['meshes'].add(n); r['groups'].add((n, part(e)))
    if two == 2: r['groups'].add((n + ' fringe', part(e)))
out = {k: dict(actors=r['actors'], components=r['components'], shapes=len(r['meshes']), instance_groups=len(r['groups'])) for k, r in res.items()}
out['ALL that could'] = {k: sum(v[k] for v in out.values()) for k in ('actors', 'components', 'shapes', 'instance_groups')}
out['must stay single'] = dict(stay)
json.dump(out, open(OUT + 'instancing6.json', 'w'), indent=1)
for k, v in out.items(): print(k, v)
