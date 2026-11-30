"""Look at waves without ears: python lr_peek.py <stem> [<stem> ...]   (stems in rollout/src or src)

Prints length, how long it sounds (> -40 dB), spectral centroid, low-end share, and two text envelopes in 20 ms
columns over the first 3 s: full band, and high band (> 1.5 kHz, where individual shots/cracks show as spikes).
'#' > -6 dB, '=' > -12, '-' > -24, '.' > -40, ' ' below.  Onsets = high-band jumps (shot candidates) in seconds.
"""
import os
import sys

import numpy as np
from scipy import signal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lr_dsp as D  # noqa: E402

COL = 0.02


def bar(env_db):
    return ''.join('#' if v > -6 else '=' if v > -12 else '-' if v > -24 else '.' if v > -40 else ' ' for v in env_db)


def env_cols(x, n_cols):
    h = int(COL * D.RATE)
    x = np.pad(x, (0, max(0, n_cols * h - len(x))))[:n_cols * h]
    e = np.sqrt(np.mean(x.reshape(n_cols, h) ** 2, axis=1) + 1e-20)
    return 20 * np.log10(e / (e.max() + 1e-20))


def onsets(x):
    h = np.abs(D.filt(x, 'highpass', 1500, 2))
    w = int(0.003 * D.RATE)
    env = np.convolve(h, np.ones(w) / w, 'same')
    lag = int(0.012 * D.RATE)
    pk, _ = signal.find_peaks(env, height=env.max() * 0.2, distance=int(0.035 * D.RATE))
    return [float(round(p / D.RATE, 3)) for p in pk if env[p] > 2.5 * env[max(0, p - lag)]]


def main():
    for stem in sys.argv[1:]:
        x = D.load(stem)
        d = D.describe(x)
        n = int(min(3.0, len(x) / D.RATE) / COL) + 1
        print('%s  len %.2fs  sounds %.2fs  centroid %d Hz  <150Hz share %.2f' % (
            stem, d['len_s'], d['ring_s'], d['centroid_hz'], d['sub150_share']))
        print('  full |' + bar(env_cols(x, n)) + '|')
        print('  >1.5k|' + bar(env_cols(D.filt(x, 'highpass', 1500, 2), n)) + '|')
        print('  onsets', onsets(x)[:40])


if __name__ == '__main__':
    main()
