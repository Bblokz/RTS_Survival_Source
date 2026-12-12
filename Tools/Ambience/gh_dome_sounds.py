"""SK_Greenhouse "Living hothouse" bed + "Dome settles + breathes" loops (owner picks 2026-12-11), synthesized offline.

    python gh_dome_sounds.py      (run gh_insect_loop.py first: the bed starts from the insect loop)

Writes to Saved/SkirmishMaps/Greenhouse/audio/:
  S_GH_Hothouse_Bed_Loop.wav   64 s stereo: the insect loop + slow drips from the roof glass round the room + a faint
                               far steam breath (the boiler house). 2D bed of DA_Ambience_Greenhouse.
  S_GH_DomeGlass_Loop.wav      89 s mono: the dome glass settling in the warmth: sparse thermal ticks and pings,
                               now and then a pane creaking in its frame. Spot sound on the dome ribs.
  S_GH_RootBreath_Loop.wav     48 s mono: the specimen root breathing: four slow deep swells (12 s), air drawn through
                               soil, a soft wet creak at the top of each breath. Spot sound at the root.
  *_preview3x.wav              each loop three times in a row, to hear the seam.
Every loop is seamless: events are indexed circularly and the reverb tail is a circular convolution.
"""
import os
import wave

import numpy as np

import gh_insect_loop as GI

SR = 48000
OUT = GI.OUT_DIR
SEED = 20261212


def read(path):
    with wave.open(path, "rb") as w:
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float64) / 32768.0
        return x.reshape(-1, w.getnchannels()).T


def write(name, x, peak):
    x = np.atleast_2d(x)
    x = x / (np.abs(x).max() + 1e-12) * peak
    for suffix, data in (("", x), ("_preview3x", np.concatenate([x, x, x], axis=1))):
        with wave.open(OUT + name + suffix + ".wav", "wb") as w:
            w.setnchannels(data.shape[0])
            w.setsampwidth(2)
            w.setframerate(SR)
            w.writeframes((data.T * 32767.0).astype("<i2").tobytes())
    seam = np.abs(x[:, 0] - x[:, -1]).max()
    step = np.abs(np.diff(x, axis=1)).max()
    rms = np.sqrt((x ** 2).mean())
    print("wrote %s %.0f s %dch rms %.1f dBFS seam %.4f vs step %.4f" % (
        name, x.shape[1] / SR, x.shape[0], 20 * np.log10(rms), seam, step))


def circ_add(buf, sig, start):
    n = buf.shape[-1]
    idx = (start + np.arange(sig.shape[-1])) % n
    np.add.at(buf, (Ellipsis, idx), sig) if buf.ndim == 1 else None
    if buf.ndim == 2:
        for c in range(buf.shape[0]):
            np.add.at(buf[c], idx, sig[c])


def circ_conv(x, ir):
    n = x.shape[-1]
    return np.real(np.fft.ifft(np.fft.fft(x, n) * np.fft.fft(ir, n)))


def band(x, lo, hi, slope=4.0):
    return GI.fft_band(x, lo, hi, slope)


def ir(rng, seconds, decay, lo, hi):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    r = rng.normal(0.0, 1.0, n) * np.exp(-t / decay)
    r = band(r, lo, hi)
    r[: int(0.015 * SR)] = 0.0
    return r / np.abs(r).max()


# ------------------------------------------------------------------------------------------------------------ the bed
def drop(rng, f0, level):
    """One drip into a shallow tray: a short falling sine bubble plus a tick."""
    n = int(0.12 * SR)
    t = np.arange(n) / SR
    f = f0 * (1.0 + 0.9 * np.exp(-t / 0.012))
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.028)
    k = int(0.003 * SR)
    s[:k] += rng.normal(0.0, 1.0, k) * np.exp(-np.arange(k) / (0.0006 * SR)) * 0.4
    return s * level


def bed(rng):
    insects = read(OUT + GI.NAME + ".wav")
    n = insects.shape[1]
    drips = np.zeros((2, n))
    # six drip points round the room, each with its own slow rhythm (period divides the loop -> seamless)
    for k in range(6):
        period = 64.0 / rng.integers(9, 26)
        p = rng.uniform(0.1, 0.9)
        gl, gr = np.cos(p * np.pi / 2), np.sin(p * np.pi / 2)
        f0 = rng.uniform(900.0, 1900.0)
        level = rng.uniform(0.35, 1.0)
        t = rng.uniform(0.0, period)
        while t < 64.0:
            if rng.random() < 0.8:      # an occasional missed drop keeps it from ticking like a clock
                s = drop(rng, f0 * rng.uniform(0.96, 1.04), level * rng.uniform(0.7, 1.0))
                circ_add(drips, np.vstack([s * gl, s * gr]), int((t + rng.normal(0.0, 0.03)) * SR) % n)
            t += period
    room = ir(rng, 1.8, 0.45, 400.0, 7000.0)
    drips = drips * 0.6 + np.vstack([circ_conv(drips[0], room), circ_conv(drips[1], room * 0.95)]) * 0.04
    # far steam: soft low hiss breathing out every 16 s (4 per loop) from the boiler house side (east)
    tt = np.arange(n) / SR
    env = np.clip(np.sin(2 * np.pi * tt / 16.0 - 1.2), 0.0, None) ** 3
    hiss = band(rng.normal(0.0, 1.0, n), 250.0, 1800.0) * env
    steam = np.vstack([hiss * 0.55, hiss * 0.85])
    ins = insects / (np.abs(insects).max() + 1e-12)
    d = drips / (np.abs(drips).max() + 1e-12)
    s = steam / (np.abs(steam).max() + 1e-12)
    return ins * 1.0 + d * 0.28 + s * 0.05


# ------------------------------------------------------------------------------------------------------- dome glass
def tick(rng, f0, level):
    """A thermal tick in a big pane: a click plus a few inharmonic ringing partials."""
    n = int(0.45 * SR)
    t = np.arange(n) / SR
    s = np.zeros(n)
    for ratio, amp, dec in ((1.0, 1.0, 0.09), (2.32, 0.55, 0.05), (4.25, 0.3, 0.03), (6.8, 0.15, 0.02)):
        s += amp * np.sin(2 * np.pi * f0 * ratio * t + rng.uniform(0, 6.28)) * np.exp(-t / dec)
    k = int(0.002 * SR)
    s[:k] += rng.normal(0.0, 1.0, k) * 0.8
    return s * level


def creak(rng, level):
    """A pane shifting in its frame: a slow stick-slip train with a resonant glass body."""
    dur = rng.uniform(0.6, 1.4)
    n = int(dur * SR)
    t = np.arange(n) / SR
    rate = rng.uniform(28.0, 60.0) * (1.0 + 0.4 * np.sin(np.pi * t / dur))
    phase = np.cumsum(rate) / SR
    pulses = (np.diff(np.floor(phase), prepend=0.0) > 0).astype(float) * rng.uniform(0.5, 1.0, n)
    body = ir(rng, 0.08, 0.02, 1200.0, 4200.0)
    s = np.convolve(pulses, body)[:n] * np.sin(np.pi * t / dur) ** 2
    return s * level


def dome_glass(rng):
    n = int(89.0 * SR)
    out = np.zeros(n)
    t = rng.uniform(0.5, 3.0)
    while t < 89.0:
        r = rng.random()
        if r < 0.72:
            s = tick(rng, rng.uniform(1800.0, 4200.0), rng.uniform(0.25, 1.0))
        elif r < 0.9:       # a little run of ticks as one pane warms
            s = np.zeros(int(0.9 * SR))
            for j in range(rng.integers(2, 5)):
                p = tick(rng, rng.uniform(2200.0, 3600.0), rng.uniform(0.2, 0.6))
                a = int(rng.uniform(0.0, 0.45) * SR)
                s[a:a + len(p)] += p[: len(s) - a]
        else:
            s = creak(rng, rng.uniform(0.5, 0.9))
        circ_add(out, s, int(t * SR))
        t += rng.exponential(3.2) + 0.6
    hall = ir(rng, 2.6, 0.75, 500.0, 8000.0)
    return out + circ_conv(out, hall) * 0.06


# --------------------------------------------------------------------------------------------------------- root breath
def root_breath(rng):
    n = int(48.0 * SR)
    tt = np.arange(n) / SR
    ph = (tt % 12.0) / 12.0
    # in-breath 0..0.42 (rising), hold, long out-breath, short rest; smooth and periodic
    env = np.where(ph < 0.42, np.sin(np.pi / 2 * ph / 0.42) ** 2,
                   np.where(ph < 0.92, np.cos(np.pi / 2 * (ph - 0.42) / 0.5) ** 2, 0.0))
    env = circ_conv(env, np.hanning(int(0.4 * SR)) / np.hanning(int(0.4 * SR)).sum())
    low = band(rng.normal(0.0, 1.0, n), 35.0, 140.0, 6.0)
    air = band(rng.normal(0.0, 1.0, n), 180.0, 900.0, 4.0)
    drone = np.sin(2 * np.pi * 43.0 * tt) * 0.5 + np.sin(2 * np.pi * 64.5 * tt + 1.0) * 0.25   # 43 Hz x 48 s = whole cycles
    s = (low / np.abs(low).max() * 0.9 + air / np.abs(air).max() * 0.18 + drone * 0.35) * env
    # a soft wet creak near the top of each in-breath
    for b in range(4):
        c = creak(rng, 0.25)
        c = band(c, 200.0, 1400.0)
        circ_add(s, c, int((b * 12.0 + 12.0 * 0.38 + rng.uniform(-0.3, 0.3)) * SR))
    return s


def main():
    rng = np.random.default_rng(SEED)
    write("S_GH_Hothouse_Bed_Loop", bed(rng), 0.35)
    write("S_GH_DomeGlass_Loop", dome_glass(rng), 0.5)
    write("S_GH_RootBreath_Loop", root_breath(rng), 0.6)


if __name__ == "__main__":
    main()
