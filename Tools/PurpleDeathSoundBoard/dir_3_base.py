"""Building blocks of agent 3: for each family its own strike, body, tail and sustain, made of different material."""
from kit import *
import pd_danger as dg


# ---- general ------------------------------------------------------------------------------------------------------------
def on(x, thr=.3):
    """Starts at the attack (recordings have up to 0.3 s before it)."""
    i = int(np.argmax(np.abs(x) > thr * np.abs(x).max())); return x[max(i - 60, 0):].copy()
def cut(x, sec, tail=.35): x = x[: max(int(sec * SR), 64)]; return k.fade(x, .0006, min(sec * tail, .5))
def R(r, pat, semi=0., sec=None, lo=None, hi=None, start=None, tail=.35):
    """A recording from its attack (or from `start` seconds), pitched, cut to sec, band-limited."""
    x = k.pick(r, pat); x = on(x) if start is None else x[int(start * SR):]
    if sec: x = x[: int(sec * SR * 2 ** (semi / 12)) + 200]
    x = k.pitched(x, semi)
    if lo or hi: x = pd.band(x, lo or 20, hi or 18000, 2)
    return cut(x, sec, tail) if sec else x
def mix(L, *layers):
    b = buf(L)
    for x, at, db in layers: put(b, x, at, db)
    return b
def dec(x, tau, att=0.): t = np.arange(len(x)) / SR; return x * np.exp(-t / tau) * (1 - np.exp(-t / att) if att else 1)
def sh(x, *pts): return k.shape(x, pts)
def curve(L, *pts): return np.exp(np.interp(tt(L), [p[0] for p in pts], np.log([p[1] for p in pts])))     # log interpolation, for Hz
def noise(r, L): return r.normal(0, 1, int(round(L * SR)))
def hump(L, rise=.5, sharp=1.): q = tt(L) / L; w = np.where(q < rise, q / rise, (1 - q) / (1 - rise)); return np.sin(np.pi / 2 * np.clip(w, 0, 1)) ** sharp


def vband(x, f, width=.5, ring=False):
    """A band-pass that moves: f is a curve in Hz, width in octaves."""
    n = len(x); y = np.concatenate([x[-4096:], x, x[:4096]]) if ring else np.pad(x, 4096)
    fr, t, z = signal.stft(y, SR, nperseg=1024, noverlap=768); f = np.broadcast_to(np.asarray(f, float), (n,))
    c = f[np.clip((t * SR).astype(int) - 4096, 0, n - 1)]
    z *= np.exp(-.5 * ((np.log2(np.maximum(fr, 20))[:, None] - np.log2(c)[None]) / width) ** 2)
    return pd.unit(signal.istft(z, SR, nperseg=1024, noverlap=768)[1][4096: 4096 + n])


def tape(x, L, *pts, start=0.):
    """Plays a long recording with a speed that changes: pts are (second, semitones)."""
    sp = 2 ** (np.interp(tt(L), [p[0] for p in pts], [p[1] for p in pts]) / 12); w = (start * SR + np.cumsum(sp)) % (len(x) - 2)
    return np.interp(w, np.arange(len(x)), x)


def turning(r, L, f0, f1, depth=.8, sharp=2., phase=0.):
    """Loudness of something that rotates: f0 to f1 turns a second, never twice the same."""
    ph = np.cumsum(np.linspace(f0, f1, int(round(L * SR)))) / SR + phase
    return 1 - depth + depth * (.5 + .5 * np.cos(TAU * ph)) ** sharp * (1 + .25 * smooth(r, len(ph), 2, 12))


def quicker(L, first, last, start=0., growth=1.16):
    """Times that come faster and faster and end just before L (laid backwards from the end). first and last: the gaps in seconds."""
    t, out, gap = L - .5 * last, [], last
    while t >= start: out.append(t); t -= gap; gap = min(gap * growth, first)
    return np.array(out[::-1])


# ---- A flesh: recordings of mud, leather, meat, water, bones -----------------------------------------------------------------
def meat(r, semi=-3, sec=.35):
    """A heavy blow into meat: flesh hit and mud together."""
    n = int(sec * SR); a, b = R(r, "bullet_impact_body_flesh_0[2-8]", semi, sec, hi=7000), R(r, "footstep_mud_land_0*", semi - 2, sec)
    return pd.unit(np.pad(a, (0, n))[:n]) + .7 * pd.unit(np.pad(b, (0, n))[:n])
def slop(r, semi=-5, sec=.5): return R(r, "footstep_mud_land_0*", semi, sec)
def splash(r, semi=-6, sec=1.): return R(r, "water_splash_object_body_0*", semi, sec, hi=6000)
def hide(r, L, a, b): return dg.leather(r, L, a, b)
def suck(r, L, a, b): return dg.sucking(r, L, a, b)
def crack(r, semi=-6, sec=.25): return R(r, "bone_break_neck_snap_crack_0[234]", semi, sec, hi=8000)
def squirt(r, L=.25, a=900, b=2600): return vband(fit(R(r, "footstep_water_splash_heavy_wading_0*", 0, L), L), curve(L, (0, a), (L, b)), .6)
def gulp(r, L=.4, a=700, b=190):
    """A swallow: water and mud squeezed through a throat, the hollow falls."""
    x = fit(R(r, "footstep_water_splash_heavy_wading_0*", -9, L), L) + fit(R(r, "footstep_mud_walk_0*", -10, L), L)
    return vband(x, curve(L, (0, a), (.7 * L, b), (L, b * 1.5)), .33) * hump(L, .3, .8)
def ripskin(r, L, semi=-7):
    """Skin that tears: reeds and mud, slowed down."""
    x = fit(R(r, "S_KU_Crush_Reeds_*", semi, L, hi=5000, start=.05), L); return x * hump(L, .35, .8) + .7 * np.abs(x).max() * pd.unit(fit(suck(r, L, -7, 0), L))
def drops(r, L, n, semi=(-14, -6), early=1.6):
    b = buf(L)
    for _ in range(n): put(b, R(r, "water_drop_drip_single_*", r.uniform(*semi), .12), max(L - .1, .01) * r.uniform() ** early, r.uniform(-14, 0))
    return b


# ---- B glass: thick volcanic glass, vessels, ice -------------------------------------------------------------------------------
OBS = (1, 1.71, 2.83, 4.27, 6.1)
def slab(r, f=240, L=.6, d=.12): x = ring_modes(f, L, r, d, OBS, .72, .006); p = R(r, "footstep_ice_crunchy_land_0*", 2, .06, lo=600); x[: len(p)] += .5 * pd.unit(p); return x
def ice(r, semi=0, sec=.5): return R(r, "footstep_ice_crack_spilt_01_*", semi, sec, hi=9000)
def crunch(r, semi=-2, sec=.5): return R(r, "footstep_ice_crunchy_land_0*", semi, sec, hi=8000)
def goblet(r, f, L, d=.8): return ring_modes(f, L, r, d)
def rub(r, f, L, rough=.25): return bowed(f, L, r, (1, 2.32, 4.25), rough)
def gritglass(r, L, rate, f=(620, 1130, 2350)): return stridulate(r, L, rate, f, 9)


# ---- C swarm: chitin, husks, rattles, wings --------------------------------------------------------------------------------------
def husk(r, semi=0, sec=.16): return R(r, "bullet_impact_wood_light_0*", semi, sec)
def legs(r, times, L, lo=700, hi=3000, d=.007, ring=False): return clicks(r, times, L, lambda q: chitin(q, lo, hi, d), .3, ring)
def many(r, L, n, early=1.): return np.sort(r.uniform(0, 1, n) ** early) * (L - .05)
def rattle(r, L, a, b, res=(900, 1700, 2900)):
    """a to b strokes a second. Every stroke is a little piece of real wood that knocks, over a dry file."""
    n = int(round(L * SR)); rate = np.linspace(a, b, n) * (1 + .15 * smooth(r, n, 2, 30)); at = np.nonzero(np.diff(np.floor(np.cumsum(rate) / SR), prepend=0) > 0)[0]; s = np.zeros(n)
    pool = [pd.unit(dec(pd.band(R(r, str(r.choice(["bullet_impact_wood_light_0*", "S_KU_Crush_FenceWood_[13]"])), np.log2(res[1] / 1150) * 12 + r.uniform(1, 5), .05), .55 * res[0], 5500), .009)) for _ in range(9)]
    for i in at: pd.add(s, pool[r.integers(9)] * r.uniform(.35, 1), i / SR, False)
    return pd.unit(s) + .45 * stridulate(r, L, np.linspace(a, b, n), res, 5)
def reeds(r, semi=-4, sec=.6): return R(r, "S_KU_Crush_Reeds_*", semi, sec, hi=6000, start=.05)
def wings(r, L, n=9, lo=110, hi=260): return pd.band(swarm(r, L, n, lo, hi), 90, 4200, 2)


# ---- D leviathan: pressure, breath, calls, space ---------------------------------------------------------------------------------
def deep(r, f0=150, f1=48, d=.2, L=1., drive=3.):
    t = tt(L); f = f1 + (f0 - f1) * np.exp(-t / (.3 * d)); return crush(np.sin(TAU * np.cumsum(f) / SR) * np.exp(-t / d) * (1 - np.exp(-t / .002)), drive)
def breath(r, L, *pts, width=.7): return vband(noise(r, L), curve(L, *pts), width) * (1 + .25 * smooth(r, int(round(L * SR)), 8, 30))
pd_wet = dg.wet
def bubbles(r, L, n, lo=140, hi=700, early=1.3):
    """Air that rises in thick fluid: real water drops, slowed down until they are large."""
    b = buf(L)
    for _ in range(n):
        f = np.exp(r.uniform(np.log(lo), np.log(hi))); x = k.glide(R(r, "water_drop_drip_single_*", 12 * np.log2(f / 2400), .22), -3, 4)
        pd.add(b, pd.band(x, 60, 2500) * r.uniform(.2, 1), max(L - .2, 0) * r.uniform() ** early, False)
    return b
def press(r, f, sec=.18):
    """A joint of a deep neck gives under pressure: a dull dry click with a hollow behind it."""
    x = noise(r, sec) * D1(sec, .004); return pd.unit(resonate(x, f, 5) + .7 * resonate(x, f * 2.3, 6) + .4 * resonate(x, f * 4.1, 7))
def abyss(x, r, d=.7, share=.45, hi=1800): return space(x, r, d, share, 50, hi)


# ---- E stolen: engines, steel, bells, horns, throats ------------------------------------------------------------------------------
def steel(r, semi=-5, sec=.6): return R(r, "bullet_impact_metal_heavy_0*", semi, sec, lo=70, hi=9000)
def drum(r, semi=-4, sec=.6): return R(r, "metal_drum_impact_thud_0*", semi, sec)
def sheet(r, semi=-3, sec=.8): return R(r, "metal_sheet_impacts_*", semi, sec)
def scrap(r, semi=-4, sec=.8): return R(r, "S_KU_Crush_ScrapMetal_*", semi, sec)
def girder(r, L, a, b): x = k.pick(r, "metal_scrape_deep_grind_squeak_0*"); return cut(fit(tape(k.stretched(x, max(1, 1.6 * L * SR / len(x)), .08, r), L, (0, a), (L, b)), L), L, .2)
def scream(r, semi=-9, sec=1.): return R(r, "RunOverScream_Male_0*", semi, sec)
def engine(r, L, *pts, name="S_Engine_MediumGas*"): return pd.band(tape(k.pick(r, name), L, *pts), 45, 5000, 2)
def bell(r, f, L, d=.8): return ring_modes(f, L, r, d, (.5, 1, 1.19, 1.5, 2.0, 2.74, 4.1), .8, .003)
def horn(r, semi, sec): return R(r, "train_horn_0*", semi, sec)


# ---- the body each family is heard through --------------------------------------------------------------------------------
HZ = (50, 150, 350, 800, 1800, 3500, 7000, 14000)
VOICE = dict(A=(3, 4, 2, -1, -7, -14, -22, -30), B=(-7, -5, -3, 0, 4, 4, -2, -8), C=(-18, -12, -5, 2, 5, 0, -8, -16), D=(4, 3, 0, -7, -15, -24, -34, -40), E=(-7, -3, 1, 5, 4, -2, -9, -18))
def tone(x, db, share=1.):
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / SR), 20); return np.fft.irfft(np.fft.rfft(x) * 10 ** (share * np.interp(np.log(f), np.log(HZ), db) / 20), len(x))
def voiced(D, share={}):
    """Wet meat is dark, glass is bright, husks are dry and thin, the deep animal has no highs, stolen steel is boxy. share: less of it for one slot."""
    low = lambda db: tuple(v * w for v, w in zip(db, (0, 0, .4, 1, 1, 1, 1, 1)))                 # "low": the weight of a gun stays, only the upper part is coloured
    def wrap(f, fam, q): return lambda r: tone(f(r), low(VOICE[fam]) if q == "low" else VOICE[fam], 1. if q == "low" else q)
    for s, fams in D.items():
        for fam, d in fams.items():
            d["slots"] = {i: wrap(f, fam, share.get("%s/%s/%s" % (s, fam, i), 1.)) for i, f in d["slots"].items()}
    return D
def echo(x, *taps):
    """Single answers of a valley: (seconds, dB, dark Hz)."""
    y = x.copy()
    for at, db, hi in taps: n = int(at * SR); y[n:] += pd.band(x, 20, hi, 1)[: len(x) - n] * 10 ** (db / 20)
    return y
def bar(r, f, L, d=.3): return ring_modes(f, L, r, d, (1, 2.76, 5.4, 8.93), .75, .003)      # a struck steel bar or rail
def pluck(r, f, L, ring=.35, bend=2.):
    """A thick string or sinew that is let go: a real crack goes round and round in it and dies; the pitch falls a little at first."""
    m = int(L * SR * 1.4); x = np.zeros(m); e = pd.band(R(r, "bow_crossbow_arrow_shoot_type2_0*", 0, .05), 40, 5000); x[: len(e)] = e
    N = int(SR / f); g = .001 ** (1 / (f * ring * 2.3)) if ring else 0; a = np.zeros(N + 2); a[0] = 1; a[N] = a[N + 1] = -.5 * g
    y = signal.lfilter([1.], a, x); sp = 2 ** (bend * np.exp(-tt(L) / .05) / 12); return pd.unit(np.interp(np.cumsum(sp), np.arange(m), y))
def D1(L, tau, att=0.): return dec(np.ones(int(round(L * SR))), tau, att)
