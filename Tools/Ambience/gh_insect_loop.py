"""Synthesizes the insect layer of the SK_Greenhouse "Living hothouse" ambience bed (owner pick 2026-12-11).

No insect recording exists in the project, so the insects are made. Everything sits in a big, warm, humid glasshouse:
    - a far cicada shimmer: band-limited noise pulsed by a tymbal rate, swelling slowly (whole cycles per loop)
    - 5 crickets at their own distance and pan, chirping in bouts (3-5 pulses per chirp), with silences
    - 2 tree crickets: a soft continuous trill that comes and goes
    - a few flies that buzz past (wingbeat tone with harmonics, doppler, pan sweep)
    - a bright glasshouse tail (circular convolution, so the tail wraps over the seam)
Every event is written with circular indexing and every slow modulation has a whole number of cycles in the loop,
so the file loops without a seam. Stereo 48 kHz, 16 bit.

    python gh_insect_loop.py   ->  Saved/SkirmishMaps/Greenhouse/audio/S_GH_Hothouse_Insects_Loop.wav (+ _preview3x.wav)
"""
import os
import wave

import numpy as np

OUT_DIR = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/audio/"
NAME = "S_GH_Hothouse_Insects_Loop"
SR = 48000
LOOP = 64.0
SEED = 20261211
N = int(LOOP * SR)
T = np.arange(N) / SR


def lowpass(x, fc):
    a = np.exp(-2.0 * np.pi * fc / SR)
    y = np.empty_like(x)
    acc = 0.0
    for i in range(len(x)):          # short signals only (events); the long layers use FFT filters
        acc = a * acc + (1.0 - a) * x[i]
        y[i] = acc
    return y


def fft_band(x, lo, hi, slope=1.0):
    """Circular band-pass in the frequency domain (keeps the loop seamless)."""
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1.0 / SR)
    g = np.ones_like(f)
    g *= 1.0 / (1.0 + (lo / np.maximum(f, 1.0)) ** (4 * slope))
    g *= 1.0 / (1.0 + (f / hi) ** (4 * slope))
    return np.fft.irfft(X * g, len(x))


def add(buf, sig, start, gain_l, gain_r):
    idx = (np.arange(len(sig)) + start) % N
    buf[0, idx] += sig * gain_l
    buf[1, idx] += sig * gain_r


def pan(p):
    """p in -1..1 -> constant-power gains."""
    a = (p + 1.0) * np.pi / 4.0
    return np.cos(a), np.sin(a)


def slow(rng, cycles_lo, cycles_hi):
    """A smooth 0..1 swell with whole cycles over the loop (sum of two sines)."""
    c1, c2 = rng.integers(cycles_lo, cycles_hi + 1, size=2)
    p1, p2 = rng.uniform(0, 2 * np.pi, size=2)
    s = 0.6 * np.sin(2 * np.pi * c1 * T / LOOP + p1) + 0.4 * np.sin(2 * np.pi * c2 * T / LOOP + p2)
    return 0.5 + 0.5 * s


def cicada_bed(rng, out):
    """Far cicadas: two decorrelated noise bands pulsed at a tymbal rate, slow swells."""
    for ch in (0, 1):
        noise = rng.normal(0.0, 1.0, N)
        band = fft_band(noise, 4900.0, 5900.0, 6.0)        # a narrow singing band, not a hiss
        rate = 92.0 + ch * 3.0                       # tymbal pulses / s (whole cycles: 64 s * 92 = 5888)
        puls = 0.55 + 0.45 * np.sin(2 * np.pi * rate * T) ** 2
        swell = 0.25 + 0.75 * slow(rng, 2, 5) ** 1.6
        out[ch] += band / np.std(band) * puls * swell * 0.017


def cricket(rng, out, f0, level, p):
    gl, gr = pan(p)
    pulse_n = int(0.017 * SR)
    tp = np.arange(pulse_n) / SR
    env = np.sin(np.pi * tp / tp[-1]) ** 2
    t = rng.uniform(0.0, 3.0)
    while t < LOOP:
        # a bout of chirps, then a rest
        bout_end = t + rng.uniform(5.0, 16.0)
        period = rng.uniform(0.7, 1.3)
        while t < bout_end and t < LOOP:
            npulses = rng.integers(3, 6)
            gap = rng.uniform(0.030, 0.042)
            f = f0 * rng.uniform(0.985, 1.015)
            lv = level * rng.uniform(0.75, 1.0)
            for k in range(npulses):
                phase = 2 * np.pi * f * tp + rng.uniform(0, 2 * np.pi)
                tone = (np.sin(phase) + 0.18 * np.sin(2 * phase)) * env * lv * (0.85 + 0.15 * (k == 0))
                add(out, tone, int((t + k * gap) * SR), gl, gr)
            t += period + rng.normal(0.0, 0.06)
        t += rng.uniform(3.0, 11.0)


def tree_cricket(rng, out, f0, level, p):
    gl, gr = pan(p)
    t = rng.uniform(0.0, 10.0)
    while t < LOOP:
        dur = rng.uniform(6.0, 14.0)
        n = int(dur * SR)
        tt = np.arange(n) / SR
        rate = rng.uniform(38.0, 46.0)
        trill = 0.5 + 0.5 * np.sign(np.sin(2 * np.pi * rate * tt)) * 0.9
        trill = np.convolve(trill, np.ones(48) / 48.0, mode="same")
        fade = np.minimum(1.0, np.minimum(tt / 1.5, (dur - tt) / 2.0))
        tone = np.sin(2 * np.pi * f0 * tt + 0.3 * np.sin(2 * np.pi * 0.7 * tt)) * trill * fade * level
        add(out, tone, int(t * SR), gl, gr)
        t += dur + rng.uniform(8.0, 20.0)


def fly(rng, out, t0, level):
    dur = rng.uniform(2.2, 3.8)
    n = int(dur * SR)
    tt = np.arange(n) / SR
    x = (tt / dur) * 2.0 - 1.0                        # -1 .. 1 across the pass
    side = rng.choice([-1.0, 1.0])
    dist = 0.35 + 0.65 * np.abs(x) ** 1.3             # nearest at the middle
    f_wing = rng.uniform(175.0, 230.0) * (1.0 - 0.035 * x * side)      # doppler: higher while it comes
    f_wing *= 1.0 + 0.02 * np.sin(2 * np.pi * rng.uniform(2, 5) * tt)  # wobble
    ph = 2 * np.pi * np.cumsum(f_wing) / SR
    tone = sum((0.75 ** h) * np.sin((h + 1) * ph + rng.uniform(0, 6.28)) for h in range(9))
    am = 0.8 + 0.2 * np.sin(2 * np.pi * rng.uniform(7, 12) * tt)
    fade = np.minimum(1.0, np.minimum(tt / 0.25, (dur - tt) / 0.35))
    sig = tone * am * fade * level / dist
    sig = lowpass(sig, 2600.0)
    p = np.clip(x * side, -1, 1) * 0.85
    gl, gr = pan(p)
    idx = (np.arange(n) + int(t0 * SR)) % N
    out[0, idx] += sig * gl
    out[1, idx] += sig * gr


def glasshouse_tail(rng, dry):
    n = int(1.6 * SR)
    tt = np.arange(n) / SR
    wet = np.zeros_like(dry)
    for ch in (0, 1):
        ir = rng.normal(0.0, 1.0, n) * np.exp(-tt / 0.38)
        ir = fft_band(ir, 300.0, 9000.0)        # bright glass room, no boom
        ir[: int(0.018 * SR)] = 0.0
        ir /= np.sqrt(np.sum(ir ** 2))
        wet[ch] = np.real(np.fft.ifft(np.fft.fft(dry[ch]) * np.fft.fft(ir, N)))
    return wet


def write(path, st):
    pcm = np.clip(st.T * 32767.0, -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def main():
    rng = np.random.default_rng(SEED)
    out = np.zeros((2, N))
    cicada_bed(rng, out)
    for f0, level, p in ((4100.0, 0.060, -0.7), (4600.0, 0.045, 0.5), (3800.0, 0.035, -0.2), (4900.0, 0.030, 0.85),
                         (4350.0, 0.025, 0.1)):
        cricket(rng, out, f0, level, p)
    tree_cricket(rng, out, 2850.0, 0.011, -0.45)
    tree_cricket(rng, out, 3150.0, 0.009, 0.6)
    t = rng.uniform(4.0, 12.0)
    while t < LOOP:
        fly(rng, out, t, rng.uniform(0.006, 0.012))
        t += rng.uniform(14.0, 28.0)
    wet = glasshouse_tail(rng, out)
    mix = out * 0.85 + wet * 0.45
    mix *= 0.35 / np.max(np.abs(mix))                  # about -9 dBFS peak: a quiet bed layer
    os.makedirs(OUT_DIR, exist_ok=True)
    write(OUT_DIR + NAME + ".wav", mix)
    write(OUT_DIR + NAME + "_preview3x.wav", np.concatenate([mix, mix, mix], axis=1))
    seam = np.abs(mix[:, 0] - mix[:, -1]).max()
    step = np.abs(np.diff(mix, axis=1)).max()
    rms = np.sqrt(np.mean(mix ** 2))
    print("wrote %s %.0f s stereo; peak %.3f rms %.4f (%.1f dBFS); seam jump %.4f vs largest step %.4f" % (
        OUT_DIR + NAME + ".wav", LOOP, np.max(np.abs(mix)), rms, 20 * np.log10(rms), seam, step))


if __name__ == "__main__":
    main()
