"""Tools for the new sound directions. Everything is mono float64 at 48 kHz.

from kit import *      gives: np, SR, TAU, pd (pd_sounds), k (pd_kit: recordings k.raw/k.pick/k.pitched/k.stretched/k.glide/k.level/k.fade/k.seamless), render, and what is below.
"""
import os
for _v in ("OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")
import json, sys, time, zlib
import numpy as np
from scipy import signal
import soundfile as sf
ROOT = "D:/UE5Projects/RTS_Survival/"
sys.path[:0] = [ROOT + "Source/Tools/PurpleDeathGrowth/sounds", ROOT + "Source/Tools/PurpleDeathSoundBoard"]
import pd_sounds as pd
import pd_kit as k
import catalog
SR, TAU = 48000, 2 * np.pi
HOME = ROOT + "Saved/PurpleFaction/sounds/"


_RINGS = {int(round(s["seconds"] * SR)) for r in catalog.S.values() for s in r["slots"] if s["loop"]}
_level = k.level


def _level_ring(x, db):
    """As pd_kit.level, but a layer as long as a loop keeps its ends: its 12 ms fade made a hole at the loop point."""
    if len(x) not in _RINGS: return _level(x, db)
    e = np.sqrt((x[: len(x) // 2400 * 2400].reshape(-1, 2400) ** 2).mean(axis=1)).max()
    return x * 10 ** (db / 20) / (e + 1e-12)


k.level = _level_ring


def buf(s): return np.zeros(int(round(s * SR)))
def tt(s): return np.arange(int(round(s * SR))) / SR
def put(b, x, at, db=0.0, ring=False): pd.add(b, k.level(x, db), at, ring)          # level() fades only the last 12 ms
def fit(x, s): n = int(round(s * SR)); return np.pad(x, (0, max(n - len(x), 0)))[:n]
def env(s, *points): return np.interp(tt(s), *zip(*points))
def smooth(rng, n, lo, hi): return pd.unit(pd.band(rng.normal(0, 1, n), lo, hi))       # slow random curve, -1..1


# ---- sources ------------------------------------------------------------------------------------------------------------
def osc(freq, kind="sine", duty=0.5):
    """freq: array in Hz (one per sample). kind sine, saw, pulse, tri; saw and pulse are softened, so no harsh aliasing."""
    ph = np.cumsum(freq) / SR; q = ph % 1
    if kind == "sine": return np.sin(TAU * ph)
    if kind == "tri": return 4 * np.abs(q - 0.5) - 1
    dt = np.maximum(freq / SR, 1e-9)
    def blep(q):
        return np.where(q < dt, 2 * q / dt - (q / dt) ** 2 - 1, np.where(q > 1 - dt, ((q - 1) / dt) ** 2 + 2 * (q - 1) / dt + 1, 0))
    saw = lambda q: 2 * q - 1 - blep(q)
    return saw(q) if kind == "saw" else (saw(q) - saw((q + 1 - duty) % 1)) * 0.5


def ring_modes(f0, seconds, rng, decay=1.0, partials=(1, 2.32, 4.25, 6.63, 9.38, 12.2), tilt=0.7, split=0.004):
    """Struck wine glass / plate / bell: inharmonic partials in beating pairs. Metal bar partials: 1, 2.76, 5.40, 8.93. Thick volcanic glass: low f0, short decay."""
    t = tt(seconds); s = np.zeros(len(t))
    for i, p in enumerate(partials):
        if f0 * p > 18000: break
        for d in (-split, split):
            s += tilt ** i * np.sin(TAU * f0 * p * (1 + d * rng.uniform(.5, 1.5)) * t + rng.uniform(0, TAU)) * np.exp(-t * (1 + .6 * i) / decay)
    return pd.unit(s)


def shards(rng, seconds, count, lo=1800, hi=9000, early=2.5, decay=0.05):
    """A shower of small glass pieces, most of them early."""
    s = buf(seconds)
    for _ in range(count):
        x = ring_modes(np.exp(rng.uniform(np.log(lo), np.log(hi))), 0.25, rng, rng.uniform(.4, 1.6) * decay, (1, 1.83, 2.71, 4.1))
        pd.add(s, x * rng.uniform(.1, 1) ** 1.5, seconds * .92 * rng.uniform() ** early, False)
    return pd.unit(s)


def bowed(freq, seconds, rng, partials=(1, 2.32, 4.25, 6.63), rough=0.15):
    """A glass or bowl that is rubbed: partials that swell and beat. freq: a number or a curve in Hz."""
    n = int(round(seconds * SR)); f = np.broadcast_to(np.asarray(freq, float), (n,)) * (1 + 0.004 * smooth(rng, n, .5, 6)); s = np.zeros(n)
    for i, p in enumerate(partials):
        s += .6 ** i * osc(f * p) * (.6 + .4 * smooth(rng, n, .3, 4)) * (1 + rough * smooth(rng, n, 30, 120))
    return pd.unit(s)


def clicks(rng, times, seconds, body, spread=0.25, ring=False):
    """Hard little taps at the given seconds, each a slightly different body. body(rng) -> short array."""
    s = buf(seconds); pool = [body(rng) for _ in range(24)]
    for at in times: pd.add(s, pool[rng.integers(24)] * rng.uniform(1 - 2 * spread, 1), at, ring)
    return s


def chitin(rng, lo=1200, hi=5200, decay=0.006):
    """One tap of a hard hollow leg."""
    f = np.exp(rng.uniform(np.log(lo), np.log(hi)))
    x = ring_modes(f, .06, rng, decay, (1, 1.52, 2.6, 3.9), .65, .02); p = pd.unit(pd.peel(rng, 1, .5 * lo, 1.6 * hi))
    x[: len(p)] += .5 * p
    return pd.unit(x)


def stridulate(rng, seconds, teeth, res=(1500, 2700, 4400), q=14):
    """A file drawn over an edge, as a cricket or a beetle. teeth: strokes per second, number or curve."""
    n = int(round(seconds * SR)); r = np.broadcast_to(np.asarray(teeth, float), (n,)) * (1 + .12 * smooth(rng, n, 2, 40))
    hit = (np.diff(np.floor(np.cumsum(r) / SR), prepend=0) > 0) * rng.uniform(.4, 1, n)
    return pd.unit(sum(resonate(hit, f * rng.uniform(.94, 1.06), q) for f in res))


def throat(freq, seconds, rng, vowels=((730, 1090, 2440), (300, 870, 2240)), rough=0.3, breath=0.15):
    """A throat: a buzz with jitter and subharmonics through moving vowel resonances. Slow, low and wide values make something large and wrong."""
    n = int(round(seconds * SR)); f = np.broadcast_to(np.asarray(freq, float), (n,)) * (1 + .02 * smooth(rng, n, 2, 14))
    src = osc(f, "saw") * (1 + rough * np.sign(osc(f / 2)) * (.5 + .5 * smooth(rng, n, 1, 9))) + breath * rng.normal(0, 1, n)
    q = np.linspace(0, len(vowels) - 1, n); v = np.asarray(vowels, float); s = np.zeros(n)
    outs = [sum(a * pd.unit(resonate(src, fr, b)) for fr, a, b in zip(row, (1, .6, .3), (7, 9, 11))) for row in v]
    for i, o in enumerate(outs): s += o * np.clip(1 - np.abs(q - i), 0, 1)
    return pd.unit(s)


def swarm(rng, seconds, count, lo, hi, kind="saw", flutter=(3, 17), ring=False):
    """Many wings: each voice wanders in pitch and comes and goes. ring=True closes the loop."""
    n = int(round(seconds * SR)); s = np.zeros(n)
    for _ in range(count):
        f = np.exp(rng.uniform(np.log(lo), np.log(hi))) * (1 + .09 * smooth(rng, n, .3, 3) + .03 * smooth(rng, n, *flutter))
        if ring: f *= np.ceil(f.sum() / SR) / (f.sum() / SR)                        # whole number of cycles
        s += osc(f, kind) * np.clip(.35 + .8 * smooth(rng, n, .2, 2.5), 0, 1) * rng.uniform(.3, 1)
    return pd.unit(s)                                                            # smooth() is made on a ring already


def whale(seconds, points, rng, partials=6, tilt=0.55, growl=0.1):
    """A gliding call. points: (second, Hz)."""
    f = np.exp(np.interp(tt(seconds), [p[0] for p in points], np.log([p[1] for p in points]))); n = len(f)
    f = np.exp(signal.savgol_filter(np.log(f), min(n // 2 * 2 - 1, 9601), 2)) * (1 + .006 * smooth(rng, n, 2, 7))
    return pd.unit(sum(tilt ** i * osc(f * (i + 1)) * (1 + growl * smooth(rng, n, 20, 60)) for i in range(partials)))


# ---- treatment ----------------------------------------------------------------------------------------------------------
def resonate(x, f, q): b, a = signal.iirpeak(min(f, .45 * SR), q, SR); return signal.lfilter(b, a, x)
def ringmod(x, f): return x * np.sin(TAU * np.broadcast_to(np.asarray(f, float), x.shape).cumsum() / SR)
def crush(x, amount): return np.tanh(amount * x) / np.tanh(amount)


def follow(x, ms=8.0):
    b, a = signal.butter(2, 1000 / ms / (SR / 2) / TAU * 2); return np.maximum(signal.filtfilt(b, a, np.abs(x)), 0)


def talk(shape, carrier, bands=22, lo=90, hi=9000, ms=9.0):
    """Vocoder: carrier takes over the movement of shape (a scream that makes a motor speak)."""
    n = min(len(shape), len(carrier)); edge = np.geomspace(lo, hi, bands + 1); s = np.zeros(n)
    for a, b in zip(edge, edge[1:]):
        c = pd.band(carrier[:n], a, b); s += c / (np.sqrt((c ** 2).mean()) + 1e-9) * follow(pd.band(shape[:n], a, b), ms)
    return pd.unit(s)


def grains(x, rng, seconds, size=0.08, density=40, spread=1.0, semis=(0, 0), ring=False):
    """A cloud of little pieces of a recording."""
    s = buf(seconds); m = int(size * SR); w = np.hanning(m)
    x = np.pad(x, (0, max(0, 4 * m - len(x))))
    for _ in range(int(density * seconds)):
        at = rng.uniform(0, 1); g = x
        p = 2 ** (rng.uniform(*semis) / 12); src = np.arange(m) * p
        o = rng.uniform(0, max(len(g) - m * p - 2, 1)) if spread >= 1 else np.clip(at * (len(g) - m * p) + rng.uniform(-spread, spread) * SR, 0, max(len(g) - m * p - 2, 1))
        pd.add(s, w * np.interp(o + src, np.arange(len(g)), g), at * (seconds if ring else max(seconds - size, 0)), ring)
    return pd.unit(s)


def freeze(x, rng, seconds, at=0.1, size=8192):
    """One moment of a recording held for ever (random phases): turns a scream or an engine into a drone. The result is a perfect ring."""
    i = int(at * SR); g = np.pad(x, (0, size))[i: i + size] * np.hanning(size); mag = np.abs(np.fft.rfft(g)); n = int(round(seconds * SR))
    m = np.interp(np.fft.rfftfreq(n, 1 / SR), np.fft.rfftfreq(size, 1 / SR), mag)
    return pd.unit(np.fft.irfft(m * np.exp(1j * rng.uniform(0, TAU, len(m))), n))


def space(x, rng, decay=0.8, share=0.3, lo=60, hi=4000, ring=False):
    """Room. decay in seconds (to about -9 dB); the tail is cut at the end of x, so leave time for it."""
    return x + share * pd.unit(pd.conv(x, pd.cave(rng, min(decay * 4, 8), decay, lo, hi), ring)) * np.abs(x).max()


def radio(x, lo=380, hi=2900, dirt=3.0): return pd.band(crush(pd.unit(pd.band(x, lo, hi)), dirt), lo, hi * 1.2)


# ---- output -------------------------------------------------------------------------------------------------------------
def finish(x, slot):
    n = int(round(slot["seconds"] * SR)); x = np.nan_to_num(np.asarray(x, float)); loop = slot["loop"]
    if loop: assert abs(len(x) - n) <= 1, "a loop must be written on a ring of exactly %d samples, got %d (k.seamless helps)" % (n, len(x))
    x = fit(x, slot["seconds"]); x = pd.band(x - x.mean(), 28, 15000, 3)
    if not loop:
        ends = "ENDS" in slot["timing"]
        x = k.fade(x, .0008, .004 if ends else min(.12, .15 * slot["seconds"]))
    x /= np.abs(x).max() + 1e-12
    e = np.sqrt((x ** 2).mean()); over = min(max(.11 / (e + 1e-9), 1), 3.5)                # very peaky sounds are rounded a little
    if over > 1.05: x = np.tanh(over * x) / np.tanh(over)
    return .84 * x / (np.abs(x).max() + 1e-12)


def _one(job):
    module, section, fam, slot = job
    import importlib
    t0 = time.time(); m = importlib.import_module(module); d = m.D[section][fam]
    rng = np.random.default_rng(zlib.crc32(("%s/%s/%s" % (section, fam, slot["id"])).encode()) + d.get("seed", 0))
    try:
        x = finish(d["slots"][slot["id"]](rng), slot)
    except Exception as e:
        import traceback; return "FAILED %s/%s/%s: %s" % (section, fam, slot["id"], traceback.format_exc()[-700:])
    os.makedirs(HOME + "new/" + section, exist_ok=True)
    sf.write(HOME + "new/%s/%s_%s.wav" % (section, fam, slot["id"]), x, SR, subtype="PCM_16")
    dt = time.time() - t0
    return "slow %.0f s %s/%s/%s" % (dt, section, fam, slot["id"]) if dt > 20 else ""


def render(module, argv, workers=6):
    """argv: nothing (all), or filters as nest_beat, nest_beat/B, nest_beat/B/mother."""
    from concurrent.futures import ProcessPoolExecutor
    import importlib
    m = importlib.import_module(module); jobs = []; t0 = time.time()
    for section, fams in m.D.items():
        for fam, d in fams.items():
            for slot in catalog.S[section]["slots"]:
                key = "%s/%s/%s" % (section, fam, slot["id"])
                if slot["id"] in d["slots"] and (not argv or any((key + "/").startswith(a.rstrip("/") + "/") for a in argv)): jobs.append((module, section, fam, slot))
    with ProcessPoolExecutor(workers) as ex:
        for r in ex.map(_one, jobs):
            if r: print(r)
    os.makedirs(HOME + "meta", exist_ok=True)
    json.dump({s: {f: {a: d[a] for a in ("name", "line", "made")} for f, d in fams.items()} for s, fams in m.D.items()}, open(HOME + "meta/%s.json" % module, "w", encoding="utf8"), indent=1)
    print("rendered %d in %.0f s" % (len(jobs), time.time() - t0))
