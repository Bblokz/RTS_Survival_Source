"""Sound loops of the Warsaw riverside objects, synthesized from the same motion curves as the vertex shader.

    python lrv_sounds.py [Name ...]  ->  Saved/Warsaw/living_river/audio/S_WAR_LRV_<Name>.wav (mono, 48 kHz, 24 s, seamless)
                                          + preview/<Name>_x2.wav (the loop twice, to hear the seam) and audio_report.json

Every loop is exactly lrv_motion.LOOP seconds and all writes are circular, so there is no seam. The cycles and phases below are
those of generate_warsaw_living_river.py. No recordings, no downloads: numpy only. The synthesis tools (modes, friction, tap, puff,
room) are imported from the Paris living set.
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "ParisMap", "living")]
import lrv_motion as M                                                                     # noqa: E402
from living_sounds import (N, SR, T, TAU, add, band, conv, friction, loud, modes, noise, peaks, puff, room, speed, tap, unit, write)  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/audio/"
PEAK = -2.0


def rattle(rng, s, at, count, spread, freqs, level):
    """A handful of small loose hits after `at`: chain links, slats, glass."""
    for _ in range(count):
        add(s, tap(rng, tuple(f * rng.uniform(0.9, 1.12) for f in freqs), 0.05, level * rng.uniform(0.3, 1.0), 0.4, 0.25), at + spread * rng.random() ** 1.4)


def canvas(rng, curve, level, lo=150, hi=1700, threshold=0.22):
    """Cloth: air while it moves, a snap where it turns round hardest."""
    s = 0.32 * noise(rng, lo * 1.4, hi * 1.3) * speed(curve) ** 1.3
    for t, h in peaks(unit(np.gradient(np.gradient(curve)))):
        if h > threshold:
            add(s, puff(rng, lo, hi, 0.004, 0.05 + 0.03 * rng.random(), 0.75 * h ** 1.2), t)
            add(s, puff(rng, 55, 200, 0.008, 0.08, 0.6 * h ** 1.4), t)
    return level * s


def slam_hits(n, phase):
    """(second, strength) of the shut and its bounces."""
    wait = np.pi / M.BOUNCE * M.LOOP / n
    return [(t + k * wait, g) for t in M.cycle_times(n, phase, M.SHUT_AT + M.SHUT_TIME) for k, g in enumerate((1.0, 0.34, 0.13))]


# ---- river -----------------------------------------------------------------------------------------------------------------
def hatch_cover(rng):
    s = np.zeros(N)
    for t, g in slam_hits(4, 0.10):                           # a plank lid on an iron coaming over an empty hold
        add(s, tap(rng, (71, 118, 203, 344, 610), 0.16, 0.95 * g, 0.9, 1.2), t)
        add(s, puff(rng, 260, 2600, 0.001, 0.045, 0.5 * g, 0.3), t)
        rattle(rng, s, t + 0.02, int(9 * g), 0.35, (1650, 2720, 4100), 0.20 * g)
    o = M.slam_open(np, T, 4, 0.10)
    s += 0.16 * friction(rng, speed(o) * (o > 0.02), (12, 38), modes((290, 480, 770), (0.08, 0.06, 0.05), (1, 0.7, 0.4), rng), 1.5, 0.08)
    s += canvas(rng, M.flag(np, T, 15, 0.4), 0.16, 260, 2600)
    return s + 0.40 * conv(s, room(rng, 1.8, 0.42, 70, 900))


def gangway(rng):
    a = M.gust(np, T, 5, 0.0)
    v = speed(a)
    s = friction(rng, v, (8, 30), modes((132, 214, 371, 590, 905), (0.30, 0.24, 0.16, 0.1, 0.07), (1, 0.8, 0.6, 0.35, 0.2), rng), 1.2, 0.12)
    s += 0.42 * noise(rng, 500, 3200) * np.clip(v - 0.12, 0, 1) ** 1.2 * (0.7 + 0.3 * unit(band(rng.normal(0, 1, N), 3, 25)))     # the foot scrapes the sand
    for t, h in peaks(np.gradient(a)):
        if h > 0.4 * np.abs(np.gradient(a)).max():
            rattle(rng, s, t, 7, 0.5, (1180, 2130, 3300), 0.17)
    return s + 0.22 * conv(s, room(rng, 1.6, 0.4, 90, 1900))


def ferry_cable(rng):
    a = M.swing(np, T, 8, 0.0)
    v = speed(a)
    hum = np.zeros(N)                                         # wind in 26 m of wire: whole cycles per loop, so it closes
    for f, g in ((86, 1.0), (129, 0.55), (173, 0.5), (260, 0.22), (347, 0.12)):
        k = round(f * M.LOOP)
        hum += g * np.sin(TAU * k * T / M.LOOP + 1.4 * np.sin(TAU * 3 * T / M.LOOP + f)) * (0.55 + 0.45 * np.sin(TAU * (2 + int(f) % 3) * T / M.LOOP + f))
    s = 0.26 * unit(hum) * (0.35 + 0.65 * v)
    s += 0.42 * friction(rng, v, (16, 58), modes((720, 1130, 1810, 2650), (0.09, 0.08, 0.05, 0.03), (1, 0.8, 0.5, 0.2), rng), 2.2, 0.35)   # the dry pulley
    for t, h in peaks(a):
        if h > 0.45:
            rattle(rng, s, t, 6, 0.45, (930, 1720, 2900), 0.20 * h)
            add(s, tap(rng, (108, 186, 322), 0.12, 0.30 * h, 0.2, 0.6), t + 0.12)
    s += 0.10 * noise(rng, 240, 900) * (0.5 + 0.5 * v)
    return s + 0.18 * conv(s, room(rng, 1.4, 0.4, 120, 2600))


def bell_buoy(rng):
    a = M.swing(np, T, 6, 0.0)
    s = np.zeros(N)
    f0 = 412.0                                                # cracked bronze: two close partials that beat, and it dies quickly
    q = np.arange(int(3.6 * SR)) / SR
    for t, h in peaks(a):
        if h > 0.42:
            ring = sum(g * np.sin(TAU * f0 * r * q + k) * np.exp(-q / d) for k, (r, g, d) in enumerate(
                ((0.5, 0.4, 1.2), (0.507, 0.35, 1.1), (1.0, 0.9, 0.8), (1.021, 0.7, 0.75), (1.21, 0.5, 0.55), (1.93, 0.6, 0.4), (2.71, 0.4, 0.24), (3.9, 0.25, 0.12))))
            add(s, ring * (1 - np.exp(-q / 0.001)) * ((h - 0.3) / 0.7) ** 1.2 * 0.42, t + 0.06)
            if h > 0.6:
                add(s, tap(rng, (1240, 2210, 3650), 0.03, 0.12 * h, 0.8, 0.2), t + 0.31)          # the clapper falls back
    hull = modes((63, 97, 158, 262), (0.5, 0.42, 0.3, 0.2), (1, 0.8, 0.5, 0.25), rng)
    s = unit(s) + 0.42 * friction(rng, speed(a), (6, 24), hull, 1.2, 0.12)
    s += 0.12 * noise(rng, 220, 1100) * speed(a) ** 1.5       # it kneads the mud
    return s + 0.26 * conv(s, room(rng, 2.2, 0.55, 120, 3200))


def river_gauge(rng):
    s = np.zeros(N)
    a = M.swing(np, T, 7, 0.0)
    s += 0.30 * friction(rng, speed(a), (18, 60), modes((880, 1420, 2260), (0.06, 0.05, 0.03), (1, 0.7, 0.35), rng), 2.0, 0.25)
    for t, h in peaks(a):
        if h > 0.5:                                           # the hollow copper float touches the pile
            add(s, tap(rng, (233, 391, 688, 1105), 0.30, 0.60 * h, 0.15, 1.2), t + 0.05)
        if h > 0.25:
            rattle(rng, s, t + 0.1, 5, 0.5, (2300, 3900), 0.13 * h)
    g = M.gust(np, T, 6, 1.2)                                 # the ratchet behind the needle
    c = np.floor(unit(g) * 9)
    for i in np.where(np.diff(c, prepend=c[-1]) != 0)[0]:
        add(s, tap(rng, (2650, 4300), 0.012, 0.18 * rng.uniform(0.6, 1), 0.8, 0.12), i / SR)
    s += 0.05 * noise(rng, 300, 1200)
    return s + 0.15 * conv(s, room(rng, 1.0, 0.25, 200, 3500))


def sludge_heave(rng):
    s = np.zeros(N)
    spots = [(158, 3, .30), (26, 4, .55), (34, 3, .75), (18, 5, .20), (22, 5, .05), (15, 6, .45), (13, 7, .80)]
    for r, cyc, ph in spots:
        for t in M.cycle_times(cyc, ph, M.POP):
            f0, g = 2600.0 / (r + 14), min(1.0, (r / 60.0) ** 0.5)
            q = np.arange(int((0.09 + 0.0028 * r) * SR)) / SR
            blup = np.sin(TAU * np.cumsum(f0 * (1 + 1.3 * (q / q[-1]) ** 1.6)) / SR) * np.clip(np.sin(np.pi * q / q[-1]), 0, 1) ** 0.6 * np.exp(-q / (0.55 * q[-1]))
            add(s, (0.95 if r > 100 else 0.55) * g * blup, t)
            add(s, puff(rng, 220, 1500, 0.003, 0.025 + 0.0006 * r, 0.42 * g, 0.5), t + 0.004)
            if r > 100:
                for k in range(5):                            # it swallows after itself
                    b = np.arange(int(0.22 * SR)) / SR
                    add(s, 0.34 * np.sin(TAU * np.cumsum((62 + 9 * k) * (1 - 1.1 * b)) / SR) * np.sin(np.pi * b / b[-1]) ** 2, t + 0.18 + 0.17 * k)
                add(s, tap(rng, (88, 141, 236, 417, 733), 0.42, 0.62, 0.3, 1.8), t + 0.14)        # the oil drum drops back
                add(s, tap(rng, (174, 322, 540), 0.09, 0.30, 0.5, 0.5), t + 0.33)                 # the plank
    s += 0.13 * noise(rng, 60, 320) * np.clip(band(rng.normal(0, 55, N), 0.2, 5), 0, 1.4)
    return s + 0.20 * conv(s, room(rng, 1.4, 0.35, 70, 1600))


# ---- Praga -----------------------------------------------------------------------------------------------------------------
def signal_arm(rng):
    a = M.arm(np, T)
    v = np.gradient(a, 1 / SR)
    s = 0.50 * friction(rng, speed(np.minimum(a, 9)) * (v > 0), (14, 44), modes((410, 655, 1020, 1580), (0.12, 0.1, 0.07, 0.05), (1, 0.8, 0.5, 0.3), rng), 1.3, 0.05)
    for t in M.ARM_HITS:                                      # the arm falls on its stop; the wire sings after it
        for k, g in enumerate((1.0, 0.45, 0.2)):
            add(s, tap(rng, (167, 298, 512, 921, 1630), 0.24, 0.95 * g, 0.8, 1.6), t + k * 0.286)
        q = np.arange(int(2.6 * SR)) / SR
        wire = sum(g * np.sin(TAU * (f * q + 9 * np.exp(-q / 0.09))) for f, g in ((312, 1), (625, 0.5), (941, 0.35), (1258, 0.2)))
        add(s, 0.17 * wire * np.exp(-q / 0.7) * (1 - np.exp(-q / 0.002)), t + 0.01)
        rattle(rng, s, t + 0.05, 9, 0.6, (1500, 2600, 4200), 0.16)
    s += 0.20 * friction(rng, speed(M.swing(np, T, 14, 0.0)), (30, 95), modes((1260, 2030, 3100), (0.05, 0.04, 0.02), (1, 0.6, 0.3), rng), 2.0, 0.35)
    s += 0.05 * noise(rng, 180, 700)
    return s + 0.24 * conv(s, room(rng, 2.0, 0.5, 150, 3600))


def wagon_tarp(rng):
    s = canvas(rng, M.flag(np, T, 11, 2.2), 1.0, 95, 1500, 0.18)                                  # the loose third, heavy
    s += canvas(rng, M.cloth(np, T, 13, 1.6), 0.40, 140, 1300, 0.3)
    s += 0.12 * friction(rng, speed(M.cloth(np, T, 13, 1.6)), (8, 26), modes((190, 330, 560), (0.12, 0.09, 0.06), (1, 0.7, 0.4), rng), 1.8, 0.3)
    for t, h in peaks(M.flag(np, T, 11, 2.2)):                # an iron eyelet hits the side boards
        if h > 0.7:
            add(s, tap(rng, (340, 610, 1420, 2900), 0.05, 0.28 * h, 0.7, 0.3), t + 0.03)
    return s + 0.12 * conv(s, room(rng, 0.9, 0.2, 80, 1500))


def ape_cage(rng):
    s = np.zeros(N)
    for t, g in slam_hits(3, 0.30):
        add(s, tap(rng, (203, 377, 641, 1130, 1985, 3120), 0.34, 0.95 * g, 0.9, 2.0), t)
        add(s, puff(rng, 700, 5200, 0.001, 0.03, 0.35 * g, 0.2), t)
        rattle(rng, s, t + 0.01, int(12 * g), 0.4, (820, 1490, 2480), 0.22 * g)                   # the bars answer
    o = M.slam_open(np, T, 3, 0.30)
    s += 0.34 * friction(rng, speed(o) * (o > 0.01), (16, 62), modes((540, 860, 1390, 2180), (0.11, 0.09, 0.06, 0.04), (1, 0.8, 0.5, 0.25), rng), 1.4, 0.05)
    a = M.swing(np, T, 8, 0.0)
    s += 0.24 * friction(rng, speed(a), (7, 22), modes((148, 236, 395), (0.09, 0.07, 0.05), (1, 0.8, 0.4), rng), 1.4, 0.2)   # rope on the ring
    return s + 0.30 * conv(s, room(rng, 1.6, 0.4, 180, 3000))


def praga_shrine(rng):
    s = 0.16 * noise(rng, 900, 5200) * speed(M.flag(np, T, 14, 1.3)) ** 1.2
    for n, ph in ((13, 0.0), (15, 2.6), (11, 3.8), (9, 1.9)):                                     # silk ribbons
        for t, h in peaks(unit(np.gradient(np.gradient(M.flag(np, T, n, ph))))):
            if h > 0.35:
                add(s, puff(rng, 750, 5200, 0.002, 0.018, 0.42 * h, 0.15), t)
    for t, h in peaks(M.swing(np, T, 15, 0.0)):               # the glass lamp ticks on its hook
        if h > 0.5:
            add(s, tap(rng, (2310, 3890, 5840), 0.10, 0.24 * h, 0.3, 0.6), t)
    s += 0.12 * friction(rng, speed(M.swing(np, T, 15, 0.0)), (25, 70), modes((1700, 2800), (0.03, 0.02), (1, 0.6), rng), 2.2, 0.4)
    return s + 0.18 * conv(s, room(rng, 0.9, 0.2, 400, 6000))


def bathing_cabins(rng):
    s = np.zeros(N)
    for t, g in slam_hits(3, 0.45):                           # thin boards, a box of a room behind them
        add(s, tap(rng, (124, 217, 389, 702, 1180), 0.055, 0.95 * g, 1.0, 0.5), t)
        add(s, puff(rng, 420, 3600, 0.001, 0.026, 0.55 * g, 0.2), t)
        rattle(rng, s, t + 0.02, int(5 * g), 0.18, (1050, 1900), 0.18 * g)
    o = M.slam_open(np, T, 3, 0.45)
    s += 0.22 * friction(rng, speed(o) * (o > 0.01), (20, 70), modes((610, 1010, 1640), (0.05, 0.04, 0.03), (1, 0.7, 0.4), rng), 1.6, 0.06)
    s += canvas(rng, M.flag(np, T, 11, 1.8), 0.34, 240, 2600)
    s += 0.12 * friction(rng, speed(M.swing(np, T, 9, 1.0)), (15, 45), modes((450, 730, 1200), (0.05, 0.04, 0.03), (1, 0.7, 0.4), rng), 1.8, 0.3)
    return s + 0.24 * conv(s, room(rng, 0.8, 0.16, 140, 2400))


# ---- Harvest ---------------------------------------------------------------------------------------------------------------
def grain_conveyor(rng):
    s = np.zeros(N)
    for f, g in ((29, 0.30), (58, 0.24), (87, 0.12), (116, 0.10), (174, 0.05)):                   # a slow single-cylinder engine
        s += g * np.sin(TAU * f * T + f) * (0.8 + 0.2 * np.sin(TAU * 7 * T / M.LOOP))
    for k in range(int(14.5 * M.LOOP)):
        add(s, puff(rng, 70, 520, 0.002, 0.022, 0.26 * rng.uniform(0.75, 1.1), 0.12), k / 14.5)
    for k in range(48):                                       # one cleat every half second over the head drum
        add(s, tap(rng, (305, 566, 1010, 1870), 0.04, 0.30 * rng.uniform(0.8, 1.1), 0.5, 0.25), k * M.LOOP / 48)
        add(s, tap(rng, (420, 760), 0.03, 0.12, 0.4, 0.2), (k + 0.42) * M.LOOP / 48)
    fall = 0.72 + 0.28 * np.sin(TAU * 48 * T / M.LOOP - 0.8)
    s += 0.24 * noise(rng, 1500, 7800) * fall * (0.85 + 0.15 * unit(band(rng.normal(0, 1, N), 4, 40)))
    s += 0.10 * friction(rng, 0.6 + 0.4 * np.sin(TAU * 37 * T / M.LOOP), (20, 44), modes((940, 1530), (0.04, 0.03), (1, 0.6), rng), 2.0, 0.3)
    return s + 0.10 * conv(s, room(rng, 0.8, 0.2, 120, 3000))


def chaff_cyclone(rng):
    turn = 19 * T / M.LOOP + 0.2 * np.sin(19 * TAU * T / M.LOOP) / TAU
    blades = 0.5 + 0.5 * np.cos(TAU * 5 * turn)
    s = 0.62 * noise(rng, 110, 780) * (0.45 + 0.55 * blades ** 2)
    s += 0.20 * noise(rng, 900, 3600) * (0.55 + 0.45 * np.sin(TAU * 4 * T / M.LOOP) ** 2)         # chaff along the tin wall
    for f, g in ((74, 0.14), (148, 0.08), (223, 0.04)):
        s += g * np.sin(TAU * f * T) * (0.85 + 0.15 * np.sin(TAU * 5 * T / M.LOOP))
    for k in range(19):
        i = np.searchsorted(turn, k + 0.3) / SR
        add(s, tap(rng, (215, 389, 702, 1260), 0.08, 0.28 * rng.uniform(0.7, 1.05), 0.2), i)
        add(s, puff(rng, 1200, 3600, 0.04, 0.09, 0.12, 0.4), i + 0.2)
    return s + 0.18 * conv(s, room(rng, 1.2, 0.3, 90, 1400))


def harvest_banner(rng):
    s = canvas(rng, M.flag(np, T, 10, 0.0), 1.0, 130, 1900, 0.2)
    for t, h in peaks(M.swing(np, T, 7, 0.6)):                # the halyard knocks on the mast
        if h > 0.5:
            add(s, tap(rng, (241, 437, 760, 1290), 0.07, 0.34 * h, 0.5, 0.4), t)
    s += 0.14 * friction(rng, speed(M.flag(np, T, 10, 0.0)), (10, 32), modes((262, 431, 705), (0.08, 0.06, 0.04), (1, 0.7, 0.4), rng), 1.8, 0.35)
    return s + 0.10 * conv(s, room(rng, 1.0, 0.25, 120, 2200))


def steamer_awning(rng):
    s = canvas(rng, M.flag(np, T, 9, 1.4), 1.0, 105, 1600, 0.2)                                   # the torn half, heavy
    s += canvas(rng, M.cloth(np, T, 11, 0.7), 0.35, 170, 1500, 0.3)
    for n, ph in ((9, 0.2), (7, 1.9), (11, 3.1)):             # loose lashings tap the hoops
        for t, h in peaks(M.swing(np, T, n, ph)):
            if h > 0.72:
                add(s, tap(rng, (420, 910, 1730, 2900), 0.06, 0.16 * h, 0.5, 0.3), t)
    return s + 0.10 * conv(s, room(rng, 0.8, 0.2, 100, 1800))


def sand_boat(rng):
    s = canvas(rng, M.flag(np, T, 10, 0.5), 1.0, 115, 1500, 0.2)
    s += 0.26 * friction(rng, speed(M.flag(np, T, 10, 0.5)), (9, 30), modes((172, 291, 468), (0.12, 0.09, 0.06), (1, 0.7, 0.4), rng), 1.8, 0.35)      # the mast in its step
    for t, h in peaks(M.swing(np, T, 8, 1.0)):                # the block knocks on the mast
        if h > 0.45:
            add(s, tap(rng, (236, 415, 688, 1090), 0.05, 0.42 * h, 0.8, 0.5), t)
    return s + 0.10 * conv(s, room(rng, 0.7, 0.18, 110, 1500))


def fairway_wisps(rng):
    s = 0.7 * noise(rng, 1800, 7600) * speed(M.swing(np, T, 7, 0.0)) ** 1.2                        # straw
    s += 0.5 * noise(rng, 2300, 8200) * speed(M.swing(np, T, 9, 1.1)) ** 1.2
    for k in range(3):                                        # two rags on each pole
        s += canvas(rng, M.flag(np, T, 13 + 2 * k, k), 0.5, 320, 3400, 0.3) + canvas(rng, M.flag(np, T, 13 + 2 * k, 1.7 + k), 0.4, 380, 3600, 0.3)
    return s


def reed_bed(rng):
    a, b = M.cloth(np, T, 5, 0.4), M.cloth(np, T, 7, 2.9)
    dry = 0.55 * noise(rng, 1800, 7600) * a ** 1.6 + 0.35 * noise(rng, 3200, 10500) * b ** 1.8
    dry *= 0.75 + 0.25 * unit(band(rng.normal(0, 1, N), 5, 45))
    for _ in range(260):                                      # stalks tick against each other in the gusts
        t = rng.uniform(0, M.LOOP)
        g = float(a[int(t * SR) % N])
        if g > 0.35:
            add(dry, tap(rng, (rng.uniform(900, 1900), rng.uniform(2200, 3800)), 0.012, 0.22 * g * rng.random(), 0.7, 0.1), t)
    return dry


# name: (maker, level of the loop). All sit below the unit and gun sounds; the attenuation takes them to nothing.
LOOPS = {"HatchCover": (hatch_cover, -22), "Gangway": (gangway, -21), "FerryCable": (ferry_cable, -22), "BellBuoy": (bell_buoy, -21),
         "RiverGauge": (river_gauge, -23), "SludgeHeave": (sludge_heave, -21), "SignalArm": (signal_arm, -26), "WagonTarp": (wagon_tarp, -21),
         "ApeCage": (ape_cage, -22), "PragaShrine": (praga_shrine, -25), "BathingCabins": (bathing_cabins, -29), "GrainConveyor": (grain_conveyor, -21),
         "ChaffCyclone": (chaff_cyclone, -22), "HarvestBanner": (harvest_banner, -22), "ReedBed": (reed_bed, -27),
         "SteamerAwning": (steamer_awning, -22), "SandBoat": (sand_boat, -22), "FairwayWisps": (fairway_wisps, -27)}


def main():
    os.makedirs(OUT + "preview", exist_ok=True)
    report = {}
    for k, (name, (maker, target)) in enumerate(LOOPS.items()):
        if len(sys.argv) > 1 and name not in sys.argv[1:]:
            continue
        x = maker(np.random.default_rng(1976 + k))
        x = band(x - x.mean(), 38, 14000, 3)
        x *= 10 ** ((target - loud(x)) / 20)
        limit = 10 ** (PEAK / 20)
        over = np.abs(x).max() / limit
        if over > 1:                                          # soft knee above 60 % of the limit
            knee, a = 0.6 * limit, np.abs(x)
            x = np.where(a > knee, np.sign(x) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), x)
        write(OUT + "S_WAR_LRV_%s.wav" % name, x)
        write(OUT + "preview/%s_x2.wav" % name, np.concatenate([x, x]))
        step = np.abs(np.diff(x))
        near = np.abs(np.diff(np.concatenate([x[-480:], x[:480]]))).max()
        a, b = x[-2400:], x[:2400]
        spec = np.abs(np.fft.rfft(x)) ** 2
        f = np.fft.rfftfreq(N, 1 / SR)
        env = np.sqrt((x.reshape(-1, 4800) ** 2).mean(1))
        report[name] = dict(seconds=len(x) / SR, peak_db=round(float(20 * np.log10(np.abs(x).max())), 1), loud_db=round(loud(x), 1),
                            seam_step=round(abs(float(x[0] - x[-1])), 4), step_max=round(float(step.max()), 4), step_near_seam=round(float(near), 4),
                            level_across_seam_db=round(float(10 * np.log10((b ** 2).mean() / (a ** 2).mean())), 1), limited_by_db=round(float(20 * np.log10(max(over, 1))), 1),
                            centre_hz=round(float((f * spec).sum() / spec.sum())), loud_to_quiet_db=round(float(20 * np.log10(np.percentile(env, 95) / (np.percentile(env, 10) + 1e-9))), 1))
        print("%-14s %s" % (name, json.dumps(report[name])), flush=True)
    old = json.load(open(OUT + "audio_report.json")) if len(sys.argv) > 1 and os.path.exists(OUT + "audio_report.json") else {}
    with open(OUT + "audio_report.json", "w") as fh:
        json.dump({**old, **report}, fh, indent=1)


if __name__ == "__main__":
    main()
