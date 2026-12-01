"""Brummbar launch + impact sounds: offline remix of exported project waves into candidates.

The current waves (BrummbarLaunch_1-3, BrummbarImpact_1-2) carry ~90 % of their energy below 150 Hz, so they boom
when loud and have no crack. Every recipe here builds the power from 150 Hz - 5 kHz and keeps the lows short.

Plain Python + numpy + scipy + soundfile; reads WAVs exported earlier (Saved/E75FireSfx/src and friends), writes
Saved/BrummbarSound/out. Nothing in Content is touched.
  python bb_lab.py                 -> 6 launch + 6 impact candidates (take 1 each), references, report.json
  python bb_lab.py launch C 4      -> 4 variations of launch recipe C (after the pick; variation 1 = auditioned take)
  python bb_lab.py impact B 4      -> same for an impact recipe
Then bb_page.py builds the listening page.

Layer chain: wave (onset-trimmed) -> pitch -> hp/lp -> drive -> envelope -> peak-normalise -> gain -> delay -> bus.
Bus chain: 38 Hz high-pass -> low band (<140 Hz) forced to decay fast -> low shelf solved so the share of energy
below 150 Hz hits the recipe's target -> presence shelf -> drive -> fade -> loudness match + limiter.
"""
import json
import os
import sys

import numpy as np
import soundfile as sf
from scipy import signal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/E75FireSound')
import e75_fire_lab as E  # noqa: E402  (DSP helpers: repitch, filt, drive, envelope, limiter, loudness...)

ROOT = 'D:/UE5Projects/RTS_Survival/'
SRC_DIRS = [ROOT + 'Saved/E75FireSfx/src/', ROOT + 'Saved/LongRangeAudio/rollout/src/',
            ROOT + 'Saved/ImpactLayers/src/', ROOT + 'Saved/LongRangeAudio/rollout_impacts/src/',
            ROOT + 'Saved/LongRangeAudio/src/']
OUT = ROOT + 'Saved/BrummbarSound/out/'
RATE = E.RATE
LOW_SPLIT = 150.0  # "bass" boundary used for the low-share target and the metrics
BANDS = [(20, 150), (150, 400), (400, 1500), (1500, 6000), (6000, 20000)]

R = lambda prefix, n, start=1, fmt='%d': [prefix + (fmt % i) for i in range(start, start + n)]  # noqa: E731

THUMP = R('explosion_large_no_tail_0', 6)
GRAINS_DIRT = R('bullet_impact_dirt_0', 8) + R('bullet_impact_grass_0', 8)
GRAINS_GRAVEL = R('bullet_impact_gravel_0', 8)

LAUNCH = {
    'A': dict(
        name='Kurzrohr', blurb='Short-barrel bark. Dry, hard 122 mm bang with a howitzer knock under it and a short '
        'outdoor tail. The tightest of the six.',
        length=2.7, low=0.36, low_t60=0.45, presence=2.0, drive=1.25,
        layers=[
            dict(name='bark', waves=R('DT_122mm_', 3), gain=0, pitch=(0.86, 0.92), hp=90,
                 env=[(0, 1), (0.25, 1), (0.9, 0.22), (1.7, 0)]),
            dict(name='knock', waves=['S_Fire155Howitzer_KV2_2'], gain=-2, pitch=(0.90, 0.96), hp=70, lp=5000,
                 env=[(0, 1), (0.5, 1), (1.0, 0)]),
            dict(name='snap', waves=R('gun_shotgun_shot_0', 4), gain=-7, pitch=(0.62, 0.70), hp=900,
                 env=[(0, 1), (0.05, 1), (0.18, 0)]),
            dict(name='thump', waves=THUMP, gain=-3, pitch=(0.70, 0.78), lp=130, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=R('gun_rifle_shot_0', 4), gain=-12, pitch=(0.55, 0.60), hp=200, lp=3500,
                 delay=(0.025, 0.035)),
        ]),
    'B': dict(
        name='Stahlkasten', blurb='Fired from inside the steel box: 128 mm bang, the casemate ringing, a hollow '
        'plate boom and the breech clanking back.',
        length=3.0, low=0.38, low_t60=0.5, presence=1.0, drive=1.2,
        layers=[
            dict(name='body', waves=R('SuperHeavy_128mm_', 3), gain=0, pitch=(0.84, 0.90), hp=80,
                 env=[(0, 1), (1.4, 1), (2.1, 0)]),
            dict(name='ring', waves=R('metal_tin_impacts_hit_hard_0', 6), gain=-8, pitch=(0.38, 0.46), hp=150,
                 lp=4000, delay=(0.005, 0.010)),
            dict(name='box', waves=R('metal_drum_impact_thud_0', 8), gain=-5, pitch=(0.60, 0.70)),
            dict(name='breech', waves=R('metal_med_impact_0', 3), gain=-15, pitch=(0.66, 0.74), hp=200,
                 delay=(0.42, 0.50)),
            dict(name='thump', waves=THUMP, gain=-4, pitch=(0.68, 0.76), lp=120, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=['Explosion_Reverb01'], gain=-10, pitch=(0.92, 1.0), hp=180, delay=(0.015, 0.025)),
        ]),
    'C': dict(
        name='Peitsche', blurb='Whip-crack. A recorded flak crack pitched down to howitzer size, heavy-MG bite on '
        'the front edge, long cracking tail. The brightest and most aggressive.',
        length=3.0, low=0.30, low_t60=0.4, presence=2.5, drive=1.3,
        layers=[
            dict(name='crack', waves=R('S_PzIII_Flak41_Recorded_', 8), gain=0, pitch=(0.60, 0.68), hp=120,
                 env=[(0, 1), (1.0, 1), (1.8, 0)]),
            dict(name='bite', waves=R('S_12_7MM_', 5), gain=-5, pitch=(0.42, 0.50), hp=500,
                 env=[(0, 1), (0.08, 1), (0.28, 0)]),
            dict(name='body', waves=['DT_Heavy'], gain=-3, pitch=(0.85, 0.90), hp=70, lp=3000,
                 env=[(0, 1), (1.0, 1), (1.6, 0)]),
            dict(name='thump', waves=THUMP, gain=-5, pitch=(0.70, 0.78), lp=130, env=[(0, 1), (0.1, 1), (0.28, 0)]),
            dict(name='tail', waves=R('gun_rifle_shot_0', 4), gain=-10, pitch=(0.50, 0.56), hp=250, delay=(0.03, 0.05)),
        ]),
    'D': dict(
        name='Talhall', blurb='The bang slaps back off the terrain twice, with a far mid-range roll instead of a '
        'low rumble. Sounds the biggest in open country.',
        length=3.3, low=0.38, low_t60=0.5, presence=1.5, drive=1.2,
        layers=[
            dict(name='bang', waves=['PTRS_50MM'], gain=0, pitch=(0.70, 0.76), hp=80, env=[(0, 1), (1.0, 1), (1.6, 0)]),
            dict(name='body', waves=['S_Fire155Howitzer_KV2_2'], gain=-2, pitch=(0.88, 0.94), hp=60,
                 env=[(0, 1), (0.6, 1), (1.1, 0)]),
            dict(name='slap1', waves=R('DT_122mm_', 3), gain=-9, pitch=(0.78, 0.82), hp=250, lp=2200,
                 delay=(0.19, 0.24), env=[(0, 1), (0.5, 0.5), (1.3, 0)]),
            dict(name='slap2', waves=R('DT_122mm_', 3), gain=-15, pitch=(0.74, 0.78), hp=300, lp=1400,
                 delay=(0.46, 0.55), env=[(0, 1), (1.0, 0)]),
            dict(name='roll', waves=R('explosion_far_distant_0', 8), gain=-12, hp=150, lp=1200, delay=(0.09, 0.12),
                 env=[(0, 0.3), (0.3, 1), (1.6, 0.5), (2.6, 0)]),
            dict(name='thump', waves=THUMP, gain=-5, pitch=(0.70, 0.78), lp=130, env=[(0, 1), (0.12, 1), (0.3, 0)]),
        ]),
    'E': dict(
        name='Druckstoss', blurb='Gritty, saturated pressure blast with a rush of muzzle gas behind it. Dirty and '
        'violent rather than clean.',
        length=3.0, low=0.40, low_t60=0.5, presence=1.0, drive=1.6,
        layers=[
            dict(name='blast', waves=R('S_KV1_L11_76mm_', 8), gain=0, pitch=(0.62, 0.68), hp=100, drive=2.5,
                 env=[(0, 1), (0.45, 1), (0.8, 0)]),
            dict(name='grit', waves=['Explosion_02_Low'], gain=-3, pitch=(0.80, 0.90), hp=200, drive=2.0),
            dict(name='gas', waves=R('S_IncendiaryRocket_320mm_', 8), gain=-10, pitch=(0.60, 0.70), hp=300,
                 env=[(0, 0.2), (0.04, 1), (0.5, 0)]),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-3, pitch=(0.88, 0.94), lp=110,
                 env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=R('explosion_med_long_tail_0', 2), gain=-6, pitch=(0.78, 0.84), hp=150,
                 delay=(0.02, 0.04)),
        ]),
    'F': dict(
        name='Doppelschlag', blurb='Two-stage hit: a sharp crack, then the heavy body blooms 30 ms later. The '
        'heaviest of the six, lows still kept short.',
        length=3.2, low=0.45, low_t60=0.6, presence=1.0, drive=1.25,
        layers=[
            dict(name='crack', waves=R('S_Flak37_Recorded_', 8), gain=-2, pitch=(0.55, 0.62), hp=300,
                 env=[(0, 1), (0.08, 1), (0.25, 0)]),
            dict(name='bloom', waves=R('SuperHeavy_128mm_', 3), gain=0, pitch=(0.74, 0.80), hp=55,
                 delay=(0.028, 0.036), env=[(0, 1), (1.5, 1), (2.3, 0)]),
            dict(name='double', waves=R('DT_122mm_', 3), gain=-3, pitch=(0.78, 0.82), hp=100, delay=(0.030, 0.034)),
            dict(name='thump', waves=THUMP, gain=-2, pitch=(0.58, 0.64), lp=140, delay=(0.030, 0.034),
                 env=[(0, 1), (0.15, 1), (0.35, 0)]),
            dict(name='tail', waves=['Explosion_GrapiqEQ01'], gain=-10, hp=160, lp=2500, delay=(0.05, 0.06)),
        ]),
}

IMPACT = {
    'A': dict(
        name='Sprengschlag', blurb='Dry, hard HE crack-bang. All punch, very little tail. Reads clearly even in a '
        'full barrage.',
        length=2.6, low=0.36, low_t60=0.45, presence=2.0, drive=1.3,
        layers=[
            dict(name='crack', waves=THUMP, gain=0, pitch=(0.85, 0.95), hp=90),
            dict(name='bite', waves=['BrummbarImpact_1'], gain=-4, hp=400, env=[(0, 1), (0.1, 1), (0.3, 0)]),
            dict(name='body', waves=['Explosion_02_Low'], gain=-3, pitch=(0.75, 0.82), hp=70),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-5, lp=100, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=R('explosion_med_long_tail_0', 2), gain=-11, pitch=(0.88, 0.94), hp=200,
                 delay=(0.015, 0.025)),
        ]),
    'B': dict(
        name='Erdfontaene', blurb='Blast that throws up a fountain of earth: clods and dirt rain back down for a '
        'second and a half.',
        length=3.3, low=0.38, low_t60=0.5, presence=1.0, drive=1.2,
        layers=[
            dict(name='blast', waves=R('explosion_med_long_tail_0', 2), gain=0, pitch=(0.72, 0.80), hp=60),
            dict(name='crack', waves=THUMP, gain=-5, pitch=(0.88, 0.96), hp=300, env=[(0, 1), (0.08, 1), (0.22, 0)]),
            dict(name='thump', waves=THUMP, gain=-4, pitch=(0.62, 0.70), lp=130, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='clods', scatter=dict(pool=GRAINS_DIRT, n=(9, 12), t=(0.22, 1.1), pitch=(0.45, 0.75),
                                            skew=1.3), gain=-9),
            dict(name='rain', scatter=dict(pool=GRAINS_GRAVEL + GRAINS_DIRT, n=(38, 46), t=(0.30, 1.9),
                                           pitch=(0.8, 1.4), skew=1.6), gain=-13, hp=300),
        ]),
    'C': dict(
        name='Splitter', blurb='Blast with shrapnel: fragments whizz outward and ricochet in the first half '
        'second. The most dangerous sounding.',
        length=3.0, low=0.34, low_t60=0.45, presence=2.0, drive=1.25,
        layers=[
            dict(name='blast', waves=['Explosion_Reverb01'], gain=0, pitch=(0.86, 0.92), hp=70),
            dict(name='crack', waves=THUMP, gain=-2, pitch=(0.90, 1.0), hp=120),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-5, lp=110, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='whizz', scatter=dict(pool=['bullet_flyby_fast_04', 'bullet_flyby_fast_08', 'bullet_flyby_fast_12', 'bullet_flyby_fast_14'], n=(6, 8), t=(0.05, 0.55),
                                            pitch=(0.7, 1.3), skew=1.4), gain=-12),
            dict(name='ricochet', scatter=dict(pool=R('Medium_Ricochet', 5), n=(2, 3), t=(0.10, 0.70),
                                               pitch=(0.9, 1.2), skew=1.0), gain=-14, hp=500),
            dict(name='hiss', waves=R('S_SmallStoneObj_Collapse_', 4), gain=-15, hp=1500, delay=(0.05, 0.08),
                 env=[(0, 1), (0.8, 0.6), (1.5, 0)]),
        ]),
    'D': dict(
        name='Truemmer', blurb='Blast followed by stones and rubble crumbling down. Heavy and destructive, the '
        'longest debris tail.',
        length=3.4, low=0.40, low_t60=0.55, presence=1.0, drive=1.2,
        layers=[
            dict(name='blast', waves=R('S_SuperHeavySandImpact_', 3), gain=0, pitch=(0.88, 0.94), hp=90,
                 env=[(0, 1), (1.1, 1), (1.6, 0)]),
            dict(name='crack', waves=THUMP, gain=-3, pitch=(0.85, 0.95), hp=250, env=[(0, 1), (0.1, 1), (0.3, 0)]),
            dict(name='rubble', waves=R('S_SmallStoneObj_Collapse_', 4), gain=-6, pitch=(0.70, 0.80), hp=120,
                 delay=(0.10, 0.14), env=[(0, 1), (1.1, 0.8), (2.2, 0)]),
            dict(name='crumble', waves=R('MediumConcreteBuildingCollapse_', 3), gain=-11, pitch=(1.05, 1.15), hp=250,
                 delay=(0.25, 0.32), env=[(0, 1), (1.0, 0.6), (2.0, 0)]),
            dict(name='stones', scatter=dict(pool=GRAINS_GRAVEL, n=(14, 18), t=(0.35, 1.7), pitch=(0.5, 0.9),
                                             skew=1.4), gain=-14),
        ]),
    'E': dict(
        name='Donnerkeil', blurb='Gritty, distorted thunderclap whose echo rolls away over the battlefield in the '
        'mids. Carries furthest.',
        length=3.4, low=0.38, low_t60=0.5, presence=1.0, drive=1.6,
        layers=[
            dict(name='clap', waves=R('Explosion_City_Fast_Medium_Distorted-0', 2), gain=0, pitch=(1.0, 1.08),
                 hp=120, drive=2.0, env=[(0, 1), (0.8, 0.6), (2.0, 0)]),
            dict(name='bang', waves=THUMP, gain=-2, pitch=(0.78, 0.86), hp=100, drive=1.8),
            dict(name='roll', waves=R('Explosion_City_Fast_Small_Modern-0', 4), gain=-8, hp=180, lp=2500,
                 delay=(0.07, 0.09), env=[(0, 0.4), (0.25, 1), (1.6, 0.5), (2.8, 0)]),
            dict(name='slap', waves=THUMP, gain=-12, pitch=(0.80, 0.88), hp=300, lp=1800, delay=(0.20, 0.24)),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-4, lp=110, env=[(0, 1), (0.12, 1), (0.3, 0)]),
        ]),
    'F': dict(
        name='Doppelknall', blurb='The shell arrives with a sharp snap, the burst whomps 70 ms behind it, then a '
        'short scatter of grit. Two clear beats.',
        length=3.0, low=0.42, low_t60=0.55, presence=1.5, drive=1.25,
        layers=[
            dict(name='snap', waves=['S_MosinSniper_Fire_%d' % i for i in (0, 1, 3, 4, 5, 7)], gain=-3, pitch=(0.50, 0.56), hp=500,
                 env=[(0, 1), (0.05, 1), (0.16, 0)]),
            dict(name='whomp', waves=R('explosion_med_long_tail_0', 2), gain=0, pitch=(0.62, 0.68), hp=50,
                 delay=(0.060, 0.075)),
            dict(name='burst', waves=['Explosion_02_Low'], gain=-4, pitch=(0.68, 0.74), hp=80, delay=(0.062, 0.070)),
            dict(name='thump', waves=THUMP, gain=-3, pitch=(0.60, 0.68), lp=130, delay=(0.062, 0.070),
                 env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='grit', scatter=dict(pool=GRAINS_GRAVEL, n=(12, 15), t=(0.30, 0.95), pitch=(0.8, 1.3),
                                           skew=1.3), gain=-15),
        ]),
}

def borrow(key, names, offset=0.0):
    """Layers of launch recipe `key` for a merge, renamed e_/f_ so both recipes' thump and tail can coexist."""
    return [dict(layer, name=key.lower() + '_' + layer['name'], gain=layer.get('gain', 0) + offset)
            for layer in LAUNCH[key]['layers'] if layer['name'] in names]


E_ALL, F_ALL = ('blast', 'grit', 'gas', 'thump', 'tail'), ('crack', 'bloom', 'double', 'thump', 'tail')
# Round 2 (owner 2026-12-01): launch = E merged with F, three ways. The merges reuse the exact takes auditioned as
# E and F (wave, pitch, delay per layer come from report.json).
MERGE = {
    'EF1': dict(
        name='Halb und halb', blurb='Even blend: every layer of E and of F at equal weight. Gritty blast and '
        'flak crack hit together, the heavy body blooms 30 ms behind.',
        length=3.2, low=0.42, low_t60=0.55, presence=1.0, drive=1.4,
        layers=borrow('E', E_ALL, -3) + borrow('F', F_ALL, -3)),
    'EF2': dict(
        name='F mit Schmutz', blurb='F leads: its crack and heavy two-stage body stay in front, the saturated '
        'blast and gas rush of E sit underneath as dirt. Cleaner attack, dirty body.',
        length=3.2, low=0.44, low_t60=0.6, presence=1.0, drive=1.55,
        layers=borrow('F', F_ALL) + borrow('E', ('blast', 'grit'), -6) + borrow('E', ('gas',), -2)),
    'EF3': dict(
        name='E mit Gewicht', blurb='E leads: its gritty blast is the front edge (no clean flak crack), the '
        '128 mm body and thump of F arrive 30 ms later as the weight behind it.',
        length=3.2, low=0.42, low_t60=0.55, presence=1.0, drive=1.6,
        layers=borrow('E', E_ALL) + borrow('F', ('bloom',), -2) + borrow('F', ('double',), -2)
        + borrow('F', ('thump',), -1)),
}

KINDS = {'launch': LAUNCH, 'impact': IMPACT}
REFERENCES = {'launch': R('BrummbarLaunch_', 3), 'impact': R('BrummbarImpact_', 2)}
SEEDS = {'launch': 42, 'impact': 142}

_cache = {}


def find(name):
    for folder in SRC_DIRS:
        path = folder + name + '.wav'
        if os.path.exists(path):
            return path
    raise FileNotFoundError(name)


def load(name):
    if name not in _cache:
        data, rate = sf.read(find(name), always_2d=True)
        data = np.repeat(data, 2, axis=1) if data.shape[1] == 1 else data[:, :2]
        if rate != RATE:
            data = signal.resample_poly(data, RATE, rate, axis=0)
        _cache[name] = data.astype(np.float64)
    return _cache[name]


def normalise(data, peak_db=0.0):
    return data * (10 ** (peak_db / 20.0) / (np.abs(data).max() + 1e-12))


def shelf(data, freq, gain_db, kind='low'):
    """RBJ shelving biquad (slope 1)."""
    if abs(gain_db) < 0.01:
        return data
    a = 10 ** (gain_db / 40.0)
    w0 = 2 * np.pi * freq / RATE
    cos, alpha = np.cos(w0), np.sin(w0) / 2 * np.sqrt(2.0)
    beta = 2 * np.sqrt(a) * alpha
    sign = 1.0 if kind == 'low' else -1.0
    b0 = a * ((a + 1) - sign * (a - 1) * cos + beta)
    b1 = sign * 2 * a * ((a - 1) - sign * (a + 1) * cos)
    b2 = a * ((a + 1) - sign * (a - 1) * cos - beta)
    a0 = (a + 1) + sign * (a - 1) * cos + beta
    a1 = -sign * 2 * ((a - 1) + sign * (a + 1) * cos)
    a2 = (a + 1) + sign * (a - 1) * cos - beta
    return signal.lfilter([b0 / a0, b1 / a0, b2 / a0], [1.0, a1 / a0, a2 / a0], data, axis=0)


def band_shares(data):
    mono = data.mean(axis=1)
    spectrum = np.abs(np.fft.rfft(mono)) ** 2
    freqs = np.fft.rfftfreq(len(mono), 1.0 / RATE)
    total = spectrum[freqs >= 20].sum() + 1e-20
    return [float(spectrum[(freqs >= lo) & (freqs < hi)].sum() / total) for lo, hi in BANDS]


def low_share(data):
    return band_shares(data)[0]


def short_lows(data, t60, split=140.0, hold=0.07):
    """Lows below `split` ring out within t60 seconds after a short hold; everything above is left alone."""
    low = signal.sosfilt(signal.butter(4, split, 'lowpass', fs=RATE, output='sos'), data, axis=0)
    times = np.arange(len(data)) / RATE
    gain = np.where(times < hold, 1.0, 10 ** (-3.0 * (times - hold) / t60))
    return (data - low) + low * gain[:, None]


def solve_low_shelf(data, target):
    """Bisect the low-shelf gain (dB at 150 Hz) that puts the share of energy below 150 Hz on target."""
    lo, hi = -30.0, 12.0
    for _ in range(22):
        mid = (lo + hi) / 2
        if low_share(shelf(data, LOW_SPLIT, mid)) > target:
            hi = mid
        else:
            lo = mid
    gain = (lo + hi) / 2
    return shelf(data, LOW_SPLIT, gain), gain


def scatter_layer(spec, length, rng):
    """Many short grains (dirt, gravel, fly-bys) sprinkled over a time window, thinning out and getting quieter."""
    out = np.zeros((length, 2))
    count = int(rng.integers(spec['n'][0], spec['n'][1] + 1))
    t0, t1 = spec['t']
    for _ in range(count):
        u = rng.random() ** spec.get('skew', 1.0)
        grain = E.repitch(E.trim_onset(load(spec['pool'][rng.integers(len(spec['pool']))])),
                          rng.uniform(*spec['pitch']))
        grain = E.taper(grain, 0.1)
        pan = rng.uniform(0.15, 0.85)
        level = 10 ** (rng.uniform(-8, 0) / 20.0) * (1.0 - 0.85 * u)
        grain = grain.mean(axis=1)[:, None] * np.array([np.cos(pan * np.pi / 2), np.sin(pan * np.pi / 2)]) * level
        start = int((t0 + (t1 - t0) * u) * RATE)
        seg = grain[: max(0, length - start)]
        out[start:start + len(seg)] += seg
    return out


def render_layer(layer, length, rng, choose, fixed):
    if 'scatter' in layer:
        data = scatter_layer(layer['scatter'], length, rng)
        pick, pitch, delay = 'scatter', 1.0, 0.0
    else:
        pool = layer['waves']
        pick = pool[choose % len(pool)] if choose is not None else pool[rng.integers(len(pool))]
        pitch = rng.uniform(*layer.get('pitch', (1.0, 1.0)))
        delay = rng.uniform(*layer.get('delay', (0.0, 0.0)))
        pick, pitch, delay = fixed.get('wave', pick), fixed.get('pitch', pitch), fixed.get('delay', delay)
        data = E.taper(E.repitch(E.trim_onset(load(pick)), pitch))
    data = E.filt(data, layer.get('hp'), layer.get('lp'))
    data = E.drive(data, layer.get('drive'))
    if layer.get('env'):
        data = E.envelope(data, layer['env'])
    data = normalise(data, layer.get('gain', 0) + fixed.get('gain', 0.0)) * rng.uniform(0.95, 1.05)
    return data, delay, dict(layer=layer['name'], wave=pick, pitch=round(pitch, 3), delay_ms=round(delay * 1000, 1))


def render(recipe, rng, choose=None, plan=None):
    """choose: layer index -> pool index (forced pick); plan: layer name -> dict(wave/pitch/delay/gain)."""
    length = int(recipe['length'] * RATE)
    bus = np.zeros((length, 2))
    picks = []
    for index, layer in enumerate(recipe['layers']):
        data, delay, pick = render_layer(layer, length, rng, (choose or {}).get(index), (plan or {}).get(layer['name'], {}))
        start = int(delay * RATE)
        seg = data[: max(0, length - start)]
        bus[start:start + len(seg)] += seg
        picks.append(pick)
    bus = signal.sosfilt(signal.butter(2, 38, 'highpass', fs=RATE, output='sos'), bus, axis=0)
    bus = short_lows(bus, recipe['low_t60'])
    bus, shelf_db = solve_low_shelf(bus, recipe['low'])
    bus = shelf(bus, 2800, recipe.get('presence', 0.0), 'high')
    bus = E.drive(bus, recipe.get('drive'))
    return E.finish(bus, fade=0.8), picks, round(shelf_db, 1)


def metrics(data):
    shares = band_shares(data)
    mono = np.abs(data).max(axis=1)
    peak = mono.max()
    env = np.convolve(mono, np.ones(960) / 960, 'same')
    top = int(np.argmax(env))
    below = np.where(env[top:] < env[top] * 0.1)[0]
    high_passed = signal.sosfilt(signal.butter(4, LOW_SPLIT, 'highpass', fs=RATE, output='sos'), data, axis=0)
    return dict(peak_db=round(20 * np.log10(peak + 1e-12), 2),
                onset_ms=round(float(np.argmax(mono > peak * 0.1)) / RATE * 1000, 1),
                t20_s=round(below[0] / RATE, 2) if len(below) else round(len(data) / RATE, 2),
                lufs=round(E.loudness(data), 2),
                small_speaker_gap_db=round(E.loudness(data) - E.loudness(high_passed), 2),
                low_pct=round(100 * shares[0], 1), mid_pct=round(100 * (shares[2] + shares[3]), 1),
                bands_pct=[round(100 * s, 1) for s in shares], length_s=round(len(data) / RATE, 2),
                end_abs=round(float(np.abs(data[-48:]).max()), 5))


def envelope_points(data, points=140, seconds=3.6):
    """Peak envelope on a fixed time axis, for the little waveform drawings on the page."""
    mono = np.abs(data).max(axis=1)
    total = int(seconds * RATE)
    mono = np.pad(mono, (0, max(0, total - len(mono))))[:total]
    return [round(float(chunk.max()), 3) for chunk in np.array_split(mono, points)]


def headroom_lufs(data):
    """Loudness this take reaches when its raw peak sits on the ceiling (no limiting)."""
    return E.loudness(data) + 20 * np.log10(E.CEILING / (np.abs(data).max() + 1e-12))


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    sf.write(OUT + name, np.clip(data, -1.0, 1.0), RATE, subtype='PCM_16')


def build_candidates():
    report = {}
    for kind, recipes in KINDS.items():
        raw = {}
        for key, recipe in recipes.items():
            raw[key] = render(recipe, np.random.default_rng(SEEDS[kind]))
        # One loudness for all six: 2 dB above what the peakiest take reaches unlimited, so nobody is limited more
        # than ~2 dB and the crack survives.
        target = min(headroom_lufs(data) for data, _, _ in raw.values()) + 2.0
        entries = {}
        for key, (data, picks, shelf_db) in raw.items():
            recipe = recipes[key]
            reduction = E.gain_reduction_db(data, target)
            data = E.match(data, target)
            name = 'BB_%s_%s_%s.wav' % (kind.capitalize(), key, recipe['name'])
            write(name, data)
            entries[key] = dict(metrics(data), file=name, name=recipe['name'], blurb=recipe['blurb'],
                                limiter_gr_db=reduction, low_shelf_db=shelf_db, picks=picks,
                                envelope=envelope_points(data))
        refs = []
        for wave_name in REFERENCES[kind]:
            data = normalise(load(wave_name), -1.0)
            name = 'BB_%s_Current_%s.wav' % (kind.capitalize(), wave_name)
            write(name, data)
            refs.append(dict(metrics(data), file=name, name=wave_name, envelope=envelope_points(data)))
        report[kind] = dict(target_lufs=round(target, 2), candidates=entries, references=refs)
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return report


def build_merges():
    """Round 2 launch: E merged with F, at the loudness of the first audition so they compare 1:1 with E and F."""
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    launch = report['launch']
    plan = {}
    for key in ('E', 'F'):
        for pick in launch['candidates'][key]['picks']:
            plan[key.lower() + '_' + pick['layer']] = dict(wave=pick['wave'], pitch=pick['pitch'],
                                                             delay=pick['delay_ms'] / 1000.0)
    entries = {}
    for key, recipe in MERGE.items():
        data, picks, shelf_db = render(recipe, np.random.default_rng(SEEDS['launch']), plan=plan)
        reduction = E.gain_reduction_db(data, launch['target_lufs'])
        data = E.match(data, launch['target_lufs'])
        name = 'BB_Launch_%s.wav' % key
        write(name, data)
        entries[key] = dict(metrics(data), file=name, name=recipe['name'], blurb=recipe['blurb'],
                            limiter_gr_db=reduction, low_shelf_db=shelf_db, picks=picks,
                            envelope=envelope_points(data))
    report['launch_merge'] = dict(target_lufs=launch['target_lufs'], candidates=entries,
                                  references=[launch['candidates']['E'], launch['candidates']['F']])
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return {'launch_merge': report['launch_merge']}


def print_report(report):
    for kind, block in report.items():
        print('== %s  (target %.2f LUFS-M)' % (kind, block['target_lufs']))
        rows = [('cur ' + r['name'], r) for r in block['references']]
        rows += [('%s %s' % (key, c['name']), c) for key, c in block['candidates'].items()]
        for label, m in rows:
            print('%-24s pk %6.2f on %5.1fms t20 %4.2fs L %6.2f gap %5.2f low %4.1f%% mid %4.1f%% GR %s shelf %s len %.1f' % (
                label, m['peak_db'], m['onset_ms'], m['t20_s'], m['lufs'], m['small_speaker_gap_db'], m['low_pct'],
                m['mid_pct'], m.get('limiter_gr_db', '-'), m.get('low_shelf_db', '-'), m['length_s']))


if __name__ == '__main__':
    if len(sys.argv) == 1:
        print_report(build_candidates())
    elif sys.argv[1] == 'merge':
        print_report(build_merges())
    else:
        import bb_variations
        bb_variations.main(sys.argv[1:])
