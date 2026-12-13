"""Heavy aircraft MG sounds: the Yak-3's 12.7 mm UBS (2026-12-13). Renders the HeavyMachineGun set offline.

  python build_aircraft_12mm_sounds.py [preview]

The UBS borrowed the MG 15 set (7.92 mm, 1050 rpm), which sounds too light for a 12.7 mm gun. This set sits between the
MG 15 and the cannons: slower (800 rpm a gun, the synchronised cowling UBS), a deeper, heavier thump per round and
heavier ground hits, but no cannon body and no HE pop, so it never reads as the 20/23/30 mm sets.

Writes D:/UE_Assets/Sounds/WeaponFire/AircraftGuns/S_Aircraft12mm_*.wav (48 kHz stereo PCM 16, like the MG set):
  FireLoop_Pair / FireLoop_Quad          2 guns (Yak-3) / 4 guns, 800 rpm a gun, 2.4 s circular-buffer loops
  FireTail_1..3                           last round with its full decay, low thump and a long slap-back
  ImpactLoop_Soft_Pair / _Soft_Quad       dirt/sand churn, 20 / 35 hits a second, pitched down, heavy earth thuds
  ImpactLoop_Hard_Pair / _Hard_Quad       stone: more ricochets, less thud
  ImpactTail_1..3                         last hits thinning out, dirt pattering down
  MetalCluster_1..6                       unit hits: 3-5 deeper clangs with a body thud, one ricochet
Imported by import_12mm_set.py into DA_AircraftGunAudio.HeavyMachineGun.

"preview" also writes Saved/AircraftGunAudio/preview_mg15_vs_12mm_vs_23mm.wav: the same strafe pass (preview_strafe_pass
rules: two bursts, fire loop + tail on the aircraft, impact churn + tail at the zone, unit-hit clusters) with the MG 15
pair, then this set, then the Il-2's 23 mm volleys with their impacts; one shared gain, 1 s apart.

Voice per round (vs the MG 15 voice in build_aircraft_gun_sounds.mg_voice):
  MG 15:  MG 42 crack (bright), 12.7 mm punch at -9 dB, low thump at -7 dB, pitched up 0-11 %.
  12.7:   recorded DShK single (the same 12.7x108 round) as the crack, cut at the next round's onset so no flam;
          12.7 mm punch at -4 dB; a 120-700 Hz chest body from the HeavyGun recording at -6 dB; a long 28-140 Hz
          thump at -1 dB; pitched down 2-10 %. No 20/37 mm autocannon layers (those make the cannon sets).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_aircraft_gun_sounds as B  # noqa: E402  (importing does not build anything)

L = B.L
SR = B.SR
S = L.SOUNDS_ROOT
RNG = np.random.default_rng(1270)
B.RNG = RNG  # the shared helpers (impact pools, verb bed) draw from this run's generator

OUT_DIR = B.OUT_DIR
PREFIX = "S_Aircraft12mm_"
PREVIEW_DIR = B.PREVIEW_DIR
PREVIEW_NAME = "preview_mg15_vs_12mm_vs_23mm.wav"

RPM = 800  # UBS synchronised through the propeller; the MG 15 set is baked at 1050
LOOP_S = 2.4  # 32 rounds a gun at 800 rpm: the cadence carries across the seam
PAIR_PANS = (-0.22, 0.22)  # two cowling guns close together
QUAD_PANS = (-0.15, 0.15, -0.4, 0.4)

DSHK = ["MachineGuns/Dshk/Dshk_%d.wav" % i for i in range(1, 7)] + \
       ["MachineGuns/Dshk/Dshk_Long_%d.wav" % i for i in (1, 2, 3)]
HEAVY_GUN = ["MachineGuns/HeavyGun/" + n for n in ("HeavyGunone.wav", "HeavyGun_2.wav", "HeavyGun_3.wav")]


def norm(d):
    return d / (np.abs(d).max() + 1e-12)


# ---------------------------------------------------------------- voices

def dshk_rounds():
    """Single DShK rounds cut from the bursts at their onsets.

    Returns (loop_rounds, tail_rounds): loop rounds are the first round of each file, cut 4 ms before the next round's
    onset (the next round never bleeds in as a flam); tail rounds are the last round of each short file with its full
    natural decay.
    """
    loop_rounds, tail_rounds = [], []
    for rel in DSHK:
        d = L.load(rel)
        # The sensitive default detector: a soft second round (Dshk_3 at 66 ms) must end the slice too.
        hits = [h / 1000.0 for h in L.hits_ms(d)]
        if not hits:
            continue
        a = max(0, int((hits[0] - 0.003) * SR))
        end = int((hits[1] - 0.004) * SR) if len(hits) > 1 else a + int(0.09 * SR)
        if end - a >= int(0.045 * SR):
            loop_rounds.append(L.fade(d[a:end], fin_s=0.001, fout_s=0.012))
        else:
            print(f"  {rel}: rounds {1000 * (hits[1] - hits[0]):.0f} ms apart, too close for a clean single; skipped")
        if "Long" not in rel and len(hits) > 1:
            a = max(0, int((hits[-1] - 0.003) * SR))
            tail = L.fade(d[a:a + int(0.3 * SR)], fin_s=0.001, fout_s=0.1)
            if len(L.hits_ms(tail)) == 1:  # one round and its decay, no echo or stray round re-triggering
                tail_rounds.append(tail)
    return loop_rounds, tail_rounds


def heavy_layers(k, length_s):
    """The weight under the crack: 12.7 mm punch, chest body and a long low thump."""
    punch = L.trim_preroll(L.load(B.PUNCH_127[k % 5], 0.0, 0.4), thresh=0.3)[: int(0.09 * SR)]
    punch = norm(L.fade(L.fft_filter(punch, lo=100, hi=1800), fout_s=0.06))
    body = L.trim_preroll(L.load(HEAVY_GUN[k % 3], 0.0, 0.6), thresh=0.3)[: int(0.11 * SR)]
    body = norm(L.fade(L.fft_filter(body, lo=120, hi=700), fout_s=0.07))
    thump = L.trim_preroll(L.load(B.PUNCH_127[(k + 2) % 5], 0.0, 0.5), thresh=0.3)[: int(length_s * SR)]
    thump = norm(L.fade(L.fft_filter(thump, lo=28, hi=140), fout_s=length_s * 0.6))
    return punch, body, thump


def voice_12mm(crack, k, ratio, length_s=0.15):
    """One UBS round: DShK crack (shaped so it stays sharp), punch, chest body, long low thump; pitched down."""
    crack = L.fft_filter(crack, lo=70, shelf_hi_db=-1.5, shelf_hi_f=5000, shelf_lo_db=2.0, shelf_f=220)
    crack = L.match_crack(L.envelope(crack, 0.007, 0.022, -13.0))
    punch, body, thump = heavy_layers(k, 0.14)
    out = np.zeros((int(length_s * SR), 2))
    for layer, gain in ((crack, 1.0), (punch, L.db(-4)), (body, L.db(-6)), (thump, L.db(-1))):
        n = min(len(layer), len(out))
        out[:n] += layer[:n] * gain
    return L.pitch(out, ratio)


def voices_12mm(loop_rounds, count=12):
    return [voice_12mm(loop_rounds[k % len(loop_rounds)], k, 0.9 + 0.08 * RNG.random()) for k in range(count)]


def tail_voice(tail_round, k):
    """Burst-end round: the DShK round with its natural decay over the same weight layers."""
    crack = L.fft_filter(tail_round, lo=60, shelf_hi_db=-2.0, shelf_hi_f=5000, shelf_lo_db=2.0, shelf_f=220)
    crack = L.match_crack(crack)
    punch, body, thump = heavy_layers(k + 1, 0.22)
    out = np.zeros((max(len(crack), len(thump)), 2))
    out[: len(crack)] += crack
    for layer, gain in ((punch, L.db(-4)), (body, L.db(-6)), (thump, L.db(0))):
        out[: len(layer)] += layer * gain
    return L.pitch(out, 0.94)


def fire_tail_12mm(tail_rounds, i, pans):
    """The last round, its decay and the slap of the shots off the ground; longer and darker than the MG 15 tail."""
    out = np.zeros((int(1.8 * SR), 2))
    L.add(out, L.pan(tail_voice(tail_rounds[i % len(tail_rounds)], i), pans[i % len(pans)]), 0.004)
    v = L.crop(L.verb_tail(B.REVERBS[(i + 1) % 4], 0.04, lo=60, hi=2600), 1.7, 1.1)
    L.add(out, v * L.db(-7.5), 0.03)
    return B.finish_shot(out, fout_s=0.7)


# ---------------------------------------------------------------- impacts

def thud_12mm():
    """Deep earth thud: longer and lower than the MG 15 thud (B.thud)."""
    rel = B.THWACK[RNG.integers(len(B.THWACK))]
    d = L.fft_filter(B.one_hit(rel, 0.2, 0.12), lo=28, hi=150)
    return norm(L.pitch(d, RNG.uniform(0.78, 0.9)))


def place_hit_12mm(out, pools, kind, t, writer):
    pan = RNG.uniform(-0.65, 0.65)
    far = RNG.random()
    gain = L.db(-9.0 * far)
    if kind == "hard":
        src = pools["stone"] if RNG.random() < 0.75 else pools["soft"]
    else:
        src = pools["soft"] if RNG.random() < 0.75 else pools["thwack"]
    hit = src[RNG.integers(len(src))]
    hit = L.pitch(hit, RNG.uniform(0.8, 0.94))  # a bigger round throws a bigger, lower splash
    if far > 0.6:
        hit = L.fft_filter(hit, hi=4000)
    writer(out, L.pan(norm(hit), pan) * gain, t)
    if RNG.random() < (0.5 if kind == "hard" else 0.75):
        writer(out, L.pan(thud_12mm(), pan * 0.5) * gain * L.db(-1.0), t + 0.004)
    if kind == "soft" and RNG.random() < 0.45:
        # Dirt clod thrown up and landing a moment later.
        clod = pools["soft"][RNG.integers(len(pools["soft"]))]
        clod = L.fft_filter(L.pitch(clod, RNG.uniform(0.75, 0.85)), hi=3000)
        writer(out, L.pan(norm(clod), pan * 0.8) * gain * L.db(-9.0), t + RNG.uniform(0.02, 0.045))


def impact_loop_12mm(pools, kind, rate_hz, loop_s, rico_hz, bed_db):
    n = int(loop_s * SR)
    out = np.zeros((n, 2))
    t = 0.0
    while t < loop_s:
        place_hit_12mm(out, pools, kind, t, B.circ_add)
        t += RNG.exponential(1.0 / rate_hz) * 0.6 + 0.4 / rate_hz
    count = max(1, int(round(rico_hz * loop_s)))
    for k in range(count):
        r = L.pitch(pools["rico"][RNG.integers(len(pools["rico"]))], RNG.uniform(0.84, 0.95))
        B.circ_add(out, L.pan(norm(r), RNG.uniform(-0.8, 0.8)) * L.db(-RNG.uniform(5, 12)),
                   (k + RNG.random()) * loop_s / count)
    out += B.bed_loop(n, bed_db)
    return B.finish_loop(out, drive=1.5)


def impact_tail_12mm(pools, i):
    out = np.zeros((int(1.5 * SR), 2))
    t = 0.0
    gap = 0.04
    for k in range(6):
        place_hit_12mm(out, pools, "soft", t, L.add)
        t += gap
        gap *= 1.35
    out *= np.linspace(1.0, 0.35, len(out))[:, None]
    patter = L.load(B.SAND_BED[(i + 1) % 3])[int(2.0 * SR): int(3.3 * SR)]
    patter = L.fade(L.fft_filter(patter, lo=1500, hi=8500), fin_s=0.2, fout_s=0.6)
    L.add(out, norm(patter) * L.db(-12), 0.14)
    if i % 2 == 0:
        r = L.pitch(pools["rico"][(i + 2) % len(pools["rico"])], 0.9)
        L.add(out, L.pan(norm(r), 0.4 - i * 0.3) * L.db(-8), 0.1)
    return B.finish_shot(out, fout_s=0.5)


def metal_cluster_12mm(pools, i):
    """Rounds hammering a unit: 3-5 deeper clangs, each with a body thud, and a ricochet."""
    out = np.zeros((int(1.1 * SR), 2))
    hits = 3 + i % 3
    t = 0.0
    metal = pools["metal"]
    heavy = metal[-4:]  # the small-calibre metal impacts: more body than the bullet pings
    for k in range(hits):
        m = heavy[RNG.integers(len(heavy))] if RNG.random() < 0.55 else metal[RNG.integers(len(metal))]
        m = L.pitch(m, RNG.uniform(0.8, 0.94))
        pan = RNG.uniform(-0.5, 0.5)
        level = L.db(-RNG.uniform(0, 6))
        L.add(out, L.pan(norm(m), pan) * level, t)
        L.add(out, L.pan(thud_12mm(), pan * 0.5) * level * L.db(-6), t + 0.003)
        t += RNG.uniform(0.05, 0.11)
    r = L.pitch(pools["rico"][(i * 2 + 1) % len(pools["rico"])], 0.88)
    L.add(out, L.pan(norm(r), RNG.uniform(-0.7, 0.7)) * L.db(-6), RNG.uniform(0.03, 0.16))
    return B.finish_shot(out, fout_s=0.35)


# ---------------------------------------------------------------- build + checks

def loop_seam_check(buf, win_s=0.01):
    """Tiles the loop twice and compares the seam with the rest of the loop.

    Returns (sample step dB re typical step, seam-window RMS / median window RMS, seam spectral flux / 99th
    percentile flux). A click shows as a step >> 0 dB or a flux ratio well above 1.
    """
    two = np.concatenate([buf, buf])
    m = two.mean(axis=1)
    hop = int(win_s * SR)
    n = len(buf)
    starts = np.arange(0, len(m) - hop, hop // 2)
    rms = np.array([np.sqrt((m[s:s + hop] ** 2).mean()) for s in starts])
    seam_idx = np.argmin(np.abs(starts + hop // 2 - n))
    rms_ratio = rms[seam_idx] / (np.median(rms) + 1e-12)
    hi = np.array([np.abs(np.fft.rfft(m[s:s + hop] * np.hanning(hop)))[hop // 8:] for s in starts])
    flux = np.r_[0.0, np.maximum(np.diff(hi, axis=0), 0).sum(axis=1)]
    flux_ratio = flux[seam_idx] / (np.percentile(flux, 99) + 1e-12)
    return B.seam_jump_db(buf), rms_ratio, flux_ratio


def character(buf):
    """Centroid (Hz), share of energy below 200 Hz (dB re total), transient onsets a second."""
    m = buf.mean(axis=1)
    spec = np.abs(np.fft.rfft(m)) ** 2
    f = np.fft.rfftfreq(len(m), 1 / SR)
    centroid = (spec * f).sum() / spec.sum()
    low = 10 * np.log10(spec[f < 200].sum() / spec.sum())
    onsets = len(L.hits_ms(buf, rise_db=6, floor_db=-18, min_gap_ms=20)) / (len(buf) / SR)
    return centroid, low, onsets


def build_all():
    os.makedirs(OUT_DIR, exist_ok=True)
    loop_rounds, tail_rounds = dshk_rounds()
    print(f"DShK rounds: {len(loop_rounds)} loop, {len(tail_rounds)} tail")
    voices = voices_12mm(loop_rounds)
    waves = {
        "FireLoop_Pair": B.fire_loop(voices, 2, RPM, LOOP_S, PAIR_PANS, jitter_s=0.004, verb_db=-15.0),
        "FireLoop_Quad": B.fire_loop(voices, 4, RPM, LOOP_S, QUAD_PANS, jitter_s=0.004, verb_db=-17.0),
    }
    for i in range(3):
        waves[f"FireTail_{i + 1}"] = fire_tail_12mm(tail_rounds, i, PAIR_PANS)
    pools = B.impact_pools()
    waves["ImpactLoop_Soft_Pair"] = impact_loop_12mm(pools, "soft", 20, 3.0, 1.3, -14)
    waves["ImpactLoop_Soft_Quad"] = impact_loop_12mm(pools, "soft", 35, 3.0, 2.0, -11)
    waves["ImpactLoop_Hard_Pair"] = impact_loop_12mm(pools, "hard", 20, 3.0, 3.2, -16)
    waves["ImpactLoop_Hard_Quad"] = impact_loop_12mm(pools, "hard", 35, 3.0, 4.8, -13)
    for i in range(3):
        waves[f"ImpactTail_{i + 1}"] = impact_tail_12mm(pools, i)
    for i in range(6):
        waves[f"MetalCluster_{i + 1}"] = metal_cluster_12mm(pools, i)
    for name, buf in waves.items():
        path = L.write(OUT_DIR, PREFIX + name + ".wav", buf)
        line = (f"{os.path.basename(path)}: {len(buf) / SR:.2f}s peak={B.peak_db(buf):.1f}dBFS"
                f" rms={20 * np.log10(np.sqrt((buf ** 2).mean())):.1f}dBFS")
        if "Loop" in name:
            step, rms_ratio, flux_ratio = loop_seam_check(buf)
            line += f" seam step={step:+.1f}dB rms@seam={rms_ratio:.2f}x flux@seam={flux_ratio:.2f}x(p99)"
        print(line)
    compare(waves)
    return waves


def compare(waves):
    """MG 15 < 12.7 mm < cannon: spectrum, low end and density of the fire loops (all at the same peak)."""
    rows = [("MG 15 pair", L.load(OUT_DIR + "S_AircraftMG_FireLoop_Pair.wav")),
            ("12.7 pair", waves["FireLoop_Pair"]),
            ("20 mm pair", L.load(OUT_DIR + "S_Aircraft20mm_FireLoop_Pair.wav")),
            ("30 mm", L.load(OUT_DIR + "S_Aircraft30mm_FireLoop.wav")),
            ("MG 15 soft impact pair", L.load(OUT_DIR + "S_AircraftMG_ImpactLoop_Soft_Pair.wav")),
            ("12.7 soft impact pair", waves["ImpactLoop_Soft_Pair"])]
    for label, buf in rows:
        c, low, onsets = character(buf)
        print(f"  {label:24s} centroid {c:6.0f} Hz  <200 Hz {low:+5.1f} dB  onsets {onsets:5.1f}/s"
              f"  rms {20 * np.log10(np.sqrt((buf ** 2).mean())):.1f} dBFS")


# ---------------------------------------------------------------- preview

def render_23mm(w23, rng, fire_volume=1.2, impact_volume=1.1):
    """Il-2 VYa-23 alone (no MG underneath): one volley one-shot every 0.4 s +-10 %, impact churn + tail, clangs."""
    P = _preview()
    out = np.zeros((int(P.PASS_S * SR), 2))
    fire_gain = np.vectorize(lambda t: P.att(P.aircraft_dist(t), P.FIRE_ATT) * fire_volume)
    zone_gain = P.att(2800.0, P.IMPACT_ATT) * impact_volume
    for a, b in P.BURSTS:
        t = a
        while t < b:
            P.place(out, w23[f"Volley_{rng.integers(1, 7)}"], t, fire_gain)
            t += 0.4 * rng.uniform(0.9, 1.1)
        P.place(out, L.fade(P.loop_segment(w23["ImpactLoop"], a, b - a + 0.05, rng), fin_s=0.02, fout_s=0.08)
                * zone_gain, a + P.FLIGHT_S)
        P.place(out, w23[f"ImpactTail_{rng.integers(1, 4)}"] * zone_gain, b + P.FLIGHT_S)
    t = 0.9 + P.FLIGHT_S
    while t < 1.5 + P.FLIGHT_S:
        P.place(out, w23[f"MetalCluster_{rng.integers(1, 7)}"] * zone_gain * 0.8, t)
        t += 0.12 + rng.random() * 0.1
    return out


def _preview():
    import preview_strafe_pass as P  # noqa: PLC0415
    return P


def render_preview(waves):
    P = _preview()
    mg = {n[:-4]: L.load(OUT_DIR + n) for n in os.listdir(OUT_DIR) if n.startswith("S_AircraftMG_")}
    # P.render_mg plays MG-named keys: hand it the 12.7 mm waves under those names.
    heavy = {"S_AircraftMG_" + k: v for k, v in waves.items()}
    vya = OUT_DIR + "23mm_Volley/S_Aircraft23mm_"
    w23 = {n: L.load(vya + n + ".wav") for n in
           [f"Volley_{i}" for i in range(1, 7)] + ["ImpactLoop"] + [f"ImpactTail_{i}" for i in (1, 2, 3)]}
    w23.update({f"MetalCluster_{i}": mg[f"S_AircraftMG_MetalCluster_{i}"] for i in range(1, 7)})
    # Fire/impact volumes as in DA_AircraftGunAudio: MG 0.8 / 0.85 (the 12.7 mm set starts as a copy), VYa 1.2 / 1.1.
    renders = (("MG 15 pair", lambda r: P.render_mg(mg, r, quad=False, fire_volume=0.8, impact_volume=0.85)),
               ("12.7 mm pair", lambda r: P.render_mg(heavy, r, quad=False, fire_volume=0.8, impact_volume=0.85)),
               ("23 mm volleys", lambda r: render_23mm(w23, r)))
    worst = {label: max(np.abs(fn(np.random.default_rng(seed))).max() for seed in range(20)) for label, fn in renders}
    gain = L.db(-1.0) / max(worst.values())
    parts = []
    for label, fn in renders:
        buf = fn(np.random.default_rng(7)) * gain
        low = L.fft_filter(buf, hi=200)
        print(f"preview {label}: worst of 20 rolls {20 * np.log10(worst[label] * gain):+.1f} dBFS,"
              f" momentary max {P.momentary_max_db(buf):+.1f} dB,"
              f" below 200 Hz rms {20 * np.log10(np.sqrt((low ** 2).mean()) + 1e-12):+.1f} dB")
        parts += [buf, np.zeros((SR, 2))]
    path = L.write(PREVIEW_DIR, PREVIEW_NAME, np.concatenate(parts))
    print(f"preview: {path} ({sum(len(p) for p in parts) / SR:.1f} s)")


if __name__ == "__main__":
    built = build_all()
    if "preview" in sys.argv:
        render_preview(built)
