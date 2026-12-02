"""Overview PNG for pa_lab.py output: waveform + spectrogram per take (current loudest shot, then A-E).
Drawn with PIL (the default Python's matplotlib is built against NumPy 1.x and fails to import).
  python pa_overview.py          -> Saved/PantherSound/PA_overview.png
  python pa_overview.py round2   -> Saved/PantherSound/PA_R2_overview.png (round 2: original shot + added bands)
"""
import json
import sys

import numpy as np
import soundfile as sf
from PIL import Image, ImageDraw, ImageFont
from scipy import signal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/PantherSound/'
W_WAVE, W_SPEC, H, PAD, TITLE = 520, 620, 120, 10, 22
ROUND2 = len(sys.argv) > 1 and sys.argv[1] == 'round2'
report = json.load(open(ROOT + ('out/report_round2.json' if ROUND2 else 'out/report.json')))
cur = report['reference'] if ROUND2 else max(report['references'], key=lambda r: r['shot_db'])
rows = [('Current (75mm_Shot4)' if ROUND2 else 'Current (loudest of 4)', cur)]
rows += [('%s  %s' % (k, c['name']), c) for k, c in report['candidates'].items()]
img = Image.new('RGB', (W_WAVE + W_SPEC + 3 * PAD, 40 + len(rows) * (H + TITLE + PAD)), (20, 20, 24))
draw = ImageDraw.Draw(img)
try:
    font, big = ImageFont.truetype('arial.ttf', 14), ImageFont.truetype('arialbd.ttf', 17)
except OSError:
    font = big = ImageFont.load_default()
draw.text((PAD, 10), ('Round 2: original shot + added bands' if ROUND2 else 'Panther KwK 42 fire - 5 directions') + ' vs current (equal in-game shot level).  Left: 0-3.2 s.  '
          'Right: spectrogram 0-1.6 s, 30 Hz-12 kHz (log)', fill=(235, 235, 235), font=big)
MAG = np.array([[0, 0, 4], [60, 15, 110], [180, 40, 110], [250, 120, 40], [252, 250, 190]], float)
for i, (label, m) in enumerate(rows):
    y0 = 40 + i * (H + TITLE + PAD)
    data, rate = sf.read(ROOT + 'out/' + m['file'], always_2d=True)
    mono = data.mean(axis=1)
    draw.text((PAD, y0), '%s    bass %.0f %%   crack in first 50 ms %.0f %%   t20 %.2f s' % (
        label, m['low_pct'], m['attack_presence_pct'], m['t20_s']), fill=(235, 235, 235), font=font)
    y0 += TITLE
    seg = np.pad(mono, (0, max(0, int(3.2 * rate) - len(mono))))[:int(3.2 * rate)]
    cols = seg[:len(seg) // W_WAVE * W_WAVE].reshape(W_WAVE, -1)
    colour = (220, 120, 60) if label.startswith('Current') else (90, 150, 220)
    draw.rectangle([PAD, y0, PAD + W_WAVE, y0 + H], fill=(32, 32, 38))
    for x, c in enumerate(cols):
        draw.line([PAD + x, y0 + H / 2 - c.max() * H / 2, PAD + x, y0 + H / 2 - c.min() * H / 2], fill=colour)
    f, t, s = signal.spectrogram(mono[:int(1.6 * rate)], rate, nperseg=1024, noverlap=896)
    db = np.clip((10 * np.log10(s + 1e-14) + 110) / 90, 0, 1)
    logf = np.geomspace(30, 12000, H)
    grid = np.array([np.interp(logf, f, db[:, j]) for j in range(db.shape[1])]).T[::-1]
    grid = np.array([np.interp(np.linspace(0, grid.shape[1] - 1, W_SPEC), np.arange(grid.shape[1]), r) for r in grid])
    idx = grid * (len(MAG) - 1)
    lo = np.floor(idx).astype(int).clip(0, len(MAG) - 2)
    rgb = MAG[lo] + (MAG[lo + 1] - MAG[lo]) * (idx - lo)[..., None]
    img.paste(Image.fromarray(rgb.astype(np.uint8)), (2 * PAD + W_WAVE, y0))
    for hz in (100, 1500, 6000):
        yy = y0 + H - 1 - int(np.log(hz / 30) / np.log(12000 / 30) * (H - 1))
        draw.text((2 * PAD + W_WAVE + 3, yy - 8), '%g k' % (hz / 1000) if hz >= 1000 else '%d' % hz,
                  fill=(200, 200, 200), font=font)
name = ROOT + ('PA_R2_overview.png' if ROUND2 else 'PA_overview.png')
img.save(name)
print(name)
