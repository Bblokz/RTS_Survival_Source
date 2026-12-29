"""tank_duel.py <show folder> : shells through gaps with the old and the new aim, from the RTS_RUINTANK END lines of a -RTSRuinFall=Tank game.
Then, from the RTS_RUINTANK SHELL and RTS_RUINFALL HIT lines: where the shells ended, and shells and hits until the first wall fell.
Shells are counted where they land: the SHOT lines watch the magazine and miss some."""
import collections, re, sys
total = collections.defaultdict(lambda: [0, 0, 0, 0, 0]); lines = 0
for l in open(sys.argv[1] + '/game.log', encoding='utf-8', errors='replace'):
    m = re.search(r'RTS_RUINTANK END (\S+) aim=(\w+) why=(\w+) minute=(\d+)/(\d+) all=(\d+)/(\d+) (.*)', l)
    if not m: continue
    lines += 1; print(*m.groups()[:3], f'first minute {m[4]} of {m[5]}, all {m[6]} of {m[7]}', m[8])
    t = total[m[2]]
    for i in range(4): t[i] += int(m[4 + i])
    t[4] += m[3] == 'down'
for aim, t in sorted(total.items()):
    print(f'{aim} aim: through a gap {t[0]} of {t[1]} shells in the first minute, {t[2]} of {t[3]} in all; houses down: {t[4]}')
# ---- where every shell ended
ends = collections.defaultdict(collections.Counter); hits = collections.defaultdict(lambda: {'shells': 0, 'hits': 0, 'first': None}); aims = {}
for l in open(sys.argv[1] + '/game.log', encoding='utf-8', errors='replace'):
    if m := re.search(r'RTS_RUINTANK SHOT (\S+) aim=(\w+) t=(\d+)', l):
        aims[m[1]] = m[2]; hits[m[1]]['t'] = int(m[3])
    elif m := re.search(r'RTS_RUINFALL HIT house=(\S+)', l): hits[m[1]]['hits'] += 1
    elif m := re.search(r'EVENT \w+ (\S+) section=', l):
        h = hits[m[1]]; h['first'] = h['first'] or [h['shells'], h['hits'], h.get('t'), int(re.match(r'\[[^\]]*\]\[ *(\d+)\]', l)[1])]
    elif m := re.search(r'RTS_RUINTANK SHELL (\S+) aim=(\w+) t=(\S+) what=(\w+) meets=(\S+) part=(\S+) .* off=(\S+)', l):
        what = m[4] if m[4] != 'other' else re.sub(r'_C?_?\d+$|_UAID.*', '', m[5]) + '/' + re.sub(r'_?\d+$', '', m[6])
        ends[m[2]][what] += 1; h = hits[m[1]]; h['shells'] += 1
        # the line of the shell that did it comes up to 3 frames after the fall
        if h['first'] and (int(re.match(r'\[[^\]]*\]\[ *(\d+)\]', l)[1]) - h['first'][3]) % 1000 <= 3: h['first'][0] += 1
for aim, c in sorted(ends.items()): print(aim, 'aim, shells ended at:', ', '.join(f'{k} {n}' for k, n in c.most_common(12)))
for house, aim in sorted(aims.items()):
    h = hits[house]; print(house, aim, 'shells', h['shells'], 'hits', h['hits'], 'until the first wall (shells, hits, seconds):', h['first'] and tuple(h['first'][:3]))
sys.exit(0 if lines else 1)
