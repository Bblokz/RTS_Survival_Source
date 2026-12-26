"""Simulates the moving parts of the real VAT kinds.   python sims.py [name ...]   ->  Saved/Paris/living2/sims/<name>.npz + .json (events)

npz: frames (480, n, 3) metres, tris (m, 3), uv (n, 2) in the atlas cell (0..1, v down), cell. json: seconds and strength of every contact.
The Blender generator puts the static parts round them; living2_sounds.py plays the same events."""
import json, math, os, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vat

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/sims/"
LOOP = 24.0


def grid_uv(rows, cols):
    return np.array([(c / cols, r / rows) for r in range(rows + 1) for c in range(cols + 1)])


def peaks(series, least, gap=0.35):
    """Local maxima of a per-frame strength -> [(second, 0..1)]"""
    s = np.asarray(series, float); k = int(gap * vat.FPS); n = len(s); top = s.max() + 1e-9
    return [(round(i / vat.FPS, 3), round(float(s[i] / top), 3)) for i in range(n)
            if s[i] > least * top and s[i] >= max(s[(i + d) % n] for d in range(-k, k + 1))]


def save(name, frames, tris, uv, cell, **events):
    os.makedirs(OUT, exist_ok=True)
    seam = float(np.abs(frames[0] - frames[-1]).max()); step = float(np.abs(np.diff(frames, axis=0)).max())
    np.savez_compressed(OUT + name + ".npz", frames=frames.astype("f4"), tris=np.asarray(tris), uv=np.asarray(uv), cell=cell)
    speed = np.linalg.norm(np.diff(frames, axis=0, append=frames[:1]), axis=2).mean(1) * vat.FPS
    json.dump(dict(events, speed=[round(float(v), 3) for v in speed]), open(OUT + name + ".json", "w"))
    lo, hi = frames.min((0, 1)), frames.max((0, 1))
    print("%-14s verts %4d  seam %.3f m (largest step %.3f)  mean speed %.2f..%.2f m/s  box %s %s  events %s" % (
        name, frames.shape[1], seam, step, speed.min(), speed.max(), np.round(lo, 2), np.round(hi, 2), {k: len(v) for k, v in events.items()}), flush=True)


def wall_banner():
    W, H, R, C = 3.6, 7.0, 20, 10
    x, e, t, at = vat.grid(R, C, lambda r, c: (0.10 + 0.02 * math.sin(9 * r + 5 * c), (c - 0.5) * W, -r * H), (H, W), bend=0.05)
    pins = [at(0, c) for c in range(0, 8)]                                  # the last fifth of the top edge has torn off its beam
    b = vat.Body(x, e, t, mass=0.32 * W * H / len(x) * 1.6, pinned=pins)
    kicks = ((3.4, 5.0), (4.6, 3.5), (10.6, 6.5), (16.2, 4.5), (17.5, 5.0), (21.4, 3.0))
    w = vat.Wind(LOOP, (0.40, -0.80, 0.22), 3.2, ((2, 1.4, 0.4), (5, 1.3, 2.0), (11, 0.9, 1.0)), eddy=2.2, seed=3, kicks=kicks, kick_width=0.55)
    f, h = vat.run(b, w, LOOP, planes=((0, 1, 0.05, None),), damp=0.5)
    save("WallBanner", f, t, grid_uv(R, C), "qbanner", slaps=peaks(h, 0.30), kicks=[k[0] for k in kicks])


def curtain():
    W, H, R, C = 1.5, 6.5, 22, 6
    x, e, t, at = vat.grid(R, C, lambda r, c: (0.15 + 1.2 * r, (c - 0.5) * W, -r * H * 0.95), (H, W), bend=0.03)
    b = vat.Body(x, e, t, mass=0.25 * W * H / len(x) * 1.6, pinned=[at(0, c) for c in range(C + 1)])
    kicks = ((5.0, 3.0), (12.4, 4.0), (18.6, 2.5))
    w = vat.Wind(LOOP, (0.88, 0.40, 0.0), 4.4, ((1, 1.0, 0.0), (3, 1.5, 1.0), (7, 1.0, 2.2)), eddy=2.2, seed=5, kicks=kicks, kick_width=0.9)
    f, h = vat.run(b, w, LOOP, planes=((0, 1, 0.06, None),), damp=0.8)
    save("Curtain", f, t, grid_uv(R, C), "velvet", slaps=peaks(h, 0.35), kicks=[k[0] for k in kicks])


def zinc_sheet():
    W, L, R, C = 3.0, 4.0, 10, 7                                            # hinged along Y at x = 0, lies towards +X on the roof (z = 0)
    x, e, t, at = vat.grid(R, C, lambda r, c: (r * L, (c - 0.5) * W, 0.03 + 0.10 * r * r), (L, W), stretch=1.0, shear=1.0, bend=0.55)
    for r in range(R + 1):                                                  # long stiffeners: sheet metal bends little
        for c in range(C + 1):
            if r + 4 <= R: e.append((at(r, c), at(r + 4, c), 4 * L / R, 0.30, 0))
            if c + 4 <= C: e.append((at(r, c), at(r, c + 4), 4 * W / C, 0.45, 0))
    pins = [at(0, c) for c in range(C + 1)] + [at(1, c) for c in range(0, 5)]
    b = vat.Body(x, e, t, mass=4.8 * W * L / len(x), pinned=pins)
    kicks = ((1.6, 11.0), (4.2, 10.0), (6.6, 12.0), (9.4, 13.0), (12.0, 10.0), (14.4, 12.0), (17.4, 13.0), (20.0, 10.0), (22.6, 11.0))   # up and down every 2.5 s: the player must see it move
    w = vat.Wind(LOOP, (-0.62, 0.18, 0.76), 3.6, ((2, 1.0, 0.3), (7, 1.0, 1.0)), eddy=1.8, seed=7, kicks=kicks, kick_width=0.62)
    f, h = vat.run(b, w, LOOP, planes=((2, 1, 0.02, None),), damp=0.6, drag=1.5, iterations=14)
    save("ZincSheet", f, t, grid_uv(R, C)[:, ::-1], "zinc", slaps=peaks(h, 0.18), kicks=[k[0] for k in kicks])


def big_tarp():
    """Torn quarantine sheet, 8 x 10 m, held by one edge and blown out from it: seen from above it shows its whole face.
    For bridge decks and quay edges: x away from the edge, z = 0 the edge, the river bed 4.4 m lower."""
    W, L, R, C = 8.0, 10.0, 20, 16
    x, e, t, at = vat.grid(R, C, lambda r, c: (0.05 + r * L * 0.96, (c - 0.5) * W, -0.25 * r * L), (L, W), bend=0.04)
    cuts = {5: 11, 11: 14}                                                  # cell column: torn from this row on
    gone = lambda i, j: any(min(i % (C + 1), j % (C + 1)) <= c < max(i % (C + 1), j % (C + 1)) and max(i // (C + 1), j // (C + 1)) > r for c, r in cuts.items())
    e = [q for q in e if not gone(q[0], q[1])]
    t = [q for q in t if not (gone(q[0], q[1]) or gone(q[1], q[2]) or gone(q[0], q[2]))]
    pins = [at(0, c) for c in range(C + 1) if c not in (6, 7, 14, 15, 16)]    # two ropes are gone
    b = vat.Body(x, e, t, mass=0.30 * W * L / len(x) * 1.4, pinned=pins)
    kicks = ((3.0, 5.0), (5.2, 4.0), (10.4, 6.0), (15.0, 5.0), (17.1, 4.0), (21.6, 5.0))
    w = vat.Wind(LOOP, (0.95, 0.12, 0.24), 4.8, ((2, 1.9, 0.6), (5, 1.6, 0.2), (9, 1.1, 1.4)), eddy=2.6, seed=17, kicks=kicks, kick_width=0.8)
    f, h = vat.run(b, w, LOOP, planes=((2, 1, -4.3, None),), damp=0.45)
    edge = [at(R, c) for c in range(C + 1)]
    v = np.linalg.norm(np.diff(f[:, edge], axis=0, append=f[:1, edge]), axis=2).max(1)
    save("BigTarp", f, t, grid_uv(R, C), "plastic", slaps=peaks(np.abs(np.diff(v, append=v[0])), 0.42, 0.45), kicks=[k[0] for k in kicks])
    z = f[:, edge, 2]; print("BigTarp free edge: height %.1f .. %.1f m, mean %.1f" % (z.min(), z.max(), z.mean()))


def parachute():
    RINGS, S, RAD = 10, 24, 3.9
    pts, uv = [(0, 0, 1.0)], [(0.5, 0.02)]
    for i in range(1, RINGS + 1):
        for k in range(S):
            a, q = 2 * math.pi * k / S, i / RINGS
            pts.append((RAD * q * 0.92 * math.cos(a), RAD * q * 0.92 * math.sin(a), 0.15 + 0.9 * (1 - q * q)))
            g = (k % 2 + 0.0); uv.append((0.02 + 0.96 * (g if k % 2 == 0 else 1.0) * 1.0, 0.03 + 0.94 * q))
    at = lambda i, k: 0 if i == 0 else 1 + (i - 1) * S + k % S
    dr = RAD / RINGS; e = []; t = []
    for i in range(1, RINGS + 1):
        q = i / RINGS; ring = 2 * RAD * math.sin(0.5 * math.pi * q * 0.80) / (0.80) * math.sin(math.pi / S) * 0.98
        for k in range(S):
            e.append((at(i, k), at(i, k + 1), ring, 0.8, 0))
            e.append((at(i, k), at(i - 1, k), dr, 0.9, 0))
            if i > 1: e.append((at(i, k), at(i - 1, k + 1), math.hypot(dr, ring * 0.9), 0.25, 0))
            if i > 2: e.append((at(i, k), at(i - 2, k), 2 * dr, 0.05, 0))
            if i == 1: t.append((0, at(1, k), at(1, k + 1)))
            else: t += [(at(i - 1, k), at(i, k), at(i, k + 1)), (at(i - 1, k), at(i, k + 1), at(i - 1, k + 1))]
    n = len(pts); box = n                                                   # suspension lines run to the load at -X
    pts.append((-7.2, 0.6, 0.9))
    for k in range(S):
        if math.cos(2 * math.pi * k / S) < 0.55: e.append((at(RINGS, k), box, 6.6, 0.8, 1))
    pins = [box] + [at(RINGS, k) for k in (11, 12, 13)]                       # three lines caught under the load
    b = vat.Body(np.array(pts), e, t, mass=0.16 * math.pi * RAD ** 2 / n * 2.2, pinned=pins)
    kicks = ((4.2, 6.5), (6.0, 5.0), (12.0, 7.5), (13.8, 6.0), (20.0, 6.0))
    w = vat.Wind(LOOP, (0.90, -0.10, 0.30), 2.4, ((1, 1.6, -1.2), (2, 1.6, 0.3), (5, 1.0, 1.1)), eddy=1.6, seed=9, kicks=kicks, kick_width=1.1)
    f, h = vat.run(b, w, LOOP, planes=((2, 1, 0.03, None),), damp=0.6, drag=1.6, friction=0.8)
    save("Parachute", f[:, :n], t, uv, "silk", slaps=peaks(h, 0.35), kicks=[k[0] for k in kicks])


def field_post():
    W, L, R, C = 5.0, 5.4, 14, 13                                           # tarpaulin over a ridge along Y at z 2.5; corner (+X, +Y) is loose
    def p(r, c):
        x = (r - 0.5) * L; return (x * 0.90, (c - 0.5) * W, 2.50 - 0.50 * abs(x) * 0.9)
    x, e, t, at = vat.grid(R, C, p, (L, W), bend=0.05)
    pins = [at(R // 2, c) for c in range(C + 1)] + [at(0, 0), at(0, 4), at(0, 9), at(0, C), at(R, 0), at(R, 2)]
    b = vat.Body(x, e, t, mass=0.5 * W * L / len(x) * 1.4, pinned=pins)
    kicks = ((2.8, 12.0), (8.6, 10.0), (9.9, 12.0), (15.4, 14.0), (20.6, 11.0))
    w = vat.Wind(LOOP, (-0.50, 0.30, 0.81), 4.0, ((2, 1.8, 0.0), (5, 1.6, 0.9), (13, 1.2, 2.0)), eddy=2.6, seed=11, kicks=kicks, kick_width=0.5)
    f, h = vat.run(b, w, LOOP, planes=((2, 1, 0.05, None),), damp=0.5)
    acc = np.abs(np.diff(np.linalg.norm(np.diff(f[:, at(R, C)], axis=0, append=f[:1, at(R, C)]), axis=1), append=0))
    save("FieldPost", f, t, grid_uv(R, C), "tarp", slaps=peaks(acc, 0.35), kicks=[k[0] for k in kicks])


def quarantine_screen():
    W, H, R, C = 9.0, 2.1, 6, 36                                            # posts at y = -4, -1.33, 1.33, 4; the last half metre is free
    x, e, t, at = vat.grid(R, C, lambda r, c: (0.05 * math.sin(20 * c), -4.0 + c * W * 0.925, 2.35 - r * H), (H, W), bend=0.04)
    posts = [0, 11, 22, 32]
    pins = [at(r, posts[0]) for r in (0, 3, 6)] + [at(r, posts[1]) for r in (0, 6)] + [at(0, posts[2])] + [at(r, posts[3]) for r in (0, 3)]
    b = vat.Body(x, e, t, mass=0.22 * W * H / len(x) * 1.6, pinned=pins)
    kicks = ((3.0, 6.0), (7.8, -11.0), (13.2, 8.0), (14.6, -9.0), (20.2, -10.0))
    w = vat.Wind(LOOP, (0.86, 0.50, 0.05), 4.6, ((1, 1.6, 0.5), (3, 1.8, 0.2), (8, 2.2, 1.0)), eddy=3.4, seed=13, kicks=kicks, kick_width=0.7)
    f, h = vat.run(b, w, LOOP, planes=((2, 1, 0.03, None),), damp=0.4)
    tip = np.linalg.norm(np.diff(f[:, at(3, C)], axis=0, append=f[:1, at(3, C)]), axis=1)
    save("QuarantineScreen", f, t, np.array([((c / C * 3) % 1.0 if c % 12 else (0.0 if c == 0 else 1.0), r / R) for r in range(R + 1) for c in range(C + 1)]),
         "plastic", slaps=peaks(np.abs(np.diff(tip, append=tip[0])), 0.40, 0.25), kicks=[k[0] for k in kicks])


def live_cable():
    """A torn tram wire from the mast head (0, 0, 7.2): rope of 30 pieces, its end dances on the street. Sparks at each touch."""
    N, LEN = 30, 8.6; seg = LEN / N
    x = [(2.4 * k / N, 1.6 * k / N, max(7.2 - k * seg * 0.97, 0.05)) for k in range(N + 1)]
    e = [(k, k + 1, seg, 1.0, 0) for k in range(N)] + [(k, k + 2, 2 * seg, 0.12, 0) for k in range(N - 1)]
    b = vat.Body(x, e, [], mass=0.25, pinned=[0])
    w = vat.Wind(LOOP, (0.7, 0.6, 0.0), 1.0, ((2, 1.0, 0.0), (5, 1.0, 1.0)), eddy=2.0, seed=15)
    jolts = [1.0, 1.35, 4.4, 4.7, 5.3, 9.1, 9.45, 13.0, 13.2, 13.9, 17.6, 18.05, 21.4, 21.7]
    rng = np.random.default_rng(4); dirs = {q: rng.normal(0, 1, 2) for q in jolts}

    def hook(body, t):
        tt = t % LOOP
        air = np.array([w.at(t, body.x[k:k + 1])[0] for k in (5, 15, 25)]).mean(0)
        body.v[1:] += 0.6 * (air - body.v[1:]) * (1 / vat.FPS / 12)
        for q in jolts:                                                     # the arc throws the end of the wire
            if 0 <= tt - q < 0.10:
                d = dirs[q] / np.linalg.norm(dirs[q]); s = np.linspace(0, 1, 8)[:, None]
                body.v[-8:] += s * np.array([d[0] * 4.0, d[1] * 4.0, 6.0]) * (1 / vat.FPS / 12) / 0.10
    f, h = vat.run(b, w, LOOP, planes=((2, 1, 0.05, None),), damp=0.5, hook=hook, iterations=20, friction=0.6)
    save("LiveCable", f, np.zeros((0, 3), int), np.zeros((N + 1, 2)), "swatch", arcs=[(q, float(s)) for q, s in zip(jolts, rng.uniform(0.55, 1.0, len(jolts)))])


ALL = dict(WallBanner=wall_banner, Curtain=curtain, ZincSheet=zinc_sheet, Parachute=parachute, FieldPost=field_post, QuarantineScreen=quarantine_screen, LiveCable=live_cable, BigTarp=big_tarp)


def go(name):
    ALL[name]()


if __name__ == "__main__":
    os.environ.setdefault("OMP_NUM_THREADS", "1")
    names = sys.argv[1:] or list(ALL)
    with ProcessPoolExecutor(min(7, len(names))) as pool:
        list(pool.map(go, names))
