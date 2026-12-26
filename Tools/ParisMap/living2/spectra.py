"""python spectra.py out.png a.wav b.wav ...   log-frequency spectrograms (60 Hz - 12 kHz) with a second grid, plus loudness and onsets in text."""
import sys, os, numpy as np, soundfile as sf
from scipy.signal import spectrogram
from PIL import Image, ImageDraw, ImageFont
def load(p):
    x, sr = sf.read(p); return (x if x.ndim == 1 else x.mean(1)), sr
def onsets(x, sr, share=0.25, hop=0.02):
    h = int(sr * hop); e = np.sqrt(np.add.reduceat(x ** 2, np.arange(0, len(x), h)) / h); d = np.diff(e, prepend=e[-1])
    return [(round(i * hop, 2), round(float(d[i] / d.max()), 2)) for i in range(len(d)) if d[i] > share * d.max() and d[i] == d[max(0, i - 6):i + 7].max()]
def picture(x, sr, w=1500, h=230):
    f, t, S = spectrogram(x, sr, nperseg=2048, noverlap=1536); S = 10 * np.log10(S + 1e-13)
    fr = np.geomspace(60, 12000, h)[::-1]; ti = np.linspace(0, len(t) - 1, w).astype(int); fi = np.clip(np.searchsorted(f, fr), 0, len(f) - 1)
    v = np.clip((S[fi][:, ti] + 105) / 65, 0, 1); im = Image.fromarray((np.dstack([v ** .7, v ** 1.4, 0.25 + 0.4 * v * (1 - v)]) * 255).astype("u1")); d = ImageDraw.Draw(im)
    for s in range(0, int(len(x) / sr) + 1): d.line((s * sr / len(x) * w, 0, s * sr / len(x) * w, 6 if s % 5 else 14), fill=(255, 255, 255))
    for q in (100, 300, 1000, 3000):
        y = np.argmin(abs(fr - q)); d.line((0, y, 12, y), fill=(255, 255, 255)); d.text((14, y - 6), str(q), fill=(255, 255, 255))
    return im
if __name__ == "__main__":
    out, files = sys.argv[1], sys.argv[2:]; f = ImageFont.truetype("arial.ttf", 16); sheet = Image.new("RGB", (1500, 250 * len(files)))
    for k, p in enumerate(files):
        x, sr = load(p); sheet.paste(picture(x, sr), (0, 250 * k + 20)); n = os.path.basename(p)
        ImageDraw.Draw(sheet).text((4, 250 * k), "%s  %.2f s  rms %.1f  peak %.1f dBFS" % (n, len(x) / sr, 20 * np.log10(np.sqrt((x ** 2).mean()) + 1e-9), 20 * np.log10(abs(x).max() + 1e-9)), font=f, fill=(255, 255, 255))
        print(n, sr, round(len(x) / sr, 3), onsets(x, sr)[:40])
    sheet.save(out)
