"""Print duration / onset / peak / band balance of every exported E75 source wave (Saved/E75FireSfx/src)."""
import os, sys, wave
import numpy as np
SRC = r"D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/src"

def load(path):
    with wave.open(path, "rb") as h:
        ch, w, r, n = h.getnchannels(), h.getsampwidth(), h.getframerate(), h.getnframes()
        raw = h.readframes(n)
    dt = {2: np.int16, 4: np.int32}[w]
    d = np.frombuffer(raw, dtype=dt).astype(np.float64) / np.iinfo(dt).max
    return d.reshape(-1, ch), r

def bands(mono, r):
    sp = np.abs(np.fft.rfft(mono)) ** 2
    f = np.fft.rfftfreq(len(mono), 1 / r)
    tot = sp.sum() + 1e-12
    out = []
    for lo, hi in [(20, 80), (80, 250), (250, 1000), (1000, 4000), (4000, 12000)]:
        out.append(10 * np.log10(sp[(f >= lo) & (f < hi)].sum() / tot + 1e-12))
    return out

flt = sys.argv[1] if len(sys.argv) > 1 else ""
for name in sorted(os.listdir(SRC)):
    if flt.lower() not in name.lower():
        continue
    d, r = load(os.path.join(SRC, name))
    m = np.abs(d).max(axis=1)
    pk = m.max() + 1e-12
    on = np.argmax(m > pk * 0.1) / r
    # time until envelope drops 30 dB below peak (smoothed)
    env = np.convolve(m, np.ones(int(r * 0.02)) / int(r * 0.02), "same")
    ipk = np.argmax(env)
    below = np.where(env[ipk:] < env[ipk] * 10 ** (-30 / 20))[0]
    t30 = (below[0] / r) if len(below) else len(d) / r
    b = bands(d.mean(axis=1), r)
    print("%-62s %dch %5dHz %5.2fs on=%4dms pk=%5.1fdB t30=%4.2fs  sub%5.1f low%5.1f mid%5.1f pres%5.1f air%5.1f" % (
        name[:62], d.shape[1], r, len(d) / r, on * 1000, 20 * np.log10(pk), t30, *b))
