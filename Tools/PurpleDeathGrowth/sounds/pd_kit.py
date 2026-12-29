"""Tools for the danger sounds: recordings of the project, bent, stretched and laid over each other.

Recordings come from Saved/Paris/death2/sound/raw (pd_export_raw.py writes them there). Everything is mono, 48 kHz, float.
"""
import functools
import glob
import os

import numpy as np
import soundfile
from scipy import signal

import pd_sounds as pd

SR = pd.SR
RAW = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/sound/raw/"


@functools.lru_cache(maxsize=None)
def raw(name):
    """A recording as it is, without the silence at both ends, loudest sample 1."""
    x, sr = soundfile.read(RAW + name + ".wav", dtype="float64", always_2d=True)
    x = x.mean(axis=1)
    if sr != SR:
        g = np.gcd(int(sr), SR)
        x = signal.resample_poly(x, SR // g, int(sr) // g)
    x = pd.band(x - x.mean(), 20, 20000, 2)
    x /= np.abs(x).max() + 1e-9
    loud = np.nonzero(np.abs(x) > 0.012)[0]
    return x[max(loud[0] - 48, 0): loud[-1] + 480].copy()


def names(pattern):
    found = sorted(os.path.basename(p)[:-4] for p in glob.glob(RAW + pattern + ".wav"))
    assert found, pattern
    return found


def pick(rng, pattern):
    return raw(str(rng.choice(names(pattern))))


def pitched(x, semitones):
    """Tape speed: lower is also longer."""
    if abs(semitones) < 0.01:
        return x
    n = max(int(len(x) * 2 ** (-semitones / 12)), 16)
    return signal.resample(x, n)


def stretched(x, factor, grain=0.09, rng=None):
    """Longer or shorter at the same pitch, by laid-over grains; rough on purpose for flesh and stone."""
    rng = rng or np.random.default_rng(3)
    size = int(grain * SR)
    if len(x) <= size:
        return x
    n = int(len(x) * factor)
    out, hop = np.zeros(n + size), size // 4
    window = np.hanning(size)
    for at in range(0, n, hop):
        src = int(np.clip(at / factor + rng.uniform(-0.15, 0.15) * size, 0, len(x) - size))
        out[at: at + size] += window * x[src: src + size]
    return out[:n] / 1.5


def seconds(x, length, rng=None):
    """Exactly this long at the same pitch."""
    y = stretched(x, length * SR / len(x), rng=rng)
    y = np.pad(y, (0, max(int(length * SR) - len(y), 0)))[: int(length * SR)]
    return fade(y, 0.004, 0.03)


def fade(x, first, last):
    x = x.copy()
    a, b = min(int(first * SR), len(x)), min(int(last * SR), len(x))
    if a:
        x[:a] *= np.linspace(0, 1, a)
    if b:
        x[-b:] *= np.linspace(1, 0, b) ** 1.5
    return x


def shape(x, points):
    """Volume curve through (second, level) points."""
    t = np.arange(len(x)) / SR
    return x * np.interp(t, *zip(*points))


def drive(x, amount):
    return np.tanh(amount * x) / np.tanh(amount)


def glide(x, start, end, curve=1.0):
    """The pitch slides from start to end (semitones) while it plays."""
    q = np.linspace(0, 1, len(x))
    speed = 2 ** ((start + (end - start) * q ** curve) / 12)
    where = np.cumsum(speed)
    where = where[where < len(x) - 1]
    return np.interp(where, np.arange(len(x)), x)


def level(x, db):
    """Loudest 50 ms at this many dBFS; the last 12 ms fade, so a cut never clicks."""
    x = fade(x, 0.0, 0.012)
    k = int(0.05 * SR)
    p = np.pad(x, (0, k))
    e = np.sqrt((p[: len(p) // k * k].reshape(-1, k) ** 2).mean(axis=1)).max()
    return x * 10 ** (db / 20) / (e + 1e-12)


def lay(length, *layers):
    """Layers are (signal, at second, dB of its loudest 50 ms)."""
    s = np.zeros(int(length * SR))
    for x, at, db in layers:
        pd.add(s, level(x, db), at, False)
    return s


def ring_lay(s, x, at, db):
    pd.add(s, level(x, db), at, True)


def room(rng, x, seconds_, decay, lo, hi, share, ring=False):
    return x + share * pd.conv(x, pd.cave(rng, seconds_, decay, lo, hi), ring)


def seamless(x, length, cross=1.5):
    """A loop out of a recording: the end is laid over the beginning."""
    n, c = int(length * SR), int(cross * SR)
    if len(x) < n + c:
        x = np.tile(x, int(np.ceil((n + c) / len(x))))
    y = x[: n + c].copy()
    q = np.linspace(0, 1, c)
    y[:c] = y[:c] * np.sqrt(q) + y[n: n + c] * np.sqrt(1 - q)
    return y[:n]
