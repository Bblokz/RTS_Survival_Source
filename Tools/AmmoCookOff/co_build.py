"""Ammo cook-off candidates, step 2: design six looping cook-off sounds + start bursts (offline, no editor).

  python co_extract.py   # once: WARFARE_SOUNDS waves -> Saved/AmmoCookOff/src
  python co_build.py     # -> Saved/AmmoCookOff/out/<id>_loop.wav, <id>_burst.wav, metrics.json

Every loop is seamless by construction:
  * one-shot events are processed as one-shots and summed into the loop buffer modulo its length (tails wrap);
  * beds are granular textures of L+X seconds whose last X seconds are equal-power cross-faded onto the head;
  * reverb is circular convolution, IIR filtering of a finished layer runs over three tiled periods (middle kept);
  * the master is a static gain + memoryless soft clip.
Each start burst ends on the same bed the loop starts with, so burst -> loop joins cleanly in a cue.
Output: mono 48 kHz 16-bit (the game plays it on an attached, attenuated audio component).
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
import lr_dsp as D  # noqa: E402

S = 'D:/UE5Projects/RTS_Survival/Saved/'
D.SRC_DIRS += [S + 'AmmoCookOff/src/', S + 'ImpactLayers/src/', S + 'LongRangeAudio/rollout_impacts/src/',
               S + 'IntroCinematic/audio/src/']
OUT = S + 'AmmoCookOff/out/'
R = D.RATE
TARGET_KW = -19.0   # K-weighted loop RMS (dB) every candidate is matched to


# ------------------------------------------------------------------------------------------------ helpers
def db(g):
    return 10 ** (g / 20)


def norm(x):
    return x / (np.abs(x).max() + 1e-12)


def src(name, p=1.0, trim=True, snap_db=None):
    """Normalised one-shot; snap_db adds a high-passed copy of its first ms (the crack of a detonating round)."""
    x = D.load(name)
    x = D.onset_trim(x) if trim else x
    x = norm(D.pitch(x, p))
    if snap_db is not None:
        c = D.crack_layer(x, snap_db, hp=1800, length=0.015)
        x = x.copy()
        x[:len(c)] += c
        x = norm(x)
    return x


def fade_out(x, keep, fade):
    return D.taper(x, keep, fade) if len(x) > int((keep + fade) * R) else x


def place(buf, x, t):
    """Add x into the circular buffer starting at t seconds (wraps)."""
    n = len(buf)
    i = int(t * R) % n
    while len(x):
        k = min(len(x), n - i)
        buf[i:i + k] += x[:k]
        x = x[k:]
        i = 0


def texture(name, n, rng, p=1.0, seg=(1.5, 4.0), xf=0.08):
    """Non-repeating granular bed of n samples from random segments of a source (equal-power joins)."""
    x = D.pitch(D.load(name), p)
    f = int(xf * R)
    out = np.zeros(n + f)
    pos = 0
    while pos < n:
        ln = int(rng.uniform(*seg) * R)
        ln = min(ln, len(x) - f - 1)
        s0 = int(rng.uniform(0, len(x) - ln - f - 1))
        g = x[s0:s0 + ln + f].copy()
        g[:f] *= np.sqrt(np.linspace(0, 1, f))
        g[-f:] *= np.sqrt(np.linspace(1, 0, f))
        e = min(len(out), pos + len(g))
        out[pos:e] += g[:e - pos]
        pos += ln
    return out[:n]


def loop_bed(make, L, X=1.5):
    """make(n) -> continuous signal; returns L seconds whose end flows into its start."""
    n, x = int(L * R), int(X * R)
    y = make(n + x)
    out = y[:n].copy()
    w = np.linspace(0, np.pi / 2, x)
    out[:x] = y[n:n + x] * np.cos(w) + y[:x] * np.sin(w)
    return out, y  # y kept so a burst can lead into the loop with the same material


def circ_filter(x, fn):
    """Run a stateful process over three tiled periods; keep the middle (seamless)."""
    n = len(x)
    return fn(np.tile(x, 3))[n:2 * n]


def circ_conv(x, ir):
    n = len(x)
    h = np.zeros(n)
    h[:min(n, len(ir))] = ir[:n]
    return np.real(np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(h), n))


def periodic_lfo(n, rng, cycles=(1, 6), parts=4, depth_db=4.0):
    """Slow gain wobble with integer cycles per loop (periodic), in linear gain."""
    t = np.arange(n) / n
    y = np.zeros(n)
    for _ in range(parts):
        y += np.sin(2 * np.pi * rng.integers(*cycles) * t + rng.uniform(0, 6.28)) / parts
    return db(depth_db * y)


def modal_ring(rng, base, n_modes=6, decay=(0.25, 0.9), length=1.6, spread=0.06):
    """Struck-hull resonance: decaying inharmonic sines (steel box modes)."""
    m = int(length * R)
    t = np.arange(m) / R
    y = np.zeros(m)
    ratios = [1.0, 1.58, 2.31, 3.12, 4.07, 5.4, 6.9]
    for k in range(n_modes):
        f = base * ratios[k] * (1 + rng.uniform(-spread, spread))
        y += np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t / rng.uniform(*decay)) / (1 + 0.5 * k)
    y *= 1 - np.exp(-t / 0.002)
    return norm(y)


def whistle(rng, dur, f0, f1, vib=0.03):
    """Propellant whistle: narrow band noise + tone gliding f0->f1 with vibrato and flutter."""
    m = int(dur * R)
    t = np.arange(m) / R
    glide = f0 + (f1 - f0) * (t / dur) ** rng.uniform(0.6, 1.6)
    f = glide * (1 + vib * np.sin(2 * np.pi * rng.uniform(4, 9) * t))
    tone = np.sin(2 * np.pi * np.cumsum(f) / R)
    noise = rng.standard_normal(m)
    band = np.zeros(m + 4800)
    win = np.hanning(4800)
    noise = np.pad(noise, (0, 4800))
    for i in range(0, m, 2400):  # overlap-added band-pass blocks that follow the glide
        c = f[min(i + 2400, m - 1)]
        seg = D.filt(D.filt(noise[i:i + 4800], 'highpass', c * 0.85, 4), 'lowpass', c * 1.18, 4)
        band[i:i + 4800] += seg * win
    band = band[:m]
    flutter = 1 + 0.35 * np.sin(2 * np.pi * rng.uniform(11, 23) * t) * rng.uniform(0.3, 1)
    env = np.clip(t / 0.12, 0, 1) * np.clip((dur - t) / 0.35, 0, 1)
    return norm((0.55 * tone + 1.4 * norm(band)) * flutter * env)


def thump(rng, f=48, decay=0.25, gain=-6):
    return D.sub_thump(f * rng.uniform(0.85, 1.15), decay, decay * 4, gain - 7)


def poisson_times(rng, L, rate_fn, t0=0.0):
    """Inhomogeneous Poisson event times on [0, L) by thinning; rate_fn(t) in events/s."""
    tmax = max(rate_fn(t) for t in np.linspace(0, L, 400)) + 1e-9
    out, t = [], t0
    while True:
        t += rng.exponential(1 / tmax)
        if t >= L:
            return out
        if rng.random() < rate_fn(t) / tmax:
            out.append(t)


def ir_outdoor(rng, big=False):
    return D.outdoor_ir(rng, 1.4 if big else 0.8, 0.5 if big else 0.3, 2.5 if big else 1.4, 0.0,
                        [(0.35, -14, 1500), (0.8, -20, 900)] if big else [(0.22, -18, 1800)], early=5,
                        early_gain=(0.1, 0.3))


def ir_hull(rng):
    """Small steel box: dense, short, ringing early reflections."""
    n = int(0.45 * R)
    t = np.arange(n) / R
    ir = rng.standard_normal(n) * np.exp(-t / 0.06)
    ir = D.filt(ir, 'lowpass', 2200, 2)
    for _ in range(14):
        ir[int(rng.uniform(0.001, 0.02) * R)] += rng.uniform(0.3, 0.8) * rng.choice([-1, 1])
    ir[0] += 1.5
    return ir / np.sqrt(np.sum(ir ** 2))


def kw_rms(x):
    y = D.filt(x, 'highpass', 60, 2)
    y = y + 0.58 * D.filt(y, 'highpass', 1500, 1)
    return 10 * np.log10(np.mean(y ** 2) + 1e-20)


def soft_clip(x, ceil_db=-1.0):
    c = db(ceil_db)
    knee = 0.7 * c
    a = np.abs(x)
    over = a > knee
    y = x.copy()
    y[over] = np.sign(x[over]) * (knee + (c - knee) * np.tanh((a[over] - knee) / (c - knee)))
    return y


# ---------------------------------------------------------------------------------------------- libraries
POPS_SMALL = ['explosion_small_no_tail_0%d' % i for i in range(1, 5)] + ['explosion_small_short_01', 'explosion_small_short_02']
POPS_MED = ['explosion_small_0%d' % i for i in range(1, 5)] + ['explosion_large_no_tail_0%d' % i for i in (1, 3, 5)]
BANGS = ['explosion_large_no_tail_0%d' % i for i in range(1, 7)]
BIG = ['Explosion_City_Slow_Large_Modern-0%d' % i for i in range(1, 5)] + ['explosion_large_0%d' % i for i in (1, 3, 5, 7)]
CRACKS = ['gun_submachine_auto_shot_0%d' % i for i in range(1, 10)] + ['gun_semi_auto_rifle_shot_0%d' % i for i in range(1, 9)]
RIFLE = ['gun_rifle_shot_0%d' % i for i in range(1, 5)] + ['gun_pistol_shot_0%d' % i for i in range(1, 6)]
PINGS = ['bullet_impact_metal_heavy_0%d' % i for i in range(1, 9)]
TINKLE = ['bullet_shell_bounce_metal1_%02d' % i for i in range(1, 15)] + ['bullet_shell_bounce_metal2_%02d' % i for i in range(1, 16)]
RICO = ['SmallCalibrre_ricochet_%d' % i for i in range(1, 7)] + ['Medium_Ricochet%d' % i for i in range(1, 6)]
WHIZZ = ['bullet_flyby_fast_0%d' % i for i in range(1, 10)]
DEBRIS = ['MetalDebrisCollapse_%d' % i for i in range(1, 6)]
HISS_LOOPS = ['gas_leak_0%d_loop' % i for i in range(1, 5)]
HISS_BURSTS = ['gas_leak_short_burst_0%d' % i for i in range(1, 4)] + ['gas_leak_med_burst_01', 'gas_leak_med_burst_02']
IGNITE = ['gas_large_flame_ignite_01', 'gas_large_flame_ignite_02', 'gas_med_flame_ignite_01']
FIRE = ['fire_burning_flames_crackle_loop_01', 'fire_burning_flames_crackle_loop_02', 'fire_burning_flames_crackle_loop_03']


def pick(rng, names):
    return names[rng.integers(len(names))]


def fire_bed(rng, n, roar_db=0.0, crackle_db=0.0, low=False):
    """Fire: a pitched-down low roar + an untouched crackle layer (+ deep rumble when low)."""
    roar = D.filt(texture('fire_burning_flames_crackle_loop_03', n, rng, p=0.65, seg=(2, 5)), 'lowpass', 1400, 2)
    crack = texture(pick(rng, FIRE), n, rng, p=rng.uniform(0.95, 1.1), seg=(1.5, 3.5))
    y = db(roar_db - 5) * norm(roar) + db(crackle_db) * norm(crack)
    if low:
        y += db(roar_db - 17) * norm(D.filt(texture('cinematic_deep_bass_rumble_01', n, rng, p=0.8, seg=(1.5, 3)), 'lowpass', 160, 2))
    return y


# ---------------------------------------------------------------------------------------------- candidates
def c1_sparse_heavy(rng, L):
    """A: slow, heavy shell pops over a deep fire roar."""
    n = int(L * R)
    bed, bed_raw = loop_bed(lambda m: fire_bed(rng, m, roar_db=6, crackle_db=-9, low=True), L)
    bed *= periodic_lfo(n, rng, (1, 4), depth_db=4)
    ev = np.zeros(n)
    t = rng.uniform(0.3, 1.0)
    times = []
    while t < L - 0.2:
        times.append(t)
        t += rng.uniform(2.8, 6.0)
    for t in times:
        g = rng.uniform(-6, 0)
        x = src(pick(rng, POPS_MED), rng.uniform(0.5, 0.7), snap_db=-6)
        x = fade_out(x, 2.0, 0.8) * db(g)
        place(ev, x, t)
        place(ev, thump(rng, 38, 0.4, g - 2), t)
        if rng.random() < 0.7:
            place(ev, fade_out(src(pick(rng, DEBRIS), rng.uniform(0.7, 0.9)), 1.6, 0.6) * db(g - 12), t + rng.uniform(0.15, 0.4))
        if rng.random() < 0.35:
            place(ev, src(pick(rng, PINGS), rng.uniform(0.75, 0.95)) * db(g - 12), t + rng.uniform(0.05, 0.3))
    for t in poisson_times(rng, L, lambda _: 0.06):  # rare lone crack between the heavies
        place(ev, src(pick(rng, POPS_SMALL), rng.uniform(0.9, 1.2)) * db(rng.uniform(-22, -15)), t)
    ev = circ_conv(ev, ir_outdoor(rng, big=True) * 0.35) + ev
    return (bed, ev), dict(bed=bed_raw, events=len(times), first=times[0])


def c2_rattle(rng, L):
    """B: dense small-arms rattle - belts of MG and rifle rounds cooking off in clusters, whizzes and tinkles."""
    n = int(L * R)
    bed, bed_raw = loop_bed(lambda m: D.filt(fire_bed(rng, m, roar_db=-14, crackle_db=0), 'highpass', 350, 2), L)
    ev = np.zeros(n)
    count = 0
    starts = poisson_times(rng, L, lambda _: 0.85)
    for t0 in starts:
        k = int(rng.integers(3, 16))
        t = t0
        base = rng.uniform(-10, -3)
        for _ in range(k):
            name = pick(rng, CRACKS) if rng.random() < 0.8 else pick(rng, RIFLE)
            x = fade_out(src(name, rng.uniform(0.85, 1.35)), 0.25, 0.25) * db(base + rng.uniform(-6, 1))
            place(ev, x, t)
            count += 1
            if rng.random() < 0.12:
                place(ev, src(pick(rng, WHIZZ), rng.uniform(0.9, 1.15)) * db(base - 10), t + 0.02)
            if rng.random() < 0.18:
                place(ev, src(pick(rng, RICO), rng.uniform(0.9, 1.3)) * db(base - 9), t + rng.uniform(0.02, 0.12))
            t += rng.exponential(0.07) + 0.025
    for t in poisson_times(rng, L, lambda _: 1.6):  # stray single rounds
        place(ev, fade_out(src(pick(rng, CRACKS), rng.uniform(0.9, 1.3)), 0.2, 0.2) * db(rng.uniform(-18, -9)), t)
        count += 1
    for t in poisson_times(rng, L, lambda _: 1.2):  # casings / fragments tinkling on the hull
        place(ev, src(pick(rng, TINKLE), rng.uniform(0.9, 1.2)) * db(rng.uniform(-26, -18)), t)
    ev = circ_conv(ev, ir_outdoor(rng) * 0.3) + ev
    return (bed, ev), dict(bed=bed_raw, events=count, first=starts[0])


def c3_escalation(rng, L):
    """C: cyclic swell - a lull, pops getting faster, one big cook-off blast, debris rain, back to the lull."""
    n = int(L * R)
    tb = 0.78 * L  # big bang position in the cycle
    swell = lambda t: (t / tb) ** 2.2 if t < tb else max(0.0, 1 - (t - tb) / (L - tb)) ** 3  # noqa: E731
    bed, bed_raw = loop_bed(lambda m: fire_bed(rng, m, roar_db=0, crackle_db=-2, low=True), L)
    tt = np.arange(n) / R
    bed_gain = db(-7 + 7 * np.array([swell(t) for t in tt[::480]]))
    bed *= np.interp(tt, tt[::480], bed_gain)
    ev = np.zeros(n)
    times = poisson_times(rng, L, lambda t: 0.6 + 4.2 * swell(t) if t < tb - 0.25 or t > tb + 3.0 else 0.0)
    for t in times:
        s = swell(t)
        if rng.random() < 0.25 + 0.35 * s:
            x = fade_out(src(pick(rng, POPS_MED), rng.uniform(0.7, 1.0), snap_db=-8), 1.0, 0.5) * db(-14 + 8 * s + rng.uniform(-3, 2))
        else:
            x = fade_out(src(pick(rng, POPS_SMALL + CRACKS[:4]), rng.uniform(0.8, 1.3)), 0.4, 0.3) * db(-18 + 8 * s + rng.uniform(-4, 2))
        place(ev, x, t)
        if rng.random() < 0.15:
            place(ev, src(pick(rng, PINGS), rng.uniform(0.8, 1.1)) * db(-22 + 6 * s), t + 0.05)
    big = np.zeros(int(4.5 * R))  # the blast: layered big explosion + heavy bang + sub + metal debris rain
    big[:len(x := fade_out(src(pick(rng, BIG), 0.9, trim=True), 3.2, 1.0))] += x[:len(big)]
    b2 = fade_out(src(pick(rng, BANGS), 0.8), 1.0, 0.4)
    big[:len(b2)] += 0.7 * b2
    s3 = thump(rng, 36, 0.6, -2)
    big[:len(s3)] += s3[:len(big)]
    for k in range(3):
        d = fade_out(src(DEBRIS[(k + rng.integers(5)) % 5], rng.uniform(0.85, 1.0)), 2.0, 0.8) * db(-12 - 3 * k)
        o = int((0.3 + 0.5 * k) * R)
        big[o:o + len(d)] += d[:max(0, len(big) - o)]
    place(ev, D.drive(big, 0.25) * db(-2), tb)
    ev = circ_conv(ev, ir_outdoor(rng, big=True) * 0.4) + ev
    return (bed, ev), dict(bed=bed_raw, events=len(times) + 1, first=times[0] if times else 0.5, bang_s=tb, roll_to=9.0)


def c4_inside_hull(rng, L):
    """D: muffled detonations inside the closed hull - low thuds, the steel box ringing, clanks; fire heard through armour."""
    n = int(L * R)
    hull_ir = ir_hull(rng)
    bed, bed_raw = loop_bed(lambda m: D.filt(fire_bed(rng, m, roar_db=2, crackle_db=-8, low=True), 'lowpass', 1100, 2), L)
    hum = np.zeros(n)  # sympathetic low drone of the hull, periodic
    tt = np.arange(n) / R
    for f, a in ((round(58 * L) / L, 1.0), (round(91.6 * L) / L, 0.5)):
        hum += a * np.sin(2 * np.pi * f * tt)
    bed = bed + 0.05 * norm(hum) * periodic_lfo(n, rng, (2, 7), depth_db=6) * np.abs(bed).max()
    ev = np.zeros(n)
    times = []
    t = rng.uniform(0.2, 0.8)
    while t < L - 0.1:
        times.append(t)
        t += rng.uniform(0.7, 2.8) if rng.random() < 0.7 else rng.uniform(0.12, 0.35)  # some double-thuds
    base = rng.uniform(70, 95)
    for t in times:
        g = rng.uniform(-8, 0)
        x = src(pick(rng, POPS_MED + POPS_SMALL), rng.uniform(0.55, 0.8))
        x = D.filt(fade_out(x, 0.8, 0.5), 'lowpass', rng.uniform(450, 900), 4)
        ring = modal_ring(rng, base * rng.uniform(0.92, 1.08), decay=(0.2, 0.7))
        place(ev, norm(x) * db(g), t)
        place(ev, ring * db(g - 10), t)
        place(ev, thump(rng, 52, 0.18, g - 3), t)
        if rng.random() < 0.4:
            c = D.filt(src(pick(rng, PINGS), rng.uniform(0.6, 0.8)), 'lowpass', 2200, 2)
            place(ev, norm(c) * db(g - 13), t + rng.uniform(0.04, 0.25))
    for t in poisson_times(rng, L, lambda _: 0.6):  # small rattles of loose kit inside
        c = D.filt(src(pick(rng, TINKLE), rng.uniform(0.7, 0.9)), 'lowpass', 1800, 2)
        place(ev, norm(c) * db(rng.uniform(-30, -22)), t)
    ev = circ_conv(ev, hull_ir) * 0.8 + ev * 0.5
    return (bed, ev), dict(bed=bed_raw, events=len(times), first=times[0], post_lp=2600)


def c5_venting(rng, L):
    """E: propellant venting - charges burning out through the hatches: hiss, whistles, torch roar, a few pops."""
    n = int(L * R)

    def bedf(m):
        hiss = D.filt(texture(pick(rng, HISS_LOOPS), m, rng, p=0.75, seg=(0.6, 1.4), xf=0.05), 'highpass', 500, 2)
        hiss2 = D.filt(texture('background_gas_air_vent_hiss_loop_02', m, rng, p=0.6, seg=(1.5, 3)), 'lowpass', 2500, 2)
        fizz = D.filt(texture('fuse_burning_bomb_dynamite_loop_01', m, rng, p=0.8, seg=(0.8, 2)), 'highpass', 900, 2)
        return 0.55 * norm(hiss) + 0.6 * norm(hiss2) + 0.35 * norm(fizz) + 0.8 * norm(fire_bed(rng, m, roar_db=0, crackle_db=-6))

    bed, bed_raw = loop_bed(bedf, L)
    bed *= periodic_lfo(n, rng, (2, 9), depth_db=5)
    ev = np.zeros(n)
    t = rng.uniform(0.2, 1.0)
    nwh = 0
    while t < L:  # whistling vents (one after another, sometimes overlapping)
        dur = rng.uniform(1.4, 4.5)
        f0 = rng.uniform(900, 2100)
        place(ev, whistle(rng, dur, f0, f0 * rng.uniform(0.75, 1.5)) * db(rng.uniform(-7, -2)), t)
        nwh += 1
        t += dur * rng.uniform(0.5, 1.1) + rng.uniform(0.1, 1.2)
    torch = poisson_times(rng, L, lambda _: 0.22)
    for t in torch:  # torch-like roaring gusts
        x = src(pick(rng, HISS_BURSTS), rng.uniform(0.45, 0.65))
        x = D.filt(x, 'lowpass', 1800, 2)
        place(ev, norm(x) * db(rng.uniform(-9, -4)), t)
        place(ev, src(pick(rng, IGNITE), rng.uniform(0.6, 0.8)) * db(-12), t)
    pops = poisson_times(rng, L, lambda _: 0.35)
    for t in pops:
        place(ev, fade_out(src(pick(rng, POPS_SMALL), rng.uniform(0.75, 1.1)), 0.6, 0.3) * db(rng.uniform(-12, -5)), t)
    ev = circ_conv(ev, ir_outdoor(rng) * 0.3) + ev
    return (bed, ev), dict(bed=bed_raw, events=nwh + len(torch) + len(pops), first=0.3, whistles=nwh)


def c6_documentary(rng, L):
    """F: realistic mixed cook-off - fire, irregular pops of every size, short MG strings, pings, one medium blast."""
    n = int(L * R)
    bed, bed_raw = loop_bed(lambda m: fire_bed(rng, m, roar_db=-1, crackle_db=-1, low=True), L)
    bed *= periodic_lfo(n, rng, (1, 5), depth_db=3)
    ev = np.zeros(n)
    count = 0
    times = poisson_times(rng, L, lambda _: 0.9)
    for t in times:
        r = rng.random()
        if r < 0.45:
            x = fade_out(src(pick(rng, POPS_SMALL), rng.uniform(0.8, 1.15)), 0.6, 0.3) * db(rng.uniform(-14, -7))
        elif r < 0.8:
            x = fade_out(src(pick(rng, POPS_MED), rng.uniform(0.7, 0.95), snap_db=-7), 1.2, 0.5) * db(rng.uniform(-10, -3))
            if rng.random() < 0.4:
                place(ev, fade_out(src(pick(rng, DEBRIS), 0.95), 1.0, 0.5) * db(-22), t + 0.2)
        else:  # short string of rounds
            tt = t
            for _ in range(int(rng.integers(2, 7))):
                place(ev, fade_out(src(pick(rng, CRACKS), rng.uniform(0.9, 1.25)), 0.2, 0.2) * db(rng.uniform(-16, -9)), tt)
                tt += rng.exponential(0.08) + 0.03
                count += 1
            x = np.zeros(1)
        place(ev, x, t)
        count += 1
        if rng.random() < 0.2:
            place(ev, src(pick(rng, PINGS + RICO), rng.uniform(0.85, 1.1)) * db(-20), t + rng.uniform(0.03, 0.2))
    tb = rng.uniform(0.35, 0.6) * L  # one medium blast per loop
    blast = fade_out(src(pick(rng, BANGS), 0.85, snap_db=-6), 1.0, 0.5)
    place(ev, blast * db(-1), tb)
    place(ev, thump(rng, 40, 0.45, -5), tb)
    place(ev, fade_out(src(pick(rng, DEBRIS), 0.9), 2.0, 0.8) * db(-13), tb + 0.25)
    for t in poisson_times(rng, L, lambda _: 0.5):
        place(ev, src(pick(rng, TINKLE), rng.uniform(0.85, 1.1)) * db(rng.uniform(-28, -20)), t)
    ev = circ_conv(ev, ir_outdoor(rng, big=True) * 0.35) + ev
    return (bed, ev), dict(bed=bed_raw, events=count + 1, first=times[0], bang_s=round(tb, 2))


# ----------------------------------------------------------------------------------------------- bursts
def burst(rng, cid, loop, B=1.8):
    """Start burst: ignition whoomph + first detonation over the loop's own last B seconds (faded in).

    Because the burst ends on exactly the samples that precede the loop's first sample, burst -> loop joins as
    seamlessly as the loop wraps onto itself (the loop's wrapped tails are already in place)."""
    m = int(B * R)
    lead = loop[-m:] * np.clip(np.arange(m) / (0.9 * R), 0, 1) ** 1.5  # loop material swells up from nothing
    y = np.zeros(m + int(2 * R))
    style = {'c1': ('POPS_MED', 0.7, 0), 'c2': ('CRACKS', 1.0, -4), 'c3': ('POPS_MED', 0.8, -2),
             'c4': ('POPS_MED', 0.6, 0), 'c5': ('IGNITE', 0.7, 0), 'c6': ('BANGS', 0.85, -2)}[cid]
    ign = src(pick(rng, IGNITE), 0.6) * db(-6)
    y[:len(ign)] += ign
    hit = fade_out(src(pick(rng, globals()[style[0]]), style[1]), 1.0, 0.6) * db(style[2])
    if cid == 'c4':
        hit = norm(D.filt(hit, 'lowpass', 750, 4)) + 0.3 * modal_ring(rng, 82)
    o = int(0.06 * R)
    y[o:o + len(hit)] += hit[:len(y) - o]
    th = thump(rng, 40, 0.35, -3)
    y[o:o + len(th)] += th
    if cid == 'c2':  # the first belt goes up at once
        t = 0.25
        while t < 1.3:
            x = fade_out(src(pick(rng, CRACKS), rng.uniform(0.9, 1.3)), 0.2, 0.15) * db(rng.uniform(-9, -3))
            i = int(t * R)
            y[i:i + len(x)] += x[:len(y) - i]
            t += rng.exponential(0.06) + 0.03
    if cid == 'c5':
        w = whistle(rng, 1.4, 1500, 2100) * db(-12)
        i = int(0.3 * R)
        y[i:i + len(w)] += w[:len(y) - i]
    if cid in ('c1', 'c3', 'c6'):
        d = fade_out(src(pick(rng, DEBRIS), 0.95), 1.2, 0.5) * db(-14)
        i = int(0.3 * R)
        y[i:i + len(d)] += d[:len(y) - i]
    y = y[:m]
    y[-int(0.5 * R):] *= np.linspace(1, 0, int(0.5 * R)) ** 2  # burst events give way to the loop
    if cid == 'c4':
        y = D.filt(y, 'lowpass', 2600, 2)
    return y, lead


BED_BELOW_DB = {'c1': 7.0, 'c2': 7.0, 'c3': 6.0, 'c4': 6.0, 'c5': 3.5, 'c6': 7.0}


def mix_layers(cid, bed, ev, post_lp=None):
    """Bed at a set level under the events (power-additive), master high-pass (+ hull low-pass), circular."""
    tot = TARGET_KW
    bed_t = tot - BED_BELOW_DB[cid]
    ev_t = 10 * np.log10(10 ** (tot / 10) - 10 ** (bed_t / 10))
    mix = bed * db(bed_t - kw_rms(bed)) + ev * db(ev_t - kw_rms(ev))
    mix = circ_filter(mix, lambda y: D.filt(y, 'highpass', 55, 2))
    if post_lp:
        mix = circ_filter(mix, lambda y: D.filt(y, 'lowpass', post_lp, 2))
    return mix, db(ev_t - kw_rms(ev))


CANDIDATES = [
    ('c1', 'Schwelbrand', c1_sparse_heavy, 26.0, 11),
    ('c2', 'MG-Gurt', c2_rattle, 22.0, 22),
    ('c3', 'Aufschaukeln', c3_escalation, 28.0, 33),
    ('c4', 'Im Rumpf', c4_inside_hull, 24.0, 44),
    ('c5', 'Treibladung', c5_venting, 25.0, 55),
    ('c6', 'Wochenschau', c6_documentary, 27.0, 66),
]


def seam_check(x):
    """Boundary sample jump and 20 ms RMS step at the wrap vs the rest of the file (ratio ~1 = invisible)."""
    d = np.abs(np.diff(np.concatenate([x, x[:1]])))
    w = int(0.02 * R)
    rms = lambda a: np.sqrt(np.mean(a ** 2) + 1e-20)  # noqa: E731
    steps = [abs(20 * np.log10(rms(x[i:i + w]) / rms(x[i - w:i]))) for i in range(w, len(x) - w, w)]
    wrap = abs(20 * np.log10(rms(x[:w]) / rms(x[-w:])))
    return dict(jump_ratio=round(float(d[-1] / (np.percentile(d, 99) + 1e-12)), 3),
                rms_step_wrap_db=round(float(wrap), 2), rms_step_p95_db=round(float(np.percentile(steps, 95)), 2))


def join_check(b, loop):
    """Burst -> loop junction: sample jump vs the loop's own 99th-percentile step, and 20 ms RMS step."""
    d = np.abs(np.diff(loop))
    w = int(0.02 * R)
    rms = lambda a: np.sqrt(np.mean(a ** 2) + 1e-20)  # noqa: E731
    return dict(jump_ratio=round(float(abs(loop[0] - b[-1]) / (np.percentile(d, 99) + 1e-12)), 3),
                rms_step_db=round(float(abs(20 * np.log10(rms(loop[:w]) / rms(b[-w:])))), 2))


def main():
    os.makedirs(OUT, exist_ok=True)
    only = sys.argv[1:]
    metrics = {}
    if os.path.isfile(OUT + 'metrics.json'):
        metrics = json.load(open(OUT + 'metrics.json'))
    loops = {}
    for cid, name, fn, L, seed in CANDIDATES:
        if only and cid not in only:
            continue
        rng = np.random.default_rng(seed)
        (bed, ev), info = fn(rng, L)
        mix, ev_gain = mix_layers(cid, bed, ev, info.get('post_lp'))
        gain = db(TARGET_KW - kw_rms(mix))
        ev_gain *= gain
        loop = soft_clip(mix * gain)
        if info.get('roll_to') is not None:  # rotate the cycle (circular, seam untouched)
            loop = np.roll(loop, int((info['roll_to'] - info['bang_s']) * R))
            info['bang_s'] = info.pop('roll_to')
        info.pop('bed')
        hit, lead = burst(np.random.default_rng(seed + 1), cid, loop)
        hit_kw = {'c1': -10, 'c2': -11, 'c3': -10, 'c4': -12, 'c5': -12, 'c6': -10}[cid]
        b = soft_clip(hit * db(hit_kw - D.kweight_st(hit)) + lead)
        sf.write(OUT + '%s_loop.wav' % cid, loop.astype(np.float32), R, subtype='PCM_16')
        sf.write(OUT + '%s_burst.wav' % cid, b.astype(np.float32), R, subtype='PCM_16')
        # preview of the in-game use: burst then two loop passes
        sf.write(OUT + '%s_ingame_preview.wav' % cid, np.concatenate([b, loop, loop]).astype(np.float32), R, subtype='PCM_16')
        loops[cid] = loop
        m = D.describe(loop)
        m.update(name=name, loop_s=L, burst_s=round(len(b) / R, 2), events=info['events'],
                 events_per_s=round(info['events'] / L, 2), kw_rms=round(kw_rms(loop), 2),
                 clip_share=round(float(np.mean(np.abs(loop) > db(-1.5))), 5), seam=seam_check(loop),
                 burst_join=join_check(b, loop),
                 **{k: v for k, v in info.items() if k not in ('first', 'events')})
        metrics[cid] = m
        print(cid, name, json.dumps(m))
    if len(loops) == 6:
        ids = sorted(loops)
        metrics['_distance'] = {a + '-' + b: D.distance(loops[a][:10 * R], loops[b][:10 * R])
                                for i, a in enumerate(ids) for b in ids[i + 1:]}
        print(json.dumps(metrics['_distance']))
    json.dump(metrics, open(OUT + 'metrics.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
