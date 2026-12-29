"""Round 7: the tested drafts become the live lists of the packages Village and Camps. Refuses when a draft is not the one that was tested (r7/approved.json) or when a class is not on the disk.
    python r7_lists.py --approve     writes down the hashes of the present drafts
    python r7_lists.py --check       only asks whether the drafts are the approved ones
    python r7_lists.py               installs; the lists of round 6 are in before_r7"""
import hashlib
import json
import os
import shutil
import sys

V = 'V:/RR_Velbert/'
F = ['village/%splacement.json', 'camps/%splacement.json']
OK = V + 'village/r7/approved.json'
md5 = {f: hashlib.md5(open(V + f % 'draft_', 'rb').read()).hexdigest() for f in F}
if '--approve' in sys.argv:
    json.dump(md5, open(OK, 'w'), indent=1)
    print('approved', md5)
    sys.exit()
if not os.path.exists(OK) or json.load(open(OK)) != md5:
    sys.exit('the drafts are not the approved ones, nothing done')
if '--check' in sys.argv:
    sys.exit()
for f in F:
    for a in json.load(open(V + f % 'draft_'))['actors']:
        p = 'D:/UE5Projects/RTS_Survival/Content' + a['class'].split('.')[0][5:] + '.uasset'
        if not os.path.exists(p):
            sys.exit('missing class ' + p)
for f in F:
    shutil.copyfile(V + f % 'draft_', V + f % '')
    print('installed', f % '', len(json.load(open(V + f % ''))['actors']), 'actors')
