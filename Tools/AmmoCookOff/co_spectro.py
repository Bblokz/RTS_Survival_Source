"""Spectrogram strips of every burst + loop (agent's visual check). Writes out/spec_<id>.jpg (page strips) and spectrograms.png.

Plain numpy + PIL (the local matplotlib is built against NumPy 1.x). Log-frequency 40 Hz-16 kHz, cyan line = burst end.
"""
import numpy as np
import soundfile as sf
from PIL import Image
from scipy import signal

import co_build as C

R = 48000
H = 140
strips = []
for cid, name, *_r in C.CANDIDATES:
    b, _ = sf.read(C.OUT + cid + '_burst.wav')
    x, _ = sf.read(C.OUT + cid + '_loop.wav')
    y = np.concatenate([b, x])
    f, t, S = signal.spectrogram(y, R, nperseg=2048, noverlap=1024)
    S = 10 * np.log10(S + 1e-14)
    rows = np.geomspace(40, 16000, H)[::-1]
    img = np.array([np.interp(rows, f, S[:, i]) for i in range(S.shape[1])]).T
    v = np.clip((img + 120) / 70, 0, 1)
    rgb = np.stack([v ** 0.8, v ** 2.2, (1 - v) * 0.35 + v ** 4], -1)
    rgb = (rgb * 255).astype(np.uint8)
    bx = int(len(b) / R / (t[1] - t[0]))
    rgb[:, bx:bx + 1] = (0, 220, 220)
    im = Image.fromarray(rgb).resize((1200, H))
    im.resize((1000, 110)).save(C.OUT + 'spec_%s.jpg' % cid, quality=72)  # page strip
    strips.append(im)
sheet = Image.new('RGB', (1200, (H + 6) * len(strips)), (30, 30, 30))
for i, im in enumerate(strips):
    sheet.paste(im, (0, i * (H + 6)))
sheet.save(C.OUT + 'spectrograms.png')
print('ok')
