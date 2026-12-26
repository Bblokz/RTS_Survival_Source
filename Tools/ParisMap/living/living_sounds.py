"""Sound loops of the Paris living objects, synthesized from the same motion curves as the vertex shader.

    python living_sounds.py      ->  Saved/Paris/living/audio/S_ParisLiving_<Name>.wav (mono, 48 kHz, 24 s, seamless)
                                     + preview/<Name>_x2.wav (the loop twice, to hear the seam) and audio_report.json

Every loop is exactly living_motion.LOOP seconds. Events sit where the motion puts them: a hinge squeaks while it turns, a
shutter bangs when it is thrown shut, a bubble pops when its dome bursts. All writes are circular, so there is no seam.
No recordings, no downloads: numpy only.
"""
import json
import os
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import living_motion as M

SR = 48000
N = int(M.LOOP * SR)
T = np.arange(N) / SR
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/audio/"
TAU = 2 * np.pi


# ---- tools --------------------------------------------------------------------------------------------------------------
def band(x, lo, hi, slope=4.0):
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** (2 * slope)) / np.sqrt(1 + (f / hi) ** (2 * slope))
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))


def conv(x, ir):
    return np.fft.irfft(np.fft.rfft(x, N) * np.fft.rfft(ir, N), N)


def add(buf, sig, at):
    np.add.at(buf, (int(at * SR) + np.arange(len(sig))) % N, sig)


def unit(x):
    return x / (np.abs(x).max() + 1e-12)


def noise(rng, lo, hi, n=N):
    return unit(band(rng.normal(0, 1, n), lo, hi))


def modes(freqs, decays, amps, rng, seconds=1.5):
    t = np.arange(int(seconds * SR)) / SR
    return sum(a * np.sin(TAU * f * t + rng.uniform(0, TAU)) * np.exp(-t / d) for f, d, a in zip(freqs, decays, amps))


def room(rng, seconds, decay, lo, hi, pre=0.012):
    n = int(seconds * SR)
    r = band(rng.normal(0, 1, n) * np.exp(-np.arange(n) / SR / decay), lo, hi)
    r[:int(pre * SR)] = 0
    return r / np.sqrt((r ** 2).sum())


def speed(curve):
    """|d/dt| of a loop curve, 0..1."""
    return np.abs(unit(np.gradient(np.concatenate([curve[-2:], curve, curve[:2]]))[2:-2]))


def peaks(curve):
    """(second, height) of the local maxima of |curve|."""
    a = np.abs(curve)
    k = np.where((a > np.roll(a, 1)) & (a >= np.roll(a, -1)))[0]
    return [(i / SR, a[i]) for i in k]


def friction(rng, vel, rate, body, power=1.4, floor=0.10):
    """Stick-slip: a train of small jerks, faster and louder with the speed of the hinge, ringing in `body`."""
    v = np.clip((vel - floor) / (1 - floor), 0, 1)
    phase = np.cumsum(rate[0] + (rate[1] - rate[0]) * v + 5 * band(rng.normal(0, 60, N), 0.4, 9)) / SR
    hits = (np.diff(np.floor(phase), prepend=0) > 0) * rng.uniform(0.35, 1.0, N)
    return unit(conv(hits * v ** power, body))


def tap(rng, freqs, decay, level, click=0.6, seconds=0.6):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    s = sum(np.sin(TAU * f * t + rng.uniform(0, 6)) * np.exp(-t / (decay * (freqs[0] / f) ** 0.6)) / (k + 1) for k, f in enumerate(freqs))
    c = int(0.004 * SR)
    s[:c] += rng.normal(0, 1, c) * click
    a = int(0.0012 * SR)
    s[:a] *= np.linspace(0, 1, a)                             # no hard step, also not at the loop point
    return s * level


def puff(rng, lo, hi, attack, decay, level, seconds=0.5):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    return unit(band(rng.normal(0, 1, n), lo, hi)) * (1 - np.exp(-t / attack)) * np.exp(-t / decay) * level


# ---- the loops ----------------------------------------------------------------------------------------------------------
def tower_girder(rng):
    a = M.swing(np, T, 4, 0.0)
    v = speed(a)
    steel = modes((58, 91, 143, 226, 351, 540), (0.55, 0.5, 0.42, 0.33, 0.25, 0.18), (0.7, 1, 0.9, 0.7, 0.4, 0.2), rng)
    s = friction(rng, v, (9, 34), steel, 1.2, 0.18)
    s += 0.30 * friction(rng, v, (22, 70), modes((410, 660, 1090), (0.2, 0.16, 0.1), (1, 0.7, 0.4), rng), 2.4, 0.45)
    for t, h in peaks(a):                                     # the cables take the load at the end of a swing
        if h > 0.35:
            add(s, tap(rng, (196, 471, 830, 1370), 0.35, 0.30 * h, 0.2, 1.2), t + 0.05)
    s += 0.16 * noise(rng, 110, 420) * (0.65 + 0.35 * np.sin(2 * TAU * T / M.LOOP))
    return s + 0.35 * conv(s, room(rng, 2.6, 0.7, 60, 2500))


def awning(rng):
    c = M.cloth(np, T, 11, 2.2)
    v = speed(c)
    s = 0.34 * noise(rng, 260, 2300) * v ** 1.3
    turn = unit(np.gradient(np.gradient(c)))                  # cloth snaps where it turns round hardest
    for t, h in peaks(turn):
        if h > 0.22:
            add(s, puff(rng, 170, 1900, 0.004, 0.05 + 0.03 * rng.random(), 0.75 * h ** 1.2), t)
            add(s, puff(rng, 60, 210, 0.008, 0.07, 0.65 * h ** 1.4), t)
    s += 0.10 * friction(rng, speed(M.swing(np, T, 5, 1.0)), (14, 40), modes((330, 540, 910), (0.09, 0.07, 0.05), (1, 0.6, 0.4), rng), 2.0, 0.4)
    return s


def creep(t):
    keys, v = M.CREEP_KEYS, np.zeros_like(t)
    for (_a, k0), (at, k1) in zip(keys[:-1], keys[1:]):
        q = np.clip((t - at) / M.SLIP, 0, 1)
        v += (k1 - k0) * q * q * (3 - 2 * q)
    return v


def carousel(rng):
    p = creep(T)
    v = speed(p)
    s = 0.75 * friction(rng, v, (16, 62), modes((187, 298, 466, 742, 1130), (0.3, 0.24, 0.17, 0.11, 0.07), (0.8, 1, 0.8, 0.5, 0.25), rng), 1.0, 0.03)
    s += 0.45 * friction(rng, v, (11, 26), modes((74, 118, 171), (0.16, 0.13, 0.1), (1, 0.8, 0.5), rng), 0.9, 0.05)
    for at, _k in M.CREEP_KEYS[1:]:
        add(s, tap(rng, (92, 171, 303, 560), 0.12, 0.55, 0.3), at + M.SLIP * 0.93)
    # the drum of the barrel organ turns with the deck: a pin plucks a pipe whenever the deck passes it, both ways
    tune = (659.3, 784.0, 987.8, 880.0, 784.0, 659.3, 587.3, 659.3, 493.9, 587.3, 659.3)
    organ = np.zeros(N)
    for k, f in enumerate(tune):
        mark = 0.04 + 0.092 * k
        for i in np.where((p[:-1] - mark) * (p[1:] - mark) < 0)[0]:
            n = int(0.85 * SR)
            t = np.arange(n) / SR
            f1 = f * 0.5 * (0.985 + 0.02 * rng.random())
            wob = np.cumsum(f1 * (1 - 0.035 * (t / 0.85) ** 2 + 0.006 * np.sin(TAU * 5.3 * t))) / SR
            env = (1 - np.exp(-t / 0.05)) * np.exp(-t / 0.28)
            note = (np.sin(TAU * wob) + 0.42 * np.sin(TAU * 2 * wob) + 0.2 * np.sin(TAU * 3 * wob)) * env
            add(organ, note + 0.10 * puff(rng, 700, 3500, 0.03, 0.2, 1.0, 0.85), i / SR)
    s = unit(s) + 0.34 * unit(organ)
    return s + 0.25 * conv(s, room(rng, 1.8, 0.45, 150, 4000))


def lamp(rng):
    a, b = M.swing(np, T, 12, 0.0), M.swing(np, T, 9, 2.1)
    s = friction(rng, speed(a), (55, 120), modes((1180, 1870, 2790), (0.035, 0.028, 0.02), (1, 0.7, 0.4), rng), 1.8, 0.35)
    s += 0.8 * friction(rng, speed(b), (38, 90), modes((840, 1390, 2210), (0.045, 0.035, 0.025), (1, 0.7, 0.4), rng), 1.8, 0.35)
    for t, h in peaks(b):                                     # loose panes tick in the broken lantern
        if h > 0.42:
            add(s, tap(rng, (2650 * rng.uniform(0.94, 1.06), 4120, 6010), 0.09, 0.42 * h, 0.15), t)
    return s + 0.12 * noise(rng, 250, 900) * (0.6 + 0.4 * np.sin(2 * TAU * T / M.LOOP))


def metro_sign(rng):
    a = M.swing(np, T, 9, 0.0)
    v = speed(a)
    up = np.clip(np.sign(np.gradient(a)), 0, 1)
    up = conv(up, np.hanning(2400) / np.hanning(2400).sum())
    s = up * friction(rng, v, (48, 135), modes((610, 1010, 1640, 2380), (0.07, 0.06, 0.04, 0.03), (1, 0.9, 0.6, 0.3), rng), 1.5, 0.22)
    s += (1 - up) * 0.85 * friction(rng, v, (34, 96), modes((455, 760, 1290, 1910), (0.08, 0.06, 0.05, 0.03), (1, 0.9, 0.6, 0.3), rng), 1.5, 0.22)
    for t, h in peaks(a):                                     # the sheet booms softly as it turns round
        if h > 0.3:
            add(s, tap(rng, (128, 214, 377), 0.16, 0.28 * h, 0.15), t)
    return s + 0.16 * conv(s, room(rng, 1.2, 0.3, 200, 5000))


def flag_loop(rng):
    c = M.flag(np, T, 15, 0.0)
    v = speed(c)
    s = 0.30 * noise(rng, 420, 3600) * v ** 1.2
    turn = unit(np.gradient(np.gradient(c)))
    for t, h in peaks(turn):
        if h > 0.25:
            add(s, puff(rng, 320, 3300, 0.003, 0.032, 0.8 * h ** 1.3, 0.3), t)
            add(s, puff(rng, 110, 330, 0.006, 0.05, 0.35 * h ** 1.3, 0.3), t)
    for t, h in peaks(M.swing(np, T, 7, 0.6)):                # the rope end knocks on the steel pole
        if h > 0.62:
            add(s, tap(rng, (1320, 2870, 4790), 0.14, 0.22, 0.2), t)
    return s


def vent_fan(rng):
    turn = 11 * T / M.LOOP + 0.2 * np.sin(11 * TAU * T / M.LOOP) / TAU
    blades = 0.5 + 0.5 * np.cos(TAU * 5 * turn)
    s = 0.60 * noise(rng, 90, 620) * (0.35 + 0.65 * blades ** 2)
    s += 0.13 * noise(rng, 700, 2600) * (0.3 + 0.7 * blades ** 3)
    for f, g in ((50, 0.17), (100, 0.13), (150, 0.05), (200, 0.03)):
        s += g * np.sin(TAU * f * T) * (0.9 + 0.1 * np.sin(TAU * 11 * T / M.LOOP))
    for k in range(11):                                       # worn bearing: a knock and a dry scrape once a turn
        i = np.searchsorted(turn, k + 0.18) / SR
        add(s, tap(rng, (142, 251, 433, 790), 0.07, 0.42 * rng.uniform(0.8, 1.05), 0.25), i)
        add(s, puff(rng, 900, 3000, 0.05, 0.13, 0.16, 0.6), i + 0.16)
    return s


def pump(rng):
    n, half = 6, M.LOOP / 12
    s = np.zeros(N)
    for f, g in ((50, 0.10), (100, 0.09), (150, 0.04)):
        s += g * np.sin(TAU * f * T)
    for k in range(2 * n):                                    # the beam turns over at every half stroke
        t = k * half
        add(s, tap(rng, (98, 187, 342, 655, 1120) if k % 2 else (112, 205, 371, 610, 1240), 0.10, 0.75, 0.5), t)
        add(s, tap(rng, (640, 1130, 1980), 0.05, 0.22, 0.4), t + 0.09)
        m = int(1.7 * SR)                                     # wet hiss: air and fluid pressed through the valve
        q = np.arange(m) / m
        gurgle = 0.55 + 0.45 * np.clip(np.sin(TAU * (9 * q + 2.2 * np.sin(TAU * 1.7 * q))), -1, 1) * band(rng.normal(0, 14, m), 3, 40)
        hiss = unit(band(rng.normal(0, 1, m), 750, 5200)) * np.clip(np.sin(np.pi * q), 0, 1) ** 1.3 * np.clip(gurgle, 0.1, 1.5)
        add(s, 0.42 * hiss, t + 0.18)
        for _ in range(7):                                    # the glass gulps
            f0 = rng.uniform(170, 420)
            b = np.arange(int(rng.uniform(0.05, 0.10) * SR)) / SR
            add(s, 0.17 * np.sin(TAU * np.cumsum(f0 * (1 + 5 * b)) / SR) * np.clip(np.sin(np.pi * b / b[-1]), 0, 1) ** 0.8, t + rng.uniform(0.4, 1.7))
    return s + 0.10 * conv(s, room(rng, 0.8, 0.18, 200, 4000))


def sludge(rng):
    # radius (cm), cycles, phase: the spots of generate_paris_living.sludge()
    spots = [(40, 2, .05), (30, 3, .40), (26, 3, .72), (34, 2, .55), (20, 4, .15), (22, 4, .85), (18, 5, .30), (14, 5, .62), (12, 6, .10), (15, 5, .95), (10, 7, .45)]
    s = np.zeros(N)
    for r, cyc, ph in spots:
        for t in M.cycle_times(cyc, ph, M.BUBBLE_POP):
            f0, g = 4300.0 / r, (r / 40.0) ** 0.6
            n = int((0.07 + 0.0035 * r) * SR)
            b = np.arange(n) / SR
            blup = np.sin(TAU * np.cumsum(f0 * (1 + 1.4 * (b / b[-1]) ** 1.6)) / SR) * np.clip(np.sin(np.pi * b / b[-1]), 0, 1) ** 0.6 * np.exp(-b / (0.5 * b[-1]))
            add(s, 0.95 * g * blup, t)
            add(s, puff(rng, 280, 1700, 0.003, 0.02 + 0.0007 * r, 0.42 * g, 0.4), t + 0.004)
            if r > 24:                                        # a slow swallow after the big ones
                q = np.arange(int(0.34 * SR)) / SR
                add(s, 0.40 * g * np.sin(TAU * np.cumsum(f0 * 0.62 * (1 - 0.8 * q)) / SR) * np.sin(np.pi * q / q[-1]) ** 2, t + 0.12)
    ooze = noise(rng, 70, 380) * np.clip(band(rng.normal(0, 55, N), 0.2, 5), 0, 1.4)
    return s + 0.16 * ooze + 0.18 * conv(s, room(rng, 1.4, 0.35, 90, 1800))


def shutter(rng):
    s = np.zeros(N)
    c = (2 * T / M.LOOP + 0.20) % 1.0
    opening = np.where(c < M.SHUT_AT, np.sin(np.pi * np.clip(c / M.SHUT_AT, 0, 1)) ** 1.5, 0)
    wood = modes((420, 690, 1080, 1560), (0.06, 0.05, 0.035, 0.03), (1, 0.8, 0.5, 0.25), rng)
    s += 0.20 * friction(rng, opening * (0.5 + 0.5 * speed(np.sin(38 * c))), (18, 52), wood, 1.1, 0.05)
    s += 0.13 * friction(rng, speed(M.swing(np, T, 7, 1.0)), (26, 80), modes((760, 1240, 1980), (0.05, 0.04, 0.03), (1, 0.7, 0.4), rng), 1.8, 0.3)
    wait = np.pi / 70 * M.LOOP / 2                            # the bounce of the SLAM motion touches the frame at these steps
    for t in M.cycle_times(2, 0.20, M.SHUT_AT + M.SHUT_TIME):
        for k, g in enumerate((1.0, 0.34, 0.13)):
            add(s, tap(rng, (86, 158, 287, 495, 880), 0.075, 0.95 * g, 1.0), t + k * wait)
            add(s, puff(rng, 500, 4200, 0.001, 0.03, 0.55 * g, 0.3), t + k * wait)
            for j in range(4):                                # loose slats
                add(s, tap(rng, (rng.uniform(900, 1500), 2100), 0.02, 0.14 * g * rng.random(), 0.8, 0.2), t + k * wait + 0.03 + 0.035 * j)
    return s + 0.22 * conv(s, room(rng, 1.6, 0.4, 120, 4200))


def stop_bell(rng):
    a = M.swing(np, T, 10, 0.0)
    s = np.zeros(N)
    f0 = 587.0
    for t, h in peaks(a):                                     # the clapper reaches the rim only on the big swings
        if h > 0.52:
            q = np.arange(int(5.0 * SR)) / SR
            ring = sum(g * np.sin(TAU * f0 * r * (1 + 0.0007 * k) * q + k) * np.exp(-q / d) for k, (r, g, d) in enumerate(
                ((0.5, 0.35, 1.9), (1.0, 0.8, 1.4), (1.187, 0.6, 1.05), (1.506, 0.35, 0.7), (2.0, 0.9, 0.85), (2.514, 0.35, 0.45), (3.01, 0.3, 0.3), (4.1, 0.2, 0.16))))
            add(s, ring * (1 - np.exp(-q / 0.0015)) * ((h - 0.40) / 0.6) ** 1.3 * 0.5, t)
    s = unit(s) + 0.10 * friction(rng, speed(a), (45, 110), modes((980, 1540), (0.04, 0.03), (1, 0.6), rng), 2.0, 0.4)
    return s + 0.25 * conv(s, room(rng, 2.4, 0.6, 200, 4000))


def pigeons(rng):
    s = np.zeros(N)

    def coo(at, f0, level):
        t0 = at
        for dur, lift, gain in ((0.24, 1.0, 0.7), (0.52, 1.16, 1.0), (0.20, 1.05, 0.6), (0.40, 0.94, 0.75)):
            q = np.arange(int(dur * SR)) / SR
            f = f0 * lift * (1 + 0.05 * np.sin(np.pi * q / dur))
            tone = np.sin(TAU * np.cumsum(f) / SR) + 0.22 * np.sin(2 * TAU * np.cumsum(f) / SR)
            roll = 0.62 + 0.38 * np.sin(TAU * 24 * q + rng.uniform(0, 6))
            env = np.clip(np.sin(np.pi * q / dur), 0, 1) ** 0.7
            add(s, (tone * roll + 0.10 * unit(band(rng.normal(0, 1, len(q)), 250, 1400))) * env * gain * level, t0)
            t0 += dur + 0.05
    for at, f0, level in ((0.9, 342, 0.9), (3.4, 385, 0.55), (7.7, 328, 0.8), (9.8, 390, 0.6), (13.2, 351, 1.0), (17.0, 372, 0.5), (18.9, 335, 0.85), (22.1, 361, 0.6)):
        coo(at, f0, level)
    for at, beats, level in ((5.6, 7, 0.5), (15.8, 11, 0.7)):                      # one shuffles, one resettles with a clatter
        for k in range(beats):
            add(s, puff(rng, 420, 3400, 0.006, 0.022, level * (0.5 + 0.5 * np.sin(np.pi * (k + 1) / (beats + 1))), 0.15), at + k * 0.082)
    for t in rng.uniform(0, M.LOOP, 16):                                           # claws on zinc
        add(s, tap(rng, (2100 * rng.uniform(0.9, 1.1), 3900), 0.012, 0.07, 0.6, 0.1), t)
    return s + 0.15 * conv(s, room(rng, 1.2, 0.3, 200, 3500))


# name: (maker, target loudness in dBFS over the louder half of the loop); the shutter is two bangs in near silence
LOOPS = {"TowerGirder": (tower_girder, -19), "Awning": (awning, -21), "Carousel": (carousel, -20), "Lamp": (lamp, -24), "MetroSign": (metro_sign, -22),
         "Flag": (flag_loop, -23), "VentFan": (vent_fan, -21), "Pump": (pump, -20), "Sludge": (sludge, -20), "Shutter": (shutter, -31),
         "StopBell": (stop_bell, -22), "Pigeons": (pigeons, -23)}
PEAK = -2.0


def loud(x):
    """RMS of the loudest half of the 0.1 s blocks: what the ear takes as the level of a loop with pauses."""
    e = np.sort((x[: N // 4800 * 4800].reshape(-1, 4800) ** 2).mean(axis=1))
    return 10 * np.log10(e[len(e) // 2:].mean() + 1e-12)


def write(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(np.round(np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


def main():
    os.makedirs(OUT + "preview", exist_ok=True)
    report = {}
    for k, (name, (maker, target)) in enumerate(LOOPS.items()):
        if len(sys.argv) > 1 and name not in sys.argv[1:]:
            continue
        x = maker(np.random.default_rng(1944 + k))
        x = band(x - x.mean(), 38, 14000, 3)
        x *= 10 ** ((target - loud(x)) / 20)
        limit = 10 ** (PEAK / 20)
        over = np.abs(x).max() / limit
        if over > 1:                                          # soft knee above 60 % of the limit; no pumping, no hard clip
            knee = 0.6 * limit
            a = np.abs(x)
            x = np.where(a > knee, np.sign(x) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), x)
        write(OUT + "S_ParisLiving_%s.wav" % name, x)
        write(OUT + "preview/%s_x2.wav" % name, np.concatenate([x, x]))
        step = np.abs(np.diff(x))
        ring = np.concatenate([x[-2400:], x[:2400]])
        around = 20 * np.log10(np.sqrt((ring[:2400] ** 2).mean()) / np.sqrt((ring[2400:] ** 2).mean()) + 1e-9)
        report[name] = dict(seconds=len(x) / SR, peak_db=round(float(20 * np.log10(np.abs(x).max())), 1), loud_db=round(loud(x), 1), rms_db=round(20 * np.log10(np.sqrt((x ** 2).mean())), 1),
                            seam_step=round(abs(float(x[0] - x[-1])), 4), step_p99=round(float(np.percentile(step, 99)), 4), level_across_seam_db=round(float(around), 1), limited_by_db=round(20 * np.log10(max(over, 1)), 1))
        print("%-12s %s" % (name, report[name]))
    if len(sys.argv) == 1:
        json.dump(report, open(OUT + "audio_report.json", "w"), indent=1)


if __name__ == "__main__":
    main()
