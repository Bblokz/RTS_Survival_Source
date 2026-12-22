"""Commander hull MG 42 'overload' loop (offline mix, run before build_assets.py in Unreal).

Mixes the two existing sounds on the HQ MG 42's round grid (16 rounds x 0.048 s = 0.768 s, ~1250 rpm), so the loop the
bullet stream starts once per burst stays locked to the muzzle flashes:
  layer A  HQ MG 42 stream loop   Saved/BulletStream/SW_BulletStream_Loop.wav (built by Tools/BulletStream/synthesize.py)
  layer B  overloaded MG rounds   single rounds cut from OverloadMG_Long.wav (the Cue_OverloadMG_Long source; its rounds
           come ~30 ms apart and carry the low thump + saturated crack), one per HQ round, re-gridded to 0.048 s
  glue     soft clip and a short low-mid 'overdrive' resonance per round so both layers read as one gun.
Writes Saved/CommanderMG42/SW_CommanderMG42_Overload_Loop.wav (48 kHz mono, seamless) and a json report.
"""
import json
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import butter, find_peaks, resample_poly, sosfilt

ROOT = Path(__file__).resolve().parents[3]
OUT_DIR = ROOT / "Saved/CommanderMG42"
HQ_LOOP = ROOT / "Saved/BulletStream/SW_BulletStream_Loop.wav"
OVERLOAD = Path("D:/Blender/BlenderProjects/BlenderTanks/Sounds/WeaponFire/SmallArms/OverloadMG/OverloadMG_Long.wav")
RATE = 48000
INTERVAL = 0.048
ROUNDS = 16
rng = np.random.default_rng(1942)


def mono(path):
    data, rate = sf.read(str(path))
    data = data if data.ndim == 1 else data.mean(axis=1)
    if rate != RATE:
        data = resample_poly(data, RATE // 300, rate // 300) if rate == 44100 else resample_poly(data, RATE, rate)
    return data


def band(signal, low, high):
    kind = "bandpass" if low and high else ("highpass" if low else "lowpass")
    edges = (low, high) if low and high else (low or high)
    return sosfilt(butter(2, edges, fs=RATE, btype=kind, output="sos"), signal)


def round_slices(signal):
    """Cut one slice per detected round: 3 ms before its crack to 46 ms after, faded out."""
    crack = band(signal, 2000, None)
    hop = RATE // 1000
    frames = np.array([np.sqrt(np.mean(crack[i:i + 2 * hop] ** 2)) for i in range(0, len(crack) - 2 * hop, hop)])
    peaks, _ = find_peaks(frames, distance=20, prominence=frames.max() * .15)
    pre, post = round(.003 * RATE), round(.046 * RATE)
    fade = np.ones(pre + post)
    fade[:pre] = np.linspace(0, 1, pre)
    tail = round(.018 * RATE)
    fade[-tail:] = np.cos(np.linspace(0, np.pi / 2, tail)) ** 2
    slices = []
    for peak in peaks:
        start = peak * hop - pre
        if start >= 0 and start + pre + post <= len(signal):
            slices.append(signal[start:start + pre + post] * fade)
    return slices, (peaks * hop / RATE).round(3).tolist()


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    hq = mono(HQ_LOOP)
    length = round(ROUNDS * INTERVAL * RATE)
    assert len(hq) == length, "HQ loop is %d samples, expected %d" % (len(hq), length)
    overload = mono(OVERLOAD)
    slices, onsets = round_slices(overload)
    assert len(slices) >= 8, "only %d overload rounds found" % len(slices)

    # Layer B: every HQ round gets an overload round, random slice without immediate repeats, +-0.6 ms jitter.
    layer = np.zeros(length)
    previous = -1
    picks = []
    for index in range(ROUNDS):
        choice = int(rng.integers(len(slices)))
        while choice == previous:
            choice = int(rng.integers(len(slices)))
        previous = choice
        picks.append(choice)
        piece = slices[choice] / (np.abs(slices[choice]).max() + 1e-9) * rng.uniform(.82, 1.)
        start = round(RATE * (index * INTERVAL + rng.uniform(-.0006, .0006)))
        layer[(start + np.arange(piece.size)) % length] += piece

    # Overload character: keep the recording's sub thump and crack, tame its 150-600 Hz so the HQ body stays clear.
    thump = band(layer, None, 180) * 1.15
    crack = band(layer, 1800, None) * .85
    mids = band(layer, 180, 1800) * .45
    overload_layer = thump + crack + mids

    # Glue: a short 'overdrive' resonance (~210 Hz, decaying in 30 ms) on each round, like a hot receiver ringing.
    t = np.arange(round(.06 * RATE)) / RATE
    ring = np.sin(2 * np.pi * 212 * t) * np.exp(-t / .03)
    glue = np.zeros(length)
    for index in range(ROUNDS):
        start = round(RATE * index * INTERVAL)
        glue[(start + np.arange(ring.size)) % length] += ring * rng.uniform(.8, 1.)

    hq_n = hq / np.sqrt(np.mean(hq ** 2))
    ov_n = overload_layer / np.sqrt(np.mean(overload_layer ** 2))
    gl_n = glue / np.sqrt(np.mean(glue ** 2))
    mix = .62 * hq_n + .52 * ov_n + .12 * gl_n
    mix = np.tanh(mix * .55)
    mix *= .86 / np.abs(mix).max()
    # Seamless: every element was wrapped modulo the loop, so sample 0 continues from the last sample.
    seam = float(abs(mix[0] - mix[-1]))

    path = OUT_DIR / "SW_CommanderMG42_Overload_Loop.wav"
    sf.write(str(path), mix.astype(np.float32), RATE, subtype="PCM_16")
    report = {
        "out": str(path), "samples": int(length), "seconds": length / RATE, "overload_rounds_found": len(slices),
        "overload_onsets_s": onsets, "picks": picks, "seam_step": round(seam, 4),
        "rms": {"hq": float(np.sqrt(np.mean(hq ** 2))), "mix": float(np.sqrt(np.mean(mix ** 2)))},
        "peak": float(np.abs(mix).max()),
    }
    spectrum = np.abs(np.fft.rfft(mix)) ** 2
    freqs = np.fft.rfftfreq(length, 1 / RATE)
    report["bands_db"] = {"%d-%d" % (lo, hi): round(10 * np.log10(spectrum[(freqs >= lo) & (freqs < hi)].sum()
                                                                     / spectrum.sum()), 1)
                          for lo, hi in [(20, 150), (150, 600), (600, 2000), (2000, 6000), (6000, 16000)]}
    (OUT_DIR / "synthesize.json").write_text(json.dumps(report, indent=1))
    print(json.dumps(report, indent=1))


main()
