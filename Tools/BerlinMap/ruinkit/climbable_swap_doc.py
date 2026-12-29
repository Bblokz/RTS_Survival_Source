"""Writes Docs/Environment/BerlinClimbableSwapList.md from Saved/Berlin/climb/swap_list.json (climbable_swap_list.py)."""
import collections
import json

ROOT = 'D:/UE5Projects/RTS_Survival/'
LOOSE = ('BP_BerlinRuin_B8_', 'BP_BerlinCoverHeap_', 'BP_BerlinFurn_', 'BP_BerlinCover_', '(Actor)')
rows = json.load(open(ROOT + 'Saved/Berlin/climb/swap_list.json'))


def group(row):
    if row['verdict'] == 'free':
        return 'free'
    if row['verdict'] in ('taken', 'clear first') and all(any(mark in name for mark in LOOSE) for name, _ in row['foreign']):
        return 'loose'
    return 'no'


out = ['# Ruins on Ger_Berlin with room for their climbable version', '',
       'Made by `Tools/BerlinMap/ruinkit/climbable_swap_list.py`, which only reads the map. How to swap: `BerlinClimbableRuins.md`.', '',
       '| New Blueprint | Free | Free once loose rubble or furniture is removed | No room |', '|---|---|---|---|']
kinds = sorted({r['to'] for r in rows})
for kind in kinds:
    count = collections.Counter(group(r) for r in rows if r['to'] == kind)
    out.append('| `BP_BerlinRuin_%s` | %d | %d | %d |' % (kind, count['free'], count['loose'], count['no']))
for kind in kinds:
    out += ['', '## `BP_BerlinRuin_%s`' % kind, '', '**Free:** ' + (', '.join('`%s`' % r['label'] for r in rows if r['to'] == kind and group(r) == 'free') or 'none')]
    loose = [r for r in rows if r['to'] == kind and group(r) == 'loose']
    if loose:
        out += ['', '| Ruin | Remove first |', '|---|---|']
        out += ['| `%s` | %s |' % (r['label'], ', '.join(name.split(' (')[0] for name, _ in r['foreign'])) for r in loose]
open(ROOT + 'Source/Docs/Environment/BerlinClimbableSwapList.md', 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
print('\n'.join(out[4:14]))
