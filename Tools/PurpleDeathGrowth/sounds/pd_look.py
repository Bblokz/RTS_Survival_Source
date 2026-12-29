"""Pictures and numbers of finished sounds: wave above, spectrum (60 Hz to 14 kHz, 80 dB) below; and how far the four spines are apart.

    python pd_look.py <out.png> <file ...>          one tile for each file (names without folder are taken from the audio folder)
    python pd_look.py levels                        how loud everything is beside what the game has already
    python pd_look.py apart                         distance table of the four spines, on a full and on a small speaker
"""
import sys

import numpy as np
import soundfile

import pd_danger as d

SR = 48000


def tile(x, name, wide=470, high=250):
    from PIL import Image, ImageDraw
    image = Image.new("RGB", (wide, high), (12, 12, 14))
    draw = ImageDraw.Draw(image)
    draw.text((4, 2), "%s  %.2f s" % (name, len(x) / SR), fill=(235, 235, 235))
    edge = np.linspace(0, len(x) - 1, wide + 1).astype(int)
    for c in range(wide):
        part = x[edge[c]: edge[c + 1] + 1]
        draw.line((c, 42 - 26 * part.max(), c, 42 - 26 * part.min()), fill=(190, 120, 210))
    size, tall = 2048, high - 74
    padded = np.concatenate([np.zeros(size // 2), x, np.zeros(size)])
    rows = np.exp(np.linspace(np.log(14000), np.log(60), tall)) * size / SR
    board = np.zeros((tall, wide), np.uint8)
    for c in range(wide):
        at = int(c / wide * len(x))
        p = np.abs(np.fft.rfft(padded[at: at + size] * np.hanning(size))) / size * 4
        board[:, c] = np.clip((20 * np.log10(np.interp(rows, np.arange(len(p)), p) + 1e-9) + 92) * 3.2, 0, 255)
    image.paste(Image.fromarray(board).convert("RGB"), (0, 72))
    for hz in (200, 1000, 5000):
        y = 72 + tall * np.log(14000 / hz) / np.log(14000 / 60)
        draw.line((0, y, 6, y), fill=(255, 200, 60))
    return image


def sheet(out, files, columns=4):
    from PIL import Image
    tiles = [tile(soundfile.read(f if "/" in f else d.OUT + f + ".wav")[0], f.split("/")[-1]) for f in files]
    w, h = tiles[0].size
    board = Image.new("RGB", ((w + 6) * columns, (h + 6) * -(-len(tiles) // columns)), (60, 60, 60))
    for n, t in enumerate(tiles):
        board.paste(t, ((n % columns) * (w + 6), (n // columns) * (h + 6)))
    board.save(out)


def features(x):
    """Where the energy lies (12 bands), and how it moves in time: strokes a second and the length of the tail."""
    x = x / (np.sqrt((x ** 2).mean()) + 1e-9)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    p = np.abs(np.fft.rfft(d.weighted(x))) ** 2
    edges = np.geomspace(90, 12000, 13)
    bands = np.array([10 * np.log10(p[(f >= a) & (f < b)].sum() / p.sum() + 1e-4) for a, b in zip(edges, edges[1:])])
    m = int(0.005 * SR)
    e = np.sqrt((d.weighted(x)[: len(x) // m * m].reshape(-1, m) ** 2).mean(axis=1))
    e = e - e.mean()
    s = np.abs(np.fft.rfft(e * np.hanning(len(e)), 1024)) ** 2
    r = np.fft.rfftfreq(1024, 0.005)
    moves = np.array([10 * np.log10(s[(r >= a) & (r < b)].sum() / s.sum() + 1e-3) for a, b in ((0.7, 3), (3, 8), (8, 20), (20, 45), (45, 100))])
    return np.concatenate([bands, moves])


def apart():
    kinds = ("Lancet", "Tusk", "Scythe", "Quill")
    for moment, takes in (("Warning", 2), ("BreakOut", 2), ("Strike", 2), ("Hurt", 3), ("WindUp", 2), ("Death", 1)):
        for speaker, how in (("full ", lambda x: x), ("small", d.small_speaker)):
            seen = {}
            for kind in kinds:
                for take in range(takes):
                    try:
                        x = soundfile.read(d.OUT + "S_PD_%s_%s%s.wav" % (kind, moment, "" if take == 0 else "_T%d" % (take + 1)))[0]
                    except Exception:
                        continue
                    seen.setdefault(kind, []).append(features(how(x)))
            rows = []
            for n, a in enumerate(kinds):
                for b in kinds[n + 1:]:
                    if a in seen and b in seen:
                        rows.append("%s-%s %.1f" % (a[:2], b[:2], min(np.sqrt(((u - v) ** 2).mean()) for u in seen[a] for v in seen[b])))
            own = [np.sqrt(((u - v) ** 2).mean()) for s in seen.values() for i, u in enumerate(s) for v in s[i + 1:]]
            print("%-9s %s  two kinds at least: %s | two takes of one kind at most: %s" % (moment, speaker, "  ".join(rows), "%.1f" % max(own) if own else "-"))


def average(x):
    """LUFS over the whole wave."""
    return -0.691 + 10 * np.log10((d.weighted(x) ** 2).mean() + 1e-12)


def levels():
    """Loudest 0.4 s and average of each wave at its volume in the game, before distance; also what a small speaker keeps."""
    import glob
    import os
    known = d.OUT.replace("audio", "raw")
    volumes = {"NestBeat": 0.8, "HeartBeat": 0.95, "Warning": 0.9, "Crawl": 0.6, "Surge": 0.85, "WeakSpot": 0.9, "NestDeath": 0.85, "HeartDeath": 0.95}
    groups = (("own, old", "S_PurpleDeath_*"), ("weapon impacts", "S_SmallArms_Impact_*"), ("weapon impacts", "MediumCaliber_StoneImpact_?"), ("collapse", "S_SmallStoneObj_*"),
              ("collapse", "MediumConcrete*"), ("tank engine", "S_*Tank*Idle*"), ("tank engine", "S_Medium_Tank_Driving*"), ("city ambience", "RTS_Ambient_Dark*"), ("Berlin spots", "S_BerlinSpot_*"), ("Paris spots", "S_ParisLiving_*"))
    rows = [(g, f) for g, pattern in groups for f in sorted(glob.glob(known + pattern + ".wav"))] + [("NEW", f) for f in sorted(glob.glob(d.OUT + "S_PD_*.wav"))]
    print("%-15s %-34s %7s %8s %8s %8s" % ("group", "sound", "volume", "loudest", "average", "small"))
    for group, path in rows:
        x, rate = soundfile.read(path)
        x = x.mean(axis=1) if x.ndim > 1 else x
        if rate != SR:
            from scipy import signal
            x = signal.resample_poly(x, SR, rate)
        name = os.path.basename(path)[:-4]
        volume = volumes.get(name.replace("S_PurpleDeath_", ""), 1.0) if group == "own, old" else d.volume(name) if group == "NEW" else 1.0
        x = x * volume
        print("%-15s %-34s %7.2f %8.1f %8.1f %8.1f" % (group, name, volume, d.loudest(x), average(x), d.loudest(d.small_speaker(x))))


if __name__ == "__main__":
    if sys.argv[1] == "apart":
        apart()
    elif sys.argv[1] == "levels":
        levels()
    else:
        sheet(sys.argv[1], sys.argv[2:])
