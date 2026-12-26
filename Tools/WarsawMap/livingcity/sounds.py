"""Sounds of the Warsaw living city, synthesised from scratch with numpy (no recordings, no downloads).

    python sounds.py [Name ...]    ->  Saved/Warsaw/livingcity/audio/S_WAR_LCT_<Name>.wav, preview/<Name>_x2.wav, audio_report.json

Loops: exactly motion.LOOP seconds, mono, 48 kHz. Events sit where the motion or the simulation puts them; every write is circular, so there
is no seam. Shots (SHOTS): single sounds for a fall, a crush, a flock that flies up."""
import json
import os
import sys
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import motion as M

SR = 48000
N = int(M.LOOP * SR)
T = np.arange(N) / SR
SAVED = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/"
OUT = SAVED + "audio/"
TAU = 2 * np.pi
PEAK = -2.0


# ---- tools --------------------------------------------------------------------------------------------------------------
def band(x, lo, hi, slope=4.0):
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** (2 * slope)) / np.sqrt(1 + (f / hi) ** (2 * slope))
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))


def conv(x, ir):
    return np.fft.irfft(np.fft.rfft(x, N) * np.fft.rfft(ir, N), N)


def add(buf, sig, at):
    np.add.at(buf, (int(at * SR) + np.arange(len(sig))) % N, sig)


def unit(x):
    return x / (np.abs(x).max() + 1e-12)


def noise(rng, lo, hi, n=N):
    return unit(band(rng.normal(0, 1, n), lo, hi))


def modes(freqs, decays, amps, rng, seconds=1.5):
    t = np.arange(int(seconds * SR)) / SR
    return sum(a * np.sin(TAU * f * t + rng.uniform(0, TAU)) * np.exp(-t / d) for f, d, a in zip(freqs, decays, amps))


def room(rng, seconds, decay, lo, hi, pre=0.012):
    n = int(seconds * SR)
    r = band(rng.normal(0, 1, n) * np.exp(-np.arange(n) / SR / decay), lo, hi)
    r[:int(pre * SR)] = 0
    return r / np.sqrt((r ** 2).sum())


def speed(curve):
    """|d/dt| of a loop curve, 0..1."""
    return np.abs(unit(np.gradient(np.concatenate([curve[-2:], curve, curve[:2]]))[2:-2]))


def peaks(curve):
    """(second, height) of the local maxima of |curve|."""
    a = np.abs(curve)
    k = np.where((a > np.roll(a, 1)) & (a >= np.roll(a, -1)))[0]
    return [(i / SR, a[i]) for i in k]


def friction(rng, vel, rate, body, power=1.4, floor=0.10):
    """Stick-slip: a train of small jerks, faster and louder with the speed of the hinge, ringing in `body`."""
    v = np.clip((vel - floor) / (1 - floor), 0, 1)
    phase = np.cumsum(rate[0] + (rate[1] - rate[0]) * v + 5 * band(rng.normal(0, 60, N), 0.4, 9)) / SR
    hits = (np.diff(np.floor(phase), prepend=0) > 0) * rng.uniform(0.35, 1.0, N)
    return unit(conv(hits * v ** power, body))


def tap(rng, freqs, decay, level, click=0.6, seconds=0.6):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    s = sum(np.sin(TAU * f * t + rng.uniform(0, 6)) * np.exp(-t / (decay * (freqs[0] / f) ** 0.6)) / (k + 1) for k, f in enumerate(freqs))
    c = int(0.004 * SR)
    s[:c] += rng.normal(0, 1, c) * click
    a = int(0.0012 * SR)
    s[:a] *= np.linspace(0, 1, a)                             # no hard step, also not at the loop point
    return s * level


def puff(rng, lo, hi, attack, decay, level, seconds=0.5):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    return unit(band(rng.normal(0, 1, n), lo, hi)) * (1 - np.exp(-t / attack)) * np.exp(-t / decay) * level


def loud(x):
    """RMS of the loudest half of the 0.1 s blocks: what the ear takes as the level of a loop with pauses."""
    e = np.sort((x[: len(x) // 4800 * 4800].reshape(-1, 4800) ** 2).mean(axis=1))
    return 10 * np.log10(e[len(e) // 2:].mean() + 1e-12)


def write(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(np.round(np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())



# ---- shared voices ------------------------------------------------------------------------------------------------------
def events(kind):
    d = json.load(open(SAVED + "sims/" + kind + ".json")); v = np.array(d["speed"]); k = np.hanning(int(0.12 * SR))
    curve = np.interp(T, np.arange(len(v) + 1) / 20.0, np.append(v, v[0])); d["curve"] = np.clip(conv(curve, k / k.sum()) / np.percentile(v, 98), 0, 1.2)
    return d


def fabric(rng, curve, slaps, lo, hi, weight, crisp=1.0):
    """Cloth: a rush that follows its speed, a soft crack where it turns round. weight 0 = shirt, 1 = stage velvet."""
    s = 0.30 * noise(rng, lo, hi) * curve ** 1.4 * (0.75 + 0.25 * np.abs(band(rng.normal(0, 9, N), 2, 14)))
    for t, h in slaps:
        add(s, puff(rng, lo * 0.8, hi, 0.003 + 0.006 * weight, 0.035 + 0.06 * weight, 0.8 * crisp * h ** 1.2, 0.5), t); add(s, puff(rng, 55, 210, 0.008, 0.06 + 0.05 * weight, (0.35 + 0.6 * weight) * h ** 1.3, 0.6), t)
        if crisp > 0.8: add(s, puff(rng, 1500, 6500, 0.001, 0.012, 0.22 * h, 0.2), t + 0.01)
    for t, h in peaks(unit(np.gradient(curve))):
        if h > 0.35: add(s, puff(rng, lo, hi, 0.006, 0.05, 0.30 * h, 0.4), t)
    return s


def brass_case(rng, level, f0=742.0):
    """An 88 mm shell case struck from inside: short, bright, a little cracked."""
    return level * unit(modes([f0 * k for k in (1, 1.004, 2.71, 2.73, 5.12, 8.05)], (1.5, 1.2, 0.75, 0.6, 0.30, 0.14), (1, 0.6, 0.62, 0.4, 0.34, 0.2), rng, 3.5) + 0) + 0.25 * level * np.pad(puff(rng, 900, 7000, 0.0006, 0.01, 1.0, 0.1), (0, int(3.5 * SR) - int(0.1 * SR)))


def fade_in(x, ms=1.5):
    k = int(ms * SR / 1000); x[:k] *= np.linspace(0, 1, k); return x


def crackle(rng, seconds, rate, lo=900, hi=9000):
    """Fire: many small ticks, some of them loud, over a breathing rumble."""
    n = int(seconds * SR); s = np.zeros(N)
    for t in rng.uniform(0, seconds, int(rate * seconds)):
        a = min(rng.pareto(1.7) * 0.10, 1.0); add(s, puff(rng, lo * rng.uniform(.5, 1.6), hi, 0.0005, rng.uniform(0.002, 0.012), a, 0.06), t)
    return s[:n] if n < N else s


def hiss(rng, lo, hi, level): return level * noise(rng, lo, hi)


def slow(*parts): return sum(a * np.sin(TAU * n * T / M.LOOP + p) for n, a, p in parts)


# ---- the loops ----------------------------------------------------------------------------------------------------------
def simmer(rng, much):
    s = 0.16 * noise(rng, 90, 600) + 0.05 * noise(rng, 2500, 9000)
    for t in rng.uniform(0, 24, int(70 + 170 * much)):                        # thick bubbles under a lid
        q = np.arange(int(0.07 * SR)) / SR; f = rng.uniform(150, 420); add(s, rng.uniform(.1, .42) * np.sin(TAU * np.cumsum(f * (1 + 5 * q)) / SR) * np.exp(-q / 0.018) * np.minimum(1, q / 0.004), t)
    for t in np.sort(rng.uniform(0, 24, 5)):
        for k in range(4): add(s, tap(rng, (1250 * rng.uniform(.97, 1.03), 2900, 4700), 0.05, 0.13 * (1 - k / 6), 0.3, 0.3), t + 0.055 * k)   # the lid dances
    return s + 0.5 * crackle(rng, 24, 5, 500, 6000)


def kitchen_full(rng):
    s = simmer(rng, 1.0)
    for t, h in peaks(M.swing(np, T, 12, 0.4)):                               # = the bell of the mesh
        if h > 0.30: add(s, fade_in(brass_case(rng, 0.62 * h * rng.uniform(.8, 1.05))), t)
    for t in np.arange(0.7, 24, 2.3):                                         # ladle on the rim, a bowl put down
        add(s, tap(rng, (560 * rng.uniform(.95, 1.05), 1540, 2980), 0.10, 0.30, 0.3, 0.7), t); add(s, tap(rng, (980 * rng.uniform(.9, 1.1), 2350, 4100), 0.05, 0.20, 0.5, 0.4), t + rng.uniform(.5, .9))
    return s + 0.12 * conv(s, room(rng, 1.6, 0.4, 200, 4000))


def food_bell(rng):
    """Only the bell and its yard: rings fade in and out with the swing of the mesh."""
    s = np.zeros(N)
    for t, h in peaks(M.swing(np, T, 12, 0.4)):
        if h > 0.30: add(s, fade_in(brass_case(rng, 0.8 * h * rng.uniform(.85, 1.05))), t)
    return s + 0.015 * noise(rng, 200, 1500) + 0.35 * conv(s, room(rng, 2.6, 0.7, 250, 4500))


def washing(rng):
    e = events("WashingLine"); s = fabric(rng, e["curve"], e["slaps"], 240, 4200, 0.15)
    return s + 0.09 * friction(rng, speed(slow((3, 0.10, 0), (7, 0.05, 1.0))), (10, 26), modes((620, 1040, 1680), (0.06, 0.05, 0.03), (1, 0.6, 0.4), rng), 1.8, 0.35)


def armbands(rng):
    s = np.zeros(N)
    for k in range(5):
        c = M.flag(np, T, 11 + k % 4, k * 1.3); v = speed(c); g = 0.5 + 0.12 * k; s += g * 0.13 * noise(rng, 700, 5200) * v ** 1.5
        for t, h in peaks(unit(np.gradient(np.gradient(c)))):
            if h > 0.45: add(s, g * puff(rng, 480, 4600, 0.002, 0.016, 0.55 * h, 0.15), t)
    return s


def arc(rng):
    e = events("TrolleyArc"); s = np.zeros(N); gate = np.full(N, 0.09); hum = sum(g * np.sin(TAU * f * T + f) for f, g in ((50, .4), (100, 1), (150, .4), (200, .55), (300, .35), (400, .2), (700, .1)))
    for t, h in e["arcs"]:
        n = int((0.30 + 0.35 * h) * SR); q = np.arange(n) / SR; buzz = np.clip(np.sin(TAU * 100 * q + 0.4) * 1.7, -1, 1) * 0.5 + 0.55; flick = 0.4 + 0.6 * (band(rng.normal(0, 1, n), 5, 40) > 0)
        k = np.hanning(96); flick = np.convolve(flick, k / k.sum(), "same"); add(s, fade_in(1.2 * h * unit(band(rng.normal(0, 1, n), 700, 12000)) * buzz * flick * np.exp(-q / (0.15 + 0.10 * h)), 0.8), t)
        add(s, 0.9 * h * puff(rng, 700, 9000, 0.0006, 0.012, 1.0, 0.2), t); add(s, 0.55 * h * puff(rng, 90, 420, 0.002, 0.05, 1.0, 0.4), t); w = int(0.9 * SR); add(gate, 0.8 * h * np.exp(-np.arange(w) / SR / 0.22) * np.minimum(1, np.arange(w) / 200), t)
        for k in range(int(4 + 9 * h)): add(s, tap(rng, (rng.uniform(2600, 5200),), 0.006, 0.10 * rng.random(), 0.9, 0.05), t + 0.15 + 0.6 * rng.random())       # drops of copper on the paint
        add(s, unit(modes((86, 131, 214, 377, 690), (0.5, 0.42, 0.3, 0.2, 0.1), (1, .8, .6, .4, .25), rng, 1.5)) * 0.26 * h * np.minimum(1, np.arange(int(1.5 * SR)) / 90), t + 0.03)   # the pole kicks, the body of the tram answers
    return s + 0.14 * unit(hum) * gate + 0.10 * conv(s, room(rng, 1.5, 0.35, 250, 5000))


def guild_sign(rng):
    a = M.swing(np, T, 9, 0.7); v = speed(a); s = 0.75 * friction(rng, v, (16, 46), modes((720, 1130, 1790, 2650), (0.07, 0.055, 0.04, 0.03), (1, 0.8, 0.5, 0.25), rng), 1.6, 0.30)
    for t, h in peaks(a):
        if h > 0.55: add(s, tap(rng, (910, 2140, 3560), 0.10, 0.20 * h, 0.3, 0.6), t + 0.04)
    return s + 0.03 * noise(rng, 200, 900) + 0.35 * conv(s, room(rng, 1.8, 0.45, 300, 4200))


def street_clock(rng):
    s = np.zeros(N)
    for t in M.TREMBLES:                                                      # the hand tries, the escapement chatters, it falls back
        for k in range(9): add(s, tap(rng, (2150 * rng.uniform(.98, 1.02), 3900, 6100), 0.012, 0.55 * np.exp(-k * 0.23), 0.7, 0.12), t + k / 7.3 + 0.004 * k * k)
        add(s, tap(rng, (330, 790, 1510), 0.10, 0.36, 0.3, 0.7), t + 0.02); add(s, unit(modes((410, 1012, 1890), (0.5, 0.3, 0.2), (1, .5, .3), rng)) * 0.05 * np.minimum(1, np.arange(int(1.5 * SR)) / 200), t + 0.03)
    k = 0
    while k * 1.0 < 24: add(s, tap(rng, (1650, 3150), 0.009, 0.10 if k % 2 else 0.075, 0.7, 0.1), k * 1.0 + 0.5); k += 1       # it still ticks inside
    return s + 0.18 * conv(s, room(rng, 1.4, 0.35, 300, 4000))


def engine(rng, rate):
    n = 4 * rate; u = TAU * T / M.LOOP; a = (n * u + 0.2 * np.sin(n * u)) / TAU; s = 0.10 * noise(rng, 60, 260); v = 0.5 + 0.5 * np.cos(u * n)
    for half in (0.0, 0.5):                                                   # two puffs of steam and a knock per turn
        for i in np.where(np.diff(np.floor(a + half)) > 0)[0]:
            t = i / SR; add(s, puff(rng, 140, 1500, 0.05 / rate, 0.24 / rate, 0.75 if half else 0.55, 1.4), t); add(s, puff(rng, 1400, 6000, 0.03, 0.13 / rate, 0.18, 0.8), t); add(s, tap(rng, (88, 171, 317, 640), 0.12, 0.60 if half else 0.38, 0.35, 0.8), t + 0.30 / rate)
    s += 0.20 * friction(rng, np.abs(np.sin(TAU * a)), (9 * rate, 22 * rate), modes((240, 410, 760), (0.10, 0.08, 0.05), (1, .7, .4), rng), 1.2, 0.15)
    for i in np.where(np.diff(np.floor(3 * a)) > 0)[0]: add(s, tap(rng, (1900, 3300), 0.010, 0.10, 0.5, 0.08), i / SR)            # the governor
    return s + 0.14 * unit(np.sin(TAU * a * 1) * noise(rng, 45, 120)) + 0.45 * conv(s, room(rng, 2.4, 0.7, 70, 2600))


def valve(rng, power):
    g = np.clip(0.62 + slow((3, .2, 0), (7, .14, 1), (13, .08, 2)), 0.15, None) * power; s = 0.62 * noise(rng, 1500, 11000) * g + 0.22 * noise(rng, 350, 1500) * g ** 1.5
    s += 0.10 * unit(band(rng.normal(0, 1, N), 2380, 2520, 6)) * g ** 2       # the leak whistles
    for t in M.TREMBLES:
        for k in range(12): add(s, tap(rng, (980 * rng.uniform(.97, 1.03), 2300, 3900), 0.03, 0.34 * np.exp(-k * 0.22), 0.4, 0.2), t + k / 11.0)
    for t in rng.uniform(0, 24, 14): q = np.arange(int(0.06 * SR)) / SR; f = rng.uniform(800, 1500); add(s, 0.22 * np.sin(TAU * np.cumsum(f * (1 + 6 * q)) / SR) * np.exp(-q / 0.013) * np.minimum(1, q / 0.0015), t)
    return s + 0.10 * conv(s, room(rng, 1.6, 0.4, 300, 6000))


def hoist(rng):
    h = M.hoist(np, T); v = np.clip(np.abs(np.gradient(h)) * SR * 5, 0, 1); s = 0.62 * friction(rng, v, (5, 15), modes((520, 870, 1460, 2210), (0.09, 0.07, 0.05, 0.03), (1, .8, .5, .3), rng), 1.0, 0.12) + 0.12 * noise(rng, 300, 1600) * v
    turns = 1290 / 360.0 * h
    for i in np.where(np.abs(np.diff(np.floor(turns * 6))) > 0)[0]: add(s, tap(rng, (410, 960, 1780), 0.03, 0.26, 0.6, 0.2), i / SR)       # pawl of the winch
    for t, lev in ((10.05, .5), (13.4, .35), (20.05, 1.0)): add(s, puff(rng, 60, 420, 0.004, 0.09, lev, 0.8), t); add(s, puff(rng, 700, 4200, 0.01, 0.14, 0.3 * lev, 0.8), t)
    return s + 0.05 * noise(rng, 120, 500) + 0.20 * conv(s, room(rng, 1.7, 0.45, 150, 3500))


def velvet(rng):
    e = events("TheatreCurtain"); s = fabric(rng, e["curve"], e["slaps"], 130, 2300, 1.0, 0.6)
    for t, h in e["slaps"]:
        for k in range(3): add(s, tap(rng, (2200 * rng.uniform(.9, 1.1), 3900, 5700), 0.05, 0.15 * h, 0.2, 0.3), t + 0.05 + 0.07 * k)     # curtain rings
    s += 0.14 * friction(rng, e["curve"], (6, 16), modes((143, 236, 391), (.25, .2, .12), (1, .8, .5), rng), 1.2, 0.3)
    return s + 0.55 * conv(s, room(rng, 3.2, 1.0, 120, 3000))


def leaves(rng):
    u = TAU * T / 24; g = np.clip(0.30 + 0.45 * np.sin(2 * u - 1.2) + 0.35 * np.sin(3 * u + 0.6), 0.04, None); s = 0.16 * noise(rng, 900, 6500) * g ** 1.5 + 0.12 * noise(rng, 90, 420) * g ** 1.4
    for t in rng.uniform(0, 24, 900):
        k = g[int(t * SR) % N]
        if rng.random() < k: add(s, puff(rng, rng.uniform(1100, 2600), 9000, 0.0008, rng.uniform(.003, .016), 0.42 * k * rng.random(), 0.08), t)
    return s


def lids(rng):
    s = 0.12 * noise(rng, 500, 3500) * speed(M.flag(np, T, 10, 0.5)) ** 1.2
    for n, ph, f in ((13, 0.0, 1310), (15, 1.8, 1540), (14, 0.9, 1180), (16, 2.6, 1720)):
        for t, h in peaks(M.swing(np, T, n, ph)):
            if h > 0.5: add(s, 0.42 * h * unit(modes((f, f * 1.62, f * 2.41, f * 3.9), (.28, .2, .13, .07), (1, .7, .5, .3), rng, 0.9)) * np.minimum(1, np.arange(int(.9 * SR)) / 60), t)
    return s + 0.10 * conv(s, room(rng, 1.4, 0.3, 300, 5000))


def piano(rng):
    """Wind over open strings. Which strings speak is random: there is no tune in it."""
    s = 0.05 * noise(rng, 200, 1400); notes = [55 * 2 ** (k / 12) for k in (0, 1, 7, 10, 14, 18, 23, 25, 30, 34)]
    for k, f0 in enumerate(notes):
        env = np.clip(slow((int(rng.integers(1, 4)), .7, rng.uniform(0, 6)), (int(rng.integers(4, 8)), .5, rng.uniform(0, 6))) - 0.25, 0, None) ** 1.4; det = np.round(f0 * 24) / 24
        for h, g in ((1, 1.0), (2, .55), (3, .34), (5, .12)): s += 0.20 * (1 - 0.05 * k) * g * env * (np.sin(TAU * det * h * T + rng.uniform(0, 6)) + 0.6 * np.sin(TAU * (det * h + 3 / 24) * T))
    for t in (4.7, 12.2, 18.8):                                              # a hammer falls on a slack string
        f = rng.choice(notes) * 2; add(s, 0.55 * unit(modes([f * q * (1 + 0.0007 * q * q) for q in range(1, 9)], [1.7 / q ** .6 for q in range(1, 9)], [1 / q for q in range(1, 9)], rng, 4.0)) * np.minimum(1, np.arange(4 * SR) / 90), t); add(s, tap(rng, (130, 260, 410), .06, .3, .3, .5), t)
    for k in range(4): s += 0.05 * noise(rng, 900, 6000) * speed(M.flag(np, T, 9 + k, 1.7 * k)) ** 2
    return s + 0.40 * conv(s, room(rng, 3.0, 0.9, 80, 3200))


def wingbeat(rng, level, bright=1.0):
    return level * (0.75 * puff(rng, 260, 2100 * bright, 0.009, 0.026, 1.0, 0.16) + 0.35 * puff(rng, 1800, 6000 * bright, 0.004, 0.012, 1.0, 0.16) + 0.45 * puff(rng, 90, 260, 0.010, 0.030, 1.0, 0.16))


def street(rng, x, wet):
    y = x + wet * conv(x, room(rng, 4.0, 1.1, 180, 1900, 0.06))
    for d, g, hi in ((0.21, 0.30, 2200), (0.47, 0.20, 1500)): y = y + wet * g * np.roll(band(x, 150, hi), int(d * SR))
    return y


def coos(rng):
    s = np.zeros(N)
    for at, f0, lev in ((0.8, 322, .9), (5.6, 356, .5), (8.8, 309, .8), (13.9, 338, 1.0), (18.6, 347, .45), (21.0, 315, .7)):
        t0 = at
        for dur, lift, gain in ((.28, .94, .55), (.60, 1.12, 1.0), (.24, 1.02, .55), (.44, .90, .75)):
            q = np.arange(int(dur * SR)) / SR; f = f0 * lift * (1 + 0.06 * np.sin(np.pi * q / dur)); p = TAU * np.cumsum(f) / SR; roll = 0.66 + 0.34 * np.sin(TAU * np.cumsum(21 + 5 * q / dur) / SR)
            add(s, ((np.sin(p) + 0.12 * np.sin(2 * p + 1)) * roll + 0.22 * unit(band(rng.normal(0, 1, len(q)), 220, 900))) * np.clip(np.sin(np.pi * q / dur), 0, 1) ** 0.8 * gain * lev, t0); t0 += dur * 0.98 + 0.04
    for t in (4.4, 16.9):
        for k in range(7): add(s, wingbeat(rng, 0.45 * np.sin(np.pi * (k + 1) / 8) + 0.1), t + k / 8.5)
    for t in rng.uniform(0, 24, 40): add(s, tap(rng, (1900 * rng.uniform(.9, 1.1), 3500), 0.010, 0.05, 0.6, 0.1), t)
    return street(rng, s, 0.36)


def swifts(rng):
    """Swifts scream: a thin rolling trill that rises and falls, several birds, passing."""
    s = np.zeros(N)
    for t0, birds, lev in ((1.6, 3, .9), (7.4, 2, .55), (12.1, 4, 1.0), (18.9, 3, .75)):
        for _ in range(birds):
            d = rng.uniform(0.9, 1.6); q = np.arange(int(d * SR)) / SR; x = q / d; f = (4300 + 900 * np.sin(np.pi * x) - 500 * x) * rng.uniform(.94, 1.05); trill = 0.45 + 0.55 * np.clip(np.sin(TAU * np.cumsum(34 + 10 * x) / SR), -.3, 1); p = TAU * np.cumsum(f * (1 + 0.035 * np.sin(TAU * np.cumsum(34 + 10 * x) / SR))) / SR
            add(s, lev * rng.uniform(.4, 1) * (np.sin(p) + 0.35 * unit(band(rng.normal(0, 1, len(q)), 3300, 6400)) + 0.15 * np.sin(2 * p)) * trill * np.sin(np.pi * x) ** 1.1, t0 + rng.uniform(0, 1.1))
    for t in np.arange(0, 24, 0.075): add(s, 0.05 * puff(rng, 900, 5000, 0.004, 0.012, 1.0, 0.06) * (0.4 + 0.6 * np.clip(np.sin(TAU * 4 * t / 24), 0, 1)), t)
    return street(rng, s, 0.40)


def gulls(rng):
    """Black-headed gulls: hoarse falling 'kree-ar' and short 'kek's, far more grate than tone."""
    s = np.zeros(N)

    def call(t, d, f0, f1, lev):
        q = np.arange(int(d * SR)) / SR; x = q / d; f = (f0 + (f1 - f0) * x ** 1.3) * (1 + 0.10 * np.sin(np.pi * np.clip(x * 2.2, 0, 1))); p = TAU * np.cumsum(f * (1 + 0.05 * band(rng.normal(0, 1, len(q)), 30, 160) * 4)) / SR
        tone = sum(g * np.sin(k * p + k) for k, g in ((1, .5), (2, 1.0), (3, .8), (4, .5), (5, .3), (6, .15))); rough = 0.55 + 0.45 * np.sin(TAU * np.cumsum(68 + 25 * x) / SR); add(s, lev * unit(tone * rough + 0.7 * unit(band(rng.normal(0, 1, len(q)), 900, 4200))) * np.minimum(1, x / .06) * (1 - x) ** .7, t)
    for t, n, lev in ((1.2, 1, .9), (3.0, 3, .5), (8.1, 1, .7), (9.0, 1, 1.0), (14.6, 4, .55), (19.3, 1, .8), (20.4, 2, .45)):
        if n == 1: call(t, rng.uniform(.42, .6), rng.uniform(980, 1100), rng.uniform(640, 720), lev)
        else:
            for k in range(n): call(t + 0.19 * k, 0.11, rng.uniform(1000, 1120), 860, lev)
    return street(rng, s, 0.55) + 0.02 * noise(rng, 120, 600)


def fire_small(rng):
    s = crackle(rng, 24, 34); return s + 0.14 * noise(rng, 60, 420) * (0.7 + 0.3 * slow((5, .5, 0), (9, .5, 1))) + 0.05 * noise(rng, 900, 4200)


def fire_big(rng):
    g = np.clip(0.75 + slow((3, .16, 0), (7, .12, 1), (17, .08, 2)), .3, None); s = 0.50 * noise(rng, 45, 330) * g + 0.18 * noise(rng, 330, 1600) * g ** 2 + 0.9 * crackle(rng, 24, 46, 600, 8000)
    for t in np.sort(rng.uniform(0, 24, 6)): add(s, tap(rng, (120 * rng.uniform(.8, 1.2), 290, 610, 1250), 0.05, 0.5, 0.9, 0.5), t); add(s, puff(rng, 80, 900, 0.05, 0.35, 0.30, 1.6), t + 0.05)      # a beam breaks
    return s + 0.2 * conv(s, room(rng, 1.8, 0.5, 80, 2500))


def stack_wind(rng):
    """Wind across the mouths of two cold power station stacks: a breathing, very low pipe note."""
    g = np.clip(0.5 + slow((2, .34, 0.4), (5, .22, 2.0), (9, .08, 1.0)), .04, None); s = 0.30 * noise(rng, 70, 520) * g + 0.10 * noise(rng, 600, 2800) * g ** 2
    for f, w, k in ((61, 3, .9), (92, 4, .55), (123, 5, .4), (187, 7, .2)): s += k * unit(band(rng.normal(0, 1, N), f - w, f + w, 6)) * np.roll(g, int(f * 900)) ** 1.8
    return s + 0.3 * conv(s, room(rng, 3.0, 1.0, 50, 1200))


# ---- single sounds ------------------------------------------------------------------------------------------------------
def shot(seconds): return np.zeros(int(seconds * SR))


def put(buf, sig, at):
    i = int(at * SR); n = min(len(sig), len(buf) - i)
    if n > 0: buf[i:i + n] += sig[:n]


def scatter(rng):
    s = shot(3.6)
    for bird in range(9):
        t, near, rate = rng.uniform(0.0, 0.30), rng.uniform(.4, 1.0), rng.uniform(8.0, 10.5)
        while t < 3.0: put(s, wingbeat(rng, near * np.exp(-t / 1.1), 1.25), t); t += rng.uniform(.95, 1.05) / rate
    return s


def gulls_up(rng):
    s = np.concatenate([0.8 * scatter(rng), shot(0.8)]); src = gulls(rng)
    for k in range(5): i = int(rng.choice((1.2, 8.1, 9.0, 19.3)) * SR); put(s, rng.uniform(.5, 1) * unit(src[i:i + int(.62 * SR)]) * 0.5 * np.hanning(int(.62 * SR)) ** .3, rng.uniform(.05, 2.4))
    return s


def whistle(rng):
    """Steam whistle of the brewery: three pipes and a lot of steam, it starts flat and wet."""
    n = int(3.4 * SR); q = np.arange(n) / SR; env = np.minimum(1, q / .12) * np.clip((2.5 - q) / .5, 0, 1); up = 1 - 0.09 * np.exp(-q / .12) - 0.05 * np.clip(q - 2.1, 0, 1); s = np.zeros(n + int(2.2 * SR))
    tone = sum(g * np.sin(TAU * np.cumsum(f * up * (1 + .004 * np.sin(TAU * 5.3 * q))) / SR + h) + .3 * g * np.sin(TAU * np.cumsum(2 * f * up) / SR) for h, (f, g) in enumerate(((523, 1), (659, .8), (784, .6))))
    dry = (0.5 * unit(tone) + 0.35 * unit(band(rng.normal(0, 1, n), 900, 9000))) * env; s[:n] += dry
    for d, g in ((.23, .28), (.51, .20), (.97, .12)): put(s, g * band(dry, 200, 2400), d)
    return s


def turbine_up(rng):
    n = int(6 * SR); q = np.arange(n) / SR; f = 38 + 205 * np.clip(q / 4.6, 0, 1) ** 1.6; p = TAU * np.cumsum(f) / SR; s = sum(g * np.sin(k * p) for k, g in ((1, .8), (2, .45), (5, .16), (11, .10))) * np.minimum(1, q / .8) * (.35 + .65 * np.clip(q / 4.6, 0, 1))
    s = unit(s) * .5 + .3 * unit(band(rng.normal(0, 1, n), 200, 3000)) * np.clip(q / 4.6, 0, 1); put(s, tap(rng, (110, 236, 512, 1180), .14, 1.1, .4, .9), .05); return s * np.clip((6 - q) / 1.1, 0, 1)


def crush_wood(rng):
    s = shot(2.2)
    for k in range(16): t = rng.uniform(0, .9) ** 1.3; put(s, tap(rng, (rng.uniform(170, 420), rng.uniform(600, 1200), rng.uniform(1500, 2600)), .035, rng.uniform(.3, 1.0) * (1 - .6 * t), 1.2, .4), t)
    put(s, puff(rng, 45, 260, .01, .22, 1.0, 1.4), 0.02)
    for k in range(9): put(s, tap(rng, (rng.uniform(900, 1700), 2900, 4300), .06, .22, .3, .3), rng.uniform(.1, 1.4))                                      # bowls and tins
    return s


def crush_metal(rng):
    s = shot(2.8); put(s, puff(rng, 40, 300, .008, .25, 1.0, 1.5), 0)
    for k in range(9): f = rng.uniform(140, 420); put(s, rng.uniform(.3, .9) * unit(modes([f * q for q in (1, 1.51, 2.27, 3.3, 5.1)], (.5, .4, .3, .2, .1), (1, .8, .6, .5, .3), rng, 1.4)) * np.minimum(1, np.arange(int(1.4 * SR)) / 60), rng.uniform(0, 1.1))
    for k in range(12): put(s, tap(rng, (rng.uniform(1300, 3000), 4200), .03, .3, .6, .2), rng.uniform(.05, 1.7))
    return s


def crush_piano(rng):
    s = 0.7 * crush_wood(rng); s = np.concatenate([s, shot(3.0)])
    for k in range(34): f = 55 * 2 ** (rng.integers(0, 48) / 12); put(s, rng.uniform(.10, .34) * unit(modes([f * q for q in (1, 2.003, 3.01, 4.03)], (1.9, 1.2, .8, .5), (1, .6, .4, .3), rng, 3.6)) * np.minimum(1, np.arange(int(3.6 * SR)) / 90), rng.uniform(0, .75))
    return s


LOOPS = {"FoodBell": (food_bell, -24), "KitchenFull": (kitchen_full, -23), "WashingLine": (washing, -26), "Armbands": (armbands, -28), "TrolleyArc": (arc, -24), "GuildSign": (guild_sign, -26), "StreetClock": (street_clock, -27),
         "Flywheel": (lambda r: engine(r, 1), -22), "FlywheelFast": (lambda r: engine(r, 2), -21), "SteamValve": (lambda r: valve(r, 1.0), -25), "SteamValveLow": (lambda r: valve(r, 0.45), -30), "GrainHoist": (hoist, -24),
         "TheatreCurtain": (velvet, -23), "LeafWhirl": (leaves, -27), "Scarecrow": (lids, -27), "WindPiano": (piano, -24), "Pigeons": (coos, -25), "Swifts": (swifts, -27), "Gulls": (gulls, -26), "FireSmall": (fire_small, -25), "FireBig": (fire_big, -21), "StackWind": (stack_wind, -23)}
SHOTS = {"PigeonScatter1": (scatter, -20), "PigeonScatter2": (scatter, -20), "PigeonScatter3": (scatter, -20), "CrushWood": (crush_wood, -17), "CrushMetal": (crush_metal, -17), "CrushPiano": (crush_piano, -17),
         "GullScatter1": (gulls_up, -20), "GullScatter2": (gulls_up, -20), "SteamWhistle": (whistle, -18), "TurbineUp": (turbine_up, -19)}


def limited(x):
    limit = 10 ** (PEAK / 20); over = np.abs(x).max() / limit
    if over > 1: knee = 0.6 * limit; a = np.abs(x); x = np.where(a > knee, np.sign(x) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), x)
    return x, round(float(20 * np.log10(max(over, 1))), 1)


def main():
    os.makedirs(OUT + "preview", exist_ok=True); path = OUT + "audio_report.json"; report = json.load(open(path)) if os.path.exists(path) else {}
    for k, (name, (maker, target)) in enumerate({**LOOPS, **SHOTS}.items()):
        if len(sys.argv) > 1 and name not in sys.argv[1:]: continue
        x = maker(np.random.default_rng(1976 + k)); loop = name in LOOPS
        if loop: x = band(x - x.mean(), 38, 14000, 3)
        else: x = band(np.concatenate([x, np.zeros(SR)]), 38, 14000, 3)[:len(x)]; f = int(.05 * SR); x[-f:] *= np.linspace(1, 0, f); x[:96] *= np.linspace(0, 1, 96)
        x *= 10 ** ((target - loud(x)) / 20); x, cut = limited(x); write(OUT + "S_WAR_LCT_%s.wav" % name, x); r = dict(seconds=round(len(x) / SR, 3), peak_db=round(float(20 * np.log10(np.abs(x).max())), 1), loud_db=round(float(loud(x)), 1), limited_by_db=cut)
        if loop:
            write(OUT + "preview/%s_x2.wav" % name, np.concatenate([x, x])); ring = np.concatenate([x[-2400:], x[:2400]]); r.update(seam_step=round(abs(float(x[0] - x[-1])), 4), step_p99=round(float(np.percentile(np.abs(np.diff(x)), 99)), 4), across_seam_db=round(float(10 * np.log10(((ring[:2400] ** 2).mean() + 1e-12) / ((ring[2400:] ** 2).mean() + 1e-12))), 1))
            r["seam_ok"] = bool(r["seam_step"] <= 1.5 * r["step_p99"])
        report[name] = r; print("%-15s %s" % (name, r), flush=True)
    json.dump(report, open(path, "w"), indent=1)


if __name__ == "__main__":
    main()
