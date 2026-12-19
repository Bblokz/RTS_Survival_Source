"""Print a fresh review worksheet from one -Check log. Never updates an accepted ledger."""
import argparse
import json
from pathlib import Path
import re

LEVELS = ('NewToRTS', 'Normal', 'Hard', 'Brutal', 'Ironman')
DATA = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/'
NATIVE = {
    'DA_Berlin_AirPatrols': ('AirPatrol_South', 'Pad'),
    'DA_Berlin_ReichstagWaves': ('RT_AttackWaves', 'Attack'),
    'DA_Berlin_HeavyTankBattalion': ('RT_HeavyTankBattalion', 'Muster'),
    'DA_Berlin_SturmovikSorties': ('BLV_SturmovikSorties', 'Strike'),
    'DA_Berlin_ResponseForce': ('RY_Rail_Main', 'Rail'),
}
EXCLUDED = {'DA_Berlin_ArrivalForce': 'P4 human arrival', 'DA_Berlin_ReichstagTraining': 'P2 economy'}


def recipe(source, group, level):
    row = dict(source=source, group=group, difficulty=level, points=1, capacity=20, perSeat=10)
    if group in ('Muster', 'Attack'):
        row['factory'] = 'RT_Base_Rus_Building_Factory_1'
    if group == 'Rail' and level in LEVELS[2:]:
        row['boss'] = dict(type='Tank_IS_1' if level == 'Hard' else 'Tank_IS_2')
    return row


def classify(key, revision):
    origin, _, node = key.partition('#')
    entry = dict(origin=origin, nodeId=node, revision=revision, reason='', disposition='Review', rows=[])
    if not origin.startswith(DATA):
        return entry
    name = origin[len(DATA):]
    if name in EXCLUDED:
        entry.update(disposition='Exclude', reason=EXCLUDED[name])
    elif name in NATIVE:
        entry.update(disposition='Native', rows=[recipe(*NATIVE[name], level) for level in LEVELS])
    elif name.startswith('DA_BerlinForces_') and name.split('_')[-1] in LEVELS[:4]:
        difficulty = name.split('_')[-1]
        levels = LEVELS[3:] if difficulty == 'Brutal' else [difficulty]
        entry['disposition'] = 'Native'
        for level in levels:
            entry['rows'].append(recipe('ForgeStation', 'Guard', level))
            for route in ('Central', 'North', 'South'):
                entry['rows'].append(recipe('BerlinPatrol_' + route, 'Patrol', level))
    return entry


def worksheet(log):
    revisions = re.findall(r'BerlinInventory ([A-Fa-f0-9]{64})\b', log)
    keys = re.findall(r'BerlinReview ([^\r\n]+)', log)
    if len(revisions) != 1 or not keys or len(set(keys)) != len(keys):
        raise ValueError('Need one complete commandlet inventory without repeats')
    return dict(inventory=revisions[0], dependencies=[],
                entries=[classify(key.strip(), revisions[0]) for key in sorted(keys)])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    print(json.dumps(worksheet(parser.parse_args().log.read_text(encoding='utf-8-sig')), indent=2))
