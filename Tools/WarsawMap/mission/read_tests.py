"""read_tests.py <index.json>: counts of an automation run and its failures."""

import json,sys
d=json.load(open(sys.argv[1],encoding='utf-8-sig'))
print('ok',d['succeeded'],'warn',d.get('succeededWithWarnings'),'failed',d['failed'],'notrun',d['notRun'])
for t in d['tests']:
    if t['state'] not in('Success',):
        print(t['state'],t['fullTestPath'])
        for e in t.get('entries',[])[:4]:
            if e['event']['type']=='Error': print('   ',e['event']['message'][:300])
