"""E75 main cannon fire sound, step 2: offline remix of exported project waves into candidate fire samples.

Plain Python + numpy + scipy, reads Saved/E75FireSfx/src (made by e75_fire_export.py), writes Saved/E75FireSfx/out.
  python e75_fire_lab.py            -> 6 candidates (take 1 each) + KwK 43 reference + an A/B file, plus a report
  python e75_fire_lab.py C 4        -> 4 variations of recipe C (for the final cue, after the pick)

Every layer: pool of waves (trimmed to their onset so the shot lands at 0 ms) -> pitch (resample, like UE pitch)
-> high/low pass -> drive -> envelope -> delay -> bus. Bus: drive, soft-knee limiter, fade, loudness match.
"""
import json
import os
import sys
import wave
from fractions import Fraction

import numpy as np
from scipy import signal

SRC = r"D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/src"
OUT = r"D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/out"
RATE = 48000
CEILING = 10 ** (-1.0 / 20)  # -1 dBFS ceiling after the limiter

R = lambda prefix, n, start=1, fmt="%d": [prefix + (fmt % i) for i in range(start, start + n)]  # noqa: E731

RECIPES = {
    "A": dict(
        label="Hammerschlag - short hard howitzer crack over a deep sub punch, dry distant tail",
        length=3.5,
        layers=[
            dict(name="crack", waves=["S_Fire155Howitzer_KV2_2"], gain=-3, pitch=(0.94, 1.0), hp=50),
            dict(name="snap", waves=R("gun_shotgun_shot_0", 4), gain=-5, pitch=(0.70, 0.78), hp=1400,
                 env=[(0, 1), (0.06, 1), (0.22, 0)]),
            dict(name="sub", waves=R("explosion_large_no_tail_0", 6), gain=5, pitch=(0.58, 0.66), lp=140,
                 delay=(0.004, 0.008)),
            dict(name="tail", waves=R("Explosion_Distant_BG_0", 4), gain=-2, delay=(0.03, 0.05), lp=3000),
        ],
        drive=1.3, shelf=4),
    "B": dict(
        label="Stahlglocke - 122 mm blast with a deep steel ring and the breech clanking back",
        length=3.5,
        layers=[
            dict(name="body", waves=R("DT_122mm_", 3), gain=-3, pitch=(0.92, 0.97)),
            dict(name="ring", waves=R("metal_tin_impacts_hit_hard_0", 6), gain=-3, pitch=(0.42, 0.50), lp=3500,
                 hp=120, delay=(0.006, 0.012)),
            dict(name="boom", waves=R("metal_drum_impact_thud_0", 8), gain=-2, pitch=(0.50, 0.56), lp=400),
            dict(name="clank", waves=["metal_med_impact_02", "metal_med_impact_03"], gain=-10, pitch=(0.66, 0.74),
                 hp=200, delay=(0.32, 0.38)),
            dict(name="tail", waves=R("75mm_Shot", 4), gain=-2, delay=(0.02, 0.03), lp=2500,
                 env=[(0, 0), (0.08, 0), (0.2, 1)]),
        ],
        drive=1.2, shelf=3),
    "C": dict(
        label="Druckwelle - slow, dark pressure wave with a long rolling thunder tail",
        length=4.2,
        layers=[
            dict(name="body", waves=["SturmTigerFIre", "BrummbarLaunch_1", "BrummbarLaunch_2", "BrummbarLaunch_3"],
                 gain=-3, pitch=(0.84, 0.90), lp=6000),
            dict(name="punch", waves=R("explosion_large_no_tail_0", 6), gain=4, pitch=(0.52, 0.58), lp=120),
            dict(name="roll", waves=R("ViolentExpl_", 4), gain=-1, pitch=(0.85, 0.92), lp=900,
                 delay=(0.06, 0.09), env=[(0, 0), (0.25, 1), (2.6, 0.6), (3.5, 0)]),
        ],
        drive=1.25, shelf=5),
    "D": dict(
        label="Donnerschlag - gritty, saturated 203 mm roar with distorted debris in the tail",
        length=3.4,
        layers=[
            # S_Fire155Howitzer_KV2_1 is left out: it carries a tonal second event ~1.3 s in (heard as a whine).
            dict(name="body", waves=["BM203_FireWeapon", "DT_Heavy"],
                 gain=-4, pitch=(0.88, 0.95), drive=2.2, env=[(0, 1), (1.0, 1), (1.3, 0.6)]),
            dict(name="crack", waves=["gun_machinegun_auto_heavy_shot_00_first"], gain=-3, pitch=(0.45, 0.52),
                 hp=350),
            dict(name="grit", waves=R("Explosion_City_Fast_Large_Distorted-0", 3), gain=-2, delay=(0.01, 0.02),
                 env=[(0, 1), (1.2, 0.5), (2.4, 0)]),
            dict(name="sub", waves=["explosion_deep_low_1"], gain=3, pitch=(0.75, 0.82), lp=100),
        ],
        drive=1.6, shelf=3),
    "E": dict(
        label="Talecho - long-barrel 88 whip-crack slapping back off the terrain twice",
        length=3.7,
        layers=[
            dict(name="crack", waves=R("S_FireFlak_", 4), gain=-2, pitch=(0.90, 0.95)),
            dict(name="body", waves=["SuperHeavy_2", "SuperHeavy_3", "SuperHeavy_1"], gain=-2, pitch=(0.86, 0.9),
                 delay=(0.002, 0.005)),
            dict(name="slap", waves=R("S_FireFlak_", 4), gain=-6, pitch=(0.86, 0.90), lp=1800, hp=80,
                 delay=(0.17, 0.22), env=[(0, 1), (0.5, 0.4), (1.4, 0)]),
            dict(name="echo2", waves=R("S_FireFlak_", 4), gain=-12, pitch=(0.84, 0.88), lp=1000, hp=80,
                 delay=(0.44, 0.52), env=[(0, 1), (1.0, 0)]),
            dict(name="far", waves=["75mm_Far1", "75mm_Far2"], gain=-3, lp=600, delay=(0.05, 0.07)),
        ],
        drive=1.2, shelf=3),
    "F": dict(
        label="Koloss - 128 mm blast pitched down and doubled, steel-floor thud, city-sized rumble",
        length=3.9,
        layers=[
            dict(name="body", waves=R("SuperHeavy_128mm_", 3), gain=-3, pitch=(0.82, 0.86)),
            dict(name="double", waves=R("100MM_", 3), gain=-2, pitch=(0.74, 0.78), delay=(0.003, 0.006)),
            dict(name="sub", waves=["explosion_deep_low_1"], gain=4, pitch=(0.78, 0.84), lp=90),
            dict(name="thud", waves=["metal_robot_large_impact_step_01", "metal_robot_impact_med_step_01"], gain=-5,
                 pitch=(0.66, 0.74)),
            dict(name="tail", waves=R("Explosion_City_Fast_Large_FarDist-0", 4), gain=-3, delay=(0.04, 0.06),
                 env=[(0, 1), (2.4, 0.6), (3.3, 0)]),
        ],
        drive=1.3, shelf=6),
}

# Variations 2-4 of a picked recipe (variation 1 = the auditioned seed-42 take). D picked 2026-11-27; take 1 was
# body BM203 @0.911, crack @0.457, grit Distorted-03 @11 ms, sub @0.776.
VARIATION_PLANS = {
    "D": [
        dict(body=dict(pitch=0.88), crack=dict(pitch=0.51), grit=dict(wave="Explosion_City_Fast_Large_Distorted-02"),
             sub=dict(pitch=0.75)),
        dict(body=dict(pitch=0.94), crack=dict(pitch=0.48), grit=dict(wave="Explosion_City_Fast_Large_Distorted-01"),
             sub=dict(pitch=0.81)),
        dict(body=dict(pitch=0.90), crack=dict(pitch=0.50), grit=dict(wave="Explosion_City_Fast_Large_Distorted-03",
                                                                      pitch=0.90, delay=0.018), sub=dict(pitch=0.79)),
    ],
}

_cache = {}


def load(name):
    return load_path(os.path.join(SRC, name + ".wav"), name)


def load_path(path, key=None):
    key = key or path
    if key in _cache:
        return _cache[key]
    with wave.open(path, "rb") as handle:
        channels, width, rate, frames = handle.getnchannels(), handle.getsampwidth(), handle.getframerate(), handle.getnframes()
        raw = handle.readframes(frames)
    dtype = {2: np.int16, 4: np.int32}[width]
    data = np.frombuffer(raw, dtype=dtype).astype(np.float64) / float(np.iinfo(dtype).max)
    data = data.reshape(-1, channels)
    if channels == 1:
        data = np.repeat(data, 2, axis=1)
    data = data[:, :2]
    if rate != RATE:
        frac = Fraction(RATE, rate).limit_denominator(1000)
        data = signal.resample_poly(data, frac.numerator, frac.denominator, axis=0)
    _cache[key] = data
    return data


def trim_onset(data, threshold_db=-36.0, pre=0.001):
    mono = np.abs(data).max(axis=1)
    above = np.where(mono > mono.max() * 10 ** (threshold_db / 20.0))[0]
    start = max(0, (above[0] if len(above) else 0) - int(pre * RATE))
    out = data[start:].copy()
    ramp = min(len(out), int(0.0008 * RATE))
    out[:ramp] *= np.linspace(0, 1, ramp)[:, None]
    return out


def taper(data, seconds=0.6):
    """Several project waves are cut off with audible tail left: fade each layer's last 0.6 s to silence."""
    n = min(len(data) // 3, int(seconds * RATE))
    if n > 0:
        data = data.copy()
        data[-n:] *= ((1 - np.linspace(0, 1, n)) ** 2)[:, None]
    return data


def repitch(data, pitch):
    if abs(pitch - 1.0) < 1e-4:
        return data
    frac = Fraction(pitch).limit_denominator(400)  # play faster by pitch: keep 1/pitch of the samples
    return signal.resample_poly(data, frac.denominator, frac.numerator, axis=0)


def filt(data, hp=None, lp=None):
    if hp:
        data = signal.sosfilt(signal.butter(2, hp, "highpass", fs=RATE, output="sos"), data, axis=0)
    if lp:
        data = signal.sosfilt(signal.butter(2, lp, "lowpass", fs=RATE, output="sos"), data, axis=0)
    return data


def drive(data, amount):
    if not amount or amount <= 1.0:
        return data
    peak = np.max(np.abs(data)) + 1e-12
    return np.tanh(data / peak * amount) / np.tanh(amount) * peak


def envelope(data, keys):
    times = np.arange(len(data)) / RATE
    gain = np.interp(times, [k[0] for k in keys], [k[1] for k in keys])
    return data * gain[:, None]


def limiter(data, ceiling=CEILING, release=0.08, look=0.0015):
    """Look-ahead peak limiter: gain follows the peak instantly (over the look-ahead), recovers exponentially."""
    peak = np.abs(data).max(axis=1)
    need = np.minimum(1.0, ceiling / np.maximum(peak, 1e-12))
    need = _sliding_min(need, int(look * RATE) + 1)
    coef = np.exp(-1.0 / (release * RATE))
    gain = np.empty_like(need)
    g = 1.0
    for i, target in enumerate(need):
        g = target if target < g else target + (g - target) * coef
        gain[i] = g
    return data * gain[:, None]


def _sliding_min(values, width):
    from scipy.ndimage import minimum_filter1d
    return minimum_filter1d(values, size=width, origin=-(width // 2), mode="nearest")


def render(recipe, rng, choose=None, plan=None):
    """choose: optional dict layer index -> wave index, to force pool picks (distinct variations)."""
    length = int(recipe["length"] * RATE)
    bus = np.zeros((length, 2))
    picks = []
    for index, layer in enumerate(recipe["layers"]):
        pool = layer["waves"]
        pick = pool[choose[index] % len(pool)] if choose and index in choose else pool[rng.integers(len(pool))]
        pitch = rng.uniform(*layer.get("pitch", (1.0, 1.0)))
        delay = rng.uniform(*layer.get("delay", (0.0, 0.0)))
        fixed = (plan or {}).get(layer["name"], {})  # planned variation: exact wave / pitch / delay per layer
        pick, pitch, delay = fixed.get("wave", pick), fixed.get("pitch", pitch), fixed.get("delay", delay)
        data = taper(repitch(trim_onset(load(pick)), pitch))
        data = filt(data, layer.get("hp"), layer.get("lp"))
        data = drive(data, layer.get("drive"))
        if layer.get("env"):
            data = envelope(data, layer["env"])
        data = data * 10 ** (layer.get("gain", 0) / 20.0) * rng.uniform(0.94, 1.06)
        start = int(delay * RATE)
        if start < length:
            seg = data[: length - start]
            bus[start:start + len(seg)] += seg
        picks.append(dict(layer=layer["name"], wave=pick, pitch=round(pitch, 3), delay_ms=round(delay * 1000, 1)))
    if recipe.get("shelf"):  # low shelf below ~110 Hz: weight in the chest, not just louder
        bus = bus + (10 ** (recipe["shelf"] / 20.0) - 1.0) * filt(bus, lp=110)
    bus = drive(bus, recipe.get("drive"))
    return finish(bus), picks


def finish(data, fade=1.0):
    """25 Hz high-pass, then a long fade over the last second (-6 dB halfway, silent at the end): no hard cut-off."""
    data = signal.sosfilt(signal.butter(1, 25, "highpass", fs=RATE, output="sos"), data, axis=0)
    n = min(len(data), int(fade * RATE))
    x = np.linspace(0, 1, n)
    data[-n:] *= ((1 - x) ** 2)[:, None]
    return data


def k_weight(mono):
    spectrum = np.fft.rfft(mono)
    freqs = np.fft.rfftfreq(len(mono), 1.0 / RATE)
    ratio = (freqs / 60.0) ** 2
    highpass = ratio / np.sqrt(1.0 + ratio ** 2)
    shelf = 1.0 + (10 ** (4.0 / 20.0) - 1.0) / (1.0 + (1500.0 / np.maximum(freqs, 1.0)) ** 2)
    return np.fft.irfft(spectrum * highpass * shelf, n=len(mono))


def loudness(data, window_s=0.4):
    mono = k_weight(data.mean(axis=1))
    window = int(RATE * window_s)
    best = 0.0
    for start in range(0, max(1, len(mono) - window), RATE // 50):
        best = max(best, np.sqrt((mono[start:start + window] ** 2).mean()))
    return 20 * np.log10(best + 1e-12)


def band_db(data, lo, hi, seconds=1.0):
    mono = data[: int(seconds * RATE)].mean(axis=1)
    sp = np.abs(np.fft.rfft(mono)) ** 2
    f = np.fft.rfftfreq(len(mono), 1 / RATE)
    return 10 * np.log10(sp[(f >= lo) & (f < hi)].sum() + 1e-12)


def stats(data):
    mono = np.abs(data).max(axis=1)
    peak = mono.max()
    onset = np.argmax(mono > peak * 0.1) / RATE
    env = np.convolve(mono, np.ones(960) / 960, "same")
    ipk = np.argmax(env)
    below = np.where(env[ipk:] < env[ipk] * 10 ** (-40 / 20))[0]
    return dict(peak_db=round(20 * np.log10(peak + 1e-12), 2), onset_ms=round(onset * 1000, 1),
                t40_s=round(below[0] / RATE, 2) if len(below) else round(len(data) / RATE, 2),
                lufs_m=round(loudness(data), 2), sub_40_120=round(band_db(data, 40, 120), 1),
                body_120_500=round(band_db(data, 120, 500), 1), crack_2k_5k=round(band_db(data, 2000, 5000), 1),
                end_abs=round(float(np.abs(data[-48:]).max()), 5), length_s=round(len(data) / RATE, 2))


def write(path, data):
    data = np.clip(data, -1.0, 1.0)
    with wave.open(path, "wb") as handle:
        handle.setnchannels(2)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes((data * 32767).astype(np.int16).tobytes())


def reference(rng, index=0):
    """Near branch of S_FireWeapon_KWK43: Mixer(Mod 0.5-0.6 x Random(Explosion_Distant_BG_01-04),
    Random(Mod pitch 0.95-1.05 vol 1-1.05 x SuperHeavy_1-3)), outer Mod 0.95-1.05, cue volume 0.8."""
    bg = load("Explosion_Distant_BG_0%d" % (1 + index % 4)) * rng.uniform(0.5, 0.6)
    gun = repitch(load("SuperHeavy_%d" % (1 + index % 3)), rng.uniform(0.95, 1.05)) * rng.uniform(1.0, 1.05)
    n = max(len(bg), len(gun))
    mix = np.zeros((n, 2))
    mix[: len(bg)] += bg
    mix[: len(gun)] += gun
    return mix * rng.uniform(0.95, 1.05) * 0.8  # mixer sums without clipping in UE; float bus


def match(data, target_lufs):
    data = data * 10 ** ((target_lufs - loudness(data)) / 20.0)
    for _ in range(8):  # limiter costs a little loudness: re-aim
        limited = limiter(data)
        data = data * 10 ** ((target_lufs - loudness(limited)) / 20.0)
    return limiter(data)


REF_LUFS = -13.5


def gain_reduction_db(data, target):
    raw = data * 10 ** ((target - loudness(data)) / 20.0)
    return round(20 * np.log10(np.abs(raw).max() / (np.abs(match(data, target)).max() + 1e-12)), 1)


def main():
    os.makedirs(OUT, exist_ok=True)
    args = sys.argv[1:]
    ref_rng = np.random.default_rng(7)
    ref = reference(ref_rng, 0)
    # Previews are matched with headroom (the in-game level comes from the cue volume): the reference sits at
    # REF_LUFS, every candidate 1.5 dB above it, all six equal to each other, with little limiting.
    ref = match(ref, REF_LUFS)
    target = REF_LUFS + 1.5
    report = {"reference": dict(stats(ref), file="E75_Reference_KwK43_current.wav"), "target_lufs": round(target, 2),
              "candidates": {}}
    if args:  # variations of one recipe
        key, count = args[0].upper(), int(args[1]) if len(args) > 1 else 4
        recipe = RECIPES[key]
        _, picked = render(recipe, np.random.default_rng(42))
        lead_index = recipe["layers"][0]["waves"].index(picked[0]["wave"])
        for v in range(count):
            if v == 0:  # variation 1 is exactly the auditioned take
                data, picks = render(recipe, np.random.default_rng(42))
            elif key in VARIATION_PLANS:  # hand-planned spread so no two variations sound alike
                data, picks = render(recipe, np.random.default_rng(1000 + v), {0: lead_index},
                                     VARIATION_PLANS[key][v - 1])
            else:  # same lead wave, other layers step through their pools, fresh pitch/delay rolls
                choose = {i: v for i in range(1, len(recipe["layers"]))}
                choose[0] = lead_index
                data, picks = render(recipe, np.random.default_rng(1000 + v), choose)
            data = match(data, target)
            name = "E75_Fire_%s_var%d.wav" % (key, v + 1)
            write(os.path.join(OUT, name), data)
            report["candidates"][name] = dict(stats(data), picks=picks)
        path = os.path.join(OUT, "variations_%s.json" % key)
    else:
        write(os.path.join(OUT, "E75_Reference_KwK43_current.wav"), ref)
        ab = [ref, np.zeros((int(0.8 * RATE), 2))]
        for key, recipe in RECIPES.items():
            data, picks = render(recipe, np.random.default_rng(42))
            gr = gain_reduction_db(data, target)
            data = match(data, target)
            name = "E75_Fire_%s_%s.wav" % (key, recipe["label"].split(" - ")[0])
            write(os.path.join(OUT, name), data)
            report["candidates"][name] = dict(stats(data), label=recipe["label"], limiter_gr_db=gr, picks=picks)
            ab += [data, np.zeros((int(0.8 * RATE), 2))]
        write(os.path.join(OUT, "E75_AB_reference_then_A_to_F.wav"), np.concatenate(ab))
        path = os.path.join(OUT, "report.json")
    with open(path, "w") as handle:
        json.dump(report, handle, indent=1)
    r = report["reference"]
    print("REF  %s" % r)
    for name, s in report["candidates"].items():
        print("%-34s pk %5.2f on %4.1fms t40 %4.2fs L %6.2f (ref %+.1f) sub %+5.1f body %+5.1f crack %+5.1f end %.4f GR %s" % (
            name, s["peak_db"], s["onset_ms"], s["t40_s"], s["lufs_m"], s["lufs_m"] - r["lufs_m"],
            s["sub_40_120"] - r["sub_40_120"], s["body_120_500"] - r["body_120_500"],
            s["crack_2k_5k"] - r["crack_2k_5k"], s["end_abs"], s.get("limiter_gr_db")))


if __name__ == "__main__":
    main()
