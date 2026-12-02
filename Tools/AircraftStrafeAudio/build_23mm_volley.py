"""The Il-2's VYa-23 sound, owner pick 2026-12-01: candidate A "Volley" from build_23mm_versions.py, with more bass.

  python build_23mm_volley.py

The game fires one VYa round a gun every 0.4 s, so the set holds one-shot VOLLEYS (both guns, ~40 ms apart, with the
slap-back) that UAircraftGunAudioPlayer plays on each volley, in step with the tracers, instead of a fire loop.

Writes D:/UE_Assets/Sounds/WeaponFire/AircraftGuns/23mm_Volley/:
  S_Aircraft23mm_Volley_1..6      one volley each (import with looping off)
  S_Aircraft23mm_ImpactLoop       impact churn at the in-game 5 rounds a second (looping)
  S_Aircraft23mm_ImpactTail_1..3
and Saved/AircraftGunAudio/preview_23mm_volley_A_then_heavy.wav: an Il-2 pass (MG 15 pair + VYa) with candidate A,
then the same pass with this set, same gain.
"""
import os

import numpy as np

import build_23mm_versions as V

B, T, P, L = V.B, V.T, V.P, V.L
SR = V.SR
RNG = np.random.default_rng(2302)
B.RNG = RNG
T.RNG = RNG
V.RNG = RNG

OUT_DIR = V.OUT + "23mm_Volley/"
VOLLEY_VARIANTS = 6
VOLLEY_LENGTH_S = 1.3
SUB_BOOM = ["TankCannon/TankCannon_Low_01.wav", "TankCannon/TankCannon_Low_Reverb_02.wav",
            "TankCannon/TankCannon_Low_Reverb_03.wav"]


def sub_boom(k):
    """Low cannon boom under each report: the weight a 23 mm shell has and the 30 mm loop lacked."""
    boom = T.first_hit(SUB_BOOM[k % 3], 0.65, 0.4, ratio=1.0 + 0.04 * (k % 3), lo=25, hi=120)
    return L.envelope(boom, 0.03, 0.25, -24.0)


def heavy_voice(k):
    """Candidate A's report (crack, 37 mm body, punch) over a long sub boom, a fuller lower body and a low shelf."""
    report = V.voice_volley(k)
    body = T.first_hit(L.AUTO37[(k + 1) % 3], 0.45, 0.28, ratio=0.75, lo=30, hi=200)
    voice = T.mix([(report, 1.0, 0.0), (sub_boom(k), L.db(4.0), 0.0), (body, L.db(-2), 0.004),
                   (T.low_thump(k + 3, 0.34, 90), L.db(1.0), 0.0)], 0.7)
    voice = L.fft_filter(voice, shelf_lo_db=4.0, shelf_f=110.0)
    # The boom takes the headroom: put the crack back on top so the shot stays sharp, not muffled.
    crack = L.envelope(T.first_hit(L.FLAK20[(k + 2) % 5], 0.08, 0.05, ratio=0.95, lo=1200), 0.004, 0.02, -18.0)
    snap = T.first_hit(L.SNAP37[(k + 1) % 3], 0.05, 0.035, lo=2500)
    return T.mix([(voice, 1.0, 0.0), (crack, L.db(4), 0.0), (snap, L.db(-3), 0.0)], 0.7)


def volley_one_shot(voices, i):
    """Both guns of one volley plus the slap of the shots off the ground."""
    out = np.zeros((int(VOLLEY_LENGTH_S * SR), 2))
    t = 0.004
    for gun in range(2):
        voice = voices[(i * 2 + gun) % len(voices)]
        L.add(out, L.pan(voice, V.PANS[gun]) * L.db(-RNG.random() * 1.2), t)
        t += 0.035 + RNG.random() * 0.015
    slap = L.crop(L.verb_tail(B.REVERBS[i % 4], 0.04, lo=60, hi=2800), 0.95, 0.6)
    L.add(out, slap * L.db(-9.0), 0.03)
    return B.finish_shot(out, drive=1.4, fout_s=0.4)


def build():
    voices = [heavy_voice(k) for k in range(12)]
    waves = {f"Volley_{i + 1}": volley_one_shot(voices, i) for i in range(VOLLEY_VARIANTS)}
    waves.update(V.build_impacts())
    for name, buf in waves.items():
        path = L.write(OUT_DIR, f"S_Aircraft23mm_{name}.wav", buf)
        print(f"{os.path.basename(path)}: {len(buf) / SR:.2f}s peak={B.peak_db(buf):.1f}dBFS"
              + (f" seam={B.seam_jump_db(buf):+.1f}dB" if "Loop" in name else ""))
    return waves


def render_volley_pass(w, mg, rng):
    """Il-2 pass: MG 15 pair loop (as in game) + one volley one-shot per in-game volley (0.4 s +- 10 %)."""
    out = P.render_mg(mg, rng, quad=False, fire_volume=V.MG_FIRE_VOLUME)
    fire_gain = np.vectorize(lambda t: P.att(P.aircraft_dist(t), P.FIRE_ATT) * V.CANNON_FIRE_VOLUME)
    zone_gain = P.att(2800.0, P.IMPACT_ATT) * 0.85
    for a, b in P.BURSTS:
        t = a
        while t < b:
            P.place(out, w[f"Volley_{rng.integers(1, VOLLEY_VARIANTS + 1)}"], t, fire_gain)
            t += V.VOLLEY_INTERVAL_S * rng.uniform(0.9, 1.1)
        P.place(out, L.fade(P.loop_segment(w["ImpactLoop"], a, b - a + 0.05, rng), fin_s=0.02, fout_s=0.08)
                * zone_gain, a + P.FLIGHT_S)
        P.place(out, w[f"ImpactTail_{rng.integers(1, 4)}"] * zone_gain, b + P.FLIGHT_S)
    return out


if __name__ == "__main__":
    heavy = build()
    mg = {n[:-4]: L.load(V.OUT + n) for n in os.listdir(V.OUT) if n.endswith(".wav")}
    candidate_a = {n: L.load(V.OUT + f"23mm_A/S_Aircraft23mmA_{n}.wav") for n in
                   ["FireLoop", "FireTail_1", "FireTail_2", "FireTail_3", "ImpactLoop", "ImpactTail_1", "ImpactTail_2",
                    "ImpactTail_3"]}
    renders = {"A": lambda r: V.render_il2_pass(candidate_a, mg, r), "heavy": lambda r: render_volley_pass(heavy, mg, r)}
    worst = {k: max(np.abs(fn(np.random.default_rng(s))).max() for s in range(20)) for k, fn in renders.items()}
    gain = L.db(-1.0) / max(worst.values())
    parts = []
    for label, fn in renders.items():
        buf = fn(np.random.default_rng(7)) * gain
        L.write(B.PREVIEW_DIR, f"preview_23mm_volley_{label}.wav", buf)
        parts += [buf, np.zeros((SR, 2))]
        low = L.fft_filter(buf, hi=150)
        print(f"preview {label}: momentary max {P.momentary_max_db(buf):+.1f} dB, "
              f"below 150 Hz rms {20 * np.log10(np.sqrt((low ** 2).mean()) + 1e-12):+.1f} dB")
    L.write(B.PREVIEW_DIR, "preview_23mm_volley_A_then_heavy.wav", np.concatenate(parts))
