"""Palettes of agent 1: small helpers and what each of the five families is made of."""
from kit import *
import pd_danger as dg

NB, HB = 3 / .35, 3 / .28


def put(b, x, at, db=0.0, ring=False):
    """As in the kit, but a bed as long as the whole loop keeps its end: k.level fades the last 12 ms, which would click at the seam."""
    if ring and len(x) == len(b):
        m = int(.05 * SR); e = np.sqrt((x[: len(x) // m * m].reshape(-1, m) ** 2).mean(1)).max(); pd.add(b, x * 10 ** (db / 20) / (e + 1e-12), at, True)
    else: pd.add(b, k.level(x, db), at, ring)


# ---- helpers -------------------------------------------------------------------------------------------------------------
def on(x, th=.3, pre=.0015):
    """Starts at the attack, so the hit is where it is put."""
    i = int(np.argmax(np.abs(x) > th * np.abs(x).max())); return k.fade(x[max(i - int(pre * SR), 0):], .0008, .01)
def cut(x, s, a=.001, b=.05): return k.fade(x[: int(s * SR)], a, b)
def R(rng, pat, semi=0., s=None, th=.3):
    x = k.pick(rng, pat); x = on(k.pitched(x, semi), th); return cut(x, s, .0008, min(.3 * s, .3)) if s else x
def bp(x, lo, hi, sl=2): return pd.band(x, lo, hi, sl)
def lay(s, *layers, ring=False):
    b = buf(s)
    for x, at, db in layers: put(b, x, at, db, ring)
    return b
def bell_curve(x, peak=.5, p=1.5):
    """Swells and dies: loudest at `peak` of the length."""
    q = np.linspace(0, 1, len(x)); g = np.log(.5) / np.log(np.clip(peak, .02, .98)); return x * np.sin(np.pi * q ** g) ** p
def sh(x, *pts): return k.shape(x, pts)
def decay(x, d, a=.002): t = np.arange(len(x)) / SR; return x * np.exp(-t / d) * (1 - np.exp(-t / a))
def loop(x, s, cross=1.2):
    n, c = int(round(s * SR)), int(cross * SR)
    if len(x) < n + c: x = tile(x, n + c)
    y = x[:n].copy(); q = np.linspace(0, 1, c); y[:c] = y[:c] * np.sqrt(q) + x[n: n + c] * np.sqrt(1 - q); return y
def tile(x, n, cross=.15):
    """A recording repeated without a click until it is long enough."""
    c = min(int(cross * SR), len(x) // 3); q = np.linspace(0, 1, c); y = x.copy()
    while len(y) < n: y = np.concatenate([y[:-c], y[-c:] * np.sqrt(1 - q) + x[:c] * np.sqrt(q), x[c:]])
    return y[:n]
def tape(x, s, *pts, start=0.):
    """Plays a recording for s seconds with the pitch going through (second, semitones)."""
    sp = 2 ** (env(s, *pts) / 12); w = np.cumsum(sp) + start * SR; y = tile(x, int(w[-1]) + 4); return np.interp(w, np.arange(len(y)), y)
def swell(s, period, *pts, at=0.):
    """A curve that repeats every `period` seconds (loops)."""
    return np.interp((tt(s) - at) % period, *zip(*pts))
def times(rng, s, rate):
    """Random moments; rate: a number, or a function of the second giving events per second."""
    f = rate if callable(rate) else (lambda t: rate); top = max(f(t) for t in np.linspace(0, s, 400)) + 1e-6
    t = rng.uniform(0, s, rng.poisson(top * s)); return np.sort([a for a in t if a > .02 and rng.random() < f(a) / top])
def scatter(rng, s, when, make, lo=-12, hi=0, ring=False, pool=14, gain=None):
    b = buf(s); p = [k.level(make(rng), 0) for _ in range(pool)]
    for at in when: pd.add(b, p[rng.integers(pool)] * 10 ** ((rng.uniform(lo, hi) + (gain(at) if gain else 0)) / 20), at, ring)
    return b
def hiss(rng, s, pts, width=.5, ring=False):
    """Air with a moving centre (second, Hz): breath, wind, steam."""
    n = int(round(s * SR)); f = np.log(np.exp(np.interp(tt(s), [p[0] for p in pts], np.log([p[1] for p in pts])))); w = rng.normal(0, 1, n); o = np.zeros(n)
    c = np.arange(np.log(60), np.log(9000), .45)
    for a in c:
        g = np.exp(-((f - a) / width) ** 2)
        if g.max() > .01: b = pd.band(w, np.exp(a - .3), np.exp(a + .3), 3); o += g * b / (b.std() + 1e-9)
    return pd.unit(o)
def rumble(rng, s, lo=40, hi=240): return pd.unit(pd.band(rng.normal(0, 1, int(round(s * SR))), lo, hi, 3))
def far(x, rng, dec=1.1, share=.7, hi=2600, dark=2800): return space(bp(x, 60, dark), rng, dec, share, 80, hi)


def glis(a, b, s): return np.geomspace(a, b, len(tt(s)))


# ---- A: flesh out of water, bags, flesh hits (not the mud and leather of today) ------------------------------------------
def meat(rng, semi=-5, s=.5):
    a = R(rng, "S_SmallArms_Impact_Flesh*", semi, s, .5); b = R(rng, "foley_combat_fight_grab_throw_*", semi - 2, s, .5); return lay(s, (a, 0, 0), (b, 0, -4))
def water(rng, semi=-7, s=.9): return R(rng, str(rng.choice(["footstep_water_splash_heavy_wading_*", "footstep_water_land_*", "water_splash_object_body_*"])), semi, s, .4)
def bag(rng, s, a=-10, b=-6):
    """Heavy sacks and hides that rub under load."""
    x = np.concatenate([k.pick(rng, "foley_sports_bag_movements_*") for _ in range(3)] + [k.pick(rng, "foley_object_grab_pickup_rough_*")]); return bp(tape(x, s, (0, a), (s, b)), 70, 3500)
def slurp(rng, s, a=-12, b=0):
    """Fluid drawn through a narrow place: wading water that slides in pitch, chopped by bubbles."""
    x = np.concatenate([R(rng, "footstep_water_splash_heavy_wading_*") for _ in range(3)]); y = tape(x, s, (0, a), (s, b)); n = len(y)
    return pd.unit(bell_curve(crush(pd.unit(bp(y, 150, 2600)), 2) * np.clip(.4 + .8 * smooth(rng, n, 6, 26), .05, 1.2), .6, .8))
def sludge(rng, s, semi=0): x = k.raw("S_ParisLiving_Sludge"); return tape(x, s, (0, semi), (s, semi), start=rng.uniform(0, 8))
def rope(rng, s, a=-14, b=-6):
    """A thick sinew drawn tight (bow strings, very low)."""
    x = np.concatenate([k.pick(rng, "bow_crossbow_arrow_draw_stretch1_*") for _ in range(5)]); return bp(tape(x, s, (0, a), (s, b)), 90, 3200)
def glug(rng, f=140, s=.22):
    """A big bubble that goes through a neck."""
    n = int(s * SR); q = np.arange(n) / n; w = bp(np.pad(k.pick(rng, "water_drop_drip_single_*"), (0, n))[:n], 200, 3000)
    return pd.unit(np.sin(TAU * np.cumsum(f * (1 + 1.1 * q ** 2)) / SR) * np.sin(np.pi * q ** .6) ** 1.4 + .35 * pd.unit(w))
def rags(rng, s, semi=-3):
    """Skin that tears: reeds and cloth, fast."""
    x = np.concatenate([R(rng, "S_KU_Crush_Reeds_*"), R(rng, "S_Cactus_Destroyed*")]); return bp(tape(x, s, (0, semi + 4), (s, semi - 4)), 250, 5000)


# ---- B: glass ------------------------------------------------------------------------------------------------------------
THICK = (1, 1.58, 2.32, 3.41, 4.25, 5.7, 6.63)
def glass(rng, f=300, s=1., d=.35, knock=True, tilt=.72):
    x = ring_modes(f, s, rng, d, THICK, tilt)
    if knock: pd.add(x, .5 * pd.unit(R(rng, "bullet_impact_rock_*", 3, .06)), 0, False)
    return pd.unit(x)
def whip(rng, hi=2600, lo=300, s=.5, src="footstep_ice_crack_spilt_01_short"):
    """A crack or a wire end that runs away: a recording and a narrow band of air that fall together, no bare tone."""
    st = 12 * np.log2(lo / hi); r = tape(on(k.raw(src), .4), s, (0, 5), (.25 * s, 5 + .4 * st), (s, 5 + .6 * st)); a = hiss(rng, s, ((0, hi), (.15 * s, (hi * lo) ** .5), (s, lo)), .3); return decay(pd.unit(r) + .5 * a, .3 * s)
def ice(rng, semi=-5, s=.6): return bp(R(rng, "footstep_ice_crunchy_land_*", semi, s), 100, 6000)
def crackle_glass(rng, semi=0):
    """One tick of a crack that runs."""
    x = ring_modes(np.exp(rng.uniform(np.log(900), np.log(4200))), .09, rng, rng.uniform(.006, .03), (1, 1.83, 2.71), .6); return pd.unit(x + .3 * np.pad(pd.unit(pd.peel(rng, 1, 1200, 5000)), (0, 9999))[: len(x)])
def smash(rng, s=1.6, n=90, lo=900, hi=5200, semi=-3, f=170):
    return lay(s, (glass(rng, 2 * f, min(s, 1.4), .3), 0, 0), (ice(rng, semi + 4, .3), 0, -5), (R(rng, "footstep_ice_crack_spilt_01_short", semi + 2, min(s, 1.4), .5), .0, -10), (shards(rng, s, n, lo, hi, 3, .05), .005, -2))


# ---- C: swarm ------------------------------------------------------------------------------------------------------------
def leg(rng): return chitin(rng, 700, 3000, .006)
def bigleg(rng): x = R(rng, "bullet_impact_wood_light_*", rng.uniform(-7, 1), .09); return pd.unit(np.pad(pd.unit(x), (0, 3000))[:3000] + .5 * np.pad(chitin(rng, 350, 1100, .012), (0, 3000))[:3000])
def shell(rng, f=210, s=.4):
    """A hollow carapace that is hit."""
    return lay(s, (ring_modes(f, s, rng, .035, (1, 1.52, 2.33, 3.1, 4.4), .75, .015), 0, -1), (R(rng, "bullet_impact_wood_heavy_*", -4, min(s, .35)), 0, -2), (R(rng, "knife_hit_small_*", -8, .15), 0, -9))
def legs(rng, s, rate, body=leg, ring=False, spread=.4): return clicks(rng, times(rng, s, rate), s, body, spread, ring)
def ratchet(rng, s, pts, body=bigleg):
    """Taps at a rate that goes through (second, taps per second), not random: a rattle."""
    r = env(s, *pts) * (1 + .07 * smooth(rng, int(round(s * SR)), 1, 9)); t = np.nonzero(np.diff(np.floor(np.cumsum(r) / SR), prepend=0) > 0)[0] / SR; return clicks(rng, t, s, body, .2)
def wings(rng, s, n=14, lo=95, hi=240, ring=False): x = swarm(rng, s, n, lo, hi, "saw", (4, 20), ring); return bp(x, 90, 2600)


# ---- D: leviathan --------------------------------------------------------------------------------------------------------
def boom(rng, f=70, s=2., d=.4):
    """Pressure: a blow under water, with enough overtones for a small speaker."""
    t = tt(s); fr = f * (1 + 1.1 * np.exp(-t / .05)); x = crush(osc(fr) * np.exp(-t / d), 3.2); w = R(rng, "cinematic_deep_boom_impact_01", 2, min(s, 2.)); return lay(s, (x, 0, 0), (w, 0, -3), (decay(rumble(rng, s, 90, 420), d * .7, .008), 0, -7))
def moan(rng, s, pts, tilt=.68, growl=.25, partials=9): return whale(s, pts, rng, partials, tilt, growl)
def lung(rng, s, pts, body=(190, 420, 900)):
    """Air through a huge animal."""
    x = hiss(rng, s, pts, .6); return pd.unit(x + .7 * sum(pd.unit(resonate(x, f, 5)) for f in body) / 3)


# ---- E: stolen -----------------------------------------------------------------------------------------------------------
BELL = (.5, 1, 1.19, 1.5, 2, 2.52, 3.01, 4.1)
def church(rng, f=220, s=4., d=1.6): x = ring_modes(f, s, rng, d, BELL, .8, .0015); pd.add(x, .5 * pd.unit(R(rng, "bullet_impact_metal_heavy_*", -8, .25)), 0, False); return pd.unit(x)
def steel(rng, semi=-5, s=1.): return lay(s, (R(rng, "metal_drum_impact_thud_*", semi, s), 0, 0), (R(rng, "metal_sheet_impacts_*", semi, s), 0, -5))
def hull(rng, s, a=-2, b=2, n="metal_low_creaking_ship_structure_*"): return bp(tape(np.concatenate([k.pick(rng, n), k.pick(rng, n)]), s, (0, a), (s, b)), 110, 4000, 3)
def motor(rng, s, *pts, name="S_TankEngine_MediumIdle_1"): return tape(k.raw(name), s, *pts, start=rng.uniform(0, 1))
def siren(rng, s, *pts):
    """A hand-wound air raid siren: the pitch is the speed of the wheel."""
    f = env(s, *pts); x = osc(f, "pulse", .35) + .6 * osc(f * 1.2, "pulse", .4); a = np.clip(f / 420, .05, 1) ** 1.3; return pd.unit(bp(x * a, 150, 2600) * (1 + .1 * smooth(rng, len(f), 3, 12)))
def men(rng, s, notes, vowels=((430, 820, 2300), (600, 1000, 2400), (350, 700, 2200)), bend=0., rough=.25):
    """Human throats together, none of them a word."""
    b = np.zeros(int(round(s * SR)))
    for f in notes: b += pd.unit(throat(f * 2 ** (env(s, (0, 0), (s, bend)) / 12), s, rng, vowels, rough, .1)) * rng.uniform(.6, 1)
    return pd.unit(b)
def cry(rng, s, semi=-6, who="Male"): x = k.pick(rng, "RunOverScream_%s_*" % who); return k.fade(tape(x, s, (0, semi), (s, semi - 3)) if s * 2 ** (semi / 12) > len(x) / SR else k.pitched(x, semi)[: int(s * SR)], .004, .1)
def ping(rng, f=900, s=.5, d=.12): return ring_modes(f, s, rng, d, (1, 2.76, 5.4), .6, .003)


# ---- every family keeps its own part of the ear, so five heavy hits in a row do not become one sound -----------------------
EQ = dict(A=(45, 1500, 1.2), B=(230, 9000, 1.6), C=(420, 4200, 1.6), D=(40, 900, 1.1), E=(280, 5500, 1.4))
class Eq:
    def __init__(self, f, make, band): self.a = f, make, band
    def __call__(self, rng): f, make, b = self.a; return pd.band(make(rng), *b)
def fam(row, **own):
    """Puts the tone of the family over every slot; own={"A_nest": (lo, hi, slope)} for the exceptions."""
    for f, d in row.items(): d["slots"] = {s: Eq(f, m, own.get(f + "_" + s, own.get(f, EQ[f]))) for s, m in d["slots"].items()}
    return row
