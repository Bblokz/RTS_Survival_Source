"""Rig and movement (numpy only). A state = net field + knot transform + feeler pull; pose(state) gives an offset per vertex.
Clip functions idle/research/sleep per version return (state, light per vertex)."""
import os
import numpy as np
import skeleton as K
HERE = os.path.dirname(os.path.abspath(__file__)); TAU = 2 * np.pi; Z = np.array([0, 0, 1.0])
def ss(a, b, x): t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def nrm(v): return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)
def rotvec(w):
    w = np.asarray(w, float); a = np.linalg.norm(w) + 1e-12; k = w / a; X = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]]); return np.eye(3) + np.sin(a) * X + (1 - np.cos(a)) * X @ X
def minrot(a, b):
    """Smallest rotations that turn unit vectors a into b."""
    v = np.cross(a, b); c = (a * b).sum(-1); X = np.zeros((len(a), 3, 3)); X[:, 0, 1], X[:, 0, 2], X[:, 1, 0], X[:, 1, 2], X[:, 2, 0], X[:, 2, 1] = -v[:, 2], v[:, 1], v[:, 2], -v[:, 0], -v[:, 1], v[:, 0]
    return np.eye(3) + X + X @ X / np.maximum(1 + c, .02)[:, None, None]
B = np.load(os.path.join(HERE, "base.npz")); V, F, NOR, MAT, TAG, OCC = B["v"], B["f"], B["n"], B["mat"], B["tag"], B["occ"]; S = K.build(); NV = len(V)

# ------------------------------------------------------------------ rig: which strands carry a vertex, where along them, on which side
flesh = np.nonzero(TAG == -1)[0]; p = V[flesh]; D, A = np.empty((len(p), len(S))), np.empty((len(p), len(S)))
for j, s in enumerate(S):
    d, seg = s.P[:-1], np.diff(s.P, axis=0); q = p[:, None] - d; t = np.clip((q * seg).sum(-1) / (seg ** 2).sum(-1), 0, 1); e = np.linalg.norm(q - t[..., None] * seg, axis=-1) - (s.r[:-1] + t * np.diff(s.r)); k = e.argmin(1); r = np.arange(len(p)); D[:, j], A[:, j] = e[r, k], s.s[k] + t[r, k] * np.diff(s.s)[k]
KIND = np.array([s.kind for s in S]); best = D.argmin(1); two = np.sort(D, 1)[:, :2]
W = np.exp(-(D - D.min(1)[:, None]) / .055); W[W < .02] = 0; W /= W.sum(1)[:, None]
path, line, side, outer, theta, centre, single, frac = np.zeros(NV), np.full(NV, -1), np.zeros((NV, 2)), np.zeros(NV), np.zeros((NV, 2)), V.copy(), np.ones(NV), np.zeros(NV)
kind = np.empty(NV, "U6"); kind[TAG >= 0], kind[TAG == -2], kind[TAG == -3] = "ball", "glass", "thread"
az = V[:, :2] / (np.linalg.norm(V[:, :2], axis=1)[:, None] + 1e-6); side[:] = az
for j, s in enumerate(S):
    m = best == j; i = flesh[m]; a = A[m, j]; f_ = lambda y: np.interp(a, s.s, y); c = np.stack([f_(s.P[:, k]) for k in range(3)], 1); T = nrm(np.stack([f_(s.T[:, k]) for k in range(3)], 1))
    path[i], line[i], centre[i], frac[i], kind[i] = f_(s.path), s.line, c, a / s.s[-1], s.kind
    if s.side is not None: side[i] = s.side
    o = np.where(np.isin(s.kind, ("helix", "ring", "tie", "stalk")), 1.0, 0.0) * np.c_[c[:, :2], np.zeros(len(c))] + np.where(np.isin(s.kind, ("helix",)), .35, 1.0) * Z; o = nrm(o - T * (o * T).sum(1)[:, None]); g = nrm(V[i] - c); theta[i, 0], theta[i, 1] = (g * o).sum(1), (g * np.cross(T, o)).sum(1); outer[i] = theta[i, 0]
side[np.isin(kind, ("stalk",))] = 0; side[(TAG == -1) & (V[:, 2] > 5.5) & (np.linalg.norm(V[:, :2], axis=1) < .75)] = 0; single[flesh] = ss(.02, .16, two[:, 1] - np.maximum(two[:, 0], 0)); radial = V - centre
for j, s in enumerate(S):
    m = TAG == j
    if m.any(): side[m], path[m], line[m], frac[m] = s.side, s.path[-1] + .1, s.line, 1
kr = nrm(V - K.KNOT); thr = np.nonzero(TAG == -3)[0]; THR_U = np.zeros(NV); THR_U[thr] = (np.arange(len(thr)) // 5) / (len(thr) // 5)
inner = np.where(np.isin(kind, ("helix", "ring", "tie", "stalk")), ss(.25, -.75, (nrm(V - centre) * nrm(centre - K.KNOT)).sum(1)), 0)                 # faces the knot
nearK = ss(3.1, 1.2, np.linalg.norm(V - K.KNOT, axis=1)); isnet, iscord, isfeel = np.isin(kind, ("helix", "ring")), np.isin(kind, ("cord", "fork")), np.isin(kind, ("feeler", "branch", "ball"))
FEEL = [j for j, s in enumerate(S) if s.kind == "feeler"]; FL = {}                                      # feeler length up to each strand's start, and total
for j in FEEL:
    FL[j] = 0.0
    for k, s in enumerate(S):
        if s.parent == j: FL[k] = S[j].s[-1]
LEN = {j: S[j].s[-1] + max(S[k].s[-1] for k in FL if S[k].parent == j) for j in FEEL}
fs = np.zeros(NV)                                                                                      # 0 at the crown .. 1 at a feeler's tip
for k in FL: m = np.zeros(NV, bool); m[flesh[best == k]] = True; m |= TAG == k; root = k if k in LEN else S[k].parent; fs[m] = np.clip((FL[k] + frac[m] * S[k].s[-1]) / LEN[root], 0, 1)

class State:
    def __init__(self): self.lean, self.twist, self.lift, self.squeeze, self.kpos, self.krot, self.ksize, self.pull, self.swell = np.zeros(2), 0.0, 0.0, (lambda z: 0 * z), np.zeros(3), np.zeros(3), 1.0, (lambda j, u: np.zeros((len(u), 3))), None

def field(st, q):
    """Net tower: still at the ground, moves more with height."""
    z = q[:, 2]; w = ss(.25, 2.2, z) * np.clip(z / K.H, 0, 1.15); a = st.twist * w; f = 1 - st.squeeze(z) * ss(.4, 1.6, z); x, y = q[:, 0] * f, q[:, 1] * f; o = np.stack([x * np.cos(a) - y * np.sin(a), x * np.sin(a) + y * np.cos(a), z + st.lift * w], 1); o[:, :2] += st.lean * (w ** 1.3)[:, None]; return o - q

def pose(st):
    off = np.zeros((NV, 3)); base = field(st, V[flesh]); wk = W.copy(); acc = np.zeros_like(base); used = np.zeros(len(p)); Rk = rotvec(st.krot)
    kx = lambda q: K.KNOT + st.kpos + (q - K.KNOT) @ Rk.T * st.ksize; R0 = rotvec([-st.lean[1] * 1.3 / K.H, st.lean[0] * 1.3 / K.H, 0]) @ rotvec(Z * st.twist)
    end = {}
    for j in list(FL):
        s = S[j]; u = (FL[j] + s.s) / LEN[j if j in LEN else s.parent]; T1 = nrm(s.T + st.pull(j if j in LEN else s.parent, u)); Q = R0 @ minrot(s.T, T1); T2 = (R0 @ T1.T).T
        start = s.P[0] + field(st, s.P[:1])[0] if s.parent < 0 else end[s.parent]; ds = np.diff(s.s)[:, None]; C = np.vstack([start, start + np.cumsum((T2[1:] + T2[:-1]) / 2 * ds, 0)]); end[j] = C[-1]
        w = wk[:, j] * (ss(.0, .55, A[:, j]) if s.parent < 0 else 1); m = np.nonzero(w > 0)[0]
        if len(m):
            i = np.clip(np.searchsorted(s.s, A[m, j], side="right") - 1, 0, len(s.s) - 2); t = ((A[m, j] - s.s[i]) / np.diff(s.s)[i])[:, None]; g = lambda i: C[i] + np.einsum("nij,nj->ni", Q[i], p[m] - s.P[i]); acc[m] += w[m, None] * ((1 - t) * g(i) + t * g(i + 1) - p[m]); used[m] += w[m]
        m = TAG == j
        if m.any(): off[m] = C[-1] + (V[m] - s.P[-1]) @ Q[-1].T - V[m]
    for j, s in enumerate(S):
        if s.kind in ("tie", "stalk"):
            w = wk[:, j]; m = np.nonzero(w > 0)[0]; t = ss(0, .92, A[m, j] / s.s[-1])[:, None]; acc[m] += w[m, None] * ((1 - t) * base[m] + t * (kx(p[m]) - p[m])); used[m] += w[m]
    off[flesh] = acc + (1 - used)[:, None] * base
    m = TAG <= -2; off[m] = kx(V[m]) - V[m]
    if st.swell is not None: off += radial * st.swell[:, None] * np.where(V[:, 2] < .02, 0, 1)[:, None]
    still = STILL; off[still] = 0; return off
STILL = (TAG == -1) & (V[:, 2] < -.02)

# ------------------------------------------------------------------ shared curves
def loop(t, T, n, ph=0.0): return np.sin(TAU * (n * t / T + ph))
IDLE = dict(A=12.0, B=12.0, C=14.0); RES = dict(A=8.0, B=8.0, C=8.0); SLEEP = 4.0
LINES = 10; ORDER = np.array([0, 7, 4, 1, 8, 5, 2, 9, 6, 3]); SPEED = dict(idle=2.7, research=4.6)
KNOT_AT = np.zeros(LINES)                                                                            # signal path length from cord tip to the knot
for s in S:
    if s.kind == "helix":                                                                             # each vein reaches the knot through the tie that holds on to its crossing
        at = np.array([np.interp(K.SIGNAL_NODE * 52, range(53), s.P[:, k]) for k in range(3)]); tie = min((q for q in S if q.kind == "tie"), key=lambda q: np.linalg.norm(q.P[0] - at)); KNOT_AT[s.line] = np.interp(K.SIGNAL_NODE * 52, range(53), s.path) + tie.s[-1]
def starts(clip): n = 2 if clip == "idle" else 3; T = IDLE["A"] if clip == "idle" else RES["A"]; return n, T, np.array([np.nonzero(ORDER == i)[0][0] for i in range(LINES)]) / LINES * T / n
def pulses(clip, t):
    """Version A: the light and the bulge of the running impulses. This is shader maths in the game: path length, line number and a clock."""
    n, T, t0 = starts(clip); L, G = np.zeros(NV), np.zeros(NV); ok = (line >= 0) & (iscord | isnet | (kind == "tie")); v = SPEED[clip]
    for k in range(n):
        for back in (0, 1):
            x = path[ok] - v * ((t - t0[line[ok]] - k * T / n) % T + back * T); f = np.where(x > 0, np.exp(-(x / .22) ** 2), np.exp(x / 1.9)); L[ok] = np.maximum(L[ok], f); G[ok] = np.maximum(G[ok], np.exp(-((x + .15) / .42) ** 2))
    up = np.where(kind == "helix", 1 - .55 * ss(.40, .95, frac), 1.0); return L * up, G * up
def arrivals(clip, t):
    n, T, t0 = starts(clip); x = 0.0
    for i in range(LINES):
        for k in range(n * 2): a = (t - t0[i] - k * T / n - (KNOT_AT[i] - .6) / SPEED[clip]) % T; x += np.where(a < 2.0, ss(0, .16, a) * np.exp(-a / .55), 0) / 2
    return float(np.minimum(x, 1.25))
JIT = np.random.default_rng(5).uniform(0, 1, (len(S), 3))
def sway(j, u, t, T, amp, n=2):
    s = S[j].side; o = np.array([s[0], s[1], 0]); c = np.array([-s[1], s[0], 0]); w = (u ** 1.2)[:, None] * amp
    return w * (o * loop(t, T, n, JIT[j, 0]) * .5 + c * loop(t, T, n, JIT[j, 1]) + Z * loop(t, T, n - 1 or 1, JIT[j, 2]) * .7)
def thread_wave(t, T, waves, turns, sharp=2.0): return (.5 + .5 * np.cos(TAU * (waves * THR_U - turns * t / T))) ** sharp * (TAG == -3)

# ------------------------------------------------------------------ A, impulses
EMBER = np.where(np.isin(kind, ("cord", "fork")), np.exp(-(np.minimum(np.abs(path - np.array([next(s.path[-1] for s in S if s.kind == "cord" and s.line == min(max(l, 0), 9)) for l in line])), 9) / .38) ** 2), 0)   # the knot of each cord never goes quite dark
def clip_A(clip, t):
    T = IDLE["A"] if clip == "idle" else RES["A"]; r = clip == "research"; st = State(); f = arrivals(clip, t); amp = 1.6 if r else 1
    st.lean = np.array([loop(t, T, 1), loop(t, T, 1, .25)]) * .10 * amp; st.twist = .05 * amp * loop(t, T, 1, .1); st.lift = .05 * loop(t, T, 2); st.ksize = 1 + .085 * f; st.krot = np.array([.05 * loop(t, T, 1, .3), .05 * loop(t, T, 1), .16 * loop(t, T, 1, .6) * amp]); st.kpos = np.array([0, 0, -.05 * f])
    st.squeeze = lambda z: .045 * f * np.exp(-((z - 3.4) / 1.6) ** 2); st.pull = lambda j, u: sway(j, u, t, T, .16 * amp, 2 if not r else 3) + (u ** 1.5)[:, None] * Z * .22 * (f - .3)
    return st, (.30 + .9 * f) * (.45 + .55 * thread_wave(t, T, 4, 3 if not r else 5, 1)) * (TAG == -3) + (.12 + .55 * f) * inner * nearK + .42 * EMBER
# ------------------------------------------------------------------ B, thinking knot
KD = np.linalg.norm((V - K.KNOT) * [1, 1, .85], axis=1)
def clip_B(clip, t):
    r = clip == "research"; T = IDLE["B"] if not r else RES["B"]; n = 1 if not r else 2; st = State(); a = loop(t, T, n); b = loop(t, T, n, -.12); grip = (.5 - .5 * np.cos(TAU * (n * t / T))) ** 1.4; g2 = (.5 - .5 * np.cos(TAU * (n * t / T - .10))) ** 1.4; k = 1.0 if not r else 1.3
    st.krot = np.array([.22 * loop(t, T, n, .3), .16 * loop(t, T, n, .1), .62 * a]) * k; st.ksize = 1 + .13 * k * (g2 - .35); st.kpos = np.array([.10 * loop(t, T, n, .2), .08 * b, .16 * loop(t, T, n, -.2)])
    st.twist = -.20 * b * k; st.squeeze = lambda z: k * (.17 * grip * np.exp(-((z - 4.7) / 1.5) ** 2) - .07 * g2 * np.exp(-((z - 2.4) / 1.1) ** 2)); st.lift = .30 * grip * k - .08
    st.pull = lambda j, u: sway(j, u, t, T, .10, 2) + ((u ** .8)[:, None] * (Z * .85 * g2 - np.array([*S[j].side, 0]) * .25 * g2)) * k
    wave = thread_wave(t, T, 5, 6 if not r else 10, 2.2); glow = (.34 + .40 * g2) if not r else (.72 + .38 * g2); band = .55 + .45 * np.cos(TAU * (V[:, 2] / 3.2 - (3 if not r else 6) * t / T)); L = wave * (.55 + .7 * g2 + .35 * r) + .16 * (TAG == -3)
    
    m = 2 if not r else 5; ripple = (.5 + .5 * np.cos(TAU * (KD / 2.6 - m * t / T))) ** 1.8; reach = np.exp(-np.maximum(KD - 1.2, 0) / (1.5 if not r else 2.0)) * (.30 + .85 * ss(-.55, .75, az @ [np.cos(TAU * n * t / T + 4.4), np.sin(TAU * n * t / T + 4.4)])) * (isnet | (kind == "tie") | (kind == "stalk"))              # thoughts spread from the knot through the net and fade out
    return st, L + inner * nearK * glow * band * .9 + reach * (.30 + .95 * ripple) * (.72 + .30 * g2 if not r else 1.02 + .2 * g2)
# ------------------------------------------------------------------ C, listening feelers
HOLDS = [(0.0, -70), (.30, 25), (.62, 165), (1.0, 290)]                                              # idle: the side it listens to (part of the loop, degrees), rests at each
def listen(clip, t):
    if clip == "research": return TAU * (t / RES["C"]) * 1 + np.radians(-70), .95
    x = (t / IDLE["C"]) % 1.0; k = [a for a in HOLDS]
    for (a, d), (b, e) in zip(k[:-1], k[1:]):
        if a <= x <= b: m = ss(a + (b - a) * .56, b, x); return np.radians(d + (e - d) * m), 1 - .45 * np.sin(np.pi * m)
def clip_C(clip, t):
    r = clip == "research"; T = RES["C"] if r else IDLE["C"]; a, e = listen(clip, t); d = np.array([np.cos(a), np.sin(a)]); st = State(); st.lean = d * .30 * e; st.twist = .06 * loop(t, T, 1); st.kpos = np.array([*d * .14 * e, 0]); st.krot = np.array([-d[1], d[0], 0]) * .12 * e; st.ksize = 1 + .03 * loop(t, T, 3)
    st.pull = lambda j, u: sway(j, u, t, T, .13, 3) + (u ** .9)[:, None] * (np.array([*d, .30]) - .25 * np.array([*S[j].side, 0]) * (S[j].side @ d < 0)) * (.85 * e)
    toward = ss(-.35, .55, side @ d) * isfeel; u = fs; k = 3 if not r else 6; run = (.5 + .5 * np.cos(TAU * (1.0 * u - k * t / T * (2 if not r else 1)))) ** 1.6; L = toward * e * (.42 + .75 * run) * ss(-.30, .12, u) * (1.12 if r else 1)
    climb = (.5 + .5 * np.cos(TAU * ((V[:, 2] - 6.4) / 4.2 - k * t / T * (2 if not r else 1)))) ** 1.8; up = (isnet | (kind == "tie")) * ss(-.30, .55, az @ d) * e * ss(.2, 2.0, V[:, 2]) * (.48 + .72 * climb); g = iscord * ss(-.05, .70, side @ d) * e * (.45 + .70 * (.5 + .5 * np.cos(TAU * ((path - 9.6) / 4.2 - k * t / T * (2 if not r else 1)))) ** 1.8); L = L + up + g      # it starts at the knot's height and climbs the same side
    ringL = 0; th = (TAG == -3) * (.30 + .45 * thread_wave(t, T, 3, 6, 1.5)); return st, L + ringL + th
CLIP = dict(A=clip_A, B=clip_B, C=clip_C)

def clip_sleep(w, t):
    """From the first idle picture: light dies from the tips to the knot, the feelers go limp and swing out, net and knot sag."""
    st0, L0 = CLIP[w]("idle", 0.0); a = ss(.25, 2.6, t); q = t / SLEEP; limp = ss(.15, 2.3, t); sw = np.exp(-max(t - 1.9, 0) * 1.5) * np.sin((t - 1.9) * 4.2) * (t > 1.9) * ss(4.0, 3.4, t); st = State(); keep = 1 - a
    st.lean, st.twist, st.kpos, st.krot, st.ksize = st0.lean * keep + np.array([.12, -.10]) * a, st0.twist * keep + .16 * a, st0.kpos * keep + np.array([0, 0, -.42]) * a, st0.krot * keep + np.array([.16, .05, .1]) * a, st0.ksize * keep + .90 * a
    st.lift = st0.lift * keep - .55 * a; s0 = st0.squeeze; st.squeeze = lambda z: s0(z) * keep + a * (.06 * np.exp(-((z - 5.4) / 1.2) ** 2) - .07 * np.exp(-((z - 2.2) / 1.2) ** 2))
    def pull(j, u):
        lag = limp if j % 2 else ss(.35, 2.6, t); o = np.array([*S[j].side, 0]); down = -Z * 3.0 + o * (.50 + .25 * JIT[j, 0]) + np.array([-o[1], o[0], 0]) * (JIT[j, 1] - .5) * .5
        return st0.pull(j, u) * (1 - lag) + (ss(-.06, .62, u) ** 1.0)[:, None] * down * (lag + .10 * sw)
    st.pull = pull; order = np.where(isfeel, 1 - fs, np.where(isnet, 1.4 + (6.4 - V[:, 2]) / 6.4 * .4, np.where(iscord, 1.0, 2.0))); return st, L0 * ss(.95, .0, t - order * 1.0)

# ------------------------------------------------------------------ alarm in any direction: a few baked "leaning" shapes, mixed with the direction
LEAN = dict(A=(.38, .95), B=(.40, .75), C=(.55, 1.75))
def alarm_state(w, ang, a):
    st = State(); d = np.array([np.cos(ang), np.sin(ang)]); l, g = LEAN[w]; st.lean = d * l * a; k = .34 if w == "B" else .22; st.kpos = np.array([*d * k * a, 0]); st.krot = np.array([-d[1], d[0], 0]) * k * a; tgt = np.array([*d, .30]); st.pull = lambda j, u: (u ** .9)[:, None] * tgt * g * a; return st
def basis(ang, a): c, s = np.cos(ang), np.sin(ang); return np.array([a * c, a * s, a, a * a * c * c, a * a * s * s, a * a * c * s, a * a * c, a * a * s])
def alarm_modes(w):
    X, Y = [], []
    for k in range(16):
        for a in (.35, .7, 1.0, 1.12): X.append(basis(k / 16 * TAU, a)); Y.append(pose(alarm_state(w, k / 16 * TAU, a)))
    X, Y = np.array(X), np.array(Y); M = np.linalg.lstsq(X, Y.reshape(len(X), -1), rcond=None)[0]; e = np.linalg.norm((X @ M).reshape(Y.shape) - Y, axis=-1); return M.reshape(8, NV, 3), e.max(), np.linalg.norm(Y, axis=-1).max()
DELAY = np.where(iscord, 0, np.where(isfeel, .85 + .45 * fs, np.where(isnet, .45 + .07 * V[:, 2], .65)))
