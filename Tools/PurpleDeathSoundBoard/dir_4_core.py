"""Shared builders of agent 4. A row file registers its sounds with @snd(row, family, slot) and its texts with say()."""
from kit import *
D = {}


def put(b, x, at, db=0.0, ring=False):
    """As in the kit, but a layer that is a whole ring keeps its last 12 ms (level() fades them, and the loop would duck)."""
    if ring and len(x) == len(b): pd.add(b, k.level(np.concatenate([x, x[:600]]), db)[: len(b)], at, True)
    else: pd.add(b, k.level(x, db), at, ring)


def seam(s, ms=60):
    """Closes a layer that is not a ring of itself: its end is laid over its beginning (the layer loses nothing but a little time)."""
    n, c = len(s), int(ms * SR / 1000); y = np.interp(np.linspace(0, n - 1, n + c), np.arange(n), s); q = np.linspace(0, 1, c)
    y[:c] = y[:c] * np.sqrt(q) + y[n:] * np.sqrt(1 - q); return y[:n]


def say(row, fam, name, line, made):
    D.setdefault(row, {}).setdefault(fam, dict(slots={})).update(name=name, line=line, made=made)


def snd(row, fam, *slots):
    def deco(f):
        for s in slots: D.setdefault(row, {}).setdefault(fam, dict(slots={}))["slots"][s] = f
        return f
    return deco


# ---- recordings ---------------------------------------------------------------------------------------------------------
def on(x, thr=.25):
    """Starts where the sound really starts, so a hit is at 0.00."""
    i = np.argmax(np.abs(x) > thr * np.abs(x).max()); return k.fade(x[max(i - 70, 0):], .0012, 0)


def R(rng, pat, semi=0., secs=None, lo=None, hi=None, start=True, end=.03):
    """A recording: pattern (or several with |), semitones, cut to seconds, limited to lo..hi Hz."""
    x = k.pick(rng, str(rng.choice(pat.split("|")))); x = on(x) if start else x
    if secs: x = x[: int(secs * SR * 2 ** (semi / 12))]
    x = k.pitched(x, semi)
    if lo or hi: x = pd.band(np.pad(x, (0, 480)), lo or 25, hi or 18000, 2)
    return k.fade(x, .0008, min(end, .4 * len(x) / SR))


def L(name, seconds, semi=0., at=0., lo=None, hi=None, cross=1.):
    """A stretch of a long recording as a ring."""
    x = k.raw(name); need = int((seconds + cross + .1) * SR * 2 ** (semi / 12)); a = int(at * SR)
    if a + need > len(x): a = max(0, len(x) - need)
    x = k.pitched(x[a: a + need], semi)
    if len(x) < seconds * SR + cross * SR: cross = min(cross, .4 * len(x) / SR)
    x = k.seamless(x, seconds, cross) if len(x) >= (seconds + cross) * SR else tile(x, seconds, cross)
    if lo or hi: x = pd.band(x, lo or 25, hi or 18000, 2)
    return pd.unit(x)


def tile(x, seconds, cross=.2):
    """A short recording repeated with soft joins into a ring."""
    c = int(cross * SR); n = int(round(seconds * SR)); hop = len(x) - c; times = max(1, int(np.ceil(n / hop))); s = np.zeros(n)
    w = np.ones(len(x)); w[:c] = np.sqrt(np.linspace(0, 1, c)); w[-c:] = np.sqrt(np.linspace(1, 0, c))
    for i in range(times): pd.add(s, x * w, i * n / times / SR, True)
    return s


# ---- time ---------------------------------------------------------------------------------------------------------------
def regular(rate, whole=False):
    """Moments of a rhythm with a (curve of a) rate in Hz; whole=True closes a ring."""
    ph = np.cumsum(rate) / SR
    if whole: ph *= max(1, round(ph[-1])) / ph[-1]
    return np.nonzero(np.diff(np.floor(ph + .5), prepend=0) > 0)[0] / SR


def random_times(rng, rate): return np.nonzero(rng.random(len(rate)) < rate / SR)[0] / SR
def loopenv(s, *p): return np.interp(tt(s), *zip(*p), period=s)
def wave(s, turns, sharp=1., phase=0.): return (.5 - .5 * np.cos(TAU * (turns * tt(s) / s + phase))) ** sharp


def lay(b, rng, times, body, gain=None, ring=False, pool=16, spread=.5):
    """body(rng) at every moment; gain: curve over the length or None."""
    P = [body(rng) for _ in range(pool)]
    for t in times:
        g = (gain[min(int(t * SR), len(gain) - 1)] if gain is not None else 1.) * rng.uniform(1 - spread, 1)
        if g > .003: pd.add(b, P[rng.integers(pool)] * g, t, ring)
    return b


def cloud(rng, seconds, rate, body, gain=None, ring=False, pool=24, spread=.8):
    """As many bodies a second as the curve says, at random."""
    n = int(round(seconds * SR)); return pd.unit(lay(buf(seconds), rng, random_times(rng, np.broadcast_to(np.asarray(rate, float), (n,))), body, gain, ring, pool, spread))


# ---- colour -------------------------------------------------------------------------------------------------------------
def tract(x, centre, octaves=.8, ring=False):
    """A mouth, pipe or cavity that moves along the sound: only what lies near the moving centre gets through."""
    n = len(x); y = np.concatenate([x[-4096:], x, x[:4096]]) if ring else np.pad(x, 4096)
    f, t, z = signal.stft(y, SR, nperseg=2048, noverlap=1536)
    c = np.interp(np.clip(t * SR - 4096, 0, n - 1), np.arange(n), np.broadcast_to(np.asarray(centre, float), (n,)))
    z *= np.exp(-.5 * ((np.log2(np.maximum(f, 20))[:, None] - np.log2(c)[None]) / octaves) ** 2)
    return pd.unit(signal.istft(z, SR, nperseg=2048, noverlap=1536)[1][4096: 4096 + n])


def white(rng, seconds): return rng.normal(0, 1, int(round(seconds * SR)))


def breath(rng, seconds, centre, gain, octaves=.5, grit=.35, ring=False):
    """Air through a large throat: two moving cavities, rough at the edges."""
    c = np.broadcast_to(np.asarray(centre, float), (int(round(seconds * SR)),)); x = white(rng, seconds)
    y = tract(x, c, octaves, ring) + .5 * tract(x, c * 2.7, .3, ring) + .22 * tract(x, c * 6.1, .4, ring)
    return pd.unit(y * gain * (1 + grit * smooth(rng, len(x), 14, 60)))


def purr(rng, seconds, rate, gain=None, lo=130, hi=1100, decay=.014, ring=False, jitter=.05):
    """A throat or belly that flaps slowly enough to hear every stroke, as a big cat or a crocodile."""
    n = int(round(seconds * SR)); r = np.broadcast_to(np.asarray(rate, float), (n,)) * (1 + jitter * smooth(rng, n, 1, 12))
    def one(g):
        m = int(.09 * SR); t = np.arange(m) / SR; f = g.uniform(.8, 1.25)
        x = pd.noise(g, m, lo, hi) * np.exp(-t / decay) + sum(a * np.sin(TAU * q * f * t) * np.exp(-t / d) for q, a, d in ((lo * 1.25, .5, .016), (lo * 2.9, .35, .012), (lo * 6.2, .2, .008)))
        return pd.unit(x * (1 - np.exp(-t / .0012)))
    return pd.unit(lay(buf(seconds), rng, regular(r, ring), one, gain, ring, 20, .35))


def whisper(rng, seconds, voices=5, rate=(3.5, 6.), low=1., ring=True):
    """People talking under their breath, no words: air through quickly changing mouths, with hissed beginnings."""
    out = buf(seconds)
    V = ((730, 1090, 2440), (300, 870, 2240), (530, 1840, 2480), (270, 2290, 3010), (570, 840, 2410), (440, 1020, 2240), (660, 1720, 2410))
    for _ in range(voices):
        size = low * rng.uniform(.8, 1.12); t = rng.uniform(0, seconds) if ring else 0.; stop = t + seconds * .97; loud = rng.uniform(.45, 1)
        while t < stop:
            for _ in range(rng.integers(3, 9)):                                            # one breath of syllables
                d = 1 / rng.uniform(*rate); m = int(d * 1.25 * SR); q = np.arange(m) / m; x = rng.normal(0, 1, m)
                a, b = V[rng.integers(7)], V[rng.integers(7)]
                y = sum(g * (resonate(x, fa * size, w) * (1 - q) + resonate(x, fb * size, w) * q) for fa, fb, g, w in zip(a, b, (1, .8, .5), (6, 9, 11)))
                y = pd.unit(y) * np.sin(np.pi * q ** .6) ** 1.6
                if rng.random() < .45:
                    c = int(rng.uniform(.03, .08) * SR); y[:c] += rng.uniform(.25, .6) * pd.noise(rng, c, 1900, 5200) * np.hanning(c)
                pd.add(out, y * loud * rng.uniform(.5, 1), t % seconds if ring else t, ring); t += d
            t += rng.uniform(.15, .8)
    return pd.unit(out)


# ---- bodies -------------------------------------------------------------------------------------------------------------
def glass(rng, lo, hi, decay=.03, secs=None, thick=True):
    """One touch of glass; thick: low, short, stony; thin: longer partials."""
    f = np.exp(rng.uniform(np.log(lo), np.log(hi))); secs = secs or min(.03 + decay * 7, 3.)
    x = ring_modes(f, secs, rng, decay * rng.uniform(.7, 1.4), (1, 1.58, 2.24, 3.4, 4.9) if thick else (1, 2.32, 4.25, 6.63), .62 if thick else .5, .006)
    p = pd.unit(pd.peel(rng, 1, 1.2 * f, 4 * f)); m = min(len(p), len(x)); x[:m] += .5 * p[:m]
    return k.fade(pd.unit(x), .0003, .01)


def knock(rng, f, decay=.05, wood=.6):
    """A hollow body that is knocked."""
    x = pd.unit(pd.modes(np.array((1, 1.72, 2.55, 3.9)) * f, np.array((1, .7, .45, .3)) * decay, (1, wood, .5 * wood, .3 * wood), rng, min(9 * decay, 1.2)))
    m = int(.006 * SR); x[:m] += .5 * pd.noise(rng, m, 2 * f, 12 * f) * np.linspace(1, 0, m); return k.fade(x, .0004, .01)


def rise(s, p=1.): return np.linspace(0, 1, int(round(s * SR))) ** p
def ding(*a, **b): return lambda r: glass(r, *a, **b)
def rec(*a, **b): return lambda r: pd.unit(R(r, *a, **b))
def floor(b, rng, db=-40, lo=120, hi=2500): put(b, pd.noise(rng, len(b), lo, hi), 0, db, True)


def pack(rng, seconds, walkers, cycles, feet=3, dash=.35):
    """Several small creatures, each with its own step rate; they run in dashes. Gives (time, gain) of every foot."""
    out = []; n = int(seconds * SR)
    for w in range(walkers):
        c = rng.integers(*cycles); go = np.clip(.5 + 1.4 * smooth(rng, n, .3, 1.4) + dash, 0, 1); ph = rng.uniform()
        for i in range(c * 2):                                                              # two groups of legs, one after the other
            t = (i / 2 + ph) / c * seconds
            for _ in range(feet):
                u = (t + rng.normal(0, .016)) % seconds; g = go[min(int(u * SR), n - 1)] * rng.uniform(.35, 1)
                if g > .12: out.append((u, g))
    return out


def play(b, rng, hits, body, ring=True, pool=30):
    P = [pd.unit(body(rng)) for _ in range(pool)]
    for t, g in hits: pd.add(b, P[rng.integers(pool)] * g, t, ring)
    return b
