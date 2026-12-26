"""Level per band (rms in dBFS over the whole file) of the Purple Death waves, and what a small speaker leaves of them.

    python pd_bands.py [folder] [out.json]

"small" = after a 150 Hz high-pass (24 dB per octave): loudness of the louder half, and how far the beats stand out of the rest there.
"""
import glob
import json
import sys
import wave

import numpy as np

BANDS = ((20, 60), (60, 120), (120, 300), (300, 2000))
PERIOD = {"NestBeat": 1 / 0.35, "HeartBeat": 1 / 0.56, "Warning": 2.4}


def db(p):
    return round(float(10 * np.log10(p + 1e-12)), 1)


def high_pass(x, sr, at=150.0):
    f = np.fft.rfftfreq(len(x), 1 / sr)
    return np.fft.irfft(np.fft.rfft(x) / np.sqrt(1 + (at / np.maximum(f, 1e-3)) ** 8), len(x))


def bands(x, sr):
    f = np.fft.rfftfreq(len(x), 1 / sr)
    p = 2 * np.abs(np.fft.rfft(x)) ** 2 / len(x) ** 2
    return [db(p[(f >= lo) & (f < hi)].sum()) for lo, hi in BANDS]


def loud_half(x, k=4800):
    e = np.sort((x[: len(x) // k * k].reshape(-1, k) ** 2).mean(axis=1))
    return db(e[len(e) // 2:].mean())


def beat(x, sr, period):
    """Envelope over one beat, averaged over the loop: how much louder its loudest 0.1 s is than its median, and where that is."""
    k = int(0.02 * sr)
    e = (x[: len(x) // k * k].reshape(-1, k) ** 2).mean(axis=1)
    share = (np.arange(len(e)) * 0.02 % period) / period
    cells = int(period / 0.05)
    fold = np.array([e[(share * cells).astype(int) == c].mean() for c in range(cells)])
    fold = (fold + np.roll(fold, -1)) / 2
    return round(db(fold.max()) - db(np.median(fold)), 1), round(float(np.argmax(fold) + 1) / cells, 2)


def measure(x, sr, name):
    small = high_pass(x, sr)
    r = dict(bands=bands(x, sr), small_bands=bands(small, sr), loud=loud_half(x), small_loud=loud_half(small), peak=db(np.abs(x).max() ** 2))
    if name in PERIOD:
        r["small_beat_db_and_share"] = beat(small, sr, PERIOD[name])
    return r


if __name__ == "__main__":
    folder = sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/Paris/living/pd_sound/audio"
    out = {}
    print("%-11s %-29s| after 150 Hz high-pass %6s| loud, small, peak | beat" % ("", "20-60 60-120 120-300 300-2000", ""))
    for path in sorted(glob.glob(folder + "/S_PurpleDeath_*.wav")):
        with wave.open(path) as w:
            sr, x = w.getframerate(), np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768
        name = path.replace("\\", "/").split("S_PurpleDeath_")[1][:-4]
        r = out[name] = measure(x, sr, name)
        print("%-11s %s | %s | %s %s %s | %s" % (name, " ".join("%6.1f" % v for v in r["bands"]), " ".join("%6.1f" % v for v in r["small_bands"]),
                                             r["loud"], r["small_loud"], r["peak"], r.get("small_beat_db_and_share", "")))
    if len(sys.argv) > 2:
        json.dump(out, open(sys.argv[2], "w"), indent=1)
