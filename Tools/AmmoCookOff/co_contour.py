"""Print per-second K-weighted level of each loop and its burst peak (agent's substitute for listening)."""
import numpy as np
import soundfile as sf

import co_build as C

for c in ['c1', 'c2', 'c3', 'c4', 'c5', 'c6']:
    x, _ = sf.read(C.OUT + c + '_loop.wav')
    b, _ = sf.read(C.OUT + c + '_burst.wav')
    R = 48000
    y = C.D.filt(x, 'highpass', 60, 2)
    y = y + 0.58 * C.D.filt(y, 'highpass', 1500, 1)
    e = [10 * np.log10(np.mean(y[i:i + R] ** 2) + 1e-12) for i in range(0, len(y) - R + 1, R)]
    print(c, ' '.join('%3d' % round(v) for v in e), '| p10 %.0f p90 %.0f | burst kw %.1f' % (
        np.percentile(e, 10), np.percentile(e, 90), C.D.kweight_st(b)))
