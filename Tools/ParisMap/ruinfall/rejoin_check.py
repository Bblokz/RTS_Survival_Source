"""rejoin_check.py <match folder>: does a guest that came back see the ruins of the host? (run_match.sh with CASE=Return)
Compares only what the guest logged in its LAST world with what the host logged at the same time."""
import re
import sys

D = sys.argv[1]
CLOCK = re.compile(r'^\[\d+\.\d+\.\d+-(\d+)\.(\d+)\.(\d+):(\d+)\]')


def read(side):
    """Dumps of the ruins: time, walls of each house, and the last line of the things that hang on them."""
    dumps, now, starts, held = [], {}, [], ''
    for line in open('%s/%s.log' % (D, side), encoding='utf-8', errors='replace'):
        c = CLOCK.match(line)
        if not c:
            continue
        t = int(c[1]) * 3600 + int(c[2]) * 60 + int(c[3]) + int(c[4]) / 1000
        if 'RTS_RUINFALL COST %s_0 ' % side in line:
            starts.append(t)
        m = re.search(r'RTS_RUINFALL (STATE|HELD|HANGING|TOTAL|EVENT|DOWN) (.*)', line)
        if not m:
            continue
        if m[1] == 'STATE':
            now[m[2].split()[0]] = re.sub(r' (sum|bytes)=\w+', '', m[2])
        elif m[1] == 'DOWN':
            now['DOWN ' + m[2].split()[0]] = m[2]
        elif m[1] == 'HELD':
            held = m[2]
        elif m[1] == 'TOTAL':
            dumps.append((t, now, held, m[2]))
            now = {}
    return dumps, starts


h, hs = read('host')
g, gs = read('guest')
print('worlds of the guest: %d, last one began at %s; host began at %s' % (len(gs), gs[-1:] , hs[-1:]))
if len(gs) < 2:
    sys.exit('THE GUEST DID NOT COME BACK: nothing to compare')
bad = 0
for k, start in enumerate(gs[1:], 1):
    end = gs[k + 1] if k + 1 < len(gs) else 1e9
    mine = [d for d in g if start < d[0] < end]
    print('\n=== return %d at %.0f: %d dumps' % (k, start, len(mine)))
    bad += not mine
    for t, walls, held, total in (mine[:3] + mine[-3:] if len(mine) > 6 else mine):
        t2, walls2, held2, total2 = min(h, key=lambda d: abs(d[0] - t))
        down, down2 = ({k: v for k, v in w.items() if k.startswith('DOWN')} for w in (walls, walls2))
        good = [k for k, v in down.items() if 'alive=0' in v and 'readable=1' in v]
        print('    wholly down: guest %d (dead record readable on %d), host %d, same houses %s' % (len(down), len(good), len(down2), set(down) == set(down2)))
        walls, walls2 = ({k: v for k, v in w.items() if not k.startswith('DOWN')} for w in (walls, walls2))
        wrong = [n for n in set(walls) | set(walls2) if walls.get(n) != walls2.get(n)]
        print('guest %.0f s after its return, host dump %.1f s apart: houses %d / %d, differ %d' % (t - start, t2 - t, len(walls), len(walls2), len(wrong)))
        print('    things guest: %s | host: %s' % (held, held2))
        print('    guest %s\n    host  %s' % (total, total2))
        for n in wrong[:8]:
            print('    ', walls2.get(n), '| guest', walls.get(n))
# the check of the game itself, and how long each step of a return took
for side in ('guest', 'host'):
    for line in open('%s/%s.log' % (D, side), encoding='utf-8', errors='replace'):
        if re.search(r'RTS_RUINFALL LEAVES|link lost|capture gave up|RTS_RUINFALL (?:THERE|CREW)|RTS_CREW (?:squad|abort|roll)|LIVE snapshot|LIVE replica|status=repair|LIVE .*(ready|complete|barrier|commit)', line):
            print(side, line[12:24], line.split(': ', 2)[-1].strip()[:420])
sys.exit(1 if bad else 0)
