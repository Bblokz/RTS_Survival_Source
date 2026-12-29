"""mission_compare.py <match folder>: fallen walls of a guest against the host in a mission match, where only the guest writes STATE lines.
The host's truth is its FALL lines (one per wall, with section and time); both games run on this PC, so their clocks are the same.
Rubble: the host writes no count here, so the guest's count is only compared with its own before the return."""
import re, sys
D = sys.argv[1]
SPARE = 3.0   # seconds a fall may be on its way to the guest
T = re.compile(r'^\[\d+\.\d+\.\d+-(\d+)\.(\d+)\.(\d+):(\d+)\]')
def lines(side):
    for l in open(f'{D}/{side}.log', encoding='utf-8', errors='replace'):
        m = T.match(l)
        if m: yield int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + int(m[4]) / 1000, l
falls, twice, hit = {}, 0, []
for t, l in lines('host'):
    if m := re.search(r'RTS_RUINFALL FALL house=(\S+) section=(\d+) cause=(\w+)', l):
        k = (m[1], int(m[2])); twice += k in falls; falls.setdefault(k, t)
    if re.search(r'RTS_RUINCOURT|RUINFALL COURT|capture gave up|link lost', l): hit.append(('host', l))
dumps, now, holes, leaves = [], {}, 0, []
for t, l in lines('guest'):
    if m := re.search(r'RTS_RUINFALL STATE (\S+) standing=\d+ holes=(\d+) sum=\w+ bytes=(\w*)', l):
        b = bytes.fromhex(m[3])[:3]; holes += int(m[2])
        now[m[1]] = {i for i in range(8 * len(b)) if b[i // 8] >> (i % 8) & 1}
    elif m := re.search(r'RTS_RUINFALL TOTAL (.*)', l):
        dumps.append((t, now, holes, m[1])); now, holes = {}, 0
    elif 'RTS_RUINFALL LEAVES' in l: leaves.append(t)
    if re.search(r'RTS_RUINCOURT|capture gave up|link lost', l): hit.append(('guest', l))
print(f'host: {len(falls)} walls fell in {len({h for h, _ in falls})} houses, logged twice {twice}; guest: {len(dumps)} dumps, left {len(leaves)} times')
clock = lambda t: '%02d:%02d:%02d' % (t // 3600, t % 3600 // 60, t % 60)
worst = 0; seen = 0
for t, state, holes, total in dumps:
    mine = {(h, s) for h, v in state.items() for s in v}
    must = {k for k, at in falls.items() if at < t - SPARE}; may = {k for k, at in falls.items() if at < t + SPARE}
    missing, extra = must - mine, mine - may
    back = sum(x < t for x in leaves); bad = len(missing) + len(extra); worst = max(worst, bad)
    new = back != seen; seen = back
    if bad or new or (t, total) == (dumps[-1][0], dumps[-1][3]) or any(t < x < t + 11 for x in leaves):
        print(clock(t), f'after return {back}' if back else 'first stay', f'host {len(must)} guest {len(mine)} missing {len(missing)} extra {len(extra)} holes {holes} |', total)
        for k in sorted(missing)[:5]: print('     missing on the guest', k, 'fell', clock(falls[k]))
        for k in sorted(extra)[:5]: print('     only on the guest', k, 'host later' if k in falls else 'host never')
print('worst difference', worst)
for side, l in hit: print(side, l[1:].split(': ', 1)[0][11:23], l.split(': ', 2)[-1].strip()[:230])
