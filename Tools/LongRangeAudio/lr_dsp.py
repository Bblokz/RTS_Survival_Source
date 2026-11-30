"""Shared DSP for long-range ("far layer") weapon sounds. Plain numpy/scipy/soundfile, 48 kHz mono float64.

Building blocks used by lr_rollout_render.py; recipes (per weapon option) only combine these with numbers.
"""
import os
from math import gcd

import numpy as np
import soundfile as sf
from scipy import signal

RATE = 48000
LR = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/'
SRC_DIRS = [LR + 'rollout/src/', LR + 'src/']
_CACHE = {}


def load(name):
    """Mono 48 kHz wave by stem; searches rollout/src (every launch cue's waves) then src (distant/boom library)."""
    if name in _CACHE:
        return _CACHE[name]
    for d in SRC_DIRS:
        p = d + name + '.wav'
        if os.path.isfile(p):
            x, sr = sf.read(p, always_2d=True)
            m = x.mean(1)
            if sr != RATE:
                g = gcd(int(sr), RATE)
                m = signal.resample_poly(m, RATE // g, int(sr) // g)
            _CACHE[name] = m.astype(np.float64)
            return _CACHE[name]
    raise FileNotFoundError(name)


def onset_trim(x, pre=0.002, thr=0.08):
    a = np.abs(x)
    if a.max() <= 0:
        return x
    i = max(0, int(np.argmax(a > a.max() * thr)) - int(pre * RATE))
    return x[i:]


def filt(x, kind, fc, order=2):
    fc = float(np.clip(fc, 10, RATE / 2 - 200))
    return signal.sosfilt(signal.butter(order, fc, btype=kind, fs=RATE, output='sos'), x)


def taper(x, keep, fade):
    n, f = int(keep * RATE), int(fade * RATE)
    y = x[:n + f].copy()
    if len(y) > n:
        y[n:] *= np.cos(np.linspace(0, np.pi / 2, len(y) - n)) ** 2
    return y


def soften(x, amount_db, attack=0.0008, release=0.06):
    """Fast peak compressor (4:1 above the body level, at most amount_db): far shots lose their snap."""
    if amount_db <= 0:
        return x
    a, r = np.exp(-1 / (attack * RATE)), np.exp(-1 / (release * RATE))
    ax = np.abs(x)
    # attack/release follower; vectorised in blocks is overkill for <6 s, plain loop is ~0.2 s
    env = np.empty_like(x)
    e = 0.0
    for i in range(len(x)):
        c = ax[i]
        e = a * e + (1 - a) * c if c > e else r * e + (1 - r) * c
        env[i] = e
    ref = np.percentile(env[env > 1e-6], 70) if np.any(env > 1e-6) else 1
    gain = np.maximum(env / (ref + 1e-12), 1.0) ** (-0.75)
    return x * np.clip(gain, 10 ** (-amount_db / 20), 1.0)


def drive(x, amount):
    """Soft saturation 0..1 (adds grit/density, the way a distant blast sounds 'torn')."""
    if amount <= 0:
        return x
    k = 1 + 9 * amount
    pk = np.abs(x).max() + 1e-12
    return np.tanh(k * x / pk) / np.tanh(k) * pk


def pitch(x, p):
    if abs(p - 1) < 1e-4:
        return x
    n = int(len(x) / p)
    return np.interp(np.linspace(0, len(x) - 1, n), np.arange(len(x)), x)


def crack_layer(x, gain_db, hp=2500, length=0.012):
    """High-passed copy of the first few ms: the supersonic crack that still reaches the listener at range."""
    n = int(length * RATE)
    c = filt(x[:n * 3].copy(), 'highpass', hp, 2)[:n * 3]
    c[n:] *= np.linspace(1, 0, len(c) - n) ** 2 if len(c) > n else 1
    return c * 10 ** (gain_db / 20)


def sub_thump(freq, decay, length, gain_db):
    """Synthetic decaying sine with a short pitch drop: low weight of a big muzzle blast far away."""
    n = int(length * RATE)
    t = np.arange(n) / RATE
    f = freq * (1 + 0.6 * np.exp(-t / 0.03))
    ph = 2 * np.pi * np.cumsum(f) / RATE
    env = (1 - np.exp(-t / 0.006)) * np.exp(-t / max(decay, 0.02))
    return np.sin(ph) * env * 10 ** (gain_db / 20)


def outdoor_ir(rng, t60_low, t60_high, length, predelay, echoes, early=6, early_gain=(0.25, 0.55), swell=0.06,
               flutter=None, slap=None):
    """Synthetic open-air impulse response: direct + ground/treeline reflections + two-band diffuse decay (highs
    die first) + distinct low-passed terrain echoes (+ optional hard urban slaps and slow 'rolling' flutter)."""
    n = int(length * RATE)
    t = np.arange(n) / RATE
    noise_l = filt(rng.standard_normal(n), 'lowpass', 700, 4)
    noise_h = filt(rng.standard_normal(n), 'highpass', 700, 4)
    diffuse = noise_l * 10 ** (-3 * t / t60_low) + 0.6 * noise_h * 10 ** (-3 * t / t60_high)
    if swell > 0:
        diffuse *= np.clip(t / swell, 0, 1)
    if flutter:
        rate, depth = flutter
        lfo = 1 - depth * 0.5 * (1 + np.sin(2 * np.pi * rate * t + rng.uniform(0, 6.28)))
        diffuse *= lfo
    p = int(predelay * RATE)
    ir = np.zeros(n + p + 1)
    ir[p:p + n] += diffuse / np.sqrt(np.mean(diffuse ** 2) * RATE * 0.1 + 1e-12)
    for _ in range(int(early)):
        d = int(rng.uniform(0.008, 0.09) * RATE)
        ir[d] += rng.uniform(*early_gain) * (-1 if rng.random() < 0.3 else 1)
    ir[0] += 1.0
    for delay, gain_db, lp in echoes:
        d = int(delay * RATE)
        if d >= len(ir):
            continue
        tap = np.zeros(int(0.08 * RATE))
        tap[0] = 10 ** (gain_db / 20)
        tap = filt(tap, 'lowpass', lp, 2)
        ir[d:d + len(tap)] += tap[:max(0, len(ir) - d)]
    for delay, gain_db in (slap or []):
        d = int(delay * RATE)
        if d < len(ir):
            ir[d] += 10 ** (gain_db / 20)
    return ir


def kweight_st(x, win=0.4):
    """Approximate K-weighted short-term loudness max (dB)."""
    y = filt(x, 'highpass', 60, 2)
    b, a = signal.iirfilter(1, 1500, btype='highpass', fs=RATE)
    y = y + 0.58 * signal.lfilter(b, a, y)
    w = int(win * RATE)
    if len(y) < w:
        y = np.pad(y, (0, w - len(y)))
    c = np.concatenate([[0.0], np.cumsum(y ** 2)])
    return 10 * np.log10(((c[w:] - c[:-w]) / w).max() + 1e-12)


def band_profile(x):
    """Log-spaced band energies (dB, 24 bands 40 Hz-12 kHz) for comparing timbres."""
    f, p = signal.welch(x, RATE, nperseg=4096)
    edges = np.geomspace(40, 12000, 25)
    out = []
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (f >= lo) & (f < hi)
        out.append(10 * np.log10(p[m].mean() + 1e-20))
    out = np.array(out)
    return out - out.max()


def envelope_db(x, hop=0.01):
    h = int(hop * RATE)
    n = len(x) // h
    e = np.sqrt(np.mean(x[:n * h].reshape(n, h) ** 2, axis=1) + 1e-20)
    return 20 * np.log10(e / (e.max() + 1e-20))


def describe(x):
    """Metrics an agent can read instead of listening."""
    env = envelope_db(x)
    above = np.where(env > -40)[0]
    f, p = signal.welch(x, RATE, nperseg=4096)
    cen = float((f * p).sum() / (p.sum() + 1e-20))
    low = float(p[f < 150].sum() / (p.sum() + 1e-20))
    return dict(len_s=round(len(x) / RATE, 3), ring_s=round(float(above[-1]) * 0.01 if len(above) else 0, 2),
                centroid_hz=round(cen), sub150_share=round(low, 3), kw_db=round(float(kweight_st(x)), 2),
                peak_db=round(float(20 * np.log10(np.abs(x).max() + 1e-12)), 2))


def distance(a, b):
    """Timbre + envelope difference between two sounds (0 = identical; ~3+ = clearly different)."""
    pa, pb = band_profile(a), band_profile(b)
    ea, eb = envelope_db(a), envelope_db(b)
    n = min(len(ea), len(eb), 400)
    spec = float(np.sqrt(np.mean((pa - pb) ** 2)))
    env = float(np.sqrt(np.mean((np.maximum(ea[:n], -60) - np.maximum(eb[:n], -60)) ** 2)))
    return round(spec / 3 + env / 6, 2)
