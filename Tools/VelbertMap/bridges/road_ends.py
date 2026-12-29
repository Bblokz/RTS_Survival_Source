"""python road_ends.py : new centre line of the high road at the east ends of hb1 and hb2 (straight off the deck, then back to the old line) -> V:/RR_Velbert/bridges/r7/road_ends.json, for `terrain`."""
import json, math
import numpy as np
import brg_plan as P
road = np.array(json.load(open('V:/RR_Velbert/terrain/gen/Ger_Velbert_layout.json'))['roads']['high_road']['points'], float)
out = {}
for b in ('hb1', 'hb2'):
    c, yaw, L = P.frame(b); k, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    d = (road - c) / 100
    s, v = d[:, 0] * k + d[:, 1] * q, -d[:, 0] * q + d[:, 1] * k
    near = np.hypot(*(d.T)).argmin(); ok = np.arange(len(s)) >= near
    best = None
    A = np.array([L / 2 + 9.0, 0.0])                                     # straight until 9 m past the deck (my loose setts end at about 7)
    for j in range(near, min(near + 90, len(s) - 2)):
        if s[j] < A[0] + 25: continue
        B = np.array([s[j], v[j]]); t1 = np.array([s[j + 1] - s[j - 1], v[j + 1] - v[j - 1]]); t1 /= np.hypot(*t1)
        D = np.hypot(*(B - A))
        for m in (0.8, 1.0, 1.2):
            u = np.linspace(0, 1, 60)[:, None]; T0, T1 = np.array([1, 0]) * D * m, t1 * D * m
            C = (2*u**3-3*u**2+1)*A + (u**3-2*u**2+u)*T0 + (-2*u**3+3*u**2)*B + (u**3-u**2)*T1
            g = np.gradient(C, axis=0); h = np.unwrap(np.arctan2(g[:, 1], g[:, 0])); r = 1 / max(1e-6, np.abs(np.gradient(h) / np.hypot(*g.T)).max())
            if r > 45 and (best is None): best = (j, r, math.degrees(np.abs(h).max()), C)
        if best: break
    j, r, turn, C = best
    old = np.stack([s, v], 1)[near:j + 1]
    away = max(min(math.dist(p, o) for o in old) for p in C)
    pts = [P.at(b, x, y) for x, y in [(z, 0.0) for z in np.arange(0, A[0], 2.5)] + [tuple(p) for p in C[::3]] + [tuple(C[-1])]]
    out[b] = {'from_road_point': int(near), 'to_road_point': int(j), 'points': pts, 'smallest_radius_m': round(r), 'largest_turn_deg': round(turn, 1), 'furthest_from_old_line_m': round(away, 1)}
    print(b, {x: y for x, y in out[b].items() if x != 'points'}, 'off axis at deck end now: %.1f m' % np.interp(L / 2, s[near:], v[near:]), len(pts), pts[-1])
json.dump(out, open('V:/RR_Velbert/bridges/r7/road_ends.json', 'w'), indent=1)
