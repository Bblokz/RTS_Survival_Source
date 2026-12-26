"""Sounds of the Purple Death, synthesized (numpy only, no recordings, no downloads).

    python pd_sounds.py [Name ...]   ->  Saved/Paris/living/pd_sound/audio/S_PurpleDeath_<Name>.wav (mono, 48 kHz) + report.json + spectra.png

Loops are written on a ring, so they have no seam. The beats sit where the material M_PD_Organism swells:
    x = frac(time * SwellRate - order * 0.18);  swell = smoothstep(0, 0.28, x) * (1 - smoothstep(0.28, 0.95, x))
Nest body 0.35 beats per second: 7 beats = 20 s. Heart body 0.28: 7 beats = 25 s, and its core beats twice as fast.
A warning shakes the ground every 2.4 s: 10 shocks = 24 s.
Change a rate in the material and the game stretches the loop to it (small changes only; the pitch moves along).
"""
import json
import os
import sys
import wave

import numpy as np

import pd_bands

SR = 48000
TAU = 2 * np.pi
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/pd_sound/audio/"
NEST_RATE, HEART_RATE, SHOCK = 0.35, 0.28, 2.4


# ---- tools --------------------------------------------------------------------------------------------------------------
def band(x, lo, hi, slope=4.0):
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** (2 * slope)) / np.sqrt(1 + (f / hi) ** (2 * slope))
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))


def unit(x):
    return x / (np.abs(x).max() + 1e-12)


def noise(rng, n, lo, hi):
    return unit(band(rng.normal(0, 1, n), lo, hi))


def add(buf, sig, at, ring=True):
    """Puts sig into buf at a second; past the end it goes on at the start (loops) or is lost (single sounds)."""
    k = int(at * SR) + np.arange(len(sig))
    if ring:
        np.add.at(buf, k % len(buf), sig)
    else:
        ok = (k >= 0) & (k < len(buf))
        buf[k[ok]] += sig[ok]


def conv(x, ir, ring=True):
    n = len(x) if ring else len(x) + len(ir)
    return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)[: len(x)]


def cave(rng, seconds, decay, lo, hi):
    n = int(seconds * SR)
    r = band(rng.normal(0, 1, n) * np.exp(-np.arange(n) / SR / decay), lo, hi)
    r[: int(0.012 * SR)] = 0
    return r / np.sqrt((r ** 2).sum())


def ramp(t, a, b):
    q = np.clip((t - a) / (b - a), 0, 1)
    return q * q * (3 - 2 * q)


def modes(freqs, decays, amps, rng, seconds=0.8):
    t = np.arange(int(seconds * SR)) / SR
    return sum(a * np.sin(TAU * f * t + rng.uniform(0, TAU)) * np.exp(-t / d) for f, d, a in zip(freqs, decays, amps))


# ---- flesh --------------------------------------------------------------------------------------------------------------
def thump(rng, f0, f1, decay, level, wet=0.3):
    """A muscle that closes: a low drop, some overtones so small speakers have it too, and wet skin on top."""
    n = int(decay * 7 * SR)
    t = np.arange(n) / SR
    f = f1 + (f0 - f1) * np.exp(-t / (0.35 * decay))
    body = np.sin(TAU * np.cumsum(f) / SR) * np.exp(-t / decay) * (1 - np.exp(-t / 0.012))
    body = np.tanh(1.9 * body) / np.tanh(1.9)
    skin = noise(rng, n, 110, 520) * np.exp(-t / (0.5 * decay)) * (1 - np.exp(-t / 0.018))
    return level * (body + wet * skin)


def blup(rng, f0, level):
    """One bubble in thick fluid."""
    n = int(rng.uniform(0.05, 0.13) * SR)
    q = np.arange(n) / n
    f = f0 * (1 + rng.uniform(0.6, 1.8) * q ** 1.5)
    return level * np.sin(TAU * np.cumsum(f) / SR) * np.sin(np.pi * q) ** 0.7 * np.exp(-1.8 * q)


def peel(rng, level, lo=700, hi=4200):
    """Sticky skin that lets go: a very short, damped click."""
    n = int(0.05 * SR)
    t = np.arange(n) / SR
    f = np.exp(rng.uniform(np.log(lo), np.log(hi)))
    s = np.sin(TAU * f * t * (1 + 3 * t) + rng.uniform(0, TAU)) + 0.8 * rng.normal(0, 1, n)
    return level * band(s, 0.5 * f, 1.7 * f, 2) * np.exp(-t / rng.uniform(0.002, 0.009)) * (1 - np.exp(-t / 0.0006))


def creak(rng, seconds, rate, body, wobble=0.25):
    """Stick-slip of stretched sinew: little jerks, faster in the middle, ringing in the body."""
    n = int(seconds * SR)
    q = np.arange(n) / n
    pull = np.sin(np.pi * q) ** 1.2
    speed = (rate[0] + (rate[1] - rate[0]) * pull) * (1 + wobble * unit(band(rng.normal(0, 1, n), 0.5, 7)))
    hits = (np.diff(np.floor(np.cumsum(speed) / SR), prepend=0) > 0) * rng.uniform(0.3, 1.0, n)
    return unit(conv(np.concatenate([hits * pull, np.zeros(len(body))]), body))


def sinew(rng, low=1.0):
    f = np.array((148, 233, 377, 590, 940)) * low
    return modes(f, (0.07, 0.06, 0.045, 0.03, 0.02), (0.7, 1, 0.8, 0.45, 0.2), rng, 0.4)


def gurgle(rng, n, lo, hi, busy):
    """Breath through fluid: noise that is chopped irregularly."""
    chop = np.clip(0.45 + 0.75 * unit(band(rng.normal(0, 1, n), 3, busy)), 0.05, 1.2)
    return noise(rng, n, lo, hi) * chop


def spray(rng, buf, at, seconds, drops, level):
    """Fluid thrown up and falling: a hiss that sinks in pitch, then single drops on the ground."""
    n = int(seconds * SR)
    t = np.arange(n) / SR
    high = noise(rng, n, 1500, 7500) * np.exp(-t / (0.16 * seconds))
    low = noise(rng, n, 350, 1700) * np.exp(-t / (0.30 * seconds)) * (1 - np.exp(-t / 0.05))
    add(buf, level * (0.75 * high + 0.9 * low) * (1 - np.exp(-t / 0.004)), at, False)
    for _ in range(drops):
        when = at + 0.35 + (seconds + 0.5) * rng.beta(1.3, 2.6)
        size = rng.uniform(0.25, 1.0)
        n1 = int(0.07 * SR)
        t1 = np.arange(n1) / SR
        add(buf, level * 0.42 * size * noise(rng, n1, 220, 2600) * np.exp(-t1 / (0.006 + 0.012 * size)), when, False)
        if size > 0.6:
            add(buf, blup(rng, rng.uniform(260, 620), level * 0.3 * size), when + 0.01, False)


def tear(rng, seconds, density, lo, hi):
    """Wet leather that rips: many fibres that snap, first few, then all, then few."""
    n = int(seconds * SR)
    buf = np.zeros(n + SR // 10)
    count = int(density * seconds)
    for when in np.sort(rng.beta(1.6, 2.2, count)) * seconds:
        add(buf, peel(rng, rng.uniform(0.2, 1.0) ** 1.6, lo, hi), when, False)
    q = np.arange(n) / n
    rip = noise(rng, n, lo, hi) * np.sin(np.pi * q ** 0.7) ** 1.4 * np.clip(0.5 + 0.8 * unit(band(rng.normal(0, 1, n), 14, 70)), 0, 1.3)
    buf[:n] += 0.8 * rip
    return unit(buf)


# ---- loops --------------------------------------------------------------------------------------------------------------
def nest_beat(rng):
    beats, period = 7, 1 / NEST_RATE
    n = int(round(beats * period * SR))
    s = np.zeros(n)
    for k in range(beats):
        at = k * period
        add(s, thump(rng, 74, 43, 0.19, rng.uniform(0.92, 1.05), 0.36), at + 0.13 * period)
        # breathes in while it swells, out while it sinks
        m = int(0.36 * period * SR)
        q = np.arange(m) / m
        add(s, 0.27 * gurgle(rng, m, 420, 1900, 22) * np.sin(np.pi * q ** 1.5) ** 1.2 * rng.uniform(0.8, 1.1), at + 0.02 * period)
        m = int(0.60 * period * SR)
        q = np.arange(m) / m
        add(s, 0.36 * gurgle(rng, m, 190, 1050, 14) * np.sin(np.pi * q ** 0.55) ** 1.3 * rng.uniform(0.85, 1.1), at + 0.37 * period)
        for _ in range(rng.integers(4, 8)):
            add(s, blup(rng, rng.uniform(130, 420), rng.uniform(0.05, 0.16)), at + period * rng.uniform(0.4, 0.95))
        if rng.random() < 0.6:
            add(s, 0.08 * creak(rng, 0.7, (14, 38), sinew(rng)), at + 0.1 * period)
    s += 0.05 * noise(rng, n, 45, 190)
    return s + 0.30 * conv(s, cave(rng, 1.3, 0.30, 60, 1500))


def heart_beat(rng):
    beats, period = 7, 1 / HEART_RATE
    n = int(round(beats * period * SR))
    s = np.zeros(n)
    for k in range(2 * beats):                              # the core: lub-dub twice for every swell of the body
        at, big = k * period / 2, k % 2 == 0
        level = 1.0 if big else 0.66
        add(s, thump(rng, 62, 33, 0.27, level, 0.55), at + 0.055 * period)
        add(s, thump(rng, 84, 45, 0.17, 0.62 * level, 0.70), at + 0.055 * period + 0.40)
        m = int(0.95 * SR)                                  # what it pumps away runs through thick vessels
        q = np.arange(m) / m
        add(s, 0.34 * level * gurgle(rng, m, 120, 760, 11) * np.sin(np.pi * q ** 0.6) ** 1.5, at + 0.055 * period + 0.46)
    for k in range(beats):                                  # the walls groan as the whole body swells
        add(s, 0.22 * creak(rng, 1.3, (9, 26), sinew(rng, 0.7)), k * period + 0.03 * period)
        for _ in range(3):
            add(s, blup(rng, rng.uniform(80, 210), rng.uniform(0.08, 0.18)), (k + rng.uniform(0.35, 0.95)) * period)
    s += 0.07 * noise(rng, n, 32, 110)
    return s + 0.42 * conv(s, cave(rng, 2.4, 0.6, 40, 900))


def crawl(rng):
    n = 24 * SR
    s = np.zeros(n)
    slow = np.clip(0.55 + 0.6 * unit(band(rng.normal(0, 1, n), 0.05, 0.7)), 0.12, 1.2)      # it creeps in pushes
    for when in rng.uniform(0, 24, 620):
        add(s, peel(rng, slow[int(when * SR) % n] * rng.uniform(0.12, 1.0) ** 2.2, 500, 3600), when)
    for when in rng.uniform(0, 24, 26):
        add(s, 0.20 * rng.uniform(0.4, 1) * creak(rng, rng.uniform(0.25, 0.8), (22, 70), sinew(rng, 1.5)), when)
    for when in rng.uniform(0, 24, 60):
        add(s, blup(rng, rng.uniform(260, 800), 0.18 * rng.uniform(0.3, 1)), when)
    s += 0.16 * noise(rng, n, 170, 760) * slow ** 1.5 * np.clip(0.6 + 0.6 * unit(band(rng.normal(0, 1, n), 2, 12)), 0.05, 1.2)
    return s


def warning(rng):
    shocks = 10
    n = int(shocks * SHOCK * SR)
    t = np.arange(n) / SR
    since = t % SHOCK
    push = (1 - np.exp(-since / 0.05)) * np.exp(-since / 0.75)
    push = np.minimum(push, ramp(-since, -SHOCK, -SHOCK + 0.12))
    s = noise(rng, n, 26, 82) * (0.30 + 0.95 * push) + 0.30 * noise(rng, n, 70, 210) * (0.15 + push)
    for k in range(shocks):
        at = k * SHOCK
        add(s, thump(rng, 58, 30, 0.30, 0.65 * rng.uniform(0.85, 1.1), 0.25), at + 0.02)
        add(s, 0.34 * rng.uniform(0.7, 1.1) * creak(rng, rng.uniform(0.7, 1.2), (12, 46), sinew(rng, rng.uniform(0.6, 0.95))), at + 0.30)
        for _ in range(rng.integers(2, 6)):
            add(s, blup(rng, rng.uniform(110, 330), rng.uniform(0.06, 0.17)), at + rng.uniform(0.5, 2.2))
        for _ in range(9):                                  # grit that jumps on the seal
            add(s, peel(rng, 0.13 * rng.uniform(0.2, 1), 1500, 5000), at + rng.gamma(1.6, 0.13))
    return s + 0.25 * conv(s, cave(rng, 1.6, 0.4, 40, 1200))


# ---- single sounds ------------------------------------------------------------------------------------------------------
def nest_burst(rng):
    s = np.zeros(int(4.2 * SR))
    add(s, 0.75 * tear(rng, 1.15, 620, 420, 3800), 0.0, False)          # six flaps in 1.2 s
    add(s, thump(rng, 92, 31, 0.42, 1.25, 0.5), 0.10, False)
    add(s, 0.42 * creak(rng, 1.0, (30, 95), sinew(rng, 0.8)), 0.05, False)
    for k in range(6):
        add(s, thump(rng, 120, 62, 0.09, rng.uniform(0.25, 0.45), 0.9), 0.35 + 0.17 * k + rng.uniform(0, 0.08), False)
    spray(rng, s, 0.16, 2.0, 46, 0.62)
    for _ in range(12):
        add(s, blup(rng, rng.uniform(90, 300), rng.uniform(0.1, 0.25)), rng.uniform(1.0, 3.3), False)
    return s + 0.30 * conv(s, cave(rng, 1.8, 0.45, 50, 2600), False)


def heart_burst(rng):
    n = int(7.0 * SR)
    t = np.arange(n) / SR
    s = 0.85 * noise(rng, n, 24, 74) * ramp(t, 0, 0.5) * (1 - ramp(t, 3.4, 5.6))      # it pushes up for four seconds
    add(s, thump(rng, 78, 24, 0.62, 1.35, 0.4), 0.05, False)
    for when, level in ((0.1, 0.8), (1.15, 0.6), (2.2, 0.7), (3.1, 0.45)):
        add(s, level * tear(rng, 1.3, 480, 260, 2900), when, False)
        add(s, 0.6 * level * creak(rng, 1.6, (9, 40), sinew(rng, 0.5)), when, False)
    add(s, thump(rng, 66, 27, 0.55, 0.95, 0.4), 3.7, False)
    spray(rng, s, 0.25, 3.2, 60, 0.42)
    for _ in range(20):
        add(s, blup(rng, rng.uniform(60, 210), rng.uniform(0.12, 0.3)), rng.uniform(1.5, 5.8), False)
    return s + 0.40 * conv(s, cave(rng, 2.6, 0.7, 40, 1800), False)


def surge(rng):
    n = int(4.6 * SR)
    t = np.arange(n) / SR
    clench = np.where(t < 3.0, np.sin(np.pi * np.clip(t / 3.0, 0, 1)) ** 1.5, 0)      # the rim clenches for three seconds
    s = 0.9 * noise(rng, n, 28, 95) * clench + 0.45 * gurgle(rng, n, 120, 780, 17) * clench ** 1.4
    f = 41 + 24 * clench
    voice = np.sin(TAU * np.cumsum(f) / SR)
    s += 0.55 * np.tanh(2.4 * voice * (0.75 + 0.25 * unit(band(rng.normal(0, 1, n), 6, 30)))) * clench
    add(s, 0.40 * creak(rng, 2.4, (10, 52), sinew(rng, 0.55)), 0.2, False)
    add(s, thump(rng, 70, 28, 0.42, 1.1, 0.4), 1.5, False)
    m = int(2.6 * SR)                                        # the wave runs out through the cover
    q = np.arange(m) / m
    add(s, 0.42 * gurgle(rng, m, 240, 1700, 24) * (1 - np.exp(-q * 30)) * (1 - q) ** 1.8, 1.6, False)
    for when in 1.6 + 2.4 * rng.beta(1.2, 2.4, 70):
        add(s, peel(rng, 0.30 * rng.uniform(0.2, 1), 500, 3000), when, False)
    return s + 0.35 * conv(s, cave(rng, 2.2, 0.6, 40, 1500), False)


def weak_spot(rng):
    s = np.zeros(int(2.4 * SR))
    n = int(0.16 * SR)
    t = np.arange(n) / SR
    add(s, 1.0 * noise(rng, n, 260, 3200) * np.exp(-t / 0.022) * (1 - np.exp(-t / 0.0008)), 0.0, False)      # the slap
    add(s, thump(rng, 135, 52, 0.12, 1.0, 0.9), 0.002, False)
    add(s, 0.40 * tear(rng, 0.45, 520, 500, 4200), 0.02, False)
    spray(rng, s, 0.03, 1.1, 30, 0.75)
    for _ in range(9):
        add(s, blup(rng, rng.uniform(140, 420), rng.uniform(0.1, 0.24)), rng.uniform(0.4, 1.8), False)
    return s + 0.16 * conv(s, cave(rng, 0.9, 0.2, 80, 2800), False)


def groan(rng, seconds, f0, f1, level):
    """Not an animal: air pressed out of a body that falls in; the pitch sinks and breaks."""
    n = int(seconds * SR)
    q = np.arange(n) / n
    f = f0 * (f1 / f0) ** (q ** 0.8) * (1 + 0.035 * unit(band(rng.normal(0, 1, n), 1, 9)) * (1 + 2 * q))
    phase = np.cumsum(f) / SR
    pulse = np.exp(-((phase % 1.0) / 0.16)) + 0.35 * np.exp(-(((phase * 0.5) % 1.0) / 0.10)) * q      # breaks down an octave
    s = np.zeros(n)
    for lo, hi, g in ((60, 190, 1.0), (240, 420, 0.75), (620, 980, 0.32)):
        s += g * unit(band(pulse - pulse.mean() + 0.10 * rng.normal(0, 1, n), lo, hi, 3))
    breath = 0.40 * gurgle(rng, n, 180, 1300, 16) * (0.3 + 0.7 * q)
    shape = (1 - np.exp(-q * 14)) * (1 - ramp(q, 0.55, 1.0))
    return level * unit(s) * shape + level * breath * (1 - np.exp(-q * 9)) * (1 - ramp(q, 0.6, 1.0))


def crackle(rng, buf, start, end, count, level):
    """Wet things that dry out: ticks that get higher, thinner and rarer."""
    for w in rng.beta(1.5, 2.0, count):
        when = start + w * (end - start)
        add(buf, peel(rng, level * rng.uniform(0.15, 1.0) ** 2 * (1.1 - 0.75 * w), 900 + 1500 * w, 3000 + 5200 * w), when, False)
    n = int((end - start) * SR)
    q = np.arange(n) / n
    add(buf, 0.10 * level * noise(rng, n, 900, 4800) * np.sin(np.pi * q ** 0.6) ** 1.6 * np.clip(0.5 + 0.8 * unit(band(rng.normal(0, 1, n), 1, 9)), 0, 1.3), start, False)


def nest_death(rng):
    s = np.zeros(int(12.5 * SR))
    add(s, groan(rng, 3.9, 128, 46, 1.0), 0.0, False)
    add(s, thump(rng, 74, 27, 0.45, 0.85, 0.6), 0.02, False)
    add(s, thump(rng, 62, 26, 0.40, 0.60, 0.6), 2.7, False)              # the funnel falls in after three seconds
    for _ in range(16):
        add(s, blup(rng, rng.uniform(90, 330), rng.uniform(0.08, 0.2)), rng.uniform(0.4, 4.2), False)
    crackle(rng, s, 2.2, 12.2, 620, 0.42)
    return s + 0.26 * conv(s, cave(rng, 1.8, 0.45, 60, 2400), False)


def heart_death(rng):
    n = int(15.0 * SR)
    t = np.arange(n) / SR
    s = 0.55 * noise(rng, n, 24, 70) * ramp(t, 0, 0.4) * (1 - ramp(t, 4.5, 7.4))      # it sinks for seven seconds
    add(s, thump(rng, 80, 24, 0.65, 1.15, 0.6), 0.02, False)
    add(s, groan(rng, 7.4, 92, 27, 1.0), 0.05, False)
    add(s, 0.40 * groan(rng, 5.2, 171, 52, 1.0), 0.7, False)
    for when, level in ((1.7, 0.7), (3.4, 0.62), (5.3, 0.5), (6.7, 0.75)):  # the last beats, each later and lower
        add(s, thump(rng, 60, 26, 0.42, level, 0.4), when, False)
    for _ in range(26):
        add(s, blup(rng, rng.uniform(60, 240), rng.uniform(0.08, 0.24)), rng.uniform(0.4, 7.2), False)
    crackle(rng, s, 4.0, 14.7, 900, 0.40)                                  # from second four the cover dries out everywhere
    return s + 0.38 * conv(s, cave(rng, 2.8, 0.8, 40, 2000), False)


# ---- the middle: what laptops and small headsets play --------------------------------------------------------------------
# A second layer from about 120 Hz up, on the same moments as the deep one. main() sets its two halves to the levels in MIDDLE.
def close(rng, f0, f1, decay, level):
    """The overtones of a thump and the wet flesh that slaps shut with it."""
    n = int(decay * 6 * SR)
    t = np.arange(n) / SR
    f = f1 + (f0 - f1) * np.exp(-t / (0.35 * decay))
    phase = TAU * np.cumsum(f) / SR
    tone = np.zeros(n)
    for k in range(2, 40):
        if 115 < k * f1 < 780:
            tone += (130 / (k * f1)) ** 1.1 * np.sin(k * phase + rng.uniform(0, TAU)) * np.exp(-t / (decay * (130 / (k * f1)) ** 0.45))
    slap = noise(rng, n, 150, 900) * np.exp(-t / (0.40 * decay)) + 0.5 * noise(rng, n, 500, 1900) * np.exp(-t / (0.16 * decay))
    return level * (unit(tone) + 0.8 * slap) * (1 - np.exp(-t / 0.007))


def nest_middle(rng):
    beats, period = 7, 1 / NEST_RATE
    s = np.zeros(int(round(beats * period * SR)))
    for k in range(beats):
        at = (k + 0.13) * period
        add(s, close(rng, 74, 43, 0.27, rng.uniform(0.92, 1.05)), at)
        add(s, 0.30 * creak(rng, 0.45, (26, 70), sinew(rng, 0.95)), at + 0.05)      # sinew that gives a little at every beat
        add(s, blup(rng, rng.uniform(170, 300), 0.22), at + 0.16)
    return s + 0.22 * conv(s, cave(rng, 1.0, 0.25, 130, 1500))


def heart_middle(rng):
    beats, period = 7, 1 / HEART_RATE
    s = np.zeros(int(round(beats * period * SR)))
    for k in range(2 * beats):
        at, level = (k / 2 + 0.055) * period, 1.0 if k % 2 == 0 else 0.7
        add(s, close(rng, 62, 33, 0.12, level), at)
        add(s, close(rng, 84, 45, 0.11, 0.80 * level), at + 0.40)
        m = int(0.5 * SR)                                   # what it pumps away
        q = np.arange(m) / m
        add(s, 0.14 * level * gurgle(rng, m, 150, 700, 13) * np.sin(np.pi * q ** 0.6) ** 1.5, at + 0.55)
    for k in range(beats):
        add(s, 0.20 * creak(rng, 0.9, (14, 40), sinew(rng, 0.75)), (k + 0.055) * period + 0.60)
    return s + 0.16 * conv(s, cave(rng, 1.8, 0.45, 120, 1100))


def warning_middle(rng):
    n = int(10 * SHOCK * SR)
    since = np.arange(n) / SR % SHOCK
    push = (1 - np.exp(-since / 0.03)) * np.exp(-since / 0.5)
    push = np.minimum(push, ramp(-since, -SHOCK, -SHOCK + 0.12))
    s = 0.30 * gurgle(rng, n, 130, 620, 16) * push
    for k in range(10):
        at = k * SHOCK + 0.02
        add(s, close(rng, 58, 30, 0.26, rng.uniform(0.85, 1.1)), at)
        add(s, rng.uniform(0.6, 0.85) * creak(rng, rng.uniform(0.7, 1.0), (14, 52), sinew(rng, rng.uniform(0.75, 1.05))), at + 0.12)
    return s + 0.22 * conv(s, cave(rng, 1.4, 0.35, 120, 1200))


def surge_middle(rng):
    n = int(4.6 * SR)
    t = np.arange(n) / SR
    clench = np.where(t < 3.0, np.sin(np.pi * np.clip(t / 3.0, 0, 1)) ** 1.5, 0)
    phase = TAU * np.cumsum(41 + 24 * clench) / SR
    shake = 0.7 + 0.3 * unit(band(rng.normal(0, 1, n), 6, 30))
    s = 0.5 * unit(sum(np.sin(k * phase + rng.uniform(0, TAU)) / k for k in range(3, 14))) * clench * shake
    s += 0.45 * gurgle(rng, n, 140, 900, 17) * clench ** 1.4
    add(s, 0.75 * creak(rng, 2.4, (12, 58), sinew(rng, 0.75)), 0.2, False)
    add(s, close(rng, 70, 28, 0.36, 1.1), 1.5, False)
    m = int(2.2 * SR)
    q = np.arange(m) / m
    add(s, 0.35 * gurgle(rng, m, 180, 1300, 22) * (1 - np.exp(-q * 30)) * (1 - q) ** 2, 1.6, False)
    return s + 0.25 * conv(s, cave(rng, 1.8, 0.45, 120, 1300), False)


def nest_burst_middle(rng):
    s = np.zeros(int(4.2 * SR))
    add(s, close(rng, 92, 31, 0.36, 1.25), 0.10, False)
    add(s, 0.7 * creak(rng, 1.0, (30, 95), sinew(rng, 0.8)), 0.05, False)
    for k in range(6):
        add(s, close(rng, 120, 62, 0.10, rng.uniform(0.35, 0.6)), 0.38 + 0.17 * k, False)
    return s + 0.25 * conv(s, cave(rng, 1.4, 0.35, 120, 1800), False)


def heart_burst_middle(rng):
    s = np.zeros(int(7.0 * SR))
    add(s, close(rng, 78, 24, 0.50, 1.3), 0.05, False)
    for when, level in ((0.1, 0.8), (1.15, 0.6), (2.2, 0.7), (3.1, 0.45)):
        add(s, level * creak(rng, 1.6, (11, 46), sinew(rng, 0.65)), when, False)
    add(s, close(rng, 66, 27, 0.45, 1.0), 3.7, False)
    return s + 0.30 * conv(s, cave(rng, 2.0, 0.5, 120, 1500), False)


def weak_middle(rng):
    s = np.zeros(int(2.4 * SR))
    add(s, close(rng, 135, 52, 0.13, 1.0), 0.002, False)
    for when, level in ((0.17, 0.5), (0.33, 0.35), (0.55, 0.25)):          # it pumps out in three gulps
        add(s, close(rng, 110, 58, 0.10, level), when, False)
    return s + 0.16 * conv(s, cave(rng, 0.9, 0.2, 120, 1800), False)


# name: (maker, dBFS wanted in 120-300 Hz, dBFS wanted in 300-2000 Hz, dB taken from the deep layer)
MIDDLE = {"NestBeat": (nest_middle, -27.0, -31.0, 2.0), "HeartBeat": (heart_middle, -26.5, -31.0, 1.5), "Warning": (warning_middle, -26.5, -31.0, 1.5),
          "Surge": (surge_middle, -26.5, -31.0, 1.5), "NestBurst": (nest_burst_middle, -27.0, -29.5, 1.5),
          "HeartBurst": (heart_burst_middle, -27.0, -28.0, 2.5), "WeakSpot": (weak_middle, -28.0, -28.5, 1.0)}


def with_middle(x, name, seed):
    maker, low_db, high_db, less = MIDDLE[name]
    layer = maker(np.random.default_rng(seed))
    halves = [band(layer, 125, 300, 5), band(layer, 300, 1900, 4)]
    x = x * 10 ** (-less / 20)

    def power(y):
        return 10 ** (np.array(pd_bands.bands(y, SR)[2:]) / 10)
    wanted, gains = 10 ** (np.array((low_db, high_db)) / 10), np.array([0.05, 0.05])
    for _ in range(60):
        gains = gains * np.clip((wanted / power(x + gains[0] * halves[0] + gains[1] * halves[1])) ** 0.35, 0.5, 2.0)
    return x + gains[0] * halves[0] + gains[1] * halves[1]


# name: (maker, is a loop, target loudness in dBFS of the louder half)
SOUNDS = {"NestBeat": (nest_beat, True, -20), "HeartBeat": (heart_beat, True, -18), "Crawl": (crawl, True, -25), "Warning": (warning, True, -18),
          "NestBurst": (nest_burst, False, -16), "HeartBurst": (heart_burst, False, -15), "Surge": (surge, False, -17),
          "WeakSpot": (weak_spot, False, -18), "NestDeath": (nest_death, False, -20), "HeartDeath": (heart_death, False, -18)}
PEAK = -2.0


def loud(x):
    e = np.sort((x[: len(x) // 4800 * 4800].reshape(-1, 4800) ** 2).mean(axis=1))
    return 10 * np.log10(e[len(e) // 2:].mean() + 1e-12)


def beat_onsets(x, period):
    """Where in the beat the low thumps rise fastest (share of the period), median over the loop."""
    low = band(x, 25, 110)
    k = int(0.02 * SR)
    env = np.sqrt((low[: len(low) // k * k].reshape(-1, k) ** 2).mean(axis=1))
    rise = np.clip(env - np.roll(env, 2), 0, None)
    per = period * SR / k
    found = []
    for b in range(int(round(len(env) / per))):
        part = rise[int(b * per): int((b + 1) * per)]
        found.append(np.argmax(part) / per)
    return round(float(np.median(found)), 3), round(float(np.ptp(found)), 3)


def picture(made):
    """Wave and spectrum (30 Hz to 12 kHz, log) of every sound, one row each."""
    from PIL import Image, ImageDraw
    wide, high = 760, 110
    sheet = Image.new("RGB", (2 * wide + 90, high * len(made)), (12, 12, 14))
    draw = ImageDraw.Draw(sheet)
    for row, (name, x) in enumerate(made.items()):
        top = row * high
        draw.text((4, top + 45), name, fill=(230, 230, 230))
        edge = np.linspace(0, len(x) - 1, wide + 1).astype(int)
        for c in range(wide):
            part = x[edge[c]: edge[c + 1] + 1]
            draw.line((80 + c, top + 53 - 50 * part.max(), 80 + c, top + 53 - 50 * part.min()), fill=(190, 120, 210))
        size = 8192
        padded = np.concatenate([np.zeros(size // 2), x, np.zeros(size)])
        rows = np.exp(np.linspace(np.log(12000), np.log(30), high - 6)) * size / SR
        image = np.zeros((high - 6, wide), np.uint8)
        for c in range(wide):
            at = int(c / wide * len(x))
            power = np.abs(np.fft.rfft(padded[at: at + size] * np.hanning(size))) / size * 4
            image[:, c] = np.clip((20 * np.log10(np.interp(rows, np.arange(len(power)), power) + 1e-9) + 95) * 3.4, 0, 255)
        sheet.paste(Image.fromarray(image).convert("RGB"), (86 + wide, top))
    sheet.save(OUT + "spectra.png")


def main():
    os.makedirs(OUT, exist_ok=True)
    report, made = {}, {}
    for k, (name, (maker, loop, target)) in enumerate(SOUNDS.items()):
        if len(sys.argv) > 1 and name not in sys.argv[1:]:
            continue
        x = maker(np.random.default_rng(1976 + k))
        x = band(x - x.mean(), 27, 13000, 3)
        if not loop:                                          # a clean start and end
            x[: int(0.002 * SR)] *= np.linspace(0, 1, int(0.002 * SR))
            tail = int(0.35 * SR)
            x[-tail:] *= np.linspace(1, 0, tail) ** 2
        x *= 10 ** ((target - loud(x)) / 20)
        if name in MIDDLE:
            x = with_middle(x, name, 4100 + k)
            if not loop:
                x[: int(0.002 * SR)] *= np.linspace(0, 1, int(0.002 * SR))
                x[-tail:] *= np.linspace(1, 0, tail) ** 2
        limit = 10 ** (PEAK / 20)
        over = np.abs(x).max() / limit
        if over > 1:                                          # soft knee above 60 % of the limit
            knee, a = 0.6 * limit, np.abs(x)
            x = np.where(a > knee, np.sign(x) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), x)
        with wave.open(OUT + "S_PurpleDeath_%s.wav" % name, "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
            w.writeframes(np.round(np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
        step = np.abs(np.diff(x))
        r = dict(seconds=round(len(x) / SR, 4), peak_db=round(float(20 * np.log10(np.abs(x).max())), 1), loud_db=round(float(loud(x)), 1), limited_by_db=round(float(20 * np.log10(max(over, 1))), 1))
        if loop:
            r.update(seam_step=round(abs(float(x[0] - x[-1])), 4), step_p99=round(float(np.percentile(step, 99)), 4))
        else:
            r.update(first=round(abs(float(x[0])), 5), last=round(abs(float(x[-1])), 5))
        period = {"NestBeat": 1 / NEST_RATE, "HeartBeat": 1 / HEART_RATE, "Warning": SHOCK}.get(name)
        if period:
            r["loudest_onset_share_and_spread"] = beat_onsets(x, period)
        f = np.fft.rfftfreq(len(x), 1 / SR)
        p = np.abs(np.fft.rfft(x)) ** 2
        r["energy_above_150Hz_db"] = round(float(10 * np.log10(p[f > 150].sum() / p.sum())), 1)
        report[name], made[name] = r, x
        print("%-11s %s" % (name, r))
    if len(sys.argv) == 1:
        json.dump(report, open(OUT + "report.json", "w"), indent=1)
    picture(made)


if __name__ == "__main__":
    main()
