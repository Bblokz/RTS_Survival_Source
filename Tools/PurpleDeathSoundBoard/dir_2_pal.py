"""Agent 2: the materials. Every family has its own hits, tears, voices and falling pieces; the rows are built from these."""
from kit import *


# ---- general --------------------------------------------------------------------------------------------------------------
def L(sec, *layers):
    """Layers are (signal, second, dB)."""
    b = buf(sec)
    for x, at, db in layers: put(b, x, at, db)
    return b


def up(x, low=0.1, p=1.5): return x * (low + (1 - low) * np.linspace(0, 1, len(x)) ** p)
def down(x, p=1.5, low=0.0): return x * (low + (1 - low) * np.linspace(1, 0, len(x)) ** p)
def cut(x, s, out=0.03): return k.fade(x[: int(s * SR)], 0, min(out, s / 2))
def sh(x, *pts): return k.shape(x, pts)
def bell(sec, rise=0.3): t = tt(sec); return np.minimum(t / (rise * sec), 1) ** 1.2 * np.minimum((sec - t) / ((1 - rise) * sec), 1) ** 1.3


def run(rng, pattern, sec, a=0.0, b=0.0, n=4, curve=1.0):
    """Recordings laid end to end (soft joints) and played for exactly sec seconds while the pitch slides from a to b semitones."""
    c = int(.03 * SR); x = np.zeros(0)
    for _ in range(n):
        y = k.level(k.fade(k.pick(rng, pattern), .03, .03), 0)
        if len(x) > c and len(y) > c: x[-c:] += y[:c]; y = y[c:]
        x = np.concatenate([x, y])
    q = np.linspace(0, 1, int(round(sec * SR))); w = np.cumsum(2 ** ((a + (b - a) * q ** curve) / 12)) % (len(x) - 1)
    return pd.unit(np.interp(w, np.arange(len(x)), x))


def hitof(rng, pattern, semis=0.0, sec=None):
    x = k.pitched(k.pick(rng, pattern), semis); i = np.argmax(np.abs(x) > .25 * np.abs(x).max()); x = x[max(i - 60, 0):]     # starts on the hit
    return cut(x, sec, .6 * sec) if sec else x


def body(rng, f0, f1, dec, parts=(1, 2, 3, 4, 5, 6), tilt=0.72, sec=None):
    """A dropping low note with enough overtones for a small speaker."""
    t = tt(sec or dec * 6); f = f1 + (f0 - f1) * np.exp(-t / (.35 * dec)); s = np.zeros(len(t))
    for i, p in enumerate(parts): s += tilt ** i * osc(f * p) * np.exp(-t * (1 + .22 * i) / dec)
    return k.fade(s, .0015, .01)


def air(rng, sec, *pts, width=0.5):
    """Rushing air whose colour moves: pts are (second, Hz)."""
    n = int(round(sec * SR)); w = rng.normal(0, 1, n); f = np.log2(np.interp(tt(sec), [p[0] for p in pts], [p[1] for p in pts])); s = np.zeros(n)
    for c in np.arange(6.5, 13.6, .5): s += np.exp(-((f - c) / width) ** 2) * pd.unit(pd.band(w, 2 ** (c - .25), 2 ** (c + .25), 3))
    return pd.unit(s)


def comb_sweep(x, *pts, width=0.35):
    """A recording heard through a mouth that moves: only a band around pts (second, Hz) is left."""
    f = np.log2(np.interp(np.arange(len(x)) / SR, [p[0] for p in pts], [p[1] for p in pts])); s = np.zeros(len(x))
    for c in np.arange(6.5, 13.6, .25): s += np.exp(-((f - c) / width) ** 2) * pd.band(x, 2 ** (c - .125), 2 ** (c + .125), 4)
    return pd.unit(s)


def flutter(x, rate, depth=1.0, sharp=4.0):
    """Chops x in soft-edged pulses: rate per second, number or curve."""
    ph = np.cumsum(np.broadcast_to(np.asarray(rate, float), x.shape)) / SR % 1
    return x * (1 - depth + depth * np.exp(-sharp * ph) * np.minimum(ph / .04, 1))


def accel(rng, sec, g0, ratio, floor, loose=0.06):
    at, g, o = 0.0, g0, []
    while at < sec - .012: o.append(at); at += g * rng.uniform(1 - loose, 1 + loose); g = max(g * ratio, floor)
    return o


def ticks(rng, sec, times, make, lo=-11.0, hi=0.0, p=1.0):
    """make(rng, q) at every time; louder towards the end."""
    b = buf(sec)
    for at in times: q = at / sec; put(b, make(rng, q), at, lo + (hi - lo) * q ** p + rng.uniform(-1, 1))
    return b


KN = (0.0, 0.98, 1.78)
def knocks(rng, make, bed, dbs=(-4, -2, 0), bed_db=-5):
    b = fit(k.level(bed, bed_db), 2.5)
    for n, at in enumerate(KN): put(b, make(rng, n), at, dbs[n])
    return b


def rain(rng, sec, count, make, early=2.0, lo=-16, hi=0):
    b = buf(sec)
    for _ in range(count): u = rng.uniform() ** early; put(b, make(rng), sec * .92 * u, rng.uniform(lo, hi) - 8 * u)
    return b


# ---- A flesh --------------------------------------------------------------------------------------------------------------
def muscle(r, st=-10, sec=0.5): return L(sec, (hitof(r, "bullet_impact_body_thump_*", st), 0, 0), (hitof(r, "footstep_mud_land_*", st + 2), 0.004, -5), (pd.band(hitof(r, "bullet_impact_body_flesh_*", st + 6), 250, 1800), 0, -8))
def slap(r, st=0, sec=0.35): return pd.band(L(sec, (hitof(r, "bullet_impact_body_flesh_*", st), 0, 0), (hitof(r, "footstep_water_land_*", st - 4), 0, -6), (hitof(r, "bullet_impact_mud_*", st), .006, -5)), 60, 1900, 2)
def pluck(r, st=0, sec=0.12): return cut(L(.3, (hitof(r, "bow_crossbow_arrow_shoot_type3_*", st), 0, 0), (k.pitched(k.pick(r, "water_drop_drip_single_*"), st), .004, -5)), sec, .08)
def tendon(r, sec, a, b): x = run(r, "bow_crossbow_arrow_draw_stretch2_*", sec, a, b, 6); y = run(r, "foley_leather_stretch_couch_chair_*", sec, a - 3, b - 3, 5); return pd.unit(k.level(x, 0) + k.level(y, -4))
def rip(r, sec, st=0): return pd.band(down(grains(pd.unit(np.concatenate([k.pick(r, "S_Cactus_Destroyed*"), k.pick(r, "S_SmallCaliber_ImpactFlesh*")])), r, sec, .05, 90, semis=(st - 4, st + 4)), .8, .05), 90, 2200, 2)
def phlegm(r, sec, rate, st=0):
    """Fluid that rattles in a windpipe."""
    n = int(round(sec * SR)); x = grains(k.pick(r, "footstep_water_splash_heavy_wading_*"), r, sec, .07, 70, semis=(st - 3, st + 3)) + .5 * r.normal(0, .3, n)
    v = throat(rate, sec, r, ((420, 980, 2300), (610, 1250, 2500)), .6, .3)
    return pd.unit(.55 * v + pd.unit(flutter(sum(resonate(x, f, 3) for f in (450, 1050, 2300)), rate)))
def slop(r, sec, n, st=-3, early=1.5): return rain(r, sec, n, lambda r: cut(hitof(r, str(r.choice(["footstep_mud_walk_*", "water_drops_drips_multiple_*", "footstep_water_land_*"])), st + r.uniform(-4, 4)), .3, .15), early)


# ---- B glass --------------------------------------------------------------------------------------------------------------
THICK = (1, 1.63, 2.41, 3.37, 4.6, 6.2)
def ping(r, f, dec=0.12, sec=0.5): x = ring_modes(f, sec, r, dec); p = pd.unit(pd.peel(r, 1, 1500, 7000)); x[: len(p)] += .35 * p[: len(x)]; return x
def slab(r, f, dec=0.16, sec=0.9): return L(sec, (ring_modes(f, sec, r, dec, THICK, .85, .006), 0, 0), (body(r, f * .9, f * .55, .08, THICK[:4]), 0, -4), (hitof(r, "bullet_impact_rock_*", -5, .03), 0, -14))
def crack(r, st=0, sec=0.5): x = cut(hitof(r, "footstep_ice_crack_spilt_01_*", st), sec, .3); return pd.unit(pd.unit(x) * .3 + pd.unit(sum(resonate(x, f, 25) for f in (560, 910, 1490, 2350))))
def smash(r, sec, n=60, lo=900, hi=6500, dec=0.06): return L(sec, (shards(r, sec, n, lo, hi, 2.6, dec), .008, 0), (cut(hitof(r, "footstep_ice_crunchy_land_*", -2), .25, .2), 0, -10), (hitof(r, "bullet_impact_rock_*", 3, .03), 0, -10))
def sing(r, sec, pts, rough=.15):
    """Rubbed glass: the tone with the wet finger's rub in it (a stick-slip roughness and a breath of friction that follow the note)."""
    f = np.exp(np.interp(tt(sec), [p[0] for p in pts], np.log([p[1] for p in pts]))); n = len(f)
    x = bowed(f, sec, r, rough=rough + .15); rub = air(r, sec, *[(a, min(3.2 * b, 6000)) for a, b in pts], width=.45) * (.6 + .4 * smooth(r, n, 9, 45))
    return pd.unit(x * (1 + .18 * smooth(r, n, 3, 11)) + .3 * rub)
def grit(r, sec, rate, lo=900, hi=4500):
    """Glass pieces shaken in a glass jar."""
    at, o = 0.0, []; rate = np.broadcast_to(np.asarray(rate, float), (int(round(sec * SR)),))
    while at < sec - .01: o.append(at); at += r.exponential(1 / rate[int(at * SR)])
    x = clicks(r, o, sec, lambda r: ring_modes(np.exp(r.uniform(np.log(lo), np.log(hi))), .12, r, r.uniform(.008, .03), (1, 1.83, 2.71, 4.1)), .4)
    return pd.unit(x + .5 * sum(resonate(x, f, 20) for f in (640, 1480)))


# ---- C swarm --------------------------------------------------------------------------------------------------------------
def tap(r, lo=1200, hi=4200, dec=0.006): return chitin(r, lo, hi, dec)
def box(x, f=(210, 390, 720), q=5): return pd.unit(x * .5 + sum(resonate(x, a, q) for a in f))
def legs(r, sec, n, width, f=(210, 390, 720), lo=700, hi=3600):
    """n legs that come down together within width seconds, on something hollow."""
    at = np.sort(np.abs(r.normal(0, width, n))); at -= at[0]
    return box(clicks(r, at[at < sec - .05], sec, lambda r: tap(r, lo, hi, .008), .3), f)
def husk(r, st=0, sec=0.5): return L(sec, (box(clicks(r, sec * .8 * r.uniform(0, 1, int(130 * sec)) ** 1.6, sec, lambda r: tap(r, 900, 4200, .005), .4), (480, 860, 1500), 4), 0, 0), (cut(hitof(r, "S_KU_Crush_Reeds*", st), .2, .15), 0, -7))
def spill(r, sec, n, early=1.8, lo=1000, hi=4800): return clicks(r, sec * .95 * r.uniform(0, 1, n) ** early, sec, lambda r: tap(r, lo, hi, .007), .45)
def file(r, sec, a, b, res=(900, 1700, 3100), q=9, p=1.0): return stridulate(r, sec, a * (b / a) ** (np.linspace(0, 1, int(round(sec * SR))) ** p), res, q)
def wings(r, sec, n=12, lo=70, hi=190): return pd.unit(pd.band(swarm(r, sec, n, lo, hi), 120, 5200, 2))


# ---- D leviathan ------------------------------------------------------------------------------------------------------------
def sperm(r, up_=1.0):
    """The click of a sperm whale: one hard pulse that comes back twice inside the head."""
    x = np.zeros(int(.05 * SR))
    for d, a in ((0, 1), (.0052, .6), (.0104, .3)): x[int(d * SR)] = a * r.uniform(.8, 1)
    return pd.unit(sum(g * resonate(x, f * up_ * r.uniform(.96, 1.04), 4) for f, g in ((720, .8), (1500, 1), (2900, .8))))
def deep(x, r, dec=0.5, share=0.16, hi=1500): return space(x, r, dec, share, 70, hi)
def boom(r, f0=150, f1=58, dec=0.28, sec=1.0): return L(sec, (body(r, f0, f1, dec, sec=sec), 0, 0), (down(pd.noise(r, int(.35 * SR), 150, 900), 3), 0, -6), (down(pd.noise(r, int(.05 * SR), 500, 2600), 2), 0, -7))
def call(r, sec, *pts, growl=.12, tilt=.6): return whale(sec, pts, r, 8, tilt, growl)
def bubbles(r, sec, n, lo=180, hi=800, early=1.0):
    b = buf(sec)
    for _ in range(n):
        d = r.uniform(.03, .09); t = tt(d); f = np.exp(r.uniform(np.log(lo), np.log(hi)))
        pd.add(b, np.sin(TAU * f * (t + 3.5 * t * t)) * np.sin(np.pi * t / d) ** .6 * np.exp(-2.5 * t / d) * r.uniform(.2, 1), (sec - .1) * r.uniform() ** early, False)
    return pd.unit(b)
def blow(r, sec, f0=900, f1=350, rise=.06): return air(r, sec, (0, f0), (sec, f1), width=.8) * bell(sec, rise)


# ---- E stolen ---------------------------------------------------------------------------------------------------------------
BAR = (1, 2.76, 5.40, 8.93)
def bar(r, f, sec=.6, dec=.16): return ring_modes(f * r.uniform(.94, 1.06), sec, r, dec, BAR, .85, .003)
def clank(r, st=0, sec=0.5): return L(sec, (bar(r, 520 * 2 ** (st / 12), sec), 0, 0), (hitof(r, "metal_tin_impacts_deep_*", st), 0, -5), (hitof(r, "bullet_impact_metal_heavy_*", st), 0, -8))
def hammer(r, st=-8, sec=1.2): return L(sec, (bar(r, 330 * 2 ** (st / 12), sec, .3), 0, 0), (hitof(r, "metal_drum_impact_thud_*", st), 0, -4), (cut(hitof(r, "metal_sheet_impacts_*", st), sec, .7 * sec), 0, -9), (body(r, 170, 70, .1), 0, -5))
def oldbell(r, f, sec=1.5, dec=0.6):
    """A cracked church bell: it buzzes where the crack is."""
    x = ring_modes(f, sec, r, dec, (.5, 1, 1.19, 1.5, 2, 2.74, 3.76, 5.1), .8, .005); return pd.unit(x + .5 * pd.band(np.maximum(x, .2) - .2, 400, 5000))
def motor(r, sec, a, b, pat="S_Engine_GasHeavy*"): return pd.unit(crush(run(r, pat, sec, a, b, 2), 2.5))
def siren(r, sec, *pts):
    f = np.exp(np.interp(tt(sec), [p[0] for p in pts], np.log([p[1] for p in pts]))); x = osc(f, "pulse", .4) + .6 * osc(f * 1.2, "pulse", .35)
    return pd.unit(sum(g * resonate(x, a, 3) for a, g in ((650, 1), (1300, .8), (2600, .5))) * (1 + .25 * smooth(r, len(f), 15, 45)))
def scream(r, sec, carrier, a=-4, b=-4, who="RunOverScream_Male*"): return talk(run(r, who, sec, a, b, 1), carrier, 24, 120, 7000)
def junk(r, sec, n, st=0, early=1.8): return rain(r, sec, n, lambda r: cut(hitof(r, str(r.choice(["metal_tin_impacts_soft_*", "metal_tin_impacts_deep_*", "knife_hit_small_*"])), st + r.uniform(-4, 5)), .25, .2), early)
def static(r, sec): i = r.uniform(0, 15); return pd.unit(k.raw("S_BerlinSpot_RadioStatic")[int(i * SR): int(i * SR) + int(sec * SR)])


def heave(r, f=95, sec=.6, st=-8):
    """A huge diaphragm that jerks: a wet slap and a closed-mouth grunt that falls."""
    v = throat(env(sec, (0, f), (.05, f * 1.25), (sec, f * .6)), sec, r, ((520, 900, 1900), (300, 620, 1700), (240, 520, 1500)), .8, .25)
    return L(sec, (v * bell(sec, .04), 0, 0), (slap(r, st, .25), 0, -3), (body(r, f * 1.3, f * .55, .09), 0, -5))
def shake(r, sec, rate):
    """An engine fires into loose steel plates: every stroke makes them ring, one in four harder."""
    n = int(round(sec * SR)); ph = np.floor(np.cumsum(np.broadcast_to(np.asarray(rate, float), (n,)) * (1 + .06 * smooth(r, n, 3, 20))) / SR)
    hit = (np.diff(ph, prepend=-1) > 0) * np.where(ph % 4 == 0, 1, .5) * r.uniform(.7, 1, n)
    return pd.unit(sum(g * resonate(hit, f, 22) for f, g in ((290, 1), (800, 1), (1130, .7), (1566, .8), (2590, .6))))


def gargle(r, sec, rate, *pts, st=0):
    """Bubbles that burst in thick slime, never in a steady beat: drops and mud at a changing rate, heard through a throat (pts: second, Hz)."""
    rate = np.broadcast_to(np.asarray(rate, float), (int(round(sec * SR)),)); at, o = 0.0, []
    while at < sec - .01: o.append(at); at += r.exponential(1 / rate[int(at * SR)])
    pop = lambda r: k.level(cut(hitof(r, str(r.choice(["water_drop_drip_single_*", "bullet_impact_mud_*", "footstep_mud_run_*"])), st + r.uniform(-7, 3)), .07, .05), 0)
    x = clicks(r, o, sec, pop, .4); return pd.unit(pd.unit(comb_sweep(x, *pts, width=.7)) + .35 * pd.unit(pd.band(x, 120, 900)))
def gasp(r, sec, a=0, b=0, at=None):
    """One breath out of the gas mask recording, starting on its onset."""
    x = k.raw("SW_GasMask"); e = follow(x, 60); i = int(np.argmax(e > .4 * e.max())) - int(.15 * SR); x = x[max(i, 0):]
    q = np.linspace(0, 1, int(round(sec * SR))); w = np.cumsum(2 ** ((a + (b - a) * q) / 12)); return pd.unit(np.interp(w % (len(x) - 1), np.arange(len(x)), x))


# ---- things that climb by force -----------------------------------------------------------------------------------------------
def slips(r, sec, g0, ratio, floor): return np.array(accel(r, sec, g0, ratio, floor, .33))
def jerky(r, sec, times, hold=.25, low=.12):
    """Level curve of something that sticks and lets go: a jump at every slip, then it dies away until the next."""
    n = int(round(sec * SR)); e = np.full(n, low); t = np.arange(n) / SR; edge = list(times) + [sec]
    for a, b in zip(edge, edge[1:]):
        m = (t >= a) & (t < b); e[m] = np.maximum(low, r.uniform(.45, 1) * np.exp(-(t[m] - a) / (hold * (b - a) + .012)))
    return signal.sosfiltfilt(signal.butter(1, 260, fs=SR, output="sos"), e)
def scrapeglass(r, sec, lo, hi, times):
    """A blade dragged over thick glass: it sticks, jumps, shrieks for a moment and breaks little pieces off."""
    rec = comb_sweep(run(r, "footstep_ice_crack_spilt_01_*", sec, -9, 5, 6), (0, lo), (sec, hi), width=.5)
    grind = comb_sweep(run(r, "metal_scrape_deep_grind_squeak_*", sec, -7, 4, 4), (0, 1.3 * lo), (sec, hi), width=.32)
    e = jerky(r, sec, times, .6, .2); b = k.level(rec * e, -2) + k.level(grind * e, -4); nxt = list(times[1:]) + [sec]
    for a, z in zip(times, nxt):
        q = a / sec; d = float(np.clip(.9 * (z - a), .03, .2)); f = lo * (hi / lo) ** q * r.uniform(.85, 1.18)
        pd.add(b, k.level(bowed(np.linspace(f, f * r.uniform(.8, .92), int(round(d * SR))), d, r, rough=1.2) * bell(d, .1), -6 + 8 * q + r.uniform(-2, 2)), a, False)
        pd.add(b, k.level(crack(r, -7 + 9 * q, r.uniform(.03, .07)), r.uniform(-13, -6)), a, False)
        if r.uniform() < .5: pd.add(b, k.level(shards(r, .22, 5, 1300, 4300, 1.4, .02), r.uniform(-17, -11)), min(a + .02, sec - .23), False)
    return b[: int(round(sec * SR))]
def strain(r, sec, a, b, times):
    """An animal that pulls with all its weight: the voice breaks upwards, slips back and catches again."""
    n = int(round(sec * SR)); t = np.arange(n) / SR; f = a * (b / a) ** (t / sec)
    for s in times: f *= 1 - r.uniform(.12, .34) * np.exp(-np.maximum(t - s, 0) / .05) * (t >= s)
    f = np.maximum(f, 25) * (1 + .06 * smooth(r, n, 5, 25))
    v = throat(f, sec, r, ((210, 480, 1300), (420, 850, 1900), (900, 1500, 2800)), .95, .45)
    call_ = comb_sweep(run(r, "goat_call_*", sec, -21, -6, 4), (0, 230), (sec, 1900), width=.5)
    hide = comb_sweep(run(r, "bow_crossbow_arrow_draw_stretch1_*", sec, -14, 1, 7), (0, 220), (sec, 2000), width=.5)
    e = jerky(r, sec, times, 1.1, .4); lung = comb_sweep(gasp(r, sec, -9, 1), (0, 300), (sec, 1300), width=.8)
    v = comb_sweep(v, (0, 170), (sec, 1300), width=.5)
    return k.level(call_ * e, 0) + k.level(v * e * (.8 + .2 * smooth(r, n, 4, 12)), 3) + k.level(hide * (1.15 - e), -6) + k.level(lung, -14)
def bending(r, sec, a, b, times, lo, hi):
    """A steel beam bent to its limit: groans of real structures that climb, seams that give, and a scream inside the metal."""
    m = run(r, "metal_low_creaking_ship_structure_*", sec, a, b, 5); g = run(r, "metal_low_creak_squeak_*", sec, a - 2, b - 1, 5); o = pd.unit(k.raw("S_BerlinSpot_GirderGroan")[int(r.uniform(0, 15) * SR):][: int(3.2 * sec * SR)])
    o = np.interp(np.cumsum(2 ** (np.linspace(a + 3, b + 6, len(m)) / 12)) % (len(o) - 1), np.arange(len(o)), o)
    base = comb_sweep(k.level(m, -3) + k.level(g, 0) + k.level(o, -9), (0, lo), (sec, hi), width=.42); e = jerky(r, sec, times, 1.6, .55)
    s = k.level(base * e, 0) + k.level(scream(r, sec, base, -11, -2) * e, -8)
    for t in times: put(s, L(.25, (bar(r, 1.6 * lo * (hi / lo) ** (.6 * t / sec), .25, .07), 0, 0), (cut(hitof(r, "metal_tin_impacts_wobble_bend_*", a + 4 + (b - a) * t / sec), .12, .1), 0, -3)), t, r.uniform(-11, -6))
    return s[: int(round(sec * SR))]
