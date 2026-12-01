"""Spectrogram contact sheet for a report.json block (sanity check for stray late events / tonal lines).
  python bb_spec.py impact_variations   -> Saved/BrummbarSound/spec_impact_variations.png"""
import json
import sys

import numpy as np
import soundfile as sf
from PIL import Image, ImageDraw
from scipy import signal

O = 'D:/UE5Projects/RTS_Survival/Saved/BrummbarSound/out/'
W, H = 420, 220
kind = sys.argv[1]
rep = json.load(open(O + 'report.json'))[kind]
items = [('ref ' + r['name'], r['file']) for r in rep['references'][:2]] + [(k + ' ' + c['name'], c['file']) for k, c in rep['candidates'].items()]
fbins = np.geomspace(30, 16000, H)
sheet = Image.new('RGB', (4 * (W + 10), 2 * (H + 30)), (20, 20, 24))
draw = ImageDraw.Draw(sheet)
for i, (label, name) in enumerate(items[:8]):
    d, r = sf.read(O + name)
    m = d.mean(1)
    m = np.pad(m, (0, max(0, int(3.6 * r) - len(m))))[:int(3.6 * r)]
    fr, t, S = signal.spectrogram(m, r, nperseg=4096, noverlap=4096 - 256)
    img = (10 * np.log10(S + 1e-12))[np.clip(np.searchsorted(fr, fbins), 0, len(fr) - 1)][::-1]
    img = img[:, np.linspace(0, img.shape[1] - 1, W).astype(int)]
    v = np.clip((img + 105) / 75, 0, 1)
    rgb = np.stack([np.clip(v * 2, 0, 1), np.clip(v * 2 - 0.7, 0, 1), np.clip(0.5 - abs(v - 0.35), 0, 1) + np.clip(v * 3 - 2, 0, 1)], -1)
    x, y = (i % 4) * (W + 10), (i // 4) * (H + 30)
    sheet.paste(Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)), (x, y + 22))
    draw.text((x + 4, y + 4), label, fill=(240, 240, 240))
sheet.save(O + '../spec_%s.png' % kind)
