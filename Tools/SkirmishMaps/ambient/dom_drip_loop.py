"""Synthesizes the roof-drip loop for BP_DOM_RoofDrip: water drops falling into a puddle in a large stone room.

No drip recording exists in the project, so the drops are made: each is a short resonant "plink" (a bubble whose pitch
rises quickly, Minnaert-style) with a tiny impact tick, from two drip points with their own rhythm (like the two drip
cards of the BP). A soft stone-room tail is added by circular convolution, so the loop wraps without a seam.

    python dom_drip_loop.py      ->  Saved/SkirmishMaps/Domruine/audio/S_DOM_RoofDrip_Loop.wav (mono 48 kHz, 24 s)
"""
import os
import wave

import numpy as np

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/audio/S_DOM_RoofDrip_Loop.wav"
SR = 48000
LOOP = 24.0
SEED = 20261210
# (mean period s, jitter s, base pitch Hz, level): two drip points, like the BP's two drip cards
SOURCES = ((1.9, 0.35, 1150.0, 1.0), (2.7, 0.6, 1550.0, 0.75))


def plink(rng, f0, level):
    n = int(0.16 * SR)
    t = np.arange(n) / SR
    f_end = f0 * rng.uniform(1.6, 2.4)
    rise = rng.uniform(0.012, 0.03)
    freq = f0 + (f_end - f0) * (1.0 - np.exp(-t / rise))
    phase = 2.0 * np.pi * np.cumsum(freq) / SR
    env = (1.0 - np.exp(-t / 0.0015)) * np.exp(-t / rng.uniform(0.025, 0.05))
    tone = np.sin(phase) * env
    tick_n = int(0.004 * SR)
    tick = np.zeros(n)
    tick[:tick_n] = rng.normal(0.0, 1.0, tick_n) * np.exp(-np.arange(tick_n) / (0.0008 * SR)) * 0.35
    return (tone + tick) * level * rng.uniform(0.7, 1.0)


def room_ir(rng):
    n = int(1.4 * SR)
    t = np.arange(n) / SR
    ir = rng.normal(0.0, 1.0, n) * np.exp(-t / 0.32)
    # darker tail: one-pole low-pass
    out = np.zeros(n)
    a = 0.82
    acc = 0.0
    for i in range(n):
        acc = a * acc + (1.0 - a) * ir[i]
        out[i] = acc
    out[: int(0.012 * SR)] = 0.0              # pre-delay
    return out / np.sqrt(np.sum(out ** 2))


def main():
    rng = np.random.default_rng(SEED)
    n = int(LOOP * SR)
    dry = np.zeros(n)
    for period, jitter, f0, level in SOURCES:
        t = rng.uniform(0.0, period)
        while t < LOOP:
            p = plink(rng, f0 * rng.uniform(0.93, 1.07), level)
            i = int(t * SR)
            idx = (np.arange(len(p)) + i) % n          # wrap: seamless
            dry[idx] += p
            t += max(0.6, period + rng.normal(0.0, jitter))
    ir = room_ir(rng)
    wet = np.real(np.fft.ifft(np.fft.fft(dry) * np.fft.fft(ir, n)))   # circular: the tail wraps into the start
    mix = dry * 0.8 + wet * 0.55
    mix *= 0.5 / np.max(np.abs(mix))                    # -6 dBFS peak
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with wave.open(OUT, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((mix * 32767.0).astype("<i2").tobytes())
    print("wrote %s %.1f s, peak %.2f, rms %.3f" % (OUT, LOOP, np.max(np.abs(mix)), np.sqrt(np.mean(mix ** 2))))


if __name__ == "__main__":
    main()
