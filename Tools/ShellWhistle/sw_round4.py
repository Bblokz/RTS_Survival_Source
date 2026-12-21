"""Round 4: round 3 (sharper) + clean ending. Owner: the end of every sound was too noisy (random noise at the end).
Fix: the noise rush and the air band duck to ~20 % over the last 0.6 s of flight, the breath band to 60 %, and the rush
band stops lower, so the whistle carries the moment of impact. Rest of the round 3 notes below.

Round 3: grounded whistle, SHARPER. Owner: round 2 sounded unclear / too processed.

What changed vs round 2 (sw_round2.py):
- whistle core is a clean oscillator (slight pitch jitter) with a breathy resonator band around it, instead of only
  filtered noise run at 1/8 rate and linearly upsampled (that smeared it and added fizz)
- rush is plain time-domain band-pass + a crisp air band, no STFT spectral shaping (phasey)
- far-distance air absorption much lighter, so the early part is not muffled
- random amplitude wobble cut from 30 % to 8 %
- no tanh limiter: peak-normalised instead
- slightly steeper distance law so the arrival is more defined
Output: Saved/ShellWhistle/round3/<cal>/SW3_<Cal>_NN.wav (+ _impact) + salvos + report3.json
Variant NN uses the same seed as round 2 NN; only variant 1 is the identical shell (later ones draw differently).
"""
import glob, json, os
import numpy as np
import soundfile as sf
import sw_build as B

OUT = os.path.join(B.OUT, "round4")
CALS = [  # name, w, length range, level offset dB, shell speed, body amount
    ("Light", 0.0, (1.30, 1.50), -3.0, 175, 0.0),
    ("Medium", 0.5, (1.50, 1.70), 0.0, 165, 0.25),
    ("Heavy", 1.0, (1.70, 1.95), 1.5, 150, 0.6),
]


def sharp(rng, w, L, v, body):
    fm = B.calib(w) * rng.uniform(0.93, 1.07)
    q = rng.uniform(70, 110)
    tone_lvl = rng.uniform(0.55, 0.75)
    breath_lvl = rng.uniform(0.3, 0.45)
    harm = rng.uniform(0.12, 0.3)
    jit_amt = rng.uniform(0.004, 0.009)
    rush_c = 1300 * fm * rng.uniform(0.9, 1.15)

    def src(tau):
        n = len(tau); srs = B.SR * 2
        x = rng.standard_normal(n)
        jit = 1 + jit_amt * B.smooth_noise(rng, n, rng.uniform(4, 8), srs)
        f0 = 560 * fm * jit
        ph = 2 * np.pi * np.cumsum(f0) / srs
        tone = np.sin(ph) + harm * np.sin(2.01 * ph + 0.7)
        d = 2  # breath band at 48 kHz: no upsampling smear
        br = B.resonator(x[::d], f0[::d], q, srs / d)
        br = np.interp(np.arange(n) / d, np.arange(len(br)), br)
        br = br / (br.std() + 1e-9)
        duck = 0.2 + 0.8 * np.clip((-tau - 0.04) / 0.6, 0, 1) ** 1.3  # 1 in flight -> 0.2 at impact
        rush = B.bp(x, 0.45 * rush_c, 1.8 * rush_c, srs, 2)
        rush = rush / (rush.std() + 1e-9) + 0.15 * B.hp(x, 3500, srs, 2) / (B.hp(x, 3500, srs, 2).std() + 1e-9)
        if body:
            lo = B.bp(x, 90 * fm / 0.8, 350 * fm / 0.8, srs, 2)
            rush = rush + body * 1.4 * lo / (lo.std() + 1e-9)
        am = 1 + 0.08 * B.smooth_noise(rng, n, 12, srs)
        song = (tone_lvl * tone / 0.75 + breath_lvl * br * (0.6 + 0.4 * duck)) * am
        return 0.9 * song + 0.75 * duck * rush / (rush.std() + 1e-9)
    return B.fly(src, L, rng, v=v * rng.uniform(0.92, 1.08), elev=rng.uniform(52, 64), k=1.25, air=0.35, over=2)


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
            y = B.fade_tail(np.nan_to_num(sharp(rng, w, L, v, body)), ms=4)
            y = y / (B.loud(y) + 1e-9) * ref * B.db(-2 + lvl)
            pk = np.abs(y).max()
            if pk > 0.95:
                y *= 0.95 / pk
            fn = "SW4_%s_%02d" % (name, i + 1)
            rel = "round4/%s/%s.wav" % (name.lower(), fn)
            sf.write(os.path.join(B.OUT, rel), y, B.SR, subtype="PCM_16")
            waves.append(y)
            ctx = np.clip(np.concatenate([y, imps[i % len(imps)][:int(2.0 * B.SR)] * B.db(lvl)]), -1, 1)
            sf.write(os.path.join(OUT, name.lower(), fn + "_impact.wav"), ctx, B.SR, subtype="PCM_16")
            items.append({"name": fn, "file": rel, "dur": len(y) / B.SR, "impact": "round4/%s/%s_impact.wav" % (name.lower(), fn),
                          "old": "round3/%s/SW3_%s_%02d.wav" % (name.lower(), name, i + 1)})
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
        salvo = "round4/%s/SW4_%s_salvo.wav" % (name.lower(), name)
        sf.write(os.path.join(B.OUT, salvo), mix, B.SR, subtype="PCM_16")
        rep["cals"].append({"name": name, "w": w, "items": items, "salvo": salvo})
        print(name, [round(it["dur"], 2) for it in items], flush=True)
    json.dump(rep, open(os.path.join(OUT, "report4.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
