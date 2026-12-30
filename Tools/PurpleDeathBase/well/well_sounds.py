"""Sounds of the Worm Well, synthesized with the kit of the mother nest.   python well_sounds.py   ->  Saved/PurpleFaction/base/well/sounds/S_PD_Well_<Name>.wav (mono, 48 kHz)
Swallow = one neck: the mouth narrows (0 to 2 s), the bulge goes down (2 to 5 s) and out along the roots (5.5 to 9 s). Fall = the necks run empty. Wake = they fill."""
import os, sys, wave
import numpy as np
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/sounds")
import pd_sounds as K
SR, OUT = K.SR, "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/well/sounds/"
NEW = lambda s: np.zeros(int(s * SR))


def wet(rng, seconds, lo, hi):
    """Flesh that slides over something large: a swelling, bubbling rush."""
    n = int(seconds * SR); return np.sin(np.linspace(0, np.pi, n)) ** 1.5 * K.gurgle(rng, n, lo, hi, 9)


def swallow(rng):
    s = NEW(9.5); K.add(s, .26 * K.creak(rng, 1.9, (7, 26), K.sinew(rng, .8)), .1, False); K.add(s, K.thump(rng, 78, 40, .16, .55), 2.0, False); K.add(s, .75 * wet(rng, 3.2, 90, 620), 1.9, False)
    K.add(s, .34 * K.groan(rng, 2.8, 70, 40, 1.0), 2.1, False); K.add(s, K.thump(rng, 58, 32, .3, .6), 5.0, False); K.add(s, .40 * wet(rng, 3.6, 55, 300), 5.3, False)
    for _ in range(9): K.add(s, K.blup(rng, rng.uniform(90, 300), rng.uniform(.05, .13)), rng.uniform(2.0, 5.2), False)
    return s


def fall(rng):
    s = NEW(5.0); K.add(s, .5 * K.groan(rng, 3.0, 84, 32, 1.0), .1, False); K.add(s, .5 * wet(rng, 3.4, 70, 420), .2, False)
    for at in (2.6, 3.0, 3.4): K.add(s, K.thump(rng, rng.uniform(60, 80), 34, .14, .45), at, False)              # three mouths shut
    return s


def wake(rng):
    s = NEW(3.4); K.add(s, .45 * wet(rng, 2.4, 80, 520), 0, False); K.add(s, .3 * K.creak(rng, 1.6, (9, 40), K.sinew(rng, .9)), .2, False)
    for at in (.9, 1.2, 1.5): K.add(s, K.blup(rng, rng.uniform(140, 260), .2), at, False)
    return s


def finish(x, peak_db, rng):
    x = x + .22 * K.conv(x, K.cave(rng, 1.2, .3, 45, 1500), False); x = K.band(x - x.mean(), 27, 9000, 3)
    a, b = int(.002 * SR), int(.3 * SR); x[:a] *= np.linspace(0, 1, a); x[-b:] *= np.linspace(1, 0, b) ** 2
    return x / np.abs(x).max() * 10 ** (peak_db / 20)


os.makedirs(OUT, exist_ok=True)
for i, (n, f, db) in enumerate((("Swallow", swallow, -9), ("Fall", fall, -5), ("Wake", wake, -7))):
    rng = np.random.default_rng(1790 + i); x = finish(f(rng), db, rng); p = np.convolve(np.abs(x), np.ones(2400) / 2400, "same")
    with wave.open(OUT + "S_PD_Well_" + n + ".wav", "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    print(n, "%.1f s, loudest at %.2f s, seconds louder than a tenth %.1f" % (len(x) / SR, np.argmax(p) / SR, (p > p.max() / 10).mean() * len(x) / SR))
