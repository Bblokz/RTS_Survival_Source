"""Reads a lr_voice_budget.py log: voices playing / dropped per ListWaves sample, plus what plays at the peak."""
import collections
import re
import sys

lines = open(sys.argv[1], encoding='utf-8', errors='replace').read().splitlines()
samples, cur, first = [], [], None
for line in lines:
    m = re.search(r'\]\s*(\d+)\.\s+(Yes| No)\s+([\d.]+)\s+([\d.]+)\s+(\S+)\s+(\S+)', line)
    if m:
        if first is None:
            first = int(m.group(1))
        cur.append((float(m.group(3)), float(m.group(4)), m.group(5).split('.')[-1], m.group(6)))
        continue
    t = re.search(r'\]Total: (\d+)', line)
    if t:
        samples.append((int(t.group(1)), first or 0, cur))
        cur, first = [], None
if not samples:
    sys.exit('no ListWaves samples found')
active = [s[0] for s in samples]
dropped = [s[1] for s in samples]
print('samples %d  active: peak %d mean %.1f  dropped: peak %d, samples with drops %d'
      % (len(samples), max(active), sum(active) / len(active), max(dropped), sum(1 for d in dropped if d)))
print('active per sample:', active)
print('dropped per sample:', dropped)
peak = max(samples, key=lambda s: s[0] + s[1])
print('\nat the peak sample (%d playing, %d dropped), by wave:' % (peak[0], peak[1]))
for wave, n in collections.Counter(w for _, _, w, _ in peak[2]).most_common(40):
    print('  %3d  %s' % (n, wave))
old = [(pt, w) for s in samples for pt, _, w, _ in s[2] if pt > 15]
print('\nvoices older than 15 s (loops, or audio clock lag):', len(old), collections.Counter(w for _, w in old).most_common(8))
