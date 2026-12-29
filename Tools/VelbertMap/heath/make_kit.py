"""kit.json of the package heath: every mesh with size, triangles, class or foliage type, use and density. python -B make_kit.py"""
import json

OUT = 'V:/RR_Velbert/heath/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/'
USE = [  # first match wins: (part of the name, use, density advice)
    ('Wall_End', 'open end of a wall that turns back into the hill (not used in the placement: bridges closes the openings)', 'as needed'),
    ('Wall_', 'rock wall, hill edge or ravine side; pivot on the lip, +X along, +Y to the low side, 10.3 m deep', 'placement.json; do not scatter'),
    ('Fringe_Bank', 'plants on the hedge bank, second component of its Blueprint', '-'), ('Fringe_', 'turf edge, roots, heather and ledge plants of the wall piece of the same name; second component of its Blueprint', '-'),
    ('Talus', 'rubble cone against a wall foot', 'placement.json'), ('Fall_', 'heap of fallen blocks', 'placement.json; more: at most 1 per 40 m of wall'), ('Block_', 'one to three fallen blocks', 'placement.json'),
    ('Boulder_', 'weathered boulder', 'placement.json; open ground at most 1 per 1500 m2'), ('Slate_', 'stack of slate slabs, quarrymen or frost', '2 to 8 on the map'),
    ('Gravel_', 'gravel bar of the dry stream', 'ravine beds only, 1 per 12 m of bed'), ('Bank_', 'hedge bank of a field edge; pivot at the start, +X along', 'placement.json'),
    ('CraterRim_', 'grown-in rim of an old bomb crater; the bowl (0.6, 0.9, 1.1 m deep, radius 2.6, 3.8, 5.2 m) belongs to the landscape', 'placement.json'), ('RadCrust_', 'baked, cracked ground round a Radixite field, faint glow in the cracks', 'placement.json; 15 to 30 per field'),
    ('Tree_Snag', 'standing dead spruce', 'burnt hill 1 per 105 m2'), ('Tree_Stump', 'spruce stump', 'burnt hill 1 per 75 m2'), ('Tree_', 'fallen trunk, log pile or root plate', 'burnt hill 1 per 330 m2'),
    ('Veg_Heather_Drift', 'heather, a drift of plants', 'heath layer 3 to 5 per 100 m2 in clumps, nothing between the clumps'), ('Veg_Heather', 'single heather', 'round the drifts, 4 per 100 m2'), ('Veg_Tussock_Drift', 'dry tussock grass, drift', 'grass layer 3 per 100 m2 in clumps'),
    ('Veg_Tussock', 'single tussock', '3 per 100 m2'), ('Veg_Bracken', 'dead bracken', 'north and east slopes, foot of the burnt hill, ravine rims: 4 per 100 m2 in clumps of 30 to 60 m2, none elsewhere'), ('Veg_Bilberry', 'bilberry carpet', 'under the spruces, 6 per 100 m2 in patches'),
    ('Veg_Moss', 'moss cushions', 'ravine beds and north feet, 3 per 100 m2'), ('Veg_Litter', 'needles, twigs, char', 'burnt layer 8 per 100 m2'), ('Veg_Broom_Young', 'young broom', 'verges, 1 per 100 m2'), ('Veg_Bramble_Low', 'low bramble', 'verges and banks, 1 per 100 m2'), ('Veg_Turf_Hang', 'turf over an edge, 2.4 m along X, hangs to +Y', 'ditches, crater rims'),
]
kit = {}
for f in ('walls', 'trees', 'land', 'plants'):
    for n, w in json.load(open(OUT + f + '.json')).items():
        role = w.get('role')
        use, dens = next(((u, d) for k, u, d in USE if k in n), ('', ''))
        e = dict(mesh=HOME + 'Meshes/' + n, size_cm=[round(b - a) for a, b in zip(w['min'], w['max'])], min=w['min'], max=w['max'], triangles=w['tris'], hulls=w['hulls'])
        if role == 'foliage':
            e.update(foliage_type=HOME + 'FoliageTypes/' + n.replace('SM_', 'FT_', 1))
        elif role in ('crushable', 'crushed'):
            use, dens = ('plant that tanks crush, used by the patch Blueprints BP_VEL_Veg_*' if role == 'crushable' else 'the same plant after the tank'), 'BP_VEL_Veg_Broom, _Thorn, _Bramble, _Bracken, _HeatherTall: 1 patch of 5 x 4 m per 800 m2 of verge'
        elif 'Fringe_' not in n:
            e.update(blueprint=HOME + n.replace('SM_', 'BP_', 1))
        if 'length' in w:
            e.update(length=w['length'], bend=w['bend'], levels=w['levels'])
        e.update(use=use, density=dens)
        kit[n] = e
json.dump(dict(package='heath', units='cm, Unreal axes', cost='masked cards, no Nanite; foliage culls at 130 to 170 m; keep the whole map under about 12000 foliage instances', pieces=kit), open(OUT + 'kit.json', 'w'), indent=1)
print(len(kit), 'pieces', [n for n, e in kit.items() if not e['use']])
