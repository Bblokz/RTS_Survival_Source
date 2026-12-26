"""Simulates the cloth and cable of the vertex animation textures.   python sims.py [name ...]  ->  Saved/Warsaw/livingcity/sims/<name>.npz + .json

npz: frames (480, n, 3) metres, tris, uv (n, 2) in the atlas cell (0..1, v down), cells (n, cell name). json: seconds and strength of contacts,
which sounds.py plays. The Blender generator puts the static parts round them."""
import json, math, os, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vat

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/sims/"
LOOP = 24.0


def grid_uv(rows, cols, s=(0.0, 1.0), v=(0.0, 1.0)):
    return np.array([(s[0] + (s[1] - s[0]) * c / cols, v[0] + (v[1] - v[0]) * r / rows) for r in range(rows + 1) for c in range(cols + 1)])


def peaks(series, least, gap=0.35):
    s = np.asarray(series, float); k = int(gap * vat.FPS); n = len(s); top = s.max() + 1e-9
    return [(round(i / vat.FPS, 3), round(float(s[i] / top), 3)) for i in range(n) if s[i] > least * top and s[i] >= max(s[(i + d) % n] for d in range(-k, k + 1))]


def save(name, frames, tris, uv, cells, **events):
    os.makedirs(OUT, exist_ok=True)
    seam = float(np.linalg.norm(frames[0] - frames[-1], axis=1).max()); step = float(np.linalg.norm(np.diff(frames, axis=0), axis=2).max())
    np.savez_compressed(OUT + name + ".npz", frames=frames.astype("f4"), tris=np.asarray(tris), uv=np.asarray(uv), cells=np.array(cells))
    speed = np.linalg.norm(np.diff(frames, axis=0, append=frames[:1]), axis=2).mean(1) * vat.FPS
    json.dump(dict(events, speed=[round(float(v), 3) for v in speed], seam_m=seam, largest_step_m=step), open(OUT + name + ".json", "w"))
    lo, hi = frames.min((0, 1)), frames.max((0, 1))
    print("%-14s verts %4d  seam %.3f m (largest step %.3f)  mean speed %.2f..%.2f m/s  box %s %s  events %s" % (
        name, frames.shape[1], seam, step, speed.min(), speed.max(), np.round(lo, 2), np.round(hi, 2), {k: len(v) for k, v in events.items()}), flush=True)


def turn_slaps(frames, least=0.45):
    """Cloth cracks where it turns round hardest."""
    v = np.diff(frames, axis=0, append=frames[:1]); a = np.linalg.norm(np.diff(v, axis=0, append=v[:1]), axis=2).mean(1)
    return peaks(a, least)


# (cell, width, height, rows, cols, middle along the line)
WASH = (("linen", 1.75, 1.55, 8, 8, -2.95), ("shirt", 0.85, 0.95, 6, 6, -1.35), ("ticking", 0.80, 1.10, 6, 5, -0.35), ("shirt", 0.80, 0.90, 6, 6, 0.65), ("linen", 1.60, 1.35, 7, 8, 2.15))


def line_at(y, t, half=4.0, sag=0.30, phase=0.0):
    """The line: hangs, sways and is pressed out by the wind. +X is the way the wind blows."""
    u = 2 * math.pi * t / LOOP; w = 1 - (y / half) ** 2
    a = 0.16 + 0.10 * math.sin(3 * u + phase) + 0.05 * math.sin(7 * u + 1.0 + phase)
    return np.stack([a * w, y, -sag * w + 0.04 * w * math.sin(5 * u + 2.0)], -1)


def washing_line():
    X, E, TR, UV, CE, pins, at0 = [], [], [], [], [], [], 0
    for cell, W, H, R, C, mid in WASH:
        def p(r, c, W=W, H=H, mid=mid):
            top = line_at(np.array([mid + (c - 0.5) * W]), 0.0)[0]
            return (top[0] + 0.25 * r * H, top[1], top[2] - 0.96 * r * H)
        x, e, t, at = vat.grid(R, C, p, (H, W), bend=0.04)
        X += x; E += [(i + at0, j + at0, d, k, o) for i, j, d, k, o in e]; TR += [tuple(q + at0 for q in tri) for tri in t]
        UV += list(grid_uv(R, C)); CE += [cell] * len(x)
        pins += [(at0 + at(0, c), mid + (c / C - 0.5) * W) for c in range(C + 1)]; at0 += len(x)
    idx, ys = np.array([q[0] for q in pins]), np.array([q[1] for q in pins])
    b = vat.Body(X, E, TR, mass=0.0075, pinned=idx)
    w = vat.Wind(LOOP, (0.92, 0.38, 0.05), 2.5, ((1, 1.0, 0.4), (3, 1.5, 1.2), (7, 1.1, 0.0), (12, 0.6, 2.0)), eddy=2.2, seed=21, kicks=((4.2, 3.5), (10.8, 4.5), (17.9, 4.0)), kick_width=0.7)

    def hook(body, t): body.x[idx] = line_at(ys, t); body.v[idx] = 0
    f, _h = vat.run(b, w, LOOP, damp=0.7, hook=hook)
    save("WashingLine", f, TR, UV, CE, slaps=turn_slaps(f), kicks=[4.2, 10.8, 17.9])


def theatre_curtain():
    """Two drapes on a batten 7 m up: the left one hangs by five hooks, the right one is a strip. Hits the boards at z -6.6."""
    X, E, TR, UV, CE, pins, at0 = [], [], [], [], [], [], 0
    for W, H, R, C, mid, held, s in ((3.4, 6.7, 20, 10, -1.9, (0, 1, 3, 5, 6, 7), (0.0, 1.0)), (1.5, 5.2, 16, 5, 2.4, (0, 2, 4, 5), (0.35, 0.8))):
        x, e, t, at = vat.grid(R, C, lambda r, c: (0.10 + 0.10 * math.sin(14 * c), mid + (c - 0.5) * W * 0.94, -0.97 * r * H), (H, W), bend=0.04)
        X += x; E += [(i + at0, j + at0, d, k, o) for i, j, d, k, o in e]; TR += [tuple(q + at0 for q in tri) for tri in t]
        UV += list(grid_uv(R, C, s)); CE += ["velvet"] * len(x); pins += [at0 + at(0, c) for c in held]; at0 += len(x)
    b = vat.Body(X, E, TR, mass=0.19, pinned=pins)
    kicks = ((3.1, 3.2), (9.6, 4.4), (15.8, 3.4), (20.4, 3.8))
    w = vat.Wind(LOOP, (0.85, 0.50, 0.05), 2.3, ((1, 1.0, 0.0), (2, 1.2, 1.0), (5, 1.1, 2.0)), eddy=1.8, seed=23, kicks=kicks, kick_width=1.0)
    f, _h = vat.run(b, w, LOOP, planes=((2, 1, -6.62, None),), damp=0.8)
    save("TheatreCurtain", f, TR, UV, CE, slaps=turn_slaps(f, 0.5), kicks=[k[0] for k in kicks])


ARCS = (0.9, 1.2, 4.1, 4.35, 4.9, 8.8, 12.6, 12.95, 13.6, 17.2, 17.5, 21.3)
POLE_FOOT, POLE_LEN = np.array([-1.95, -1.2, 2.10]), 4.6         # on the roof edge of the tipped tram, Unreal-free Blender axes, metres


def pole_tip(t):
    """The trolley pole on its spring: sways, and jumps when it arcs. (..., 3)"""
    u = 2 * np.pi * np.asarray(t, float) / LOOP
    pitch = np.radians(52 + 2.2 * np.sin(4 * u) + 1.1 * np.sin(9 * u + 1.0)); yaw = np.radians(18 + 3.0 * np.sin(3 * u + 0.6))
    for q in ARCS:
        d = np.mod(np.asarray(t, float) - q, LOOP); k = np.where(d < 3.0, np.exp(-4.5 * d) * np.sin(24 * d), 0.0); pitch = pitch + np.radians(5.0) * k; yaw = yaw + np.radians(2.5) * k
    return POLE_FOOT + POLE_LEN * np.stack([np.cos(pitch) * np.cos(yaw), np.cos(pitch) * np.sin(yaw), np.sin(pitch)], -1)


def trolley_arc():
    """The torn overhead wire: from a wall hook, over the wheel of the trolley pole, down to the ground, where the end drags."""
    N, over = 36, 20; tip = pole_tip(0.0); hook = np.array([6.6, 4.6, 6.9]); down = np.array([tip[0] + 1.9, tip[1] - 0.9, 0.05])
    a = [hook + (tip - hook) * k / over - np.array([0, 0, 1.3]) * math.sin(math.pi * k / over) for k in range(over)]
    b = [tip + (down - tip) * k / (N - over) for k in range(N - over + 1)]; x = np.array(a + b); e = [(k, k + 1, float(np.linalg.norm(x[k + 1] - x[k])) * 1.01, 1.0, 0) for k in range(N)]
    e += [(k, k + 2, float(np.linalg.norm(x[k + 2] - x[k])), 0.10, 0) for k in range(N - 1)]
    body = vat.Body(x, e, [], mass=0.22, pinned=[0, over]); w = vat.Wind(LOOP, (0.7, 0.6, 0.0), 1.2, ((2, 1.0, 0.0), (5, 1.0, 1.0)), eddy=2.0, seed=25); rng = np.random.default_rng(6); side = {q: rng.normal(0, 1, 2) for q in ARCS}

    def move(bd, t):
        tt = t % LOOP; bd.x[over] = pole_tip(tt); bd.v[over] = 0
        air = w.at(t, bd.x[[5, 15, 28]]).mean(0); bd.v[1:] += 0.6 * (air - bd.v[1:]) / vat.FPS / 12
        for q in ARCS:
            if 0 <= tt - q < 0.10: bd.v[over + 1:over + 9] += np.array([side[q][0] * 2.2, side[q][1] * 2.2, 2.0]) / vat.FPS / 12 / 0.10
    f, _h = vat.run(body, w, LOOP, planes=((2, 1, 0.05, None),), damp=0.5, hook=move, iterations=20, friction=0.6)
    save("TrolleyArc", f, np.zeros((0, 3), int), np.zeros((N + 1, 2)), ["rope"] * (N + 1), arcs=[(q, float(s)) for q, s in zip(ARCS, rng.uniform(0.55, 1.0, len(ARCS)))])


ALL = dict(WashingLine=washing_line, TheatreCurtain=theatre_curtain, TrolleyArc=trolley_arc)


def go(name): ALL[name]()


if __name__ == "__main__":
    os.environ.setdefault("OMP_NUM_THREADS", "1")
    names = sys.argv[1:] or list(ALL)
    with ProcessPoolExecutor(3) as pool: list(pool.map(go, names))
