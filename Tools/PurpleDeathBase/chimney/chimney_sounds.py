"""Sounds of the Cloud Chimney, synthesized with the kit of the mother nest.
    python chimney_sounds.py   ->  Saved/PurpleFaction/base/chimney/sounds/S_PD_Chimney_<Name>.wav (mono, 48 kHz)
Breath = one crown lets a small cloud go. Release = the sheaf wrings itself, at 2.15 s the seven crowns blow. Fall = it goes limp. Wake = it gets up."""
import os, sys, wave
import numpy as np
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/sounds")
import pd_sounds as K
SR, OUT = K.SR, "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/chimney/sounds/"
NEW = lambda s: np.zeros(int(s * SR))


def air(rng, seconds, lo, hi, attack, tail):
    """Breath through a narrow throat: hiss that rises quickly and dies slowly, its pitch sinking a little."""
    n = int(seconds * SR); q = np.arange(n) / SR; shape = (1 - np.exp(-q / attack)) * np.exp(-q / tail)
    return shape * (.65 * K.noise(rng, n, lo, hi) * np.exp(-q / (1.5 * tail)) + .6 * K.gurgle(rng, n, .5 * lo, .55 * hi, 11))


def breath(rng):
    s = NEW(2.4); K.add(s, .5 * air(rng, 2.0, 260, 2300, .16, .55), .04, False); K.add(s, .14 * K.creak(rng, .5, (12, 34), K.sinew(rng, 1.3)), 0, False)
    for _ in range(4): K.add(s, K.blup(rng, rng.uniform(140, 420), rng.uniform(.03, .08)), rng.uniform(.0, .5), False)
    return s


def release(rng):
    s = NEW(6.0); K.add(s, .34 * K.creak(rng, 1.9, (8, 44), K.sinew(rng, .75)), .05, False); K.add(s, .30 * K.creak(rng, 1.6, (14, 60), K.sinew(rng, 1.5)), .3, False); K.add(s, .30 * K.groan(rng, 2.0, 62, 98, 1.0), .1, False)
    for i in range(7):                                    # the crowns open one after the other
        at = 2.15 + .06 * i; K.add(s, K.thump(rng, rng.uniform(75, 105), 38, .13, .42), at, False); K.add(s, .34 * air(rng, 3.0, 170 + 25 * i, 1900, .05, .75), at, False)
    K.add(s, K.thump(rng, 70, 30, .3, .8), 2.15, False); K.add(s, .22 * K.creak(rng, 1.2, (6, 22), K.sinew(rng, .8)), 3.4, False)
    return s


def fall(rng):
    s = NEW(4.8); K.add(s, .50 * K.groan(rng, 2.7, 92, 34, 1.0), .1, False); K.add(s, .34 * K.creak(rng, 2.6, (8, 30), K.sinew(rng, .7)), .3, False); K.add(s, .30 * air(rng, 2.6, 120, 900, .4, .8), .2, False)
    for i in range(7): K.add(s, K.thump(rng, rng.uniform(58, 84), 34, .12, rng.uniform(.25, .5)), 2.55 + .11 * i + rng.uniform(-.04, .04), False)       # one column after the other hangs still
    return s


def wake(rng):
    s = NEW(3.2); K.add(s, .42 * K.creak(rng, 1.8, (10, 52), K.sinew(rng, .9)), .0, False); K.add(s, .30 * K.creak(rng, 1.3, (18, 60), K.sinew(rng, 1.6)), .3, False); K.add(s, .32 * air(rng, 2.0, 150, 1200, .7, .6), .1, False)
    K.add(s, K.thump(rng, 62, 40, .16, .5), 1.75, False)
    return s


def finish(x, peak_db, rng):
    x = x + .22 * K.conv(x, K.cave(rng, 1.2, .3, 45, 1500), False); x = K.band(x - x.mean(), 27, 13000, 3)
    a, b = int(.002 * SR), int(.3 * SR); x[:a] *= np.linspace(0, 1, a); x[-b:] *= np.linspace(1, 0, b) ** 2
    return x / np.abs(x).max() * 10 ** (peak_db / 20)


os.makedirs(OUT, exist_ok=True)
for i, (n, f, db) in enumerate((("Breath", breath, -12), ("Release", release, -3), ("Fall", fall, -5), ("Wake", wake, -7))):
    rng = np.random.default_rng(1760 + i); x = finish(f(rng), db, rng); p = np.convolve(np.abs(x), np.ones(2400) / 2400, "same")
    with wave.open(OUT + "S_PD_Chimney_" + n + ".wav", "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    print(n, "%.1f s, loudest at %.2f s" % (len(x) / SR, np.argmax(p) / SR))
