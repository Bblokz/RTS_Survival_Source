"""Sounds of the Nest, synthesized with the kit of the mother nest.   python nest_sounds.py   ->  Saved/PurpleFaction/base/nest/sounds/S_PD_Nest_<Name>.wav (mono, 48 kHz)"""
import os, sys, wave
import numpy as np
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/sounds")
import pd_sounds as K
SR, OUT = K.SR, "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/nest/sounds/"
NEW = lambda s: np.zeros(int(s * SR))


def wet(rng, seconds, lo, hi):
    """Flesh that slides over something large: a swelling, bubbling rush."""
    n = int(seconds * SR); return np.sin(np.linspace(0, np.pi, n)) ** 1.5 * K.gurgle(rng, n, lo, hi, 9)


def hatch(rng):
    """Presses three times (0.4, 1.05 s), tears at 1.6 s, then the cup goes slack."""
    s = NEW(3.2); K.add(s, .3 * K.creak(rng, 1.5, (10, 48), K.sinew(rng, 1.1)), .05, False); K.add(s, .35 * wet(rng, 1.6, 110, 700), 0, False)
    for at, k in ((.4, .3), (1.05, .5)): K.add(s, K.thump(rng, 95, 50, .10, k), at, False)
    K.add(s, .8 * K.tear(rng, .7, 60, 500, 4200), 1.52, False); K.add(s, K.thump(rng, 80, 38, .16, .6), 1.6, False); K.add(s, .6 * wet(rng, 1.3, 90, 560), 1.65, False)
    for _ in range(6): K.add(s, K.blup(rng, rng.uniform(140, 420), rng.uniform(.06, .16)), rng.uniform(1.7, 2.7), False)
    return s


def ripe(rng):
    s = NEW(1.4); K.add(s, .3 * wet(rng, .9, 120, 600), 0, False); K.add(s, K.blup(rng, 210, .2), .35, False); K.add(s, K.blup(rng, 320, .14), .55, False); return s


def cut(rng):
    s = NEW(4.6); K.add(s, .5 * K.groan(rng, 2.8, 120, 46, 1.0), .1, False); K.add(s, .5 * wet(rng, 3.4, 80, 480), .2, False)
    for at in (2.2, 2.7, 3.0): K.add(s, K.thump(rng, rng.uniform(70, 95), 42, .12, .35), at, False)
    return s


def wake(rng):
    s = NEW(3.0); K.add(s, .45 * wet(rng, 2.2, 90, 600), 0, False); K.add(s, .3 * K.creak(rng, 1.4, (9, 40), K.sinew(rng, .9)), .2, False)
    for at in (.7, 1.0, 1.4): K.add(s, K.blup(rng, rng.uniform(170, 320), .2), at, False)
    return s


def finish(x, peak_db, rng):
    x = x + .22 * K.conv(x, K.cave(rng, 1.2, .3, 45, 1500), False); x = K.band(x - x.mean(), 27, 9000, 3)
    a, b = int(.002 * SR), int(.3 * SR); x[:a] *= np.linspace(0, 1, a); x[-b:] *= np.linspace(1, 0, b) ** 2
    return x / np.abs(x).max() * 10 ** (peak_db / 20)


os.makedirs(OUT, exist_ok=True)
for i, (n, f, db) in enumerate((("Hatch", hatch, -6), ("Ripe", ripe, -15), ("Cut", cut, -8), ("Wake", wake, -9))):
    rng = np.random.default_rng(1810 + i); x = finish(f(rng), db, rng); p = np.convolve(np.abs(x), np.ones(2400) / 2400, "same")
    with wave.open(OUT + "S_PD_Nest_" + n + ".wav", "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    print(n, "%.1f s, loudest at %.2f s, seconds louder than a tenth %.1f" % (len(x) / SR, np.argmax(p) / SR, (p > p.max() / 10).mean() * len(x) / SR))
