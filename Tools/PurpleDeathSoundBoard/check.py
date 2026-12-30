"""python check.py <agent number | section ...> [--sheet]   Numbers for every clip and how far the directions of a row lie apart.
FAIL must be repaired. NEAR = two directions of one row (or a direction and today's sound) are hard to tell apart: change the source or mechanism, not a parameter."""
from kit import *
import pd_danger
from concurrent.futures import ProcessPoolExecutor


def feature(x, loop):
    """Spectrum shape, pitchedness, roughness, and shape over time."""
    f, t, z = signal.stft(x, SR, nperseg=2048, noverlap=1536); p = np.abs(z) ** 2 + 1e-14
    edge = np.geomspace(50, 14000, 25); b = np.stack([p[(f >= a) & (f < c)].sum(0) for a, c in zip(edge, edge[1:])])
    w = b.sum(0); mean = 10 * np.log10((b.sum(1)) / b.sum() + 1e-5); mean = (mean - mean.mean()) / 9
    keep = w > w.max() * 1e-4
    q = p[(f > 80) & (f < 9000)][:, keep]; flat = np.exp(np.log(q).mean(0)) / q.mean(0); tone = np.log10((flat * w[keep]).sum() / w[keep].sum() + 1e-6)
    e = follow(x, 4); e = e[:: SR // 400]; m = np.abs(np.fft.rfft(e - e.mean())) / (e.sum() + 1e-9); fm = np.fft.rfftfreq(len(e), 1 / 400)
    mod = np.log10(np.array([np.sqrt((m[(fm >= a) & (fm < c)] ** 2).sum()) for a, c in ((.5, 3), (3, 9), (9, 25), (25, 70), (70, 180))]) + 1e-3)
    c = (b * np.arange(24)[:, None]).sum(0) / w; move = [np.sqrt(np.average((c - np.average(c, weights=w)) ** 2, weights=w)) / 3]
    shape = [] if loop else list(np.interp(np.linspace(0, 1, 8), np.linspace(0, 1, len(e)), follow(np.repeat(e, 8), 200)[::8] / e.max()))
    return np.concatenate([mean, [2.2 * tone], 1.6 * mod, 1.5 * np.array(move), 1.5 * np.array(shape)])


def apart(a, b): return float(np.sqrt(((a - b) ** 2).mean() * len(a) / 24))


def one(job):
    path, slot = job
    x, sr = sf.read(path); x = x if x.ndim == 1 else x.mean(1); bad = []
    n = int(round(slot["seconds"] * SR))
    if abs(len(x) - n) > 1: bad.append("length %.3f" % (len(x) / SR))
    small = pd_danger.loudest(x) - pd_danger.loudest(pd_danger.small_speaker(x))
    if small > 7: bad.append("nothing left on a phone (-%.0f dB)" % small)
    if pd_danger.clicks(x) > 34 and slot["loop"]: bad.append("a click %.0f" % pd_danger.clicks(x))
    if slot["loop"]:
        d = np.abs(np.diff(np.concatenate([x[-2400:], x[:2400]]))); 
        if d[2390:2410].max() > 3.0 * np.percentile(np.abs(np.diff(x)), 99.5): bad.append("seam jumps")
        r = lambda y: 10 * np.log10((y ** 2).mean() + 1e-9)
        bs = [r(x[i: i + SR // 5]) for i in range(0, len(x) - SR // 5, SR // 5)]
        if min(bs) < -75: bad.append("a hole of silence")
    if "at 0.00" in slot["timing"] and not slot["loop"]:
        a = np.argmax(np.abs(x) > .25 * np.abs(x).max()) / SR
        if a > .06: bad.append("starts late: %.0f ms" % (a * 1000))
    if "ENDS" in slot["timing"]:
        e = follow(x, 10); last = np.nonzero(e > .08 * e.max())[0][-1] / SR
        if last < slot["seconds"] - .12: bad.append("ends %.2f s too early" % (slot["seconds"] - last))
    if np.abs(x).max() < .5: bad.append("quiet file")
    e = follow(x, 20); quiet = (e > .02 * e.max()).mean()
    if not slot["loop"] and quiet < .35: bad.append("only %.0f %% of the length is heard" % (100 * quiet))
    hi = signal.sosfilt(signal.butter(4, 5500, "hp", fs=SR, output="sos"), x); harsh = 10 * np.log10((hi ** 2).sum() / (x ** 2).sum() + 1e-9)
    if harsh > -3: bad.append("harsh: mostly above 5.5 kHz")
    return path, bad, feature(x, slot["loop"])


if __name__ == "__main__":
    want = [a for a in sys.argv[1:] if a[0] != "-"]; jobs = []; t0 = time.time()
    rows = {s: r for s, r in catalog.S.items() if not want or s in want or str(r["agent"]) in want}
    for s, r in rows.items():
        for slot in r["slots"]:
            for f in "ABCDE":
                p = HOME + "new/%s/%s_%s.wav" % (s, f, slot["id"])
                if os.path.exists(p): jobs.append((p, slot))
            if slot["orig"]: jobs.append((HOME + "orig/%s.wav" % slot["orig"], dict(slot, timing="", seconds=sf.info(HOME + "orig/%s.wav" % slot["orig"]).duration)))
    got = {}
    with ProcessPoolExecutor(8) as ex:
        for (p, slot), (_, bad, v) in zip(jobs, ex.map(one, jobs)):
            got[p, slot["id"]] = v
            if bad and "/new/" in p: print("FAIL", p[len(HOME) + 4:], "; ".join(bad))
    for s, r in rows.items():
        need = 4 if r["new"] else 5; pairs = {}; have = set()
        for slot in r["slots"]:
            vs = {f: got[HOME + "new/%s/%s_%s.wav" % (s, f, slot["id"]), slot["id"]] for f in "ABCDE" if (HOME + "new/%s/%s_%s.wav" % (s, f, slot["id"]), slot["id"]) in got}
            if len(vs) != need: print("MISSING %s/%s has %d of %d" % (s, slot["id"], len(vs), need))
            if slot["orig"]: vs["today"] = got[HOME + "orig/%s.wav" % slot["orig"], slot["id"]]
            names = list(vs)
            for i, a in enumerate(names):
                for b in names[i + 1:]: pairs.setdefault((a, b), []).append(apart(vs[a], vs[b]))
        near = sorted((np.mean(v), a, b) for (a, b), v in pairs.items())
        if near: print("%-14s closest: %s" % (s, "  ".join("%s-%s %.2f%s" % (a, b, d, " NEAR" if d < .75 else "") for d, a, b in near[:4])))
    print("%d clips in %.0f s" % (len(jobs), time.time() - t0))
    if "--sheet" in sys.argv:
        from PIL import Image, ImageDraw
        heat = np.array([[int(255 * min(1, v * 1.7)), int(255 * max(0, min(1, v * 2 - .75))), int(255 * (min(.5, v * 1.4) if v < .6 else max(.2, v * 2 - 1.2)))] for v in np.linspace(0, 1, 256)], np.uint8)
        W, H = 260, 96
        for s, r in rows.items():
            page = Image.new("RGB", (6 * (W + 6), len(r["slots"]) * (H + 18)), (24, 24, 28)); draw = ImageDraw.Draw(page)
            for i, slot in enumerate(r["slots"]):
                for j, c in enumerate(["today"] + list("ABCDE")):
                    p = HOME + ("orig/%s.wav" % slot["orig"] if c == "today" else "new/%s/%s_%s.wav" % (s, c, slot["id"]))
                    if not os.path.exists(p): continue
                    x, _ = sf.read(p); draw.text((j * (W + 6) + 3, i * (H + 18) + 2), "%s %s %.1fs" % (c, slot["id"], len(x) / SR), fill=(230, 230, 230))
                    f, t, z = signal.stft(x, SR, nperseg=2048, noverlap=2048 - max(256, min(1024, len(x) // W))); y = np.geomspace(40, 15000, H)
                    im = np.stack([np.interp(y, f, q) for q in np.abs(z).T], 1); im = np.clip((20 * np.log10(im / im.max() + 1e-4) + 65) / 65, 0, 1)
                    page.paste(Image.fromarray(heat[(im[::-1] * 255).astype(int)]).resize((W, H)), (j * (W + 6), i * (H + 18) + 16))
            page.save(HOME + "sheets/%s.png" % s)
        print("sheets in", HOME + "sheets (left to right: today, A-E; 40 Hz to 15 kHz)")
