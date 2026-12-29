"""Sound loops of the living things of Ger_Velbert, made from the same motion as the picture (motion.py): the hammer is heard when it lands.
    python sounds.py [Name ...]   ->  V:/RR_Velbert/living/audio/S_VEL_LIV_<Name>.wav (mono, 48 kHz, 24 s, seamless; one-shots shorter), preview/<Name>_x2.wav, audio_report.json
numpy only, no recordings. The tools (modes, friction, tap, puff, room ...) come from the Paris living set."""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, "..", "..", "ParisMap", "living"))
import motion as V                                                                              # noqa: E402
from living_sounds import N, SR, T, TAU, band, conv, friction, loud, modes, noise, peaks, puff, room, speed, tap, unit, write          # noqa: E402

OUT = "V:/RR_Velbert/living/audio/"
PEAK = 0.78
LOUD = dict(Train=-19, TrainFire=-21, WeldArc=-22, FeltFlap=-23, SwingLamp=-25, DeadLamp=-24, TarFire=-21, TripHammer=-18, TestEngine=-18, Grindstone=-23, SearchBeam=-26, Bats=-29, Owl=-24, TelegraphPole=-25,
            WoodShed=-25, Shutter=-24, FieldGate=-24, BirdScarer=-24, EmberStump=-27, WarmSteam=-27, FlareChute=-24, FoilSnag=-27, LocatorHorns=-26)          # loudness of the louder half in dB; else -22


def add(buf, sig, at):
    """Writes round the ring of the loop."""
    i, n = int(at * SR) % N, len(sig)
    first = min(n, N - i)
    buf[i:i + first] += sig[:first]
    if first < n:
        buf[:n - first] += sig[first:]


def curve(kind, amount, cycles, phase):
    """Angle or travel over the loop at the sample rate (the compiled motion at 400 Hz, drawn out)."""
    t = np.arange(0, V.LOOP, 1 / 400)
    if kind in (V.FLAG, V.CLOTH, V.SHAKE):
        p = V.track(t, kind, amount=amount, cycles=cycles, phase=phase, point=(0, 0, 0))[:, 0]
    else:
        p = V.turn(t, kind, amount, cycles, phase)
    return np.interp(T, np.append(t, V.LOOP), np.append(p, p[0]))


def rattle(rng, s, at, count, spread, freqs, level):
    for _ in range(count):
        add(s, tap(rng, tuple(f * rng.uniform(.9, 1.12) for f in freqs), .05, level * rng.uniform(.3, 1), .4, .25), at + spread * rng.random() ** 1.4)


def cloth(rng, c, level, lo=140, hi=1700, threshold=.22):
    """Air while it moves, a snap where it turns round hardest."""
    s = .30 * noise(rng, lo * 1.4, hi * 1.3) * speed(c) ** 1.3
    for t, h in peaks(unit(np.gradient(np.gradient(c)))):
        if h > threshold:
            add(s, puff(rng, lo, hi, .004, .05 + .03 * rng.random(), .75 * h ** 1.2), t)
            add(s, puff(rng, 55, 200, .008, .08, .6 * h ** 1.4), t)
    return level * s


def fire(rng, level, crackle, lo=90, hi=900):
    """Flames: a flutter of low air and dry cracks."""
    breath = .55 + .45 * unit(band(rng.normal(0, 1, N), .2, 3))
    s = .5 * noise(rng, lo, hi) * breath + .30 * noise(rng, 900, 4200) * np.clip(unit(band(rng.normal(0, 1, N), 5, 22)), 0, 1) ** 2
    for _ in range(crackle):
        add(s, tap(rng, (rng.uniform(900, 2600), rng.uniform(2600, 5200)), .006 + .012 * rng.random(), .55 * rng.random() ** 2.2 + .05, 1.0, .08), rng.random() * V.LOOP)
    return level * s


def hum(freqs, wobble=0.0):
    """Steady tones with whole cycles per loop."""
    s = np.zeros(N)
    for f, g in freqs:
        k = round(f * V.LOOP)
        s += g * np.sin(TAU * k * T / V.LOOP + wobble * np.sin(TAU * 2 * T / V.LOOP + f))
    return s


def pulses(rng, times, make):
    s = np.zeros(N)
    for k, t in enumerate(times):
        add(s, make(rng, k), t % V.LOOP)
    return s


# ---- the lie ----------------------------------------------------------------------------------------------------------------------------
def train(rng):
    """At running speed 330 cm/s: rail joints every 5 m under two axles, a small diesel, squealing flanges, rattling tin."""
    s = .30 * noise(rng, 45, 260) + .12 * noise(rng, 300, 1500) * (.6 + .4 * unit(band(rng.normal(0, 1, N), 1, 6)))
    beats = 16                                                                                   # 16 x 5 m in 24 s
    for k in range(beats):
        for car, d in enumerate((0.0, .49, 1.02, 1.51, 2.02, 2.50)):                              # wheels one after another over the same joint
            t = (k + .02 * rng.normal()) * V.LOOP / beats + d * .5
            add(s, tap(rng, (82, 164, 390, 760), .07, .55 * (1 - .09 * car), .8, .5), t % V.LOOP)
            add(s, tap(rng, (1210, 1980), .03, .16, .5, .2), (t + .012) % V.LOOP)
    fires = 24 * 11
    s += .55 * pulses(rng, np.arange(fires) * V.LOOP / fires, lambda r, k: puff(r, 60, 420, .004, .030 + .01 * (k % 2), .36 + .10 * (k % 2), .14))
    squeal = np.clip(unit(band(rng.normal(0, 1, N), .08, .5)) - .25, 0, 1)
    s += .13 * squeal * hum(((1870, 1), (2790, .5), (3730, .22)), 9)
    for _ in range(40):
        rattle(rng, s, rng.random() * V.LOOP, 3, .12, (640, 1480, 2700), .09)
    return s


def train_fire(rng):
    s = fire(rng, 1.0, 420, 70, 800)
    for _ in range(9):                                                                            # tin that bends in the heat
        add(s, tap(rng, (132, 296, 571, 1140), .5, .34, .3, 1.8), rng.random() * V.LOOP)
    return s


def furnace(rng):
    a = curve(V.SPIN, 1, 3, 0)
    s = .55 * fire(rng, 1, 60, 60, 420)
    s += .20 * friction(rng, np.ones(N) * (.7 + .3 * np.sin(TAU * 3 * T / V.LOOP)), (3, 8), modes((210, 412, 733), (.12, .1, .06), (1, .6, .4), rng), 1.0, .4)
    for k in range(48):                                                                           # clockwork
        add(s, tap(rng, (1850, 3120, 4700), .02, .16 if k % 2 else .22, .8, .15), k * V.LOOP / 48)
    s += cloth(rng, curve(V.FLAG, 17, 13, 1.2), .30)
    return s + 0 * a


def weld(rng):
    t = np.arange(N) / SR
    g = V.glow(np.full(24 * 400, V.WELD), 0.0, np.arange(24 * 400) / 400)[:, 2]
    level = np.interp(t, np.arange(24 * 400) / 400, g)
    s = level * (.55 * noise(rng, 1500, 9000) * (.5 + .5 * np.abs(hum(((50, 1),)))) + .30 * hum(((100, 1), (200, .7), (300, .4), (400, .25))))
    on = np.maximum(np.diff(np.append(level[-1], (level > .2).astype(float))), 0)
    starts = V.cycle_times(V.WELD_CYCLES, 0.0, 0.0)
    for k in starts:
        add(s, tap(rng, (2100, 3900), .02, .7, 1.0, .2), k)
        rattle(rng, s, k + .2, 14, 2.0, (3200, 5200), .10)
    return s + 0 * on


def felt(rng):
    s = np.zeros(N)
    for k, (amount, cycles) in enumerate(((30, 9), (22, 11), (38, 8), (18, 13))):
        s += cloth(rng, curve(V.FLAG, amount, cycles, 1.7 * k), .5, 220, 2600, .30)
    for t, h in peaks(np.abs(curve(V.CLOTH, 7, 7, .4))):
        add(s, tap(rng, (310, 720, 1290), .03, .25, .7, .2), t)
    return s


def canvas(rng):
    s = cloth(rng, curve(V.FLAG, 46, 8, 1.1), 1.0, 70, 1200, .20) + cloth(rng, curve(V.CLOTH, 15, 6, 0), .5, 60, 700, .3)
    return s + .10 * friction(rng, speed(curve(V.CLOTH, 15, 6, 0)), (6, 20), modes((240, 505, 880), (.1, .08, .05), (1, .6, .4), rng), 1.4, .1)


def lamp(rng):
    a = curve(V.SWING, 15, 7, .4)
    s = .55 * friction(rng, speed(a), (14, 40), modes((890, 1420, 2350, 3300), (.09, .07, .05, .03), (1, .8, .5, .3), rng), 2.0, .12)
    s += .10 * hum(((100, 1), (200, .5), (300, .35), (500, .2))) * V.LOOP / 24
    for _ in range(38):                                                                           # moths against the enamel
        add(s, tap(rng, (1500, 2600), .012, .10 * rng.random() + .02, .9, .06), rng.random() * V.LOOP)
    return s


def dead_lamp(rng):
    a = curve(V.SWING, 22, 9, 2.1)
    s = .8 * friction(rng, speed(a), (12, 34), modes((620, 1010, 1730, 2540), (.12, .09, .06, .04), (1, .8, .5, .3), rng), 2.0, .10)
    for t, h in peaks(np.abs(a)):
        if h > 8:
            rattle(rng, s, t, 4, .10, (1900, 3100), .12)
    return s + cloth(rng, curve(V.FLAG, 12, 14, .7), .25, 500, 4000)


def tar_fire(rng):
    s = fire(rng, 1.0, 300)
    for _ in range(16):                                                                           # tar bubbles
        f, t0 = rng.uniform(110, 230), np.arange(int(.12 * SR)) / SR
        add(s, .4 * np.sin(TAU * (f * t0 + 700 * t0 ** 2)) * np.exp(-t0 / .03), rng.random() * V.LOOP)
    return s


def stack(rng):
    pipe = room(rng, .8, .12, 90, 420, .001)
    s = fire(rng, .8, 90, 60, 420)
    return s + .9 * conv(s, pipe) + .12 * hum(((92, 1), (138, .4)), 3) * (.5 + .5 * np.sin(TAU * 5 * T / V.LOOP))


# ---- the workshop -----------------------------------------------------------------------------------------------------------------------
def hammer(rng):
    s = np.zeros(N)
    for k, t in enumerate(V.cycle_times(V.HAMMER, 0.0, V.TRIP_AT + V.TRIP_FALL)):
        g = rng.uniform(.86, 1.0)
        add(s, tap(rng, (58, 96, 171), .16, 1.0 * g, .4, 1.0), t)                                   # block and floor
        add(s, tap(rng, (640, 1130, 1870, 2960, 4210), .11, .62 * g, .9, .9), t)                    # hot iron between hammer and anvil
        add(s, puff(rng, 1500, 7000, .001, .05, .30 * g, .2), t + .004)
        rattle(rng, s, t + .03, 5, .15, (1500, 2700), .08)
    a = np.concatenate([[0], np.diff(curve(V.TRIP, 11, V.HAMMER, 0))])
    up = np.clip(a, 0, None)
    s += .30 * friction(rng, unit(up), (10, 26), modes((180, 337, 610), (.12, .08, .05), (1, .7, .4), rng), 1.2, .05)
    return s + .30 * conv(s, room(rng, 1.4, .34, 90, 2400))


def wheel(rng):
    s = np.zeros(N)
    for k in range(4 * 20):                                                                        # each bucket creaks past the pit cheek
        t = k * V.LOOP / 80
        if k % 20 not in (6, 13):
            add(s, tap(rng, (118, 236, 415, 730), .07, .30 * rng.uniform(.5, 1), .5, .4), t + .02 * rng.random())
    turn = .7 + .3 * np.sin(TAU * 4 * T / V.LOOP)
    s += .60 * friction(rng, turn, (7, 22), modes((151, 263, 447, 812), (.25, .18, .1, .07), (1, .8, .5, .3), rng), 1.6, .15)
    return s + .16 * noise(rng, 60, 320) * turn


def hoist(rng):
    s = .5 * friction(rng, speed(curve(V.SWING, 3.2, 5, 0)), (9, 26), modes((410, 730, 1290, 2110), (.16, .12, .08, .05), (1, .7, .5, .3), rng), 1.6, .08)
    for k in range(5 * 12):                                                                         # pawl of the hoist
        add(s, tap(rng, (980, 1760, 3050), .03, .20, .9, .2), k * V.LOOP / 60)
    for t, h in peaks(np.abs(curve(V.SWING, 7, 8, 1.4))):
        rattle(rng, s, t, 6, .25, (1650, 2720, 4100), .13)
    return s + cloth(rng, curve(V.FLAG, 14, 12, .6), .25)


def forge(rng):
    s = .35 * fire(rng, 1, 130, 80, 600)
    c = (V.BELLOWS * T / V.LOOP) % 1.0
    blow = np.where(c < V.PRESS, np.abs(np.sin(np.pi * c / V.PRESS)) ** .7, 0)
    suck = np.where(c >= V.PRESS, np.sin(np.pi * (c - V.PRESS) / (1 - V.PRESS)), 0)
    s += .85 * blow * noise(rng, 110, 900) + .35 * blow ** 2 * noise(rng, 900, 3000) + .22 * suck * noise(rng, 300, 1400)
    for k in range(V.BELLOWS):
        for at_, g in ((0.0, .5), (V.PRESS, .8)):                                                  # leather valve, lid on its stop
            add(s, tap(rng, (92, 188, 340), .06, .55 * g, .7, .4), (k + at_) * V.LOOP / V.BELLOWS)
    return s + .22 * friction(rng, blow + suck, (6, 18), modes((230, 402, 690), (.14, .1, .06), (1, .7, .4), rng), 1.4, .05)


def engine(rng):
    """V12 at 720 rpm: 72 exhaust strokes a second with twelve unequal cylinders, one of them misses now and then."""
    gains = rng.uniform(.72, 1.0, 12)
    count = int(72 * V.LOOP)
    s = np.zeros(N)
    stroke = [puff(rng, 45, 520, .002, .012, 1.0, .06) for _ in range(12)]
    for k in range(count):
        g = gains[k % 12] * (0.15 if (k % 12 == 7 and (k // 12) % 9 in (3, 4)) else 1)
        add(s, g * stroke[k % 12], k * V.LOOP / count)
    s = unit(s) * .8 + .25 * hum(((36, 1), (72, .8), (144, .5), (216, .3))) * .5
    s += .12 * noise(rng, 700, 3600) * (.6 + .4 * hum(((72, 1),)))                                   # valves and fan
    s += .05 * hum(((960, 1), (1920, .4)))
    return s + .25 * conv(s, room(rng, 1.0, .2, 70, 1300))


def grind(rng):
    turn = .75 + .25 * np.sin(TAU * 40 * T / V.LOOP)
    s = .8 * turn * noise(rng, 1700, 6500) + .22 * hum(((2210, 1), (3340, .5), (4470, .3)), 7) * turn
    return s + .30 * noise(rng, 70, 300) * turn


# ---- the night --------------------------------------------------------------------------------------------------------------------------
def beam(rng):
    """Carbon arc and the motor that turns the head."""
    s = .30 * hum(((100, 1), (200, .6), (300, .4), (600, .2))) + .18 * noise(rng, 1800, 7000) * (.7 + .3 * unit(band(rng.normal(0, 1, N), 2, 20)))
    a = curve(V.SWING, 20, 2, 0)
    return s + .30 * friction(rng, speed(a), (18, 46), modes((330, 640, 1190), (.1, .07, .05), (1, .6, .4), rng), 1.2, .15)


def bats(rng):
    """High chirps at the edge of hearing, brought down to 5 to 9 kHz, and dry wing beats."""
    s = np.zeros(N)
    for _ in range(26):
        at_, n = rng.random() * V.LOOP, rng.integers(3, 9)
        for k in range(n):
            d = np.arange(int(.022 * SR)) / SR
            f0 = rng.uniform(7200, 9200)
            add(s, .5 * np.sin(TAU * (f0 * d - 60000 * d ** 2)) * np.sin(np.pi * d / .022) ** 2 * (1 - k / n * .6), at_ + k * rng.uniform(.045, .06))
    for _ in range(18):
        at_ = rng.random() * V.LOOP
        for k in range(rng.integers(4, 10)):
            add(s, puff(rng, 260, 1500, .006, .018, .20, .06), at_ + k / 9)
    return s


def chute(rng):
    """Silk that fills and falls: softer and quicker than canvas, the lines tick on the flare's tin."""
    s = cloth(rng, curve(V.FLAG, 48, 7, .4), .9, 160, 2300, .24) + cloth(rng, curve(V.FLAG, 40, 9, 2.3), .7, 200, 2800, .28)
    for t, h in peaks(np.abs(curve(V.CLOTH, 9, 6, 1.2))):
        rattle(rng, s, t, 2, .15, (1450, 2300), .12)
    return s


def foil(rng):
    """Thin metal ribbons on twigs: dry, high rustling that comes and goes with the gusts."""
    s = np.zeros(N)
    for k in range(7):
        c = curve(V.FLAG, 24, 9 + k % 5, .9 * k)
        s += .22 * noise(rng, 2600, 9500) * speed(c) ** 2.2
        for t, h in peaks(unit(np.gradient(np.gradient(c)))):
            if h > .4:
                rattle(rng, s, t, 4, .09, (3900, 6200, 8300), .08 * h)
    return s


def horns(rng):
    """The locator turns on its worm gear: a dry iron creak and a tick per tooth, silence while it listens."""
    v = speed(curve(V.HEAD, 55, 1, 0))
    s = .5 * friction(rng, v, (9, 30), modes((210, 430, 790, 1350), (.12, .09, .06, .04), (1, .7, .5, .3), rng), 1.6, .1)
    angle = np.cumsum(v)
    for i in np.flatnonzero(np.diff(np.floor(angle / angle[-1] * 64))):
        add(s, tap(rng, (880, 1720), .02, .16, .8, .15), i / SR)
    return s


def owl(rng):
    """Tawny owl: the long call, a rest, the quavering answer, once per loop each; a keewick in between."""
    s = np.zeros(N)

    def hoo(start, seconds, f, shake=0.0, level=.8):
        d = np.arange(int(seconds * SR)) / SR
        pitch = f * (1 + .035 * np.sin(np.pi * d / seconds) - .03 * d / seconds) * (1 + .012 * np.sin(TAU * 5.5 * d))
        env = np.sin(np.pi * np.clip(d / seconds, 0, 1)) ** .5 * (1 - shake * (.5 + .5 * np.sin(TAU * 14 * d)))
        p = TAU * np.cumsum(pitch) / SR
        add(s, level * env * (np.sin(p) + .10 * np.sin(2 * p) + .05 * np.sin(3 * p) + .04 * band(rng.normal(0, 1, len(d)), 500, 1500)), start)
    hoo(2.7, .75, 800); hoo(5.5, .16, 760, 0, .45); hoo(6.0, 1.7, 815, .75)
    hoo(14.0, .8, 805); hoo(17.1, .16, 765, 0, .4); hoo(17.6, 1.5, 820, .75, .7)
    for at_ in (10.4, 11.3):
        d = np.arange(int(.22 * SR)) / SR
        add(s, .22 * np.sin(TAU * np.cumsum(1150 + 1500 * np.sin(np.pi * d / .22)) / SR) * np.sin(np.pi * d / .22) ** 2, at_)
    return s + .35 * conv(s, room(rng, 2.2, .6, 400, 1600, .06))


def wires(rng):
    a = curve(V.SWING, 8, 7, -1.4)
    s = .26 * unit(hum(((98, 1), (147, .6), (221, .45), (294, .25), (441, .12)), 2.2)) * (.35 + .65 * (.5 + .5 * np.sin(TAU * 3 * T / V.LOOP)))
    s += .30 * friction(rng, speed(a), (10, 28), modes((150, 290, 540, 910), (.2, .15, .1, .06), (1, .7, .5, .3), rng), 1.8, .08)
    for t, h in peaks(np.abs(a)):
        rattle(rng, s, t, 3, .2, (2900, 4600), .10)                                                 # glass and copper
    return s


def slates(rng):
    s = np.zeros(N)
    shut = V.SHUT_AT + V.SHUT_TIME
    for k in range(13):
        n, ph, f = int(rng.integers(3, 7)), rng.random(), rng.uniform(.85, 1.2)
        for t in V.cycle_times(n, ph, shut):
            for j, g in enumerate((1, .36, .14)):
                add(s, tap(rng, (930 * f, 1720 * f, 2850 * f, 4300 * f), .025, .42 * g, .9, .15), t + j * np.pi / V.BOUNCE * V.LOOP / n)
    return s + .10 * noise(rng, 300, 1800) * (.5 + .5 * np.sin(TAU * 3 * T / V.LOOP))


def shutter(rng):
    s, n = np.zeros(N), 4
    for t in V.cycle_times(n, 0.0, V.SHUT_AT + V.SHUT_TIME):
        for j, g in enumerate((1, .34, .12)):
            add(s, tap(rng, (88, 176, 342, 690), .09, .95 * g, .9, .6), t + j * np.pi / V.BOUNCE * V.LOOP / n)
            rattle(rng, s, t + .02, int(6 * g), .12, (1700, 2900), .13 * g)
    a = curve(V.SLAM, 104, n, 0)
    return s + .30 * friction(rng, speed(a), (9, 30), modes((540, 930, 1610, 2380), (.12, .09, .06, .04), (1, .8, .5, .3), rng), 1.0, .06) + .2 * conv(s, room(rng, 1.0, .22, 120, 2200))


def gate(rng):
    a = curve(V.GUST, 58, 3, .6)
    s = .85 * friction(rng, speed(a), (6, 24), modes((470, 790, 1340, 2060), (.18, .13, .08, .05), (1, .8, .5, .3), rng), 1.3, .10)
    low = np.argsort(a)[:1]
    for t, _h in peaks(-a):
        add(s, tap(rng, (120, 260, 480), .08, .45, .8, .4), t)
        rattle(rng, s, t, 7, .4, (1650, 2720, 4100), .14)
    return s + 0 * low.sum()


def scarer(rng):
    s = np.zeros(N)
    for k in range(26 * 8):                                                                         # ratchet: eight teeth a turn, one worn
        if k % 8 != 5:
            add(s, tap(rng, (690, 1480, 2620), .018, .45 if k % 8 else .6, 1.0, .12), k * V.LOOP / 208)
    for k in range(4):
        for t, h in peaks(np.abs(curve(V.SWING, 26, 9 + 2 * k, 1.3 * k))):
            if h > 14:
                add(s, tap(rng, (1240 + 170 * k, 2230 + 260 * k, 3900), .16, .20, .5, .5), t)
    return s + cloth(rng, curve(V.FLAG, 15, 10, .4), .3)


def tarp(rng):
    return cloth(rng, curve(V.CLOTH, 17, 7, .9), 1.0, 90, 1500, .18) + cloth(rng, curve(V.FLAG, 12, 9, 2), .4, 300, 2800, .3)


def embers(rng):
    return fire(rng, .35, 170, 90, 420)


def steam(rng):
    """Warm ground: water in the clay, a soft hiss that swells and fades; no drama."""
    breath = np.clip(.45 + .55 * np.sin(TAU * 3 * T / V.LOOP) * np.sin(TAU * 2 * T / V.LOOP + 1), 0, 1)
    s = .35 * noise(rng, 1400, 5200) * breath + .25 * noise(rng, 90, 380)
    for _ in range(46):
        f, d = rng.uniform(240, 620), np.arange(int(.09 * SR)) / SR
        add(s, .30 * rng.random() * np.sin(TAU * (f * d + 1500 * d ** 2)) * np.exp(-d / .022), rng.random() * V.LOOP)
    return s


# ---- once -------------------------------------------------------------------------------------------------------------------------------
def derail(rng):
    """One-shot, 5 s: wheels jump, five cars run into each other, tin and slag come to rest."""
    s = np.zeros(N)
    add(s, .7 * unit(band(rng.normal(0, 1, int(1.4 * SR)), 300, 3600)) * np.linspace(.3, 1, int(1.4 * SR)) ** 2, 0.0)
    for k, t in enumerate((.12, .30, .46, .72, .95, 1.22, 1.6)):
        g = (.7, .8, 1, .95, .8, .6, .4)[k]
        add(s, tap(rng, (46, 73, 128, 241), .26, 1.2 * g, .7, 1.4), t)
        add(s, tap(rng, (320, 655, 1180, 2090, 3300), .22, .60 * g, .9, 1.2), t + .02)
        rattle(rng, s, t, 16, .8, (700, 1500, 2600), .30 * g)
    rattle(rng, s, 1.8, 30, 2.2, (900, 1900, 3200), .12)
    n = int(5 * SR)
    return (s + .35 * conv(s, room(rng, 2.0, .5, 60, 1800)))[:n] * np.clip((n - np.arange(n)) / SR / 1.2, 0, 1)


LOOPS = dict(Train=train, TrainFire=train_fire, FurnaceDrum=furnace, WeldArc=weld, FeltFlap=felt, CanvasWall=canvas, SwingLamp=lamp, DeadLamp=dead_lamp, TarFire=tar_fire, SparkStack=stack, TripHammer=hammer, MillWheel=wheel,
             ChainHoist=hoist, Forge=forge, TestEngine=engine, Grindstone=grind, SearchBeam=beam, Bats=bats, Owl=owl, TelegraphPole=wires, WoodShed=slates, Shutter=shutter, FieldGate=gate, BirdScarer=scarer, TarpPile=tarp,
             EmberStump=embers, WarmSteam=steam, FlareChute=chute, FoilSnag=foil, LocatorHorns=horns)
SHOTS = dict(TrainDerail=derail)


def main():
    os.makedirs(OUT + "preview", exist_ok=True)
    wanted = sys.argv[1:]
    path = OUT + "audio_report.json"
    report = json.load(open(path)) if wanted and os.path.exists(path) else {}
    for index, (name, make) in enumerate({**LOOPS, **SHOTS}.items()):
        if wanted and name not in wanted:
            continue
        x = make(np.random.default_rng(700 + index))
        x = band(x, 32, 15000, 2)
        if name in LOOPS:
            x *= 10 ** ((LOUD.get(name, -22) - loud(x)) / 20)
        else:
            x *= 1.6 * PEAK / np.abs(x).max()
        over = float(np.abs(x).max() / PEAK)
        if over > 1:                                                                              # soft knee: only the tips of the blows are rounded
            knee, a = .55 * PEAK, np.abs(x)
            x = np.where(a > knee, np.sign(x) * (knee + (PEAK - knee) * np.tanh((a - knee) / (PEAK - knee))), x)
        write(OUT + "S_VEL_LIV_%s.wav" % name, x)
        if name in LOOPS:
            write(OUT + "preview/%s_x2.wav" % name, np.tile(x, 2))
        step = float(np.abs(x[0] - x[-1])) if name in LOOPS else 0.0
        inner = float(np.percentile(np.abs(np.diff(x)), 99.9))
        rms = float(20 * np.log10(np.sqrt((x ** 2).mean()) + 1e-9))
        f = np.fft.rfftfreq(len(x), 1 / SR)
        p = np.abs(np.fft.rfft(x)) ** 2
        report[name] = dict(seconds=round(len(x) / SR, 3), rms_db=round(rms, 1), loud_db=round(float(loud(x)), 1) if name in LOOPS else None, peak=round(float(np.abs(x).max()), 2), rounded_db=round(20 * np.log10(max(over, 1)), 1),
                            centre_hz=round(float((f * p).sum() / p.sum())), seam_step=round(step, 4), usual_step=round(inner, 4), seam_ok=bool(step <= 1.5 * inner + 1e-3))
        print("%-14s %s" % (name, report[name]), flush=True)
    json.dump(report, open(path, "w"), indent=1)


if __name__ == "__main__":
    main()
