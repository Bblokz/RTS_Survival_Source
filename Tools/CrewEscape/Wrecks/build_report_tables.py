"""Prints the data tables for REPORT.md (counts, exceptions, size classes, shared meshes, plan status).
python build_report_tables.py > Saved/CrewEscape/Wrecks/report_tables.md"""
import json
from collections import defaultdict

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
inv = json.load(open(ROOT + 'inventory.json'))
index = json.load(open(ROOT + 'plans/_index.json'))

print('## Counts\n')
for key, value in inv['counts'].items():
    print('- %s: %s' % (key, value))
planned = {k: v for k, v in index.items() if 'error' not in v}
print('- planned meshes (plan files): %d' % len(planned))
print('- planned meshes with validator notes: %d' % sum(1 for v in planned.values() if v.get('problems')))
print('- plan errors (no plan written): %d' % sum(1 for v in index.values() if 'error' in v))
print('- sockets planned in total: %d' % sum(v.get('sockets', 0) for v in planned.values()))
print('- flagged plans (do not apply yet): %d' % sum(1 for v in planned.values() if v.get('flag')))
kinds = {}
for name in planned:
    for p in json.load(open(ROOT + 'plans/%s.json' % name)):
        kinds[p['kind']] = kinds.get(p['kind'], 0) + 1
print('- sockets per kind: ' + ', '.join('%s %d' % kv for kv in sorted(kinds.items())))

print('\n## Size classes (proposed)\n')
by_size = defaultdict(list)
for entry in inv['subtypes']:
    by_size[entry['size_class']].append(entry['subtype'].replace('Tank_', '').replace('Nomadic_', 'Nomadic '))
for size in ('VerySmall', 'Light', 'Medium', 'Heavy', 'SpecialHeavy', 'None'):
    print('- **%s** (%d): %s' % (size, len(by_size[size]), ', '.join(sorted(by_size[size]))))
notes = [(e['subtype'], e['size_note']) for e in inv['subtypes'] if e.get('size_note')]
if notes:
    print('\nJudgement calls: ' + '; '.join('%s: %s' % n for n in notes))

print('\n## Meshes referenced outside wreck BPs\n')
for mesh in inv['unique_meshes']:
    refs = mesh['non_wreck_referencers']
    if not refs:
        continue
    tag = '**LIVE VEHICLE**' if mesh['shared_with_live_vehicle'] else ''
    print('- %s %s: %s' % (mesh['name'], tag, ', '.join('%s (%s)' % (r['package'].split('/')[-1], r['kind'])
                                                        for r in refs)))

print('\n## Plan status per mesh\n')
print('| mesh | family | sockets | review | flag (do not apply) | validator notes |')
print('| --- | --- | --- | --- | --- | --- |')
for name in sorted(index):
    v = index[name]
    print('| %s | %s | %s | %s | %s | %s |' % (name, v.get('family') or 'manual', v.get('sockets', '-'),
                                              v.get('review', '-'), v.get('flag') or '',
                                              v.get('error') or '; '.join(v.get('problems', [])) or 'ok'))
