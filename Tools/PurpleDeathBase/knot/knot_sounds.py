"""Sounds of the Nerve Knot, synthesized with the kit of the mother nest.
    python knot_sounds.py   ->  Saved/PurpleFaction/base/knot/sounds/S_PD_Knot_<Name>.wav (mono, 48 kHz)
Turn = the crown leans over to another side. Alarm = an enemy is felt: cords twitch, then the feelers whip round. Research = one round of the busy crown.
Fall = it goes limp. Wake = it gets up."""
import os, sys, wave
import numpy as np
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/sounds")
import pd_sounds as K
SR, OUT = K.SR, "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/knot/sounds/"
NEW = lambda s: np.zeros(int(s * SR))


def clicks(rng, s, start, end, number, lo, hi, loud):
    """Nerves that fire: short wet ticks."""
    for at in np.sort(rng.uniform(start, end, number)): K.add(s, loud * rng.uniform(.4, 1) * K.blup(rng, rng.uniform(lo, hi), rng.uniform(.012, .035)), at, False)


def turn(rng):
    s = NEW(2.8); K.add(s, .30 * K.creak(rng, 1.7, (9, 30), K.sinew(rng, 1.4)), .05, False); K.add(s, .16 * K.creak(rng, 1.2, (16, 48), K.sinew(rng, 2.0)), .4, False); clicks(rng, s, .1, 1.9, 14, 500, 1500, .35); return s


def alarm(rng):
    s = NEW(4.0)
    for at in (.0, .11, .24): K.add(s, K.thump(rng, rng.uniform(95, 130), 44, .10, .6), at, False)
    clicks(rng, s, .0, .9, 34, 700, 2600, .8); K.add(s, .5 * K.creak(rng, .9, (26, 90), K.sinew(rng, 1.5)), .45, False); K.add(s, .36 * K.groan(rng, 1.6, 78, 128, 1.0), .5, False)
    K.add(s, .30 * K.creak(rng, 1.3, (30, 14), K.sinew(rng, 1.0)), 1.3, False); clicks(rng, s, 1.0, 3.2, 22, 500, 1700, .35); return s


def research(rng):
    s = NEW(5.0); K.add(s, .16 * K.groan(rng, 4.2, 56, 74, 1.0), .1, False); K.add(s, .16 * K.creak(rng, 3.6, (12, 26), K.sinew(rng, 1.5)), .4, False)
    for k in range(5): clicks(rng, s, .2 + .85 * k, .55 + .85 * k, 9, 600, 2000, .45)
    return s


def fall(rng):
    s = NEW(4.6); K.add(s, .46 * K.groan(rng, 2.6, 104, 36, 1.0), .1, False); K.add(s, .34 * K.creak(rng, 2.4, (24, 7), K.sinew(rng, .9)), .2, False)
    for i in range(9): K.add(s, K.thump(rng, rng.uniform(70, 110), 36, .10, rng.uniform(.15, .4)), 1.7 + .12 * i + rng.uniform(-.05, .05), False)       # feeler after feeler hangs still
    return s


def wake(rng):
    s = NEW(3.2); K.add(s, .42 * K.creak(rng, 1.8, (10, 46), K.sinew(rng, 1.1)), .0, False); K.add(s, .24 * K.groan(rng, 1.8, 44, 84, 1.0), .2, False); clicks(rng, s, .6, 2.2, 24, 500, 1900, .5); return s


def finish(x, peak_db, rng):
    x = x + .22 * K.conv(x, K.cave(rng, 1.2, .3, 45, 1500), False); x = K.band(x - x.mean(), 27, 13000, 3); a, b = int(.002 * SR), int(.3 * SR); x[:a] *= np.linspace(0, 1, a); x[-b:] *= np.linspace(1, 0, b) ** 2
    return x / np.abs(x).max() * 10 ** (peak_db / 20)


os.makedirs(OUT, exist_ok=True)
for i, (n, f, db) in enumerate((("Turn", turn, -14), ("Alarm", alarm, -3), ("Research", research, -13), ("Fall", fall, -5), ("Wake", wake, -7))):
    rng = np.random.default_rng(1790 + i); x = finish(f(rng), db, rng); p = np.convolve(np.abs(x), np.ones(2400) / 2400, "same")
    with wave.open(OUT + "S_PD_Knot_" + n + ".wav", "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    print(n, "%.1f s, loudest at %.2f s" % (len(x) / SR, np.argmax(p) / SR))
