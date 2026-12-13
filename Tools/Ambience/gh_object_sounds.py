"""SK_Greenhouse object sounds (owner picks 2026-12-12: steam pipes, glass tanks, chimney moan), synthesized offline.

    python gh_object_sounds.py

Writes to Saved/SkirmishMaps/Greenhouse/audio/ (plus *_preview3x.wav, each loop three times, to hear the seam):
  S_GH_SteamPipe_Loop.wav      60 s mono: a soft hiss leaking at the joints, now and then a knock that runs down the
                               pipe (the knock, then two duller echoes further along), and thermal ticks.
  S_GH_TankDrip_Loop.wav       48 s mono: slow drips into the water of a glass tank, a small bubble now and then,
                               a faint glass ring.
  S_GH_TankDripCracked_Loop.wav 48 s mono: a cracked tank: faster drips, a thin trickle, more bubbles.
  S_GH_ChimneyMoan_Loop.wav    72 s mono: wind across the broken stove pipe: a low, slow moan that swells and sinks,
                               pitched down, with a soft rumble of air in the flue.
Every loop is seamless: events are indexed circularly, tails are circular convolutions and every tone and swell
completes whole cycles in the loop.
"""
import numpy as np

import gh_dome_sounds as D

SR = D.SR
SEED = 20261213
band = D.band


# ----------------------------------------------------------------------------------------------------------- steam pipe
def knock(rng, level):
    """A water-hammer knock in a cast-iron pipe: a thud plus low inharmonic ringing partials."""
    n = int(0.7 * SR)
    t = np.arange(n) / SR
    f0 = rng.uniform(150.0, 230.0)
    s = np.zeros(n)
    for ratio, amp, dec in ((1.0, 1.0, 0.12), (2.71, 0.6, 0.07), (5.2, 0.35, 0.04), (8.9, 0.18, 0.025)):
        s += amp * np.sin(2 * np.pi * f0 * ratio * t + rng.uniform(0, 6.28)) * np.exp(-t / dec)
    k = int(0.006 * SR)
    s[:k] += band(rng.normal(0.0, 1.0, k), 80.0, 1500.0) * 1.4
    return s * level


def travelling_knock(rng, level):
    """The knock and two duller, later copies: the pressure wave running on down the pipe."""
    first = knock(rng, level)
    out = np.zeros(len(first) + int(0.5 * SR))
    out[:len(first)] += first
    delay = 0.0
    for gain, top in ((0.45, 1600.0), (0.22, 900.0)):
        delay += rng.uniform(0.07, 0.16)
        echo = band(knock(rng, level * gain), 60.0, top)
        a = int(delay * SR)
        out[a:a + len(echo)] += echo[: len(out) - a]
    return out


def steam_pipe(rng):
    seconds = 60.0
    n = int(seconds * SR)
    tt = np.arange(n) / SR
    # leak hiss: breathing slowly (periods divide the loop) so it never sits as a flat noise floor
    swell = 0.65 + 0.2 * np.sin(2 * np.pi * tt / 20.0) + 0.15 * np.sin(2 * np.pi * tt / 7.5 + 1.3)
    hiss = band(rng.normal(0.0, 1.0, n), 1800.0, 9000.0) * swell
    hiss += band(rng.normal(0.0, 1.0, n), 300.0, 1200.0) * swell * 0.35
    hiss /= np.abs(hiss).max()
    events = np.zeros(n)
    t = rng.uniform(2.0, 6.0)
    while t < seconds - 0.5:
        if rng.random() < 0.55:
            s = travelling_knock(rng, rng.uniform(0.55, 1.0))
        else:     # a thermal tick of the metal as it warms
            s = D.tick(rng, rng.uniform(900.0, 1700.0), rng.uniform(0.15, 0.35))
        D.circ_add(events, s, int(t * SR))
        t += rng.uniform(5.0, 13.0)
    room = D.ir(rng, 1.6, 0.4, 150.0, 5000.0)
    events = events + D.circ_conv(events, room) * 0.05
    events /= np.abs(events).max()
    return hiss * 0.22 + events * 1.0


# ----------------------------------------------------------------------------------------------------------- glass tank
def bubble(rng, level):
    """A small cluster of air bubbles rising: short upward-gliding sines."""
    n = int(0.5 * SR)
    out = np.zeros(n)
    for _ in range(rng.integers(2, 5)):
        m = int(rng.uniform(0.03, 0.07) * SR)
        t = np.arange(m) / SR
        f0 = rng.uniform(350.0, 750.0)
        f = f0 * (1.0 + 2.5 * t)
        s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.sin(np.pi * t / t[-1]) * np.exp(-t / 0.03)
        a = int(rng.uniform(0.0, 0.35) * SR)
        out[a:a + m] += s[: n - a] * rng.uniform(0.5, 1.0)
    return out * level


def glass_ring(rng, level):
    """A faint ring of the tank wall: a drop landing on the rim."""
    return D.tick(rng, rng.uniform(2400.0, 3400.0), level)


def tank(rng, seconds, drip_points, cracked):
    n = int(seconds * SR)
    out = np.zeros(n)
    for _ in range(drip_points):
        # each drip point keeps its own rhythm; the period divides the loop, so the loop stays seamless
        period = seconds / rng.integers(8, 16) if not cracked else seconds / rng.integers(26, 46)
        f0 = rng.uniform(800.0, 1500.0)
        level = rng.uniform(0.5, 1.0)
        t = rng.uniform(0.0, period)
        while t < seconds:
            if rng.random() < 0.85:
                s = D.drop(rng, f0 * rng.uniform(0.95, 1.05), level * rng.uniform(0.7, 1.0))
                D.circ_add(out, s, int((t + rng.normal(0.0, 0.04)) * SR) % n)
            t += period
    t = rng.uniform(1.0, 6.0)
    bubble_gap = (5.0, 12.0) if cracked else (14.0, 26.0)
    while t < seconds - 0.5:
        D.circ_add(out, bubble(rng, rng.uniform(0.35, 0.7)), int(t * SR))
        if rng.random() < 0.3:
            D.circ_add(out, glass_ring(rng, 0.12), int((t + 0.2) * SR) % n)
        t += rng.uniform(*bubble_gap)
    if cracked:     # a thin trickle down the crack, wavering slowly (whole cycles in the loop)
        tt = np.arange(n) / SR
        waver = 0.6 + 0.4 * np.sin(2 * np.pi * tt / (seconds / 4)) * np.sin(2 * np.pi * tt / (seconds / 7))
        trickle = band(rng.normal(0.0, 1.0, n), 1500.0, 6000.0) * waver
        out = out / (np.abs(out).max() + 1e-12) + trickle / np.abs(trickle).max() * 0.08
    body = D.ir(rng, 0.9, 0.18, 500.0, 6000.0)       # inside the glass: a small, bright box
    return out + D.circ_conv(out, body) * 0.08


# --------------------------------------------------------------------------------------------------------- chimney moan
def chimney_moan(rng):
    seconds = 72.0
    n = int(seconds * SR)
    tt = np.arange(n) / SR
    # three moans per loop (24 s), each a slow swell; a soft rest between them
    ph = (tt % 24.0) / 24.0
    env = np.where(ph < 0.7, np.sin(np.pi * ph / 0.7) ** 2, 0.0)
    env = D.circ_conv(env, np.hanning(int(0.8 * SR)) / np.hanning(int(0.8 * SR)).sum())
    # the tone: a pipe resonance near 58 Hz with harmonics; its pitch sags a little through each moan.
    # The phase is closed at the seam below, so the tone joins without a click.
    base = 58.0
    glide = 1.0 + 0.035 * np.sin(2 * np.pi * tt / 24.0 - 1.4)
    phase = 2 * np.pi * np.cumsum(base * glide) / SR
    phase -= (phase[-1] - np.round(phase[-1] / (2 * np.pi)) * 2 * np.pi) * tt / seconds   # close the phase at the seam
    tone = np.sin(phase) + 0.45 * np.sin(2 * phase + 0.7) + 0.2 * np.sin(3 * phase + 1.9) + 0.08 * np.sin(5 * phase)
    # breathy part: air through the flue, band-passed round the tone's first formants
    air = band(rng.normal(0.0, 1.0, n), 70.0, 320.0, 5.0)
    air /= np.abs(air).max()
    rumble = band(rng.normal(0.0, 1.0, n), 20.0, 70.0, 6.0)
    rumble /= np.abs(rumble).max()
    s = (tone * 0.6 + air * 0.55) * env + rumble * 0.18 * (0.5 + 0.5 * env)
    flue = D.ir(rng, 2.2, 0.6, 60.0, 1200.0)
    return s + D.circ_conv(s, flue) * 0.08


def main():
    rng = np.random.default_rng(SEED)
    D.write("S_GH_SteamPipe_Loop", steam_pipe(rng), 0.5)
    D.write("S_GH_TankDrip_Loop", tank(rng, 48.0, 2, False), 0.45)
    D.write("S_GH_TankDripCracked_Loop", tank(rng, 48.0, 3, True), 0.45)
    D.write("S_GH_ChimneyMoan_Loop", chimney_moan(rng), 0.55)


if __name__ == "__main__":
    main()
