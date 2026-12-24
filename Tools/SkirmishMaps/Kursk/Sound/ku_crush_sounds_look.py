"""Measurement and pictures for the crushable prop sounds (offline; numpy, PIL, ffmpeg).

Usage: python ku_crush_sounds_look.py raw|wav
Prints one line of numbers per file and writes one sheet per group into Saved/SkirmishMaps/Kursk/agents/sound/look/:
per file a waveform (top) and a spectrogram (bottom, log frequency 40 Hz - 20 kHz, 90 dB range, grid every 0.1 s).
The meter is the Berlin furniture one (furn_audio.py), so numbers compare with BerlinFurniture.md.
"""
import glob
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

PROJECT = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, PROJECT + 'Source/Tools/BerlinMap/furniture/sounds')
import furn_audio as fa  # noqa: E402

ROOT = PROJECT + 'Saved/SkirmishMaps/Kursk/agents/sound/'
RATE = fa.RATE
GROUPS = ['DryGrass', 'Wheat', 'Rock', 'FenceWood', 'Stump', 'ScrapMetal',
          'Stalks', 'Reeds', 'Twigs', 'Leaves', 'Tumbleweed']


def envelope_db(signal, window=0.005):
    """RMS envelope in dB re its own maximum, one value per 1 ms (window `window`, looking forward)."""
    size, hop = int(window * RATE), RATE // 1000
    power = np.concatenate([[0.0], np.cumsum(np.concatenate([signal, np.zeros(size)]) ** 2)])
    starts = np.arange(0, len(signal), hop)
    env = (power[starts + size] - power[starts]) / size
    return 10.0 * np.log10(np.maximum(env / max(env.max(), 1e-20), 1e-12))


def energy_db(signal):
    weighted = fa.k_weight(signal)
    return -0.691 + 10.0 * np.log10(max(float((weighted * weighted).sum() / RATE), 1e-12))


def tonality(signal):
    """Share (0-1) of the 80 Hz - 8 kHz energy inside the strongest 1/12 octave held through the sound: hum and music."""
    size, hop = 4096, 1024
    padded = np.concatenate([signal, np.zeros(size)])
    frames = np.array([padded[a:a + size] * np.hanning(size) for a in range(0, len(signal), hop)])
    power = np.median(np.abs(np.fft.rfft(frames)) ** 2, axis=0)
    freqs = np.fft.rfftfreq(size, 1.0 / RATE)
    keep = (freqs > 80) & (freqs < 8000)
    power, freqs = power[keep], freqs[keep]
    peak = freqs[int(power.argmax())]
    near = np.abs(np.log2(freqs / peak)) < 1.0 / 24.0
    return float(power[near].sum() / max(power.sum(), 1e-20)), float(peak)


def measure(signal):
    env = envelope_db(signal)
    spec = np.abs(np.fft.rfft(signal)) ** 2
    freqs = np.fft.rfftfreq(len(signal), 1.0 / RATE)
    peak = float(np.abs(signal).max())
    rms = float(np.sqrt(np.mean(signal * signal)))
    tone, tone_hz = tonality(signal)
    above = np.nonzero(env > -30.0)[0]
    return dict(seconds=round(len(signal) / RATE, 3),
                onset_ms=round(1000 * fa.onset(signal), 1),            # first sample within 30 dB of the peak
                attack_ms=int(np.nonzero(env > -10.0)[0][0]),          # envelope first within 10 dB of its maximum
                loudest_ms=int(env.argmax()),
                active_s=round((above[-1] - above[0]) / 1000.0, 2),
                centroid_hz=round(float((spec * freqs).sum() / max(spec.sum(), 1e-20))),
                below_120=round(float(spec[freqs < 120].sum() / max(spec.sum(), 1e-20)), 3),
                crest_db=round(fa.db(peak) - fa.db(rms), 1), peak_db=round(fa.db(peak), 1),
                lufs_m=round(fa.loudness(signal), 1), energy_db=round(energy_db(signal), 1),
                tone=round(tone, 2), tone_hz=round(tone_hz))


def picture(signal, width=620, wave_h=70, spec_h=220, seconds=2.0):
    image = Image.new('RGB', (width, wave_h + spec_h), (12, 12, 16))
    draw = ImageDraw.Draw(image)
    per = seconds * RATE / width
    top = max(float(np.abs(signal).max()), 1e-9)
    for x in range(width):
        part = signal[int(x * per):int((x + 1) * per)]
        if len(part):
            draw.line([(x, wave_h / 2 - part.max() / top * wave_h / 2), (x, wave_h / 2 - part.min() / top * wave_h / 2)], fill=(120, 200, 255))
    size = 2048
    padded = np.concatenate([np.zeros(size // 2), signal, np.zeros(size)])
    centres = (np.arange(width) * per).astype(int)
    frames = np.array([padded[c:c + size] if c < len(signal) else np.zeros(size) for c in centres]) * np.hanning(size)
    mag = 20 * np.log10(np.maximum(np.abs(np.fft.rfft(frames)), 1e-9))
    rows = np.geomspace(20000, 40, spec_h)
    bins = np.clip(np.round(rows / (RATE / size)).astype(int), 0, size // 2)
    level = np.clip((mag[:, bins].T - mag.max() + 90) / 90, 0, 1)
    rgb = np.stack([np.clip(level * 2 - 0.4, 0, 1), np.clip(level * 2 - 1, 0, 1), np.clip(level * 1.6, 0, 1) * (1 - 0.5 * level)], -1)
    image.paste(Image.fromarray((rgb * 255).astype(np.uint8)), (0, wave_h))
    for tenth in range(1, int(seconds * 10)):
        x = int(tenth * 0.1 * RATE / per)
        draw.line([(x, wave_h), (x, wave_h + (12 if tenth % 5 else spec_h))], fill=(90, 90, 90))
    for hz in (100, 1000, 10000):
        y = wave_h + int(np.abs(rows - hz).argmin())
        draw.text((2, y - 6), f'{hz}', fill=(200, 200, 200))
    return image


def main():
    kind = sys.argv[1] if len(sys.argv) > 1 else 'wav'
    os.makedirs(ROOT + 'look', exist_ok=True)
    for group in GROUPS:
        files = sorted(glob.glob(ROOT + (f'raw/{group}_*.mp3' if kind == 'raw' else f'wav/S_KU_Crush_{group}_*.wav')))
        cells = []
        for path in files:
            signal = fa.load(path)
            info = measure(signal)
            print(os.path.basename(path), info)
            cells.append((os.path.basename(path), info, picture(signal)))
        if not cells:
            continue
        w, h = cells[0][2].size
        sheet = Image.new('RGB', (2 * w + 10, ((len(cells) + 1) // 2) * (h + 24)), (30, 30, 34))
        draw = ImageDraw.Draw(sheet)
        for i, (name, info, image) in enumerate(cells):
            x, y = (i % 2) * (w + 10), (i // 2) * (h + 24)
            draw.text((x + 4, y + 6), f'{name}  {info["seconds"]} s  {info["lufs_m"]} LUFS  centroid {info["centroid_hz"]}  tone {info["tone"]} @ {info["tone_hz"]}', fill=(255, 255, 255))
            sheet.paste(image, (x, y + 24))
        sheet.save(f'{ROOT}look/{kind}_{group}.png')


if __name__ == '__main__':
    main()
