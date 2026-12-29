"""Sounds made by script: burning magnesium (loop), its ignition, and the ten seconds of the warning. 48 kHz mono WAV."""
import numpy as np
from scipy import signal
from scipy.io import wavfile

OUT, RATE = "V:/RR_Velbert/death/sounds/", 48000
r = np.random.default_rng(7)


def band(x, low, high):
    return signal.sosfilt(signal.butter(3, [low, high], "band", fs=RATE, output="sos"), x)


def slow(n, hz, lo, hi):
    points = r.uniform(lo, hi, int(n / RATE * hz) + 3)
    return np.interp(np.arange(n) / RATE * hz, np.arange(len(points)), points)


def crackle(n, per_second, low, high):
    out = np.zeros(n)
    for at in r.integers(0, n - 4000, int(n / RATE * per_second)):
        long = r.integers(60, 1400)
        out[at:at + long] += r.normal(size=long) * np.exp(-np.arange(long) / (long / 5)) * r.uniform(.2, 1) ** 2
    return band(out, low, high)


def store(name, x, peak):
    x = x / np.abs(x).max() * peak
    wavfile.write(OUT + name + ".wav", RATE, (x * 32767).astype(np.int16))
    print(name, "%.1f s, rms %.3f" % (len(x) / RATE, np.sqrt((x ** 2).mean())))


def loop(x, fade):
    """The tail is laid over the head, so the end runs into the start."""
    k = int(fade * RATE)
    w = np.sin(np.linspace(0, np.pi / 2, k))
    head = x[:k] * w + x[-k:] * w[::-1]
    return np.concatenate([head, x[k:-k]])


import os
os.makedirs(OUT, exist_ok=True)
n = 13 * RATE
fizz = band(r.normal(size=n), 2600, 9000) * slow(n, 9, .5, 1) * .30 + band(r.normal(size=n), 300, 1100) * slow(n, 5, .3, 1) * .30
roar = band(r.normal(size=n), 60, 190) * slow(n, 3, .5, 1) * .9
store("S_VEL_DTH_Magnesium", loop(fizz + roar + crackle(n, 26, 900, 9000) * 1.1, 1.0), .7)

n = int(2.6 * RATE)
t = np.arange(n) / RATE
strike = band(r.normal(size=n), 1200, 10000) * (np.exp(-t * 26) * 1.4 + np.clip((t - .12) * 2.4, 0, 1) * np.exp(-np.clip(t - .5, 0, 9) * 1.6))
thump = np.sin(2 * np.pi * (58 * t + 30 * (1 - np.exp(-t * 9)) / 9)) * np.exp(-t * 7) * np.clip(t * 60, 0, 1) * .8
store("S_VEL_DTH_Ignite", (strike * .6 + thump + crackle(n, 50, 1500, 9000) * np.exp(-t * 1.2)) * np.clip((2.6 - t) * 4, 0, 1), .85)

n = int(10.4 * RATE)
t = np.arange(n) / RATE
rise = np.clip(t / 10, 0, 1)
hiss = band(r.normal(size=n), 1500, 7000) * (.9 * np.exp(-t * .55) + .30) * slow(n, 7, .7, 1)
whistle = np.sin(2 * np.pi * np.cumsum(1500 - 620 * rise + 40 * slow(n, 6, -1, 1)) / RATE) * .10 * np.exp(-t * .3)
groan = signal.sawtooth(2 * np.pi * np.cumsum(41 + 26 * rise ** 2 + 5 * slow(n, 3, -1, 1)) / RATE)
groan = band(groan, 50, 420) * (.15 + 1.1 * rise ** 1.6)
beat = sum(np.where(t > at, np.exp(-np.clip(t - at, 0, 9) * 9) * np.sin(2 * np.pi * 47 * (t - at)), 0) for at in np.cumsum(np.linspace(1.5, .42, 11)))
wet = crackle(n, 34, 250, 2200) * (.3 + 2.0 * rise)
store("S_VEL_DTH_Warning", (hiss * .55 + whistle + groan * .55 + beat * 1.2 * (.4 + rise) + wet) * np.clip((10.4 - t) * 5, 0, 1) * np.clip(t * 50, 0, 1), .88)
