"""Sound loops of the second Paris living set.   python living2_sounds.py [Name ...]  ->  Saved/Paris/living2/audio/S_ParisLiving2_<Name>.wav

24 s, mono, 48 kHz, seamless. Contacts come from the simulations (sims/<Kind>.json), so a slap is heard when the sheet hits. Cloth, metal,
paper and arcs are grains of recordings the project already owns (ref_wav/, exported from Content); wind, clock, mill, wings and birds are
synthesized with the tools of the first set (../living/living_sounds.py)."""
import json, os, sys
import numpy as np
import soundfile as sf
from scipy.signal import resample_poly
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../living"))
import living_motion as M
import living_sounds as L
from living_sounds import SR, N, T, TAU, band, conv, add, unit, noise, modes, room, speed, peaks, friction, tap, puff

SAVED = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/"
_cache = {}


def rec(name, lo=None, hi=None, pitch=1.0):
    key = (name, lo, hi, pitch)
    if key not in _cache:
        x, sr = sf.read(SAVED + "ref_wav/" + name + ".wav"); x = x if x.ndim == 1 else x.mean(1)
        x = resample_poly(x, SR, int(sr * pitch)) if (sr != SR or pitch != 1.0) else x
        _cache[key] = band(x, lo or 30, hi or 15000) if lo or hi else x
    return _cache[key]


def grains(x, count, before=0.012, length=0.30, gap=0.25):
    """The strongest separate onsets of a recording, faded at both ends."""
    hop = int(0.01 * SR); e = np.sqrt((x[:len(x) // hop * hop].reshape(-1, hop) ** 2).mean(1)); d = np.diff(e, prepend=e[0]); taken, out = [], []
    for i in np.argsort(-d):
        if all(abs(i - j) * 0.01 > gap for j in taken) and i * hop > before * SR and i * hop + length * SR < len(x):
            taken.append(i); a = int(i * hop - before * SR); g = x[a:a + int((before + length) * SR)].copy()
            f = int(0.006 * SR); g[:f] *= np.linspace(0, 1, f); g *= np.minimum(1, np.linspace(3.0, 0, len(g))); out.append(unit(g))
        if len(out) == count: break
    return out


def bed(x, seconds=M.LOOP, start=0.0, fade=1.5):
    """24 s of a recording made circular with an equal-power fade."""
    n, f, a = int(seconds * SR), int(fade * SR), int(start * SR)
    if len(x) < a + n + f: x = np.tile(x, int(np.ceil((a + n + f) / len(x))))
    y = x[a:a + n].copy(); q = np.linspace(0, np.pi / 2, f)
    y[:f] = y[:f] * np.sin(q) + x[a + n:a + n + f] * np.cos(q)
    return y


def flat(x, width=0.4):
    """Takes the slow level changes out of a recording, so that a motion curve can set the level."""
    k = np.hanning(int(width * SR)); x = np.clip(x, *(np.percentile(np.abs(x), 99.5) * np.array([-1, 1])))
    y = x / (np.sqrt(np.maximum(conv(x ** 2, k / k.sum()), 0)) + 0.15 * np.sqrt((x ** 2).mean())); return 3.0 * np.tanh(y / 3.0)


def events(kind):
    d = json.load(open(SAVED + "sims/" + kind + ".json")); v = np.array(d["speed"])
    curve = np.interp(T, np.arange(len(v) + 1) / 20.0, np.append(v, v[0])); k = np.hanning(int(0.12 * SR))
    d["curve"] = np.clip(conv(curve, k / k.sum()) / np.percentile(v, 98), 0, 1.2)
    return d


def cloth(kind, rng, source="Flag_loop", start=0.0, pitch=1.0, lo=120, hi=5200, snap=0.8, power=1.3, thump=0.4):
    e = events(kind)
    s = 0.17 * flat(bed(rec(source, lo, hi, pitch), start=start)) * (0.10 + e["curve"] ** power)
    g = grains(rec("Flag_loop", 150, 7000, pitch), 14)
    for k, (t, h) in enumerate(e["slaps"]):
        add(s, snap * h * g[rng.integers(len(g))], t - 0.012); add(s, thump * h * puff(rng, 55, 190, 0.006, 0.08, 1.0), t)
    turn = unit(np.gradient(e["curve"]))                                     # small snaps where the cloth changes speed
    for t, h in peaks(turn):
        if h > 0.35: add(s, 0.35 * snap * h * g[rng.integers(len(g))], t)
    return s, e


def wall_banner(rng):
    s, _ = cloth("WallBanner", rng, start=20, pitch=0.86, snap=0.55)
    s += 0.10 * friction(rng, speed(M.swing(np, T, 7, 1.0)), (12, 32), modes((240, 410, 690), (0.09, 0.07, 0.05), (1, 0.6, 0.4), rng), 2.0, 0.4)
    return s + 0.20 * conv(s, room(rng, 1.6, 0.35, 150, 3500))


def curtain(rng):
    s, _ = cloth("Curtain", rng, start=50, pitch=0.94, lo=200, hi=3800, snap=0.28, thump=0.2, power=1.1)
    return s + 0.25 * conv(s, room(rng, 1.4, 0.30, 200, 3000))


def parachute(rng):
    s, e = cloth("Parachute", rng, start=35, pitch=0.70, lo=90, hi=4200, snap=0.36, thump=0.5, power=1.1)
    fill = np.zeros(N)
    for t in e["kicks"]: add(fill, puff(rng, 60, 420, 0.5, 0.7, 0.55, 3.0), t - 0.9)          # the air goes in
    return s + fill


def big_tarp(rng):
    """Ten metres of heavy sheet in the open: lower and slower than the banner, the big fills boom, the torn ends crack."""
    s, e = cloth("BigTarp", rng, start=5, pitch=0.62, lo=80, hi=4600, snap=0.62, thump=0.8, power=1.25)
    crack = grains(rec("SW_Hazmat_suit_sound", 500, 8000), 5, length=0.28)
    for t in e["kicks"]: add(s, puff(rng, 48, 300, 0.35, 0.6, 0.75, 2.0), t - 0.9)
    for t, h in e["slaps"]: add(s, 0.32 * h * crack[rng.integers(5)], t + 0.02)
    return s + 0.12 * conv(s, room(rng, 1.6, 0.4, 120, 2600))


def cage_curves():                                                         # = cage_motion() of the generator
    u = TAU * T / M.LOOP
    return 11.0 * (0.72 + 0.28 * np.sin(u + 0.6)) * np.sin(4 * u), 26.0 * np.sin(u + 0.4) + 9.0 * np.sin(3 * u + 2.0)


def lift_cage(rng):
    """The rope sheave groans with the swing, highest where the cage is fastest; the loose door knocks once at each end."""
    swing, twist = cage_curves(); v = np.abs(np.gradient(swing)) * SR; v /= v.max()
    s = 0.62 * friction(rng, v, (8, 24), modes((124, 203, 338, 547, 890), (0.24, 0.20, 0.15, 0.09, 0.06), (0.8, 1, 0.9, 0.5, 0.3), rng), 1.2, 0.25)
    s += 0.16 * friction(rng, v, (30, 62), modes((610, 980, 1630), (0.09, 0.07, 0.05), (1, 0.6, 0.35), rng), 1.8, 0.35)
    s += 0.10 * noise(rng, 140, 900) * v ** 1.5
    for i in np.where(np.diff(np.sign(np.gradient(swing))) != 0)[0]:
        h = abs(swing[i]) / 11.0; add(s, 0.62 * h * tap(rng, (138, 291, 520, 910, 1480), 0.13, 0.9, 0.5, 0.6), i / SR + 0.10); add(s, 0.24 * h * tap(rng, (210, 455, 1130), 0.08, 0.6, 0.5), i / SR + 0.34)
    return s + 0.22 * conv(s, room(rng, 2.6, 0.7, 120, 2800))


def screen(rng):
    s, e = cloth("QuarantineScreen", rng, source="SW_Hazmat_suit_sound", start=17, lo=350, hi=8000, snap=0.40, thump=0.12, power=1.2)
    for t, h in e["slaps"]: add(s, puff(rng, 900, 6500, 0.0012, 0.022, 0.55 * h, 0.2), t)      # thin film cracks
    return s


def zinc(rng):
    e = events("ZincSheet"); s = np.zeros(N)
    metal = [g for k in (1, 2, 3) for g in grains(rec("S_KU_Crush_ScrapMetal_%d" % k, 90, 9000), 1, length=0.42)] + grains(rec("S_BerlinSpot_FuselageRattle", 120, 9000), 5, length=0.45)
    sheet = modes((47, 71, 113, 164, 231, 327, 455, 640, 905), (0.30, 0.34, 0.30, 0.26, 0.24, 0.2, 0.16, 0.12, 0.09), (0.5, 0.8, 1, 0.9, 0.8, 0.6, 0.45, 0.3, 0.2), rng, 1.6)
    for t, h in e["slaps"]:
        for q, g in ((0, 1.0), (0.11 + 0.03 * h, 0.42), (0.20 + 0.05 * h, 0.18)):              # the edge bounces twice
            add(s, 0.85 * h * g * metal[rng.integers(len(metal))], t + q - 0.012); add(s, 0.42 * h * g * unit(sheet), t + q)
    wobble = np.sin(TAU * np.cumsum(6.5 + 2.5 * band(rng.normal(0, 30, N), 0.3, 3)) / SR)       # bending sheet: soft thunder while it is up
    s += 0.36 * noise(rng, 70, 520) * e["curve"] ** 1.1 * (0.55 + 0.45 * wobble)
    s += 0.12 * friction(rng, np.clip(e["curve"], 0, 1), (22, 60), modes((520, 870, 1420), (0.10, 0.08, 0.05), (1, 0.7, 0.4), rng), 1.4, 0.2)
    return s + 0.22 * conv(s, room(rng, 1.8, 0.45, 120, 4000))


def field_post(rng):
    s, _ = cloth("FieldPost", rng, start=60, pitch=0.80, snap=0.7, thump=0.5)
    radio = band(bed(rec("S_BerlinSpot_TowerChatter"), fade=0.01), 380, 3000)
    return 0.8 * unit(s) + 0.62 * unit(radio) * (0.75 + 0.25 * np.sin(TAU * T / M.LOOP + 1))


def live_cable(rng):
    e = events("LiveCable"); s = np.zeros(N); arc = rec("S_BerlinSpot_PowerArc", 300, 14000); hum = np.zeros(N)
    for f, g in ((50, 0.4), (100, 1.0), (150, 0.4), (200, 0.55), (300, 0.35), (400, 0.2), (700, 0.1)): hum += g * np.sin(TAU * f * T + f)
    gate = np.full(N, 0.10)
    for t, h in e["arcs"]:
        n = int((0.32 + 0.35 * h) * SR); a = rng.integers(0, len(arc) - n); q = np.arange(n) / SR
        buzz = np.clip(np.sign(np.sin(TAU * 100 * q)) * 0.5 + 0.62, 0.12, 1.12)                    # an arc on mains power breaks 100 times a second
        flick = 0.45 + 0.55 * (np.sin(TAU * np.cumsum(17 + 9 * rng.normal(0, 1, n).cumsum() / SR ** 0.5) / SR) > -0.2)
        add(s, 1.5 * h * unit(arc[a:a + n]) * buzz * flick * np.exp(-q / (0.16 + 0.10 * h)) * np.minimum(1, q / 0.0008), t)
        add(s, 0.9 * h * puff(rng, 700, 9000, 0.0006, 0.012, 1.0, 0.2), t); add(s, 0.5 * h * puff(rng, 90, 420, 0.002, 0.05, 1.0, 0.4), t)
        for k in range(int(4 + 9 * h)): add(s, tap(rng, (rng.uniform(2600, 5200),), 0.006, 0.10 * rng.random(), 0.9, 0.05), t + 0.12 + 0.7 * rng.random())
        w = int(0.9 * SR); add(gate, 0.8 * h * np.exp(-np.arange(w) / SR / 0.22) * np.minimum(1, np.arange(w) / 200), t)
        add(s, tap(rng, (410, 930, 1720), 0.05, 0.22, 0.4), t + 0.33)                              # the wire falls back on the stones
    return s + 0.14 * unit(hum) * gate + 0.10 * conv(s, room(rng, 1.5, 0.35, 250, 5000))


GUSTS = (1.2, 7.6, 13.0, 19.4)                                              # = METRO_GUSTS of the generator


def metro_breath(rng):
    s = np.zeros(N); throat = room(rng, 3.0, 0.8, 50, 900); body = modes((63, 97, 141, 219, 318), (0.5, 0.45, 0.35, 0.25, 0.18), (1, 0.9, 0.7, 0.45, 0.3), rng)
    paper = [g for k in (1, 2, 3) for g in grains(rec("S_KU_Crush_Leaves_%d" % k, 500, 9000), 1, before=0.0, length=0.3)] + grains(rec("SW_Hazmat_suit_sound", 700, 9000), 4)
    for t in GUSTS:
        n = int(4.6 * SR); q = np.arange(n) / SR
        env = np.clip(q / 0.9, 0, 1) ** 1.6 * np.exp(-np.clip(q - 1.2, 0, None) / 1.1)
        add(s, 0.9 * unit(band(rng.normal(0, 1, n), 70, 640)) * env, t - 0.8); add(s, 0.20 * unit(band(rng.normal(0, 1, n), 900, 3200)) * env ** 2, t - 0.8)
        for k in range(16):
            when = rng.uniform(0, 1.0) if k < 7 else rng.uniform(1.0, 5.5); add(s, rng.uniform(0.10, 0.34) * (1.0 if k < 7 else 0.5) * paper[rng.integers(len(paper))], t + when)
    s += 0.20 * noise(rng, 60, 260)
    s += 0.20 * unit(conv(s, body)) + 0.55 * conv(s, throat)
    for k in range(5): add(s, tap(rng, (118, 236, 391), 0.12, 0.10, 0.1, 0.8), rng.uniform(0, 24))
    return s


def searchlight(rng):
    pan = np.cos(TAU * T / M.LOOP); v = np.abs(np.sin(TAU * T / M.LOOP))
    s = np.zeros(N)
    f0 = np.round(43 * M.LOOP) / M.LOOP                                     # generator at its foot: an even, tired two-stroke
    ph = f0 * T + 0.10 * np.sin(TAU * 5 * T / M.LOOP); beat = np.clip(np.cos(TAU * ph), 0, 1) ** 5
    s += 0.42 * band(beat - beat.mean(), 60, 1500) + 0.22 * noise(rng, 160, 1300) * beat
    whine = sum(g * np.sin(TAU * np.cumsum(k * (150 + 130 * v)) / SR) for k, g in ((1, 0.6), (2, 1.0), (3, 0.4), (5, 0.2)))
    k = np.sum((150 + 130 * v)) / SR; whine *= np.clip(np.minimum(T, M.LOOP - T) / 0.4, 0, 1) if abs(k - round(k)) > 1e-3 else 1
    s += 0.10 * whine * v ** 0.7
    s += 0.30 * friction(rng, v, (7, 19), modes((330, 560, 910, 1500), (0.08, 0.06, 0.05, 0.03), (1, 0.8, 0.5, 0.3), rng), 1.0, 0.1)
    for t in (0.0, 12.0): add(s, tap(rng, (190, 420, 880, 1500), 0.08, 0.55, 0.4), t + 0.05); add(s, tap(rng, (260, 610, 1300), 0.05, 0.3, 0.4), t + 0.24)
    return s


def ad_column(rng):
    v = np.clip(1 + 0.2 * 2 * np.cos(2 * TAU * T / M.LOOP), 0, None) / 1.4
    turn = (2 * T / M.LOOP) % 1.0
    s = 0.62 * friction(rng, v * (0.55 + 0.45 * np.sin(TAU * turn) ** 2), (10, 26), modes((158, 262, 431, 702, 1180), (0.22, 0.18, 0.13, 0.08, 0.05), (0.8, 1, 0.8, 0.5, 0.3), rng), 1.2, 0.30)
    paper = grains(rec("SW_Hazmat_suit_sound", 500, 7000), 5, length=0.28)
    for k in range(4): add(s, 0.40 * paper[k], (k * 6.0 + 1.3 + (0.7 if k % 2 else 0)) % 24)       # the loose bills brush the frame twice a turn
    for k in range(2): add(s, tap(rng, (96, 183, 344, 620), 0.13, 0.5, 0.3), 12.0 * k + 4.2)
    return s + 0.18 * conv(s, room(rng, 1.4, 0.35, 150, 3500))


def red_mill(rng):
    a = 2 * T / M.LOOP + 0.2 * np.sin(2 * TAU * T / M.LOOP) / TAU + 0.3 / TAU; v = np.clip(np.gradient(a) * SR * 12, 0, 1.3)
    s = np.zeros(N)
    for k, g in ((0, 1.0), (1, 0.7), (3, 0.9)):                              # a sail with cloth passes the foot of the tower
        for i in np.where(np.diff(np.floor(a + (90 * k + 20) / 360.0 + 0.5)) > 0)[0]:
            add(s, 0.55 * g * puff(rng, 130, 1500, 0.35, 0.40, 1.0, 1.9), i / SR - 0.55)
            add(s, 0.40 * g * grains(rec("Flag_loop", 150, 6000, 0.8), 6)[rng.integers(6)], i / SR + 0.05)
    s += 0.55 * friction(rng, v / 1.3, (6, 15), modes((112, 187, 296, 477, 760), (0.20, 0.17, 0.13, 0.09, 0.06), (0.9, 1, 0.8, 0.5, 0.3), rng), 1.1, 0.2)
    for i in np.where(np.diff(np.floor(a * 4)) > 0)[0]: add(s, tap(rng, (78, 149, 262, 470), 0.12, 0.55, 0.45), i / SR)   # worn wooden cog
    return s + 0.18 * conv(s, room(rng, 1.8, 0.45, 100, 2800))


def station_clock(rng):
    s = np.zeros(N); c = 3 * T / M.LOOP
    for k in range(3):
        t0 = 8.0 * k
        for j in range(9): add(s, tap(rng, (1450, 2300, 3700), 0.018, 0.26 * (0.7 + 0.05 * j), 0.6, 0.15), t0 + 0.4 + 0.5 * j)      # the pawl climbs, tooth by tooth
        fall = t0 + 8.0 * (M.SHUT_AT + M.SHUT_TIME)
        for q in range(6): add(s, tap(rng, (1700, 2900), 0.010, 0.18, 0.8, 0.08), t0 + 8.0 * M.SHUT_AT + 0.035 * q)
        for q, g in ((0, 1.0), (0.36, 0.35), (0.72, 0.14)):
            add(s, 0.75 * g * tap(rng, (104, 211, 397, 742, 1290), 0.16, 1.0, 0.6, 1.0), fall + q); add(s, 0.20 * g * unit(modes((263, 391, 655, 1044, 1523), (1.3, 0.9, 0.6, 0.4, 0.25), (1, 0.8, 0.6, 0.4, 0.2), rng, 3.0)), fall + q)
    return s + 0.25 * conv(s, room(rng, 2.0, 0.5, 150, 3500))


def wingbeat(rng, level, bright=1.0):
    """One down stroke of a pigeon: a short soft clap and a rush of air."""
    return level * (0.75 * puff(rng, 260, 2100 * bright, 0.009, 0.026, 1.0, 0.16) + 0.35 * puff(rng, 1800, 6000 * bright, 0.004, 0.012, 1.0, 0.16) + 0.45 * puff(rng, 90, 260, 0.010, 0.030, 1.0, 0.16))


def coo(rng, s, at, f0, level):
    """Rock pigeon: low, breathy, rolled r; real ones sit at 250-450 Hz with weak overtones."""
    t0 = at
    for dur, lift, gain in ((0.30, 0.94, 0.55), (0.62, 1.10, 1.0), (0.26, 1.02, 0.55), (0.46, 0.90, 0.75)):
        q = np.arange(int(dur * SR)) / SR; f = f0 * lift * (1 + 0.06 * np.sin(np.pi * q / dur) + 0.006 * band(rng.normal(0, 1, len(q)), 3, 30) * 20)
        p = TAU * np.cumsum(f) / SR; roll = 0.66 + 0.34 * np.sin(TAU * np.cumsum(21 + 5 * q / dur) / SR)
        breath = unit(band(rng.normal(0, 1, len(q)), 220, 900))
        add(s, ((np.sin(p) + 0.12 * np.sin(2 * p + 1)) * roll + 0.22 * breath) * np.clip(np.sin(np.pi * q / dur), 0, 1) ** 0.8 * gain * level, t0); t0 += dur * 0.98 + 0.04


def street_echo(rng, x, wet):
    """A dead street: three late, dull reflections and a long thin tail."""
    y = x + wet * conv(x, room(rng, 4.0, 1.1, 180, 1900, 0.06))
    for d, g, hi in ((0.21, 0.30, 2200), (0.47, 0.20, 1500), (0.83, 0.12, 1100)): y = y + wet * g * np.roll(band(x, 150, hi), int(d * SR))
    return y


def roost(rng):
    s = np.zeros(N)
    for at, f0, lev in ((1.0, 318, 0.9), (6.9, 352, 0.45), (9.7, 306, 0.8), (17.4, 335, 1.0), (21.2, 360, 0.35)): coo(rng, s, at, f0, lev)
    for at, beats in ((5.40 + 0.25 * 2, 9), (5.40, 9), (14.7, 9)):                 # = the hops of pigeons 2, 6 and 9 in the mesh
        for k in range(beats): add(s, wingbeat(rng, 0.65 * np.sin(np.pi * (k + 1) / (beats + 1)) + 0.15), at + k / 8.0 * 1.0)
    for t in rng.uniform(0, 24, 22): add(s, tap(rng, (1900 * rng.uniform(.9, 1.1), 3500), 0.010, 0.05, 0.6, 0.1), t)
    return street_echo(rng, s, 0.42)


def flock_wings(rng):
    s = np.zeros(N); beat = 1 / 6.4
    for bird in range(5):
        rate = beat * rng.uniform(0.93, 1.07); t = rng.uniform(0, beat); near = (1.0, 0.7, 0.45, 0.3, 0.22)[bird]
        rest = np.sort(rng.uniform(0, 24, 7))
        while t < 24:
            gliding = any(0 < t - r < 1.3 for r in rest)
            if not gliding: add(s, wingbeat(rng, near * rng.uniform(0.7, 1.0), 0.8 + 0.3 * near), t)
            t += rate * rng.uniform(0.97, 1.03)
    whistle = noise(rng, 1500, 2600) * np.clip(np.sin(TAU * T * np.round(6.4 * 24) / 24), 0, 1) ** 3 * 0.05       # pigeon feathers sing a little
    s += whistle + 0.03 * noise(rng, 200, 1200)
    return s * (0.75 + 0.25 * np.sin(TAU * 2 * T / 24 + 1)) + 0.06 * conv(s, room(rng, 1.8, 0.5, 200, 2200))


def river_flock(rng):
    s = np.zeros(N)
    for bird in range(4):
        rate = 1 / rng.uniform(10.5, 12.5); t = rng.uniform(0, rate); near = rng.uniform(0.3, 0.9)
        while t < 24:
            if np.sin(TAU * (t * 9 / 24 + bird * 0.13)) > -0.35: add(s, 0.45 * near * puff(rng, 700, 4200, 0.005, 0.013, 1.0, 0.08), t)
            t += rate
    calls = np.zeros(N)
    for t, f0, lev in ((2.1, 2450, 0.7), (2.9, 2380, 0.4), (10.6, 2600, 0.5), (16.8, 2300, 0.75), (17.7, 2240, 0.45)):      # one thin falling note, breathy, never twice the same
        d = rng.uniform(0.22, 0.34); q = np.arange(int(d * SR)) / SR; f = f0 * (1.06 - 0.20 * (q / d) ** 1.4) * (1 + 0.004 * band(rng.normal(0, 1, len(q)), 8, 60) * 12)
        p = TAU * np.cumsum(f) / SR; n = unit(band(rng.normal(0, 1, len(q)), f0 * 0.8, f0 * 1.25))
        add(calls, lev * (0.75 * np.sin(p) + 0.30 * n) * np.sin(np.pi * q / d) ** 0.8, t)
    return s + 0.45 * street_echo(rng, band(calls, 900, 3600), 1.4) * 0.6


def stork(rng):
    s = np.zeros(N)
    for t0, dur in ((3.0, 2.2), (15.2, 2.6)):                               # = CLATTER of the generator; the bill shuts ten times a second there
        n = int(dur * 10)
        for k in range(n + 1):
            q = k / n; lev = (0.45 + 0.55 * np.sin(np.pi * min(1, q * 1.25)) ** 0.7) * (1 - 0.45 * q) * rng.uniform(0.85, 1.05); lift = 1 + 0.16 * np.sin(np.pi * q)
            add(s, lev * (tap(rng, (760 * lift, 1240 * lift, 1980 * lift, 2900), 0.011, 1.0, 1.1, 0.1) + 0.7 * puff(rng, 500, 3000, 0.0006, 0.010, 1.0, 0.1)), t0 + k * 0.1 + rng.uniform(-0.004, 0.004))
            add(s, 0.5 * lev * tap(rng, (690 * lift, 1130 * lift, 1850), 0.009, 1.0, 0.9, 0.1), t0 + k * 0.1 + 0.047 + rng.uniform(-0.004, 0.004))   # the rebound between two shuts
    for t in (8.3, 11.5, 20.0): add(s, 0.20 * grains(rec("S_KU_Crush_Twigs_1", 400, 7000), 1, before=0.0, length=0.25)[0], t)             # the nest under its feet
    return street_echo(rng, s, 0.36)


def bridge_wind(rng):
    g = 0.55 + 0.30 * np.sin(TAU * T / 24) + 0.25 * np.sin(TAU * 3 * T / 24 + 1.2)
    s = 0.5 * noise(rng, 70, 420) * g
    for f, w, a in ((122, 7, 0.55), (183, 9, 0.40), (276, 12, 0.22)): s += a * unit(band(rng.normal(0, 1, N), f - w, f + w, 6)) * np.clip(g + 0.4 * np.sin(TAU * 2 * T / 24 + f), 0, None) ** 1.5   # the arch hoots
    s += 0.13 * noise(rng, 600, 2600) * g ** 2
    for t in (2.7, 5.1, 9.8, 13.4, 14.2, 19.6, 22.3):                       # drops into the sludge under the vault
        q = np.arange(int(0.09 * SR)) / SR; f = rng.uniform(520, 900); add(s, 0.42 * np.sin(TAU * np.cumsum(f * (1 + 7 * q)) / SR) * np.exp(-q / 0.02) * np.minimum(1, q / 0.002), t)
    return s + 0.45 * conv(s, room(rng, 3.0, 0.9, 80, 2200, 0.03))


def metro_empty(rng):
    g = 0.6 + 0.4 * np.sin(TAU * T / 24 + 2)
    s = 0.40 * noise(rng, 55, 300) * g + 0.34 * unit(band(rng.normal(0, 1, N), 148, 162, 6)) * g ** 2 + 0.18 * unit(band(rng.normal(0, 1, N), 232, 250, 6)) * g ** 2
    for t in (1.8, 4.2, 6.6, 9.0, 11.5, 16.4, 18.8, 21.3):
        q = np.arange(int(0.07 * SR)) / SR; f = rng.uniform(900, 1300); add(s, 0.34 * np.sin(TAU * np.cumsum(f * (1 + 6 * q)) / SR) * np.exp(-q / 0.014) * np.minimum(1, q / 0.0015), t)
    for t in (7.9, 20.2): add(s, tap(rng, (92, 188, 341, 660), 0.25, 0.42, 0.2, 1.6), t); add(s, tap(rng, (104, 230, 402), 0.2, 0.2, 0.2, 1.4), t + 0.6)   # a door far down moves in the draught
    return s + 0.9 * conv(s, room(rng, 5.0, 1.6, 90, 2600, 0.05))


LOOPS = {"WallBanner": (wall_banner, -21), "Curtain": (curtain, -24), "ZincSheet": (zinc, -22), "Parachute": (parachute, -22), "FieldPost": (field_post, -22), "QuarantineScreen": (screen, -22),
         "LiveCable": (live_cable, -24), "MetroBreath": (metro_breath, -21), "Searchlight": (searchlight, -23), "AdColumn": (ad_column, -22), "RedMill": (red_mill, -21), "StationClock": (station_clock, -26),
         "Roost": (roost, -24), "FlockWings": (flock_wings, -22), "RiverFlock": (river_flock, -25), "Stork": (stork, -28), "BridgeWind": (bridge_wind, -22), "MetroEmpty": (metro_empty, -23), "BigTarp": (big_tarp, -21), "LiftCage": (lift_cage, -23)}


def main():
    os.makedirs(SAVED + "audio", exist_ok=True); path = SAVED + "audio/audio_report.json"
    report = json.load(open(path)) if os.path.exists(path) else {}
    for k, (name, (maker, target)) in enumerate(LOOPS.items()):
        if len(sys.argv) > 1 and name not in sys.argv[1:]: continue
        x = maker(np.random.default_rng(2045 + k)); x = band(x - x.mean(), 38, 14000, 3); x *= 10 ** ((target - L.loud(x)) / 20); limit = 10 ** (L.PEAK / 20); over = np.abs(x).max() / limit
        if over > 1: knee = 0.6 * limit; a = np.abs(x); x = np.where(a > knee, np.sign(x) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), x)
        L.write(SAVED + "audio/S_ParisLiving2_%s.wav" % name, x)
        small = band(x, 150, 14000, 4); ring = np.concatenate([x[-2400:], x[:2400]])
        report[name] = dict(peak_db=round(float(20 * np.log10(np.abs(x).max())), 1), loud_db=round(float(L.loud(x)), 1), loud_above_150Hz_db=round(float(L.loud(small)), 1), limited_by_db=round(float(20 * np.log10(max(over, 1))), 1),
                            seam_step=round(abs(float(x[0] - x[-1])), 4), step_p99=round(float(np.percentile(np.abs(np.diff(x)), 99)), 4), across_seam_db=round(float(10 * np.log10((ring[:2400] ** 2).mean() / (ring[2400:] ** 2).mean())), 1))
        print("%-17s %s" % (name, report[name]), flush=True)
    json.dump(report, open(path, "w"), indent=1)


if __name__ == "__main__":
    main()
