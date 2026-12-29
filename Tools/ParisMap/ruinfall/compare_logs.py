"""compare_logs.py <folder with host.log and guest.log>: the RTS_RUINFALL lines of both sides, side by side."""
import re
import sys
from collections import OrderedDict

D = sys.argv[1]


def read(side):
    out = dict(events=[], state=OrderedDict(), rows=[], bad=[])
    for line in open('%s/%s.log' % (D, side), encoding='utf-8', errors='replace'):
        if re.search(r'Fatal error|Assertion failed|Ensure condition|has sections but|OBJ_UNRESOLVED|not in this map', line):
            out['bad'].append(line.strip()[:220])
        m = re.search(r'RTS_RUINFALL (\w+) (.*)', line)
        if not m:
            continue
        if m[1] == 'EVENT':
            out['events'].append(re.sub(r' silent=\d', '', m[2]))
        elif m[1] == 'STATE':
            out['state'][m[2].split()[0]] = m[2]
        else:
            out['rows'].append(m[1] + ' ' + m[2])
    return out


h, g = read('host'), read('guest')
key = lambda e: tuple(e.split()[:3])                                # noqa: E731
he, ge = {key(e): e for e in h['events']}, {key(e): e for e in g['events']}
far = 0
for k, e in he.items():
    a, b = (re.search(r'lies=(-?\d+),(-?\d+),(-?\d+)', x) for x in (e, ge.get(k, '')))
    if a and b:
        far = max(far, max(abs(int(a[i]) - int(b[i])) for i in (1, 2, 3)))
print('EVENTS host %d guest %d, missing on the guest %d, only on the guest %d, landing places differ by at most %d cm' % (
    len(he), len(ge), len(set(he) - set(ge)), len(set(ge) - set(he)), far))
for k in list(set(he) - set(ge))[:8]:
    print('   missing', he[k])
diff = [n for n in h['state'] if h['state'][n] != g['state'].get(n)]
walls = lambda t: re.sub(r' (sum|bytes)=\w+', '', t or '')                      # noqa: E731
wrong = [n for n in h['state'] if walls(h['state'][n]) != walls(g['state'].get(n))]
print('STATES host %d guest %d: walls or number of holes differ %d, bytes differ %d' % (
    len(h['state']), len(g['state']), len(wrong), len(diff)))


def holes(line):
    """The holes of NetPackState: 3 bytes mask of fallen sections, 2 per fall, count, 7 per hole (cm, cm, cm, radius / 2)."""
    m = re.search(r'bytes=(\w+)', line or '')
    if not m:
        return None
    b = bytes.fromhex(m[1])
    at = 3 + 2 * sum(bin(x).count('1') for x in b[:3])
    return b[:at], [[int.from_bytes(b[at + 1 + 7 * i + 2 * k:at + 3 + 7 * i + 2 * k], 'little', signed=True) for k in range(3)]
                    + [2 * b[at + 7 + 7 * i]] for i in range(b[at])]


pairs = [(n, holes(h['state'][n]), holes(g['state'].get(n))) for n in h['state']]
if any(a and b for _, a, b in pairs):
    odd = [n for n, a, b in pairs if not a or not b or a[0] != b[0] or len(a[1]) != len(b[1])]
    off = max([abs(x - y) for n, a, b in pairs if n not in odd for p, q in zip(a[1], b[1]) for x, y in zip(p, q)] or [0])
    print('BYTES: falls or number of holes differ in %d houses %s; the farthest hole is %d cm off' % (len(odd), odd[:6], off))
for n in wrong[:8]:
    print('   ', h['state'][n], '|', g['state'].get(n))
for side, d in (('host', h), ('guest', g)):
    for r in d['rows']:
        if not r.startswith('TOTAL') or r == [x for x in d['rows'] if x.startswith('TOTAL')][-1]:
            print(side, r)
    for b in d['bad'][:12]:
        print(side, 'BAD', b)
