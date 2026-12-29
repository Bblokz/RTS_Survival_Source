"""Round 6: closes the ravines behind the border with a head wall. wall_places.json + wall_line.json -> wall_places_e6.json, wall_line_r6.json, ends6.png
Inside |x| < 31000 nothing changes. Unreal axes, cm; the low side lies to the right of the walk (+Y of a piece)."""
import json, math, sys, itertools
import numpy as np
sys.dont_write_bytecode = True
OUT = 'V:/RR_Velbert/heath/'
PL = json.load(open(OUT + 'wall_places.json'))
LINE = json.load(open(OUT + 'wall_line.json'))
CH = json.load(open(OUT + 'wall_chain.json'))
W = json.load(open(OUT + 'walls.json'))
HEAD_X = 31700


def end(x, y, yaw, L, bend):
    a = math.radians(yaw)
    b = math.radians(bend)
    lx, ly = (L / b * math.sin(b), L / b * (1 - math.cos(b))) if b else (L, 0)
    return x + lx * math.cos(a) - ly * math.sin(a), y + lx * math.sin(a) + ly * math.cos(a), yaw + bend


def piece_end(p):
    w = W[p['mesh']]
    return end(p['at'][0], p['at'][1], p['yaw'], w['length'] * p['sx'], w['bend'])


runs = {}
for i, p in enumerate(PL):
    p['i'] = i
    runs.setdefault(p['run'], []).append(p)
MOUTH = [('ravine1_4', 6, 'ravine1_3', 2), ('ravine2_4', 5, 'ravine2_3', 2), ('ravine1_0', 14, 'ravine1_7', 2), ('ravine2_0', 20, 'ravine2_7', 2)]      # outward run and its last kept piece, inward run and its first kept piece
STR = {k: [n for n, w in W.items() if '_Wall_S%d_' % k in n and 'Broken' not in n] for k in (12, 9, 6)}
CORNER = ([45, 45], [45, 22.5, 22.5], [22.5, 45, 22.5], [22.5, 22.5, 45], [45, 22.5], [22.5, 45])
wrap = lambda a: (a + 180) % 360 - 180      # noqa: E731


def close(A, B, seq):
    """Kinks at the joints and one common scale that lead from A to B; least squares by Newton steps."""
    n = len(seq)
    t = np.zeros(n + 2)                                          # n + 1 joints, scale - 1

    def go(t):
        x, y, h = A
        for (L, b), k in zip(seq, t):
            x, y, h = end(x, y, h + k, L * 100 * (1 + t[-1]), b)
        return np.array([(x - B[0]) / 100, (y - B[1]) / 100, wrap(h + t[n] - B[2])])
    D = np.diag([1.0] * (n + 1) + [0.035 ** 2 / 4.0 ** 2 * 1.0])     # 3.5 % of length costs as much as 4 degrees
    for _ in range(12):
        f = go(t)
        J = np.stack([(go(t + e) - f) / 1e-4 for e in np.eye(n + 2) * 1e-4], 1)
        full = f - J @ t
        t = -D @ J.T @ np.linalg.solve(J @ D @ J.T, full)
    return t, float(np.abs(go(t)).max())


def names(seq, l0, l1, before, after, south):
    """Shapes whose beds meet; no shape twice, none that its neighbours have."""
    best = []

    def rec(i, l, got):
        if best or i == len(seq):
            if i == len(seq) and l == l1 and not best:
                best.extend(got)
            return
        L, b = seq[i]
        c = STR[L] if not b else [n for n in W if '_Wall_In%d_' % int(b) in n]
        for n in sorted(c, key=lambda n: (hash_(n) % 97)):
            if W[n]['levels'][0] == l and n not in got[-3:] and n not in before and n not in after:
                rec(i + 1, W[n]['levels'][1], got + [n])
    rec(0, l0, [])
    return best


hash_ = lambda n: sum(ord(c) * (i + 3) for i, c in enumerate(n))      # noqa: E731

if __name__ == '__main__':
    line = {r['id']: r for r in LINE['runs']}
    drop, extra, gone = set(), [], set()
    for ro, last, ri, first in MOUTH:
        best = None
        for la, fi in itertools.product((last, last - 1, last + 1), (first, first - 1, first + 1)):
            a, b = runs[ro][la], runs[ri][fi]
            A, B = piece_end(a), (b['at'][0], b['at'][1], b['yaw'])
            if abs(A[0]) < 30500 or abs(B[0]) < 30500:            # joints stay outside the play area, with 5 m to spare
                continue
            for pre, c1, mid, c2, post in itertools.product(([], [6], [9]), CORNER, ([], [6], [9], [12], [6, 6], [9, 6]), CORNER, ([], [6], [9])):
                seq = [(L, 0) for L in pre] + [(8, b_) if b_ else (9, 0) for b_ in c1] + [(L, 0) for L in mid] + [(8, b_) if b_ else (9, 0) for b_ in c2] + [(L, 0) for L in post]
                t, e = close(A, B, seq)
                if e > 0.01 or abs(t[-1]) > 0.06 or np.abs(t[:-1]).max() > 11:
                    continue
                c = float((t[:-1] ** 2).sum()) + (t[-1] / 0.035 * 4) ** 2 + 4 * len(seq)
                x, y, h = A
                far = 0
                for (L, b_), k in zip(seq, t):
                    x, y, h = end(x, y, h + k, L * 100 * (1 + t[-1]), b_)
                    far = max(far, abs(x))
                c += 2.2 * max(0, (far - 31300) / 100) ** 1.5
                if best is None or c < best[0]:
                    nm = names(seq, W[a['mesh']]['levels'][1], W[b['mesh']]['levels'][0], [a['mesh']], [b['mesh']], A[0] > 0)
                    if nm:
                        best = (c, la, fi, seq, t, nm, A)
        c, la, fi, seq, t, nm, (x, y, h) = best
        new = []
        for (L, bend), k, n in zip(seq, t, nm):
            h += k
            p = dict(mesh=n, run=ro, kind='ravine', at=[round(x, 1), round(y, 1), 0.0], yaw=round(h % 360, 2), sx=round(1 + t[-1], 4), play=False, first=False, last=False)
            new.append(p)
            x, y, h = end(x, y, h, L * 100 * (1 + t[-1]), bend)
        keep_o, keep_i = runs[ro][:la + 1], runs[ri][fi:]
        gone |= {p['i'] for p in runs[ro][la + 1:] + runs[ri][:fi]}
        extra += new
        far = max(abs(p['at'][0]) for p in new)
        print(ro, '->', ri, 'keeps', la + 1, 'and from', fi, [n[12:] for n in nm], 'kinks', np.round(t[:-1], 1), 'scale %.3f' % (1 + t[-1]), 'lip at most x', round(far))
        lip = line[ro]['lip'][:(la + 1) * 5]
        for p in new:
            for i in range(5):
                w = W[p['mesh']]
                q = end(p['at'][0], p['at'][1], p['yaw'], w['length'] * p['sx'] * i / 4, w['bend'] * i / 4)
                lip.append([round(q[0], 1), round(q[1], 1), 0.0])
        line[ro] = dict(line[ro], lip=lip + line[ri]['lip'][fi * 5:])
        drop.add(ri)
        for p in keep_i:
            p['run'] = ro
    assert all(len(r['lip']) == 5 * len(runs[k]) for k, r in {q['id']: q for q in LINE['runs']}.items())
    json.dump(dict(LINE, runs=[line[r['id']] for r in LINE['runs'] if r['id'] not in drop]), open(OUT + 'wall_line_r6.json', 'w'))
    out = [p for p in PL if p['i'] not in gone] + extra
    json.dump([{k: v for k, v in p.items() if k != 'i'} for p in out], open(OUT + 'wall_places_e6.json', 'w'))
    json.dump(sorted(gone), open(OUT + 'ends6_gone.json', 'w'))
    old = {tuple(q) for r in LINE['runs'] for q in r['lip'] if abs(q[0]) < 30500}
    now = {tuple(q) for r in line.values() if r['id'] not in drop for q in r['lip'] if abs(q[0]) < 30500}
    print('lip points inside x 30500 the same:', old == now, len(old), 'pieces', len(PL), '->', len(out), 'gone', len(gone), 'new', len(extra))
    lay = json.load(open('D:/UE5Projects/RTS_Survival/MapDesigner/MissionIdeas/decoy/decoy_C.layout.json'))
    from shapely.geometry import LineString
    for q in lay['paths']:
        if q['kind'] == 'rail':
            r = LineString(q['points'])
            d = min(r.distance(LineString([v[:2] for v in line[m[0]]['lip'] if abs(v[0]) > 30500][:200])) for m in MOUTH)
            print('rail', q.get('id'), 'nearest new lip', round(d / 100, 1), 'm')
