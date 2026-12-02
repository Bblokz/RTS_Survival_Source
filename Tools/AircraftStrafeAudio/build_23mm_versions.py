"""Candidate sound sets for the Il-2's 23 mm VYa-23 strafe cannons (2026-12-01).

  python build_23mm_versions.py

The VYa-23 played the Ho 229's 30 mm "Hammer" loop (2 guns x 600 rpm = 20 reports a second). Next to the Il-2's
MG 15 pair it read as one more machine gun. In game the VYa fires one volley (one round a gun) every 0.4 s.

Writes D:/UE_Assets/Sounds/WeaponFire/AircraftGuns/23mm_<X>/*.wav and Saved/AircraftGunAudio/preview_23mm_<X>.wav:
a strafe pass of an Il-2 (MG 15 pair loop + VYa candidate, same rules and gain as the other previews), plus
preview_23mm_current.wav (MG pair + today's 30 mm loop) for comparison. Nothing is imported; the owner picks one first.

A "Volley": the cadence the player sees, 2 heavy reports (one a gun, ~40 ms apart) every 0.4 s; deep 37 mm body, hard
  23 mm crack, long slap-back. Reads as a cannon "BOM-BOM ... BOM-BOM" over the MG rattle.
B "Pom-pom": 300 rpm a gun, a punchy medium-calibre autocannon thump; busier than A, still clearly slower than the MGs.
C "VYa rattle": the real VYa rate (600 rpm a gun), a sharp 23 mm crack with more body than the 20 mm set; louder than
  the MGs, but a continuous rattle like today.
All: fire loop + 3 tails, one shared 23 mm impact churn loop (heavy HE pops at the in-game 5 rounds a second) + 3 tails.
"""
import os

import numpy as np

import build_aircraft_gun_sounds as B
import build_30mm_versions as T
import preview_strafe_pass as P

L = B.L
SR = B.SR
RNG = np.random.default_rng(2301)
B.RNG = RNG
T.RNG = RNG

OUT = L.WEAPON_ROOT + "AircraftGuns/"
PANS = (-0.28, 0.28)
VOLLEY_INTERVAL_S = 0.4
LOOP_S = 2.4  # whole number of volleys (6) and of rounds at 300 / 600 rpm: the cadence carries across the seam
CANNON_FIRE_VOLUME = 1.2  # the HeavyCannon set's level today, so the comparison is level-matched
MG_FIRE_VOLUME = 0.8


# ---------------------------------------------------------------- voices

def voice_volley(k):
    """Heavy single 23 mm report: hard crack, deep 37 mm body, low punch and a short ring."""
    crack = T.first_hit(L.FLAK20[k % 5], 0.12, 0.06, ratio=0.9 + 0.03 * (k % 3), lo=90)
    crack = L.envelope(crack, 0.006, 0.025, -15.0)
    body = T.first_hit(L.AUTO37[k % 3], 0.34, 0.2, ratio=0.9, lo=35, hi=320)
    snap = T.first_hit(L.SNAP37[k % 3], 0.05, 0.035, lo=2500)
    return T.mix([(crack, 1.0, 0.0), (body, L.db(-1), 0.002), (snap, L.db(-10), 0.0),
                  (T.low_thump(k, 0.22, 140), L.db(0), 0.0)], 0.38)


def voice_pompom(k):
    """Punchy medium-calibre autocannon thump."""
    crack = T.first_hit(T.CANNON30[k % 2], 0.1, 0.05, ratio=0.95 + 0.04 * (k % 3), lo=80, hi=6500)
    crack = L.envelope(crack, 0.007, 0.025, -14.0)
    body = T.first_hit(L.AUTO20[k % 5], 0.24, 0.14, ratio=0.85, lo=40, hi=360)
    return T.mix([(crack, 1.0, 0.0), (body, L.db(-2), 0.002), (T.low_thump(k, 0.16, 150), L.db(-2), 0.0)], 0.28)


def voice_rattle(k):
    """Sharp 23 mm crack, more body than the 20 mm set."""
    body = T.first_hit(L.AUTO37[k % 3], 0.2, 0.12, ratio=0.95, lo=40, hi=300)
    return T.mix([(B.cannon_voice(k), 1.0, 0.0), (body, L.db(-5), 0.002)], 0.22)


def volley_loop(voices, verb_db):
    """One report a gun per volley, the guns ~40 ms apart, a volley every VOLLEY_INTERVAL_S."""
    n = int(LOOP_S * SR)
    out = np.zeros((n, 2))
    shots = []
    volleys = int(round(LOOP_S / VOLLEY_INTERVAL_S))
    for v in range(volleys):
        t0 = v * VOLLEY_INTERVAL_S + RNG.normal(0, 0.01)
        for g in range(2):
            t = t0 + g * (0.035 + RNG.random() * 0.015)
            voice = voices[RNG.integers(len(voices))]
            B.circ_add(out, L.pan(voice, PANS[g]) * L.db(-RNG.random() * 1.5), t)
            shots.append(t)
    # Every volley feeds the slap-back (verb_bed_loop takes every 6th shot; feed it each volley's first shot 6 times).
    out += B.verb_bed_loop(n, sorted(s for s in shots for _ in range(6)), verb_db)
    return B.finish_loop(out)


# ---------------------------------------------------------------- impacts (shared)

def build_impacts():
    pools = B.impact_pools()
    hits = [T.hit_a(pools, k) for k in range(12)]
    hits = [L.pitch(h, 1.08) for h in hits]  # a little smaller than the 30 mm bursts
    waves = {"ImpactLoop": T.impact_loop(hits, 5.0, 3.0, -12, 220)}
    for i in range(3):
        waves[f"ImpactTail_{i + 1}"] = T.impact_tail(hits, i)
    return waves


def build(label, voice, fire_loop_fn, tail_verb_db, impacts):
    voices = [voice(k) for k in range(8)]
    waves = {"FireLoop": fire_loop_fn(voices)}
    for i in range(3):
        waves[f"FireTail_{i + 1}"] = B.fire_tail(voices, i, PANS, verb_db=tail_verb_db)
    waves.update(impacts)
    out_dir = OUT + f"23mm_{label}/"
    for name, buf in waves.items():
        path = L.write(out_dir, f"S_Aircraft23mm{label}_{name}.wav", buf)
        print(f"{os.path.basename(path)}: {len(buf) / SR:.2f}s peak={B.peak_db(buf):.1f}dBFS"
              + (f" seam={B.seam_jump_db(buf):+.1f}dB" if "Loop" in name else ""))
    return waves


# ---------------------------------------------------------------- preview: Il-2 pass = MG 15 pair + VYa pair

def render_il2_pass(cannon, mg, rng):
    out = P.render_mg(mg, rng, quad=False, fire_volume=MG_FIRE_VOLUME)
    fire_gain = np.vectorize(lambda t: P.att(P.aircraft_dist(t), P.FIRE_ATT) * CANNON_FIRE_VOLUME)
    zone_gain = P.att(2800.0, P.IMPACT_ATT) * 0.85
    for a, b in P.BURSTS:
        P.place(out, L.fade(P.loop_segment(cannon["FireLoop"], a, b - a + 0.05, rng), fin_s=0.004, fout_s=0.05), a,
                fire_gain)
        P.place(out, cannon[f"FireTail_{rng.integers(1, 4)}"], b, fire_gain)
        P.place(out, L.fade(P.loop_segment(cannon["ImpactLoop"], a, b - a + 0.05, rng), fin_s=0.02, fout_s=0.08)
                * zone_gain, a + P.FLIGHT_S)
        P.place(out, cannon[f"ImpactTail_{rng.integers(1, 4)}"] * zone_gain, b + P.FLIGHT_S)
    return out


def load_current_30mm():
    names = ["FireLoop", "FireTail_1", "FireTail_2", "FireTail_3", "ImpactLoop", "ImpactTail_1", "ImpactTail_2",
             "ImpactTail_3"]
    return {n: L.load(OUT + f"S_Aircraft30mm_{n}.wav") for n in names}


if __name__ == "__main__":
    impacts = build_impacts()
    sets = {
        "A": build("A", voice_volley, lambda v: volley_loop(v, -10.0), -6.0, impacts),
        "B": build("B", voice_pompom, lambda v: B.fire_loop(v, 2, 300, LOOP_S, PANS, jitter_s=0.006, verb_db=-13.0),
                   -8.0, impacts),
        "C": build("C", voice_rattle, lambda v: B.fire_loop(v, 2, 600, LOOP_S, PANS, jitter_s=0.005, verb_db=-16.0),
                   -9.0, impacts),
    }
    mg = {n[:-4]: L.load(OUT + n) for n in os.listdir(OUT) if n.endswith(".wav")}
    renders = {"current": load_current_30mm(), **sets}
    # One shared gain: the loudest roll of all candidates sits at -1 dBFS, so they keep their loudness relative to
    # each other (and to today's sound).
    worst = {k: max(np.abs(render_il2_pass(w, mg, np.random.default_rng(s))).max() for s in range(20))
             for k, w in renders.items()}
    gain = L.db(-1.0) / max(worst.values())
    parts = []
    for label, w in renders.items():
        buf = render_il2_pass(w, mg, np.random.default_rng(7)) * gain
        L.write(B.PREVIEW_DIR, f"preview_23mm_{label}.wav", buf)
        parts += [buf, np.zeros((SR, 2))]
        print(f"preview 23mm {label}: momentary max {P.momentary_max_db(buf):+.1f} dB")
    L.write(B.PREVIEW_DIR, "preview_23mm_all_current_A_B_C.wav", np.concatenate(parts))
