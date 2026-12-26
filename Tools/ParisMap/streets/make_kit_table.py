"""Writes Saved/Paris/streets/kit_table.json (for the terrain generator) and placement.json (the station) from streets_table.py."""
import json

import streets_table as tab

info = json.load(open(tab.SOURCE + 'pieces.json'))
PLACES = {
    'kerb': 'on the pavement, pivot 0.6 m behind the kerb', 'tree_row': 'on the pavement, pivot 1.6 m behind the kerb, in line',
    'pavement': 'free pavement, at least 1.5 m from the kerb and 1 m from the wall', 'wall': 'pivot exactly on the facade line, +X away from the wall',
    'wall_front': '1.0 to 1.6 m in front of a facade, best under an AwningFrame', 'median': 'middle strip of a wide avenue',
    'square': 'anywhere on a square', 'carriageway': 'on the road, turned within 25 degrees of the road or freely for wrecks',
    'choke': 'across the road (its long axis from kerb to kerb), leave a gap of 5 m or more for heavy tanks'}


def entry(name, places, spacing, weight, rule, face, note, cover):
    r = info['SM_Paris_' + name]
    lo, hi = r['bounds_min'], r['bounds_max']
    return dict(name=name, **{'class': f'{tab.ROOT}/BP_Paris_{name}.BP_Paris_{name}_C'}, mesh=f'{tab.ROOT}/Meshes/SM_Paris_{name}',
                footprint_cm=dict(x=[lo[0], hi[0]], y=[lo[1], hi[1]]), height_cm=hi[2], places=places, faces=face, spacing_m=spacing, weight=weight,
                crushed_by=rule.lower(), gives_cover=cover, triangles=r['tris'], note=note)


kit = [entry(n, r['places'], r['spacing_m'], r['weight'], r['rule'], r['face'], r['note'], False) for n, r in tab.PROPS.items()]
kit += [entry(n, r['places'], r['spacing_m'], r['weight'], r['rule'], 'along X' if 'Barricade' not in n else 'long axis is Y', '', True) for n, r in tab.COVER.items()]
json.dump(dict(package='Streets', prefix='PAR_STREETS_', units='Unreal cm, footprint around the pivot at yaw 0, pivot on the ground', places=PLACES,
               rules=['Place every piece as an actor: instances of the mesh can not be crushed, shot or used as cover.',
                      'spacing_m = usual distance to the next piece of the same family (lamps, trees, benches, cars ...).',
                      'weight = share when a rule picks one of several pieces for the same place. About one in three lamps, trees and benches broken.',
                      'Keep 7.5 m of every named route free of pieces that heavy tanks alone can crush (BusFallen), and lamps out of doorways.',
                      'MetroEntrance: at most 3 or 4 on the map, one of them broken; +X is the stair mouth.'],
               pieces=kit), open(tab.SAVED + 'kit_table.json', 'w'), indent=1)
json.dump(dict(package='Streets', prefix='PAR_STREETS_', actors=[
    dict(label='MetroStation', **{'class': f'{tab.ROOT}/BP_ParisMetroStation.BP_ParisMetroStation_C'}, at=[-2050, 12940, -480], yaw=3.6, scale=1, ground=True, props={})]),
    open(tab.SAVED + 'placement.json', 'w'), indent=1)
print('RESULT kit table', len(kit), 'pieces')
