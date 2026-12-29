"""Which wall piece stands where: wall_chain.json -> wall_places.json (system python). Beds must meet at every joint, and no piece may be seen twice in a row.
The player looks north: walls that face south get the strictest rule against repeats and all the broken pieces.
    python -B pick.py"""
import collections
import json
import math
import random

OUT = 'V:/RR_Velbert/heath/'
W = json.load(open(OUT + 'walls.json'))
BY = collections.defaultdict(list)
for n, w in W.items():
    if 'End' not in n and 'length' in w:
        BY[(int(w['length']), w['bend'])].append((n, *w['levels'], 'Broken' in n))


def seen(p):
    """1 = the face looks at the camera (south), 0 = away from it."""
    return 0.5 + 0.5 * math.sin(math.radians(p['yaw']))


def run(ps, r):
    closed = not ps[0]['first']
    best = None
    for start in (0, 1):
        beam = [(0.0, start, [])]
        for p in ps:
            nxt = []
            s = seen(p)
            for c, l, seq in beam:
                for n, a, b, broken in BY[(p['len'], p['bend'])]:
                    if a != l:
                        continue
                    k = c + r.random() * 1.2
                    for back in range(1, 9):
                        if len(seq) >= back and seq[-back] == n:
                            k += (6.0 + 6.0 * s) / back ** 1.3
                    if broken:
                        k += -3.0 + 11 * (s < 0.7) + (50 if any('Broken' in q for q in seq[-6:]) else 0) + (50 if p['first'] or p['last'] or not seq else 0)
                    nxt.append((k, b, seq + [n]))
            nxt.sort(key=lambda t: t[0])
            beam = [t for t in nxt if t[1] == 0][:60] + [t for t in nxt if t[1] == 1][:60]
        for c, l, seq in beam:
            if closed and l != start:
                continue
            if best is None or c < best[0]:
                best = (c, seq)
    return best


def loose(chain):
    """Talus in drifts along the foot, fallen blocks before it, a heap at every open end. z = the ground's own height."""
    import numpy as np
    h = np.load('V:/RR_Velbert/terrain/gen/height.npy')
    keep = json.load(open(OUT + 'keep_free.json'))
    r = random.Random(5)
    out, runs = [], collections.OrderedDict()
    for p in chain:
        runs.setdefault(p['run'], []).append(p)

    def z(x, y):
        a, b = int((50400 - x) / 100), int((y + 50400) / 100)
        return float(np.min(h[max(0, a - 1):a + 2, max(0, b - 1):b + 2])) if 0 <= a < h.shape[0] and 0 <= b < h.shape[1] else None

    def put(mesh, x, y, yaw, s, tag):
        g = z(x, y)
        if g is None or any(math.hypot(x - kx, y - ky) < kr for kx, ky, kr in keep):
            return
        out.append(dict(mesh=mesh, run=tag, kind='loose', at=[round(x, 1), round(y, 1), round(g - 4, 1)], yaw=round(yaw % 360, 1), s=round(s, 3), play=abs(x) < 30600 and abs(y) < 38100))

    TL = {'SM_VEL_Talus_a': 1000, 'SM_VEL_Talus_b': 700, 'SM_VEL_Talus_c': 1300, 'SM_VEL_Talus_d': 500}
    for k, ps in runs.items():
        wave = r.uniform(0, 6.28)
        s = 0.0
        for p in ps:
            L = p['len'] * p['scale']
            yaw, b = math.radians(p['yaw']), math.radians(p['bend'])
            drift = 0.5 + 0.5 * math.sin(s / 2600.0 + wave) + 0.25 * math.sin(s / 900.0 + 2 * wave)
            a = yaw + b / 2
            mx, my = p['x'] + math.cos(a) * L / 2, p['y'] + math.sin(a) * L / 2
            nx, ny = -math.sin(a), math.cos(a)
            if drift > 0.45 and abs(p['bend']) < 30 and p['bend'] >= 0 and not p['last']:
                m = r.choice([q for q, w in TL.items() if w <= L * 1.12])
                g = r.uniform(0.85, 1.2)
                w = TL[m] * g
                put(m, mx - math.cos(a) * w / 2 + nx * 120, my - math.sin(a) * w / 2 + ny * 120, math.degrees(a), g, k)
            if r.random() < 0.10 + 0.5 * max(0, drift - 0.3):
                m = r.choice(['Block_a', 'Block_b', 'Block_c', 'Block_c', 'Fall_b', 'Fall_c'])
                q, o = r.uniform(250, 620), r.uniform(-0.4, 0.4) * L
                put('SM_VEL_' + m, mx + math.cos(a) * o + nx * q, my + math.sin(a) * o + ny * q, r.uniform(0, 360), r.uniform(0.8, 1.15), k)
            s += L
        if ps[0]['first']:
            for p, end in ((ps[0], 0), (ps[-1], 1)):
                a = math.radians(p['yaw'] + (p['bend'] if end else 0))
                x = p['x'] + (math.cos(math.radians(p['yaw'] + p['bend'] / 2)) * p['len'] * p['scale'] if end else 0)
                y = p['y'] + (math.sin(math.radians(p['yaw'] + p['bend'] / 2)) * p['len'] * p['scale'] if end else 0)
                put('SM_VEL_Fall_a' if r.random() < 0.6 else 'SM_VEL_Fall_b', x - math.sin(a) * 210, y + math.cos(a) * 210, math.degrees(a), 1.0, k + '_end')
    json.dump(out, open(OUT + 'extra_places.json', 'w'))
    print(len(out), 'loose:', dict(collections.Counter(q['mesh'] for q in out)))


def main():
    chain = json.load(open(OUT + 'wall_chain.json'))
    runs = collections.OrderedDict()
    for p in chain:
        runs.setdefault(p['run'], []).append(p)
    res = []
    for k, ps in runs.items():
        c, seq = run(ps, random.Random(k))
        for p, n in zip(ps, seq):
            res.append(dict(mesh=n, run=k, kind=p['kind'], at=[p['x'], p['y'], p['z']], yaw=p['yaw'], sx=p['scale'], play=p['play'], first=p['first'], last=p['last']))
    json.dump(res, open(OUT + 'wall_places.json', 'w'))
    loose(chain)
    cnt = collections.Counter(q['mesh'] for q in res)
    near = min((j - i for i in range(len(res)) for j in range(i + 1, min(i + 9, len(res))) if res[i]['mesh'] == res[j]['mesh'] and res[i]['run'] == res[j]['run']), default=99)
    print(len(res), 'pieces; same piece at least', near, 'apart;', dict(cnt))


if __name__ == '__main__':
    main()
