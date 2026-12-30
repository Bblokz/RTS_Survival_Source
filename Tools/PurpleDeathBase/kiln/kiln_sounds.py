"""Sounds of the Glass Kiln, synthesized with the kit of the mother nest.   python kiln_sounds.py   ->  Saved/PurpleFaction/base/kiln/sounds/S_PD_Kiln_<Name>.wav (mono, 48 kHz)
Draw = 1.2 s of horn and sinew under load. Shot (3 versions) = the cord snaps, the spine rings away. Sleep = the bow sinks. Death = it falls onto the body, glass breaks."""
import os, sys, wave
import numpy as np
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/sounds")
import pd_sounds as K
SR, OUT = K.SR, "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/kiln/sounds/"
NEW = lambda s: np.zeros(int(s * SR))


def ring(rng, seconds, freqs, decay):
    """Glass that sounds on: a few partials that are no harmonics."""
    t = np.arange(int(seconds * SR)) / SR; return sum(np.sin(2 * np.pi * f * t + rng.uniform(0, 6)) * np.exp(-t / (decay * (freqs[0] / f) ** .5)) / (i + 1) for i, f in enumerate(freqs))


def tight(rng, seconds, f0, f1):
    """A cord whose tone climbs while it is pulled."""
    n = int(seconds * SR); t = np.linspace(0, 1, n); f = f0 * (f1 / f0) ** t; return np.sin(2 * np.pi * np.cumsum(f) / SR + 1.6 * np.sin(2 * np.pi * np.cumsum(f * .5) / SR)) * t ** 1.4 * (1 - t ** 14)


def draw(rng):
    s = NEW(1.7); K.add(s, .55 * K.creak(rng, 1.15, (14, 62), K.sinew(rng, .8)), .0, False); K.add(s, .30 * K.creak(rng, 1.0, (9, 30), K.sinew(rng, .5)), .15, False)
    K.add(s, .16 * tight(rng, 1.2, 52, 118), 0, False); K.add(s, .25 * K.gurgle(rng, int(1.1 * SR), 70, 420, 7), .05, False); return s


def shot(rng):
    s = NEW(2.2); K.add(s, K.thump(rng, rng.uniform(120, 145), 42, .13, 1.0), .02, False); t = np.arange(int(.5 * SR)) / SR; f = rng.uniform(82, 96)
    K.add(s, .7 * np.sin(2 * np.pi * f * t + 3.5 * np.exp(-t / .05) * np.sin(2 * np.pi * f * 2.01 * t)) * np.exp(-t / .12), .02, False)       # the cord
    K.add(s, .5 * K.band(rng.standard_normal(int(.09 * SR)), 900, 6500, 2) * np.exp(-np.linspace(0, 6, int(.09 * SR))), .015, False)
    K.add(s, .16 * ring(rng, 1.5, [rng.uniform(610, 700), 1180, 1930, 2870], .28), .03, False); n = int(.55 * SR); K.add(s, .35 * K.band(rng.standard_normal(n), 380, 2600, 2) * np.exp(-np.linspace(0, 5, n)), .05, False); return s


def sleep(rng):
    s = NEW(3.2); K.add(s, .5 * K.groan(rng, 2.3, 88, 38, 1.0), .05, False); K.add(s, .35 * K.creak(rng, 1.8, (34, 7), K.sinew(rng, .7)), .1, False); K.add(s, K.thump(rng, 62, 34, .2, .5), 1.95, False); return s


def death(rng):
    s = NEW(5.2); K.add(s, .7 * K.groan(rng, 3.2, 92, 28, 1.0), 0, False); K.add(s, .4 * K.creak(rng, 1.5, (40, 9), K.sinew(rng, .6)), .1, False); K.add(s, K.thump(rng, 70, 28, .4, 1.1), 1.55, False); K.add(s, K.thump(rng, 95, 40, .2, .6), 1.72, False)
    for _ in range(16): K.add(s, rng.uniform(.03, .11) * ring(rng, .9, [rng.uniform(700, 1900), rng.uniform(2100, 3000), rng.uniform(3300, 5200)], .12), 1.55 + rng.exponential(.45), False)
    K.add(s, .4 * K.gurgle(rng, int(2.4 * SR), 50, 300, 8), 2.0, False); return s


def finish(x, peak_db, rng):
    x = x + .18 * K.conv(x, K.cave(rng, 1.0, .25, 45, 1800), False); x = K.band(x - x.mean(), 27, 11000, 3); a, b = int(.002 * SR), int(.12 * SR); x[:a] *= np.linspace(0, 1, a); x[-b:] *= np.linspace(1, 0, b) ** 2
    return x / np.abs(x).max() * 10 ** (peak_db / 20)


os.makedirs(OUT, exist_ok=True)
for i, (n, f, db) in enumerate((("Draw", draw, -8), ("Shot", shot, -2), ("Shot_T2", shot, -2), ("Shot_T3", shot, -2), ("Sleep", sleep, -8), ("Death", death, -4))):
    rng = np.random.default_rng(1830 + i); x = finish(f(rng), db, rng); p = np.convolve(np.abs(x), np.ones(2400) / 2400, "same")
    with wave.open(OUT + "S_PD_Kiln_" + n + ".wav", "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    print(n, "%.1f s, loudest at %.2f s, seconds louder than a tenth %.1f" % (len(x) / SR, np.argmax(p) / SR, (p > p.max() / 10).mean() * len(x) / SR))
