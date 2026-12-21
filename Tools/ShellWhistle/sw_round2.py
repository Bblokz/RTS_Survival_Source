"""Round 2: direction F (grounded whistle, owner picked the 1.6 s variant SW_F_1) in three calibres x 8 variants.

light  = LeFH 105 class: higher, thinner song, shorter
medium = sFH 18 / ML-20 class: the picked voicing
heavy  = B-4 203 class: low moaning song, heavy body of torn air, slower shell
Output: Saved/ShellWhistle/round2/{light,medium,heavy}/SW2_<Cal>_NN.wav + salvo mixes + report2.json
"""
import glob, json, os
import numpy as np
import soundfile as sf
import sw_build as B

OUT = os.path.join(B.OUT, "round2")
CALS = [  # name, w, length range, level offset dB, shell speed, body amount
    ("Light", 0.0, (1.30, 1.50), -3.0, 175, 0.0),
    ("Medium", 0.5, (1.50, 1.70), 0.0, 165, 0.15),
    ("Heavy", 1.0, (1.70, 1.95), 1.5, 150, 0.55),
]


def grounded(rng, w, L, v, body):
    fm = B.calib(w) * rng.uniform(0.93, 1.07)
    q = rng.uniform(35, 60) * (1 + 0.4 * w)
    song_lvl = rng.uniform(0.45, 0.7)
    harm = rng.uniform(0.15, 0.4)
    jit_amt = rng.uniform(0.01, 0.022)
    flutter = rng.uniform(0, 0.25) if rng.random() < 0.4 else 0.0
    rush_c = 1300 * fm * rng.uniform(0.9, 1.15)

    def src(tau):
        n = len(tau); srs = B.SR * 2
        x = rng.standard_normal(n)
        jit = 1 + jit_amt * B.smooth_noise(rng, n, rng.uniform(4, 8), srs)
        f0 = 560 * fm * jit
        d = 8
        song = B.resonator(x[::d], f0[::d], q, srs / d)
        song = np.interp(np.arange(n) / d, np.arange(len(song)), song)
        x2 = x[1::d]
        m = min(len(x2), len(f0[::d]))
        song2 = B.resonator(x2[:m], (f0 * 2.01)[::d][:m], q * 0.7, srs / d)
        song2 = np.interp(np.arange(n) / d, np.arange(len(song2)), song2)
        rush = B.shape(x, srs, lambda T, F: B.logbell(F, rush_c, 1.5) + body * B.logbell(F, 200 * fm / 0.8, 1.1))
        s = song / (song.std() + 1e-9) + harm * song2 / (song2.std() + 1e-9)
        am = 1 + 0.3 * B.smooth_noise(rng, n, 15, srs)
        if flutter:
            am *= 1 - flutter + flutter * np.cos(2 * np.pi * rng.uniform(25, 40) * tau) ** 2
        return song_lvl * s * am + rush / (rush.std() + 1e-9)
    return B.fly(src, L, rng, v=v * rng.uniform(0.92, 1.08), elev=rng.uniform(52, 64), k=1.05)


def main():
    origs = sorted(glob.glob(os.path.join(B.OUT, "orig", "S_Artillery_Descent_*.wav")))
    ref = np.mean([B.loud(B.load(f)) for f in origs])
    imps = [B.load(f) for f in B.IMPACTS]
    imps = [i / (B.loud(i) + 1e-9) * ref * B.db(4) for i in imps]
    rep = {"ref": "dirs/SW_F_1.wav", "cals": []}
    for name, w, (l0, l1), lvl, v, body in CALS:
        os.makedirs(os.path.join(OUT, name.lower()), exist_ok=True)
        rng = np.random.default_rng(2000 + int(w * 10))
        waves, items = [], []
        for i in range(8):
            L = float(np.round(rng.uniform(l0, l1), 2))
            y = B.fade_tail(np.nan_to_num(grounded(rng, w, L, v, body)))
            y = y / (B.loud(y) + 1e-9) * ref * B.db(-2 + lvl)
            y = 0.95 * np.tanh(y / 0.95)
            fn = "SW2_%s_%02d" % (name, i + 1)
            rel = "round2/%s/%s.wav" % (name.lower(), fn)
            sf.write(os.path.join(B.OUT, rel), y, B.SR, subtype="PCM_16")
            waves.append(y)
            items.append({"name": fn, "file": rel, "dur": len(y) / B.SR})
            # each variant also with its impact, for the "+ impact" button
            ctx = np.clip(np.concatenate([y, imps[i % len(imps)][:int(2.0 * B.SR)] * B.db(lvl)]), -1, 1)
            sf.write(os.path.join(OUT, name.lower(), fn + "_impact.wav"), ctx, B.SR, subtype="PCM_16")
            items[-1]["impact"] = "round2/%s/%s_impact.wav" % (name.lower(), fn)
        crng = np.random.default_rng(31 + int(w * 10))
        mix = np.zeros(int(9.0 * B.SR)); tt = 2.6
        for s in range(8):
            wv = waves[s] * B.db(crng.uniform(-5, 0))
            ip = imps[crng.integers(len(imps))] * B.db(crng.uniform(-4, 0) + lvl)
            hit = int(tt * B.SR)
            mix[hit - len(wv):hit] += wv
            seg = ip[:len(mix) - hit]
            mix[hit:hit + len(seg)] += seg
            tt += crng.uniform(0.45, 0.8)
        if np.abs(mix).max() > 0.9:
            mix *= 0.9 / np.abs(mix).max()
        salvo = "round2/%s/SW2_%s_salvo.wav" % (name.lower(), name)
        sf.write(os.path.join(B.OUT, salvo), mix, B.SR, subtype="PCM_16")
        rep["cals"].append({"name": name, "w": w, "items": items, "salvo": salvo})
        print(name, [it["dur"] for it in items], flush=True)
    json.dump(rep, open(os.path.join(OUT, "report2.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
