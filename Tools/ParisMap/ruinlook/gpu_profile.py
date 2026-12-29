"""Medians of the ProfileGPU dumps of look_pair_shots.py: python gpu_profile.py <tag>   whole frame, base pass and depth pass in ms, per set and view."""
import re
import statistics as st
import sys

rows, key = {}, None
for line in open('D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/logs/shots_%s.log' % sys.argv[1], encoding='utf-8', errors='ignore'):
    m = re.search(r'RUINLOOK GPU (\w+) ?(\S*)', line)
    if m:
        key = None if m.group(1) == 'end' else (m.group(2), m.group(1))
    elif key:
        m = re.search(r'%\s*([\d.]+)ms\s+(Frame \d+|BasePass\b|Nanite::BasePass\b|PrePass|ShadowDepths\b)', line)
        if m:
            rows.setdefault(key, {}).setdefault(m.group(2).split(' ')[0], []).append(float(m.group(1)))
for k in sorted(rows):
    print('%-16s %-7s' % k, '  '.join('%s %.2f (%.2f-%.2f, n%d)' % (n, st.median(v), min(v), max(v), len(v)) for n, v in rows[k].items()))
