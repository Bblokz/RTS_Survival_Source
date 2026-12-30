"""Sounds of the Living Heart, one per movement, so they stay in time at every rate. Synthesized with the kit of the mother nest.
    python heart_sounds.py   ->  Saved/PurpleFaction/base/heart/sounds/S_PD_Heart_<Name>.wav (mono, 48 kHz) and beat_45.wav to listen to
"""
import os, sys, wave
import numpy as np
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/sounds")
import pd_sounds as K
SR = K.SR
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/heart/sounds/"
NEW = lambda s: np.zeros(int(s * SR))


def close(s, rng, f0, f1, decay, level, at):
    """Deep drop plus its overtones, which small speakers can play."""
    K.add(s, K.thump(rng, f0, f1, decay, level, 0.45), at, False)
    K.add(s, K.close(rng, f0, f1, decay, 0.42 * level), at, False)


def flow(rng, seconds, lo, hi, busy, shape=0.6):
    m = int(seconds * SR); q = np.arange(m) / m
    return K.gurgle(rng, m, lo, hi, busy) * np.sin(np.pi * q ** shape) ** 1.5


def fore(rng):                                            # "lub": two small chambers, higher and wetter
    s = NEW(0.9); close(s, rng, 88, 50, 0.11, 0.75, 0.0); K.add(s, 0.16 * flow(rng, 0.35, 260, 1300, 22), 0.05, False)
    return s


def main_(rng):                                           # "DUB": the big ones, then blood through the great vessels
    s = NEW(1.7); close(s, rng, 68, 35, 0.21, 1.0, 0.0); K.add(s, 0.10 * K.creak(rng, 0.4, (16, 40), K.sinew(rng, 0.8)), 0.0, False)
    K.add(s, 0.30 * flow(rng, 0.85, 120, 800, 12), 0.10, False)
    return s


def open_(rng):                                           # the chambers fall open and fill
    s = NEW(1.1); close(s, rng, 58, 44, 0.09, 0.42, 0.0); K.add(s, 0.24 * flow(rng, 0.7, 180, 950, 9, 1.0), 0.02, False)
    for _ in range(5): K.add(s, K.blup(rng, rng.uniform(110, 330), rng.uniform(0.05, 0.13)), rng.uniform(0.1, 0.8), False)
    return s


def squeeze(rng):                                         # the last one: it clenches and does not let go
    s = NEW(3.4); close(s, rng, 72, 30, 0.38, 1.0, 0.0)
    K.add(s, 0.5 * K.groan(rng, 2.3, 104, 46, 1.0), 0.10, False); K.add(s, 0.30 * K.creak(rng, 2.2, (10, 34), K.sinew(rng, 0.7)), 0.15, False)
    return s


def sink(rng):                                            # breath and fluid leave it, the skin dries
    s = NEW(4.6); close(s, rng, 60, 26, 0.45, 0.8, 0.0); K.add(s, 0.62 * flow(rng, 2.4, 110, 900, 8, 0.5), 0.05, False)
    K.add(s, 0.35 * K.groan(rng, 2.0, 80, 27, 1.0), 0.1, False)
    for _ in range(12): K.add(s, K.blup(rng, rng.uniform(60, 240), rng.uniform(0.06, 0.2)), rng.uniform(0.2, 2.4), False)
    K.crackle(rng, s, 1.0, 4.3, 260, 0.22)
    return s


def finish(x, peak_db, rng):
    x = x + 0.25 * K.conv(x, K.cave(rng, 1.2, 0.3, 45, 1500), False)
    x = K.band(x - x.mean(), 27, 13000, 3)
    a, b = int(0.002 * SR), int(0.25 * SR); x[:a] *= np.linspace(0, 1, a); x[-b:] *= np.linspace(1, 0, b) ** 2
    return x / np.abs(x).max() * 10 ** (peak_db / 20)


def write(name, x):
    with wave.open(OUT + name + ".wav", "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


os.makedirs(OUT, exist_ok=True); made = {}
for i, (n, f, db) in enumerate((("Fore", fore, -7), ("Main", main_, -3), ("Open", open_, -11), ("LastSqueeze", squeeze, -2.5), ("Sink", sink, -5))):
    rng = np.random.default_rng(1970 + i); made[n] = finish(f(rng), db, rng); write("S_PD_Heart_" + n, made[n])
    onset = np.argmax(np.abs(made[n]) > 0.5 * np.abs(made[n]).max()) / SR
    print(n, "%.2f s" % (len(made[n]) / SR), "half of its peak after %.0f ms" % (onset * 1000))
period = 60 / 45; s = NEW(6 * period + 2)
for k in range(6):
    for n, ph in (("Fore", -0.06), ("Main", 0.13), ("Open", 0.44)): K.add(s, made[n], (k + 0.1 + ph) * period, False)
write("beat_45", s / max(1, np.abs(s).max() * 1.05))
