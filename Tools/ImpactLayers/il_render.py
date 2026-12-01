"""Impact layer prototypes, step 2: render 3 sound-design directions for big impacts as stems + listening page.

Offline only (numpy/scipy + ffmpeg). Nothing in Content is touched.
  python il_render.py            -> Saved/ImpactLayers/listen.html (self-contained, base64 MP3 stems) + design.json

Directions (same idea in every class, scaled per class):
  A "Punch"      tight harmonic sub thump + transient crack, body high-passed so the thump owns the lows, short sprinkle
  B "Aftermath"  original body + light sub, surface-specific debris tail (dirt rain / stone rattle / metal rattle)
  C "Shockwave"  natural deep boom + delayed pressure whomp + crack + medium debris (close-only layer in engine)

Every take is a set of stems on one timeline (t=0 = blast onset), the page mixes them in WebAudio so each layer
can be muted. Body = the cue's own wave with its real gain, cue volume and random pitch roll.
"""
import base64
import json
import os
import subprocess
import sys

import numpy as np
import soundfile as sf
from scipy.ndimage import minimum_filter1d, uniform_filter1d
from scipy.signal import lfilter

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
import lr_dsp as D  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/'
D.SRC_DIRS[:] = [ROOT + 'Saved/LongRangeAudio/rollout_impacts/src/', ROOT + 'Saved/ImpactLayers/src/']
OUT = ROOT + 'Saved/ImpactLayers/'
TMP = OUT + 'tmp/'
R = D.RATE
TAKES = 3
STEM_SCALE = 10 ** (-3 / 20)
ROLLS = 12

HEAVY_USERS = ('Tiger E / H1, Flak 88 (towed + pit), King Tiger 88, Panther D / G / II, JagdPanther, JagdPz IV/70, '
               'Jagd E-100, T-34/85, T-34/100, IS-1 / 2 / 3, KV-IS, KV-3 107 mm, QF 3 (stone + metal also Panzerschreck)')
SUPER_USERS = 'Maus, E-100 (128 mm), King Tiger 105 mm, KV-5, T-44 155 mm, ISU-152, SU-100'
BRUMM_USERS = ('towed leFH / sFH 18, ML-20, M1938, B-4, Mörser, Brummbär, Wespe, sIG 33, SturmTiger scatter, '
               'rocket launchers (BM-13, Wurfrahmen), SU-122, KV-1 ARC; one cue for every surface')
PIT_USERS = 'pit guns: leFH 18 / 105 mm, sFH 18, ML-20, B-4 (+ concrete pits), Panther II leFH'

GROUPS = [
    dict(id='g88', title='88 mm class', size='heavy', users=HEAVY_USERS, surfaces=[
        dict(id='def', label='Default / air / flesh', cue='Cue_HeavyCaliber_DefaultImpact', mat='dirt', vol=0.70,
             pitch=(0.85, 1.05), waves=['S_HeavyCaliber_Impact', 'S_HeavyCaliber_Impact2', 'S_HeavyCaliber_Impact3']),
        dict(id='sand', label='Sand', cue='Cue_HeavyCaliber_SandImpact', mat='sand', vol=0.70, pitch=(0.85, 1.05),
             waves=['S_HeavyCaliber_ImpactSand_1', 'S_HeavyCaliber_ImpactSand_2', 'S_HeavyCaliber_ImpactSand_3']),
        dict(id='stone', label='Stone', cue='Cue_HeavyCaliber_StoneImpact', mat='stone', vol=0.70, pitch=(0.85, 1.05),
             waves=['S_HeavyCaliber_ImpactStone_1', 'S_HeavyCaliber_ImpactStone_2', 'S_HeavyCaliber_ImpactStone_4']),
        dict(id='metal', label='Metal (armour hit)', cue='Cue_HeavyCaliber_MetalImpact', mat='metal', vol=0.70,
             pitch=(0.85, 1.05),
             waves=['S_HeavyCaliber_ImpactMetal_1', 'S_HeavyCaliber_ImpactMetal_2', 'S_HeavyCaliber_ImpactMetal_3']),
    ]),
    dict(id='g128', title='128 mm class', size='super', users=SUPER_USERS, surfaces=[
        dict(id='sand', label='Sand / default / air', cue='Cue_SuperHeavy_SandImpact', mat='sand', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['S_SuperHeavySandImpact_1', 'S_SuperHeavySandImpact_2', 'S_SuperHeavySandImpact_3']),
        dict(id='stone', label='Stone', cue='Cue_SuperHeavyCaliber_StoneImpact', mat='stone', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['S_Superheavy_StoneImpact_1', 'S_Superheavy_StoneImpact_2', 'S_Superheavy_StoneImpact_3']),
        dict(id='metal', label='Metal (armour hit)', cue='Cue_SuperHeavy_MetalImpact', mat='metal', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['S_SuperHeavyMetalImpact_1', 'S_SuperHeavyMetalImpact_2', 'S_SuperHeavyMetalImpact_3']),
    ]),
    dict(id='gart', title='Artillery', size='art', users=BRUMM_USERS + '. Pit guns: ' + PIT_USERS, surfaces=[
        dict(id='brumm', label='Towed + SP guns (S_BrummbarImpact)', cue='S_BrummbarImpact', mat='dirt', vol=0.50,
             pitch=(0.9, 1.1), waves=['BrummbarImpact_1', 'BrummbarImpact_2'], users=BRUMM_USERS),
        dict(id='def', label='Pit guns · default', cue='Cue_Artillery_Impact', mat='dirt', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['Artillery_DefaultImpact_1', 'Artillery_DefaultImpact_2', 'Artillery_DefaultImpact_3'],
             users=PIT_USERS),
        dict(id='sand', label='Pit guns · sand', cue='Cue_Artillery_SandImpact', mat='sand', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['Artillery_SandImpact_1', 'Artillery_SandImpact_2', 'Artillery_SandImpact_3'], users=PIT_USERS),
        dict(id='stone', label='Pit guns · stone', cue='Cue_Artillery_StoneImpact', mat='stone', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['Artillery_StoneImpact_1', 'Artillery_StoneImpact_2', 'Artillery_StoneImpact_3'], users=PIT_USERS),
        dict(id='metal', label='Pit guns · metal', cue='Cue_Artillery_MetalImpact', mat='metal', vol=0.75,
             pitch=(0.85, 1.05),
             waves=['Artillery_MetalImpact_1', 'Artillery_MetalImpact_2', 'Artillery_MetalImpact_3'], users=PIT_USERS),
    ]),
]

# Per-class scaling. f0 = sub thump fundamental, sub_decay s, debris = tail length/density scale,
# whomp = pressure wave peak delay after the blast (s).
SIZE = {
    'heavy': dict(f0=54, sub_decay=0.11, debris=1.0, whomp=0.085, clods=0),
    'super': dict(f0=46, sub_decay=0.15, debris=1.35, whomp=0.105, clods=3),
    'art': dict(f0=40, sub_decay=0.19, debris=1.75, whomp=0.13, clods=6),
}

# Layer levels. 'pk' = dB of layer peak relative to the body peak; 'kw' = dB of layer K-weighted loudness relative to
# the body's. body_hp = high-pass (Hz) on the body, applied in the page with a 2nd-order Butterworth biquad.
VARIANTS = {
    'A': dict(name='Punch', blurb='Tight sub thump + crack, body high-passed so the thump owns the lows; short '
              'grit sprinkle.', body_hp=45, duck=(7.0, 0.07, 0.18), layers=dict(sub=('tight', 'pk', 0.0), crack=('crack', 'kw', -3.0),
                                                         debris=('short', 'kw', -11.0))),
    'B': dict(name='Aftermath', blurb='Original body + light sub; surface debris tail: dirt rain on earth, stone '
              'rattle on stone, metal rattle on armour.', body_hp=0,
              layers=dict(sub=('tight_soft', 'pk', -7.0), debris=('full', 'kw', -2.0))),
    'C': dict(name='Shockwave', blurb='Deep natural boom + delayed pressure "whomp" (close-only in game) + crack + '
              'medium debris.', body_hp=35, duck=(6.0, 0.16, 0.25), gap=(5.0, 0.06),
              layers=dict(sub=('natural', 'pk', -2.0), crack=('crack', 'kw', -5.0), whomp=('whomp', 'pk', 1.5),
                          debris=('medium', 'kw', -6.0))),
}


# ---------------------------------------------------------------- helpers
def onset(x, thr=0.1):
    a = np.abs(x)
    return int(np.argmax(a > a.max() * thr))


def trim(x, pre=0.005, thr=0.1):
    return x[max(0, onset(x, thr) - int(pre * R)):]


def place(buf, x, t):
    i = int(round(t * R))
    if i >= len(buf):
        return
    n = min(len(x), len(buf) - i)
    buf[i:i + n] += x[:n]


def norm_pk(x):
    return x / (np.abs(x).max() + 1e-12)


def fade_in(x, s):
    n = min(len(x), int(s * R))
    y = x.copy()
    y[:n] *= np.linspace(0, 1, n) ** 2
    return y


def hp_biquad(x, fc):
    """Same response as the page's BiquadFilter highpass (Q=0.7071) = 2nd-order Butterworth."""
    return D.filt(x, 'highpass', fc, 2) if fc else x


GRAINS = ['bullet_impact_dirt_0%d' % i for i in range(1, 9)]


def grain(rng, p):
    g = trim(D.load(GRAINS[rng.integers(len(GRAINS))]), 0.002)
    return D.pitch(g, p)


def density_bed(times, gains, length, rng, lo, hi):
    """Filtered noise following the grain density: the 'sifting' under a dirt rain."""
    n = int(length * R)
    env = np.zeros(n)
    for t, g in zip(times, gains):
        i = int(t * R)
        if i < n:
            env[i] += g
    a = np.exp(-1 / (0.08 * R))  # one-pole decay, same as convolving with exp(-t/80 ms)
    env = lfilter([1.0], [1.0, -a], env)
    env = D.filt(env, 'lowpass', 12, 2)
    noise = D.filt(D.filt(rng.standard_normal(n), 'highpass', lo, 2), 'lowpass', hi, 2)
    return noise * np.maximum(env, 0)


# ---------------------------------------------------------------- layers
def layer_sub_tight(sz, rng, soft=False):
    f0 = sz['f0'] * rng.uniform(0.95, 1.05) * (0.9 if soft else 1.0)
    decay = sz['sub_decay'] * (1.4 if soft else 1.0)
    n = int((decay * 7 + 0.05) * R)
    t = np.arange(n) / R
    f = f0 * (1 + 1.3 * np.exp(-t / 0.022))
    ph = 2 * np.pi * np.cumsum(f) / R
    env = (1 - np.exp(-t / 0.0025)) * np.exp(-t / decay)
    s = np.sin(ph) * env
    # odd harmonics (2.5x f0 region) so the thump still reads on laptop speakers
    s = np.tanh(2.4 * s) / np.tanh(2.4)
    return D.filt(s, 'lowpass', 320, 2)


def layer_sub_natural(sz, rng):
    src = ['cinematic_deep_boom_impact_01', 'explosion_deep_low_1'][rng.integers(2)]
    x = trim(D.load(src), 0.003)
    x = D.pitch(x, rng.uniform(0.9, 1.05) * (1.0 if sz is SIZE['heavy'] else 0.92 if sz is SIZE['super'] else 0.85))
    x = D.filt(x, 'lowpass', 150, 4)
    return D.taper(x, 0.5 + sz['sub_decay'] * 4, 0.6)


def layer_crack(mat, rng):
    src = ['explosion_large_06', 'explosion_large_08', 'explosion_med_long_tail_01', 'explosion_med_long_tail_02']
    x = trim(D.load(src[rng.integers(len(src))]), 0.001)
    x = D.filt(x, 'highpass', 1400, 2)
    out = D.taper(x, 0.035, 0.14)
    out = norm_pk(out)
    if mat == 'metal':
        c = trim(D.load('S_MetalObj_Destruction_%d' % rng.integers(1, 4)), 0.001)
        c = D.taper(D.filt(c, 'highpass', 350, 2), 0.25, 0.4)
        buf = np.zeros(max(len(out), len(c) + int(0.01 * R)))
        place(buf, out, 0)
        place(buf, norm_pk(c) * 0.9, 0.004)
        out = buf
    elif mat == 'stone':
        c = trim(D.load('S_SmallStoneObj_Collapse_%d' % rng.integers(1, 5)), 0.001)
        c = D.taper(D.filt(c, 'highpass', 900, 2), 0.06, 0.12)
        buf = np.zeros(max(len(out), len(c)) + int(0.01 * R))
        place(buf, out, 0)
        place(buf, norm_pk(c) * 0.7, 0.003)
        out = buf
    return out


def dirt_rain(sz, scale, rng, fine):
    """Clods early, then a falling cloud of fine grit; sand = finer + hissier."""
    L = 0.3 + 2.6 * scale
    buf = np.zeros(int((L + 0.6) * R))
    t0 = 0.2 + 0.06 * scale
    n = int(26 * scale * (1.4 if fine else 1.0))
    times = t0 + rng.gamma(2.0, 0.28 * scale, n)
    times = times[times < L]
    gains = np.exp(-(times - t0) / (0.8 * scale)) * rng.uniform(0.25, 1.0, len(times))
    for t, g in zip(times, gains):
        p = rng.uniform(1.25, 1.9) if fine else rng.uniform(0.95, 1.6)
        gr = D.filt(grain(rng, p), 'highpass', 900 if fine else 500, 2)
        gr = D.filt(gr, 'lowpass', 7000, 2)
        place(buf, norm_pk(gr) * g * 0.75, t)
    for _ in range(int(sz['clods'] * scale / max(sz['debris'], 1e-6)) if sz['clods'] else 0):
        t = rng.uniform(t0 + 0.05, t0 + 0.5 * scale)
        gr = D.filt(grain(rng, rng.uniform(0.5, 0.8)), 'lowpass', 2600, 2)
        place(buf, norm_pk(gr) * rng.uniform(0.35, 0.6), t)
    bed = density_bed(times, gains, len(buf) / R, rng, 1500 if fine else 900, 7000 if fine else 4500)
    buf += norm_pk(bed) * (0.4 if fine else 0.28) * (np.abs(buf).max() + 1e-9)
    return buf


def stone_rubble(sz, scale, rng):
    L = 0.3 + 2.4 * scale
    buf = np.zeros(int((L + 1.0) * R))
    c = trim(D.load('S_SmallStoneObj_Collapse_%d' % rng.integers(1, 5)), 0.002)
    c = D.pitch(c, rng.uniform(0.85, 1.1))
    place(buf, norm_pk(D.taper(c, 0.8 * scale + 0.4, 0.8)), 0.16 + 0.04 * scale)
    if scale > 1.1:
        m = D.load('MediumConcreteBuildingCollapse_%d' % rng.integers(1, 4))
        pk = int(np.argmax(np.abs(m)))
        seg = m[max(0, pk - int(0.05 * R)):]
        seg = fade_in(D.taper(D.filt(seg, 'highpass', 300, 2), 1.0 * scale, 0.9), 0.04)
        place(buf, norm_pk(seg) * 0.55, 0.32)
    t0 = 0.22
    n = int(18 * scale)
    times = t0 + rng.gamma(2.0, 0.3 * scale, n)
    times = times[times < L]
    for t in times:
        gr = D.filt(grain(rng, rng.uniform(1.6, 2.4)), 'highpass', 1500, 2)
        place(buf, norm_pk(gr) * rng.uniform(0.15, 0.5) * np.exp(-(t - t0) / (0.9 * scale)), t)
    return buf


def metal_rattle(sz, scale, rng):
    L = 0.3 + 2.2 * scale
    buf = np.zeros(int((L + 1.0) * R))
    m = trim(D.load('MetalDebrisCollapse_%d' % rng.integers(1, 6)), 0.002)
    m = D.pitch(m, rng.uniform(0.75, 0.95) if scale > 1.2 else rng.uniform(0.85, 1.05))
    place(buf, norm_pk(D.taper(m, 0.7 * scale + 0.4, 0.7)), 0.1 + 0.03 * scale)
    t0 = 0.25
    for t in t0 + rng.gamma(2.0, 0.3 * scale, int(8 * scale)):
        if t < L:
            gr = D.filt(grain(rng, rng.uniform(1.1, 1.6)), 'highpass', 700, 2)
            place(buf, norm_pk(gr) * rng.uniform(0.15, 0.4), t)
    return buf


def layer_debris(mat, sz, kind, rng):
    scale = sz['debris'] * {'short': 0.35, 'medium': 0.75, 'full': 1.0}[kind]
    if mat in ('dirt', 'sand'):
        return dirt_rain(sz, scale, rng, fine=(mat == 'sand'))
    if mat == 'stone':
        return stone_rubble(sz, scale, rng)
    return metal_rattle(sz, scale, rng)


def layer_whomp(sz, rng):
    """Delayed pressure wave: trimmed cinematic low whoosh-impact + synthetic air push, peak at sz['whomp']."""
    src = 'cinematic_deep_low_whoosh_impact_0%d' % rng.integers(1, 6)
    x = D.load(src)
    env = D.envelope_db(x, 0.005)
    pk = int(np.argmax(env)) * int(0.005 * R)
    lead = int(0.045 * R)
    seg = fade_in(x[max(0, pk - lead):], 0.03)
    seg = D.taper(D.filt(seg, 'lowpass', 450, 2), 0.35 + sz['sub_decay'], 0.6)
    n = int(0.9 * R)
    t = np.arange(n) / R
    push = D.filt(D.filt(rng.standard_normal(n), 'highpass', 260, 2), 'lowpass', 1300, 2)
    push *= (1 - np.exp(-t / 0.012)) * np.exp(-t / 0.22)
    press = D.filt(rng.standard_normal(n), 'lowpass', 95, 4) * (1 - np.exp(-t / 0.014)) * np.exp(-t / 0.15)
    buf = np.zeros(int(sz['whomp'] * R) + len(seg) + n)
    d = sz['whomp'] - 0.045
    place(buf, norm_pk(seg), d)
    place(buf, norm_pk(press) * 0.7, d + 0.03)
    place(buf, norm_pk(push) * 0.28, d + 0.035)
    return buf


def build_layer(spec, surf, sz, rng):
    kind = spec[0]
    if kind in ('tight', 'tight_soft'):
        return layer_sub_tight(sz, rng, soft=(kind == 'tight_soft'))
    if kind == 'natural':
        return layer_sub_natural(sz, rng)
    if kind == 'crack':
        return layer_crack(surf['mat'], rng)
    if kind == 'whomp':
        return layer_whomp(sz, rng)
    return layer_debris(surf['mat'], sz, kind, rng)


def body_take(surf, idx, rng):
    w = surf['waves'][idx % len(surf['waves'])]
    x = trim(D.load(w), 0.005)
    p = rng.uniform(*surf['pitch'])
    return w, round(p, 3), D.pitch(x, p) * 1.05 * surf['vol']


def tame_crest(x, crest_db, win=0.05):
    """Pull a layer's spikes down to crest_db over its loudest 50 ms RMS (fast limiter; debris/crack are mostly
    high-frequency so the short window does not distort audibly)."""
    w = int(win * R)
    c = np.concatenate([[0.0], np.cumsum(x ** 2)])
    rms = np.sqrt(((c[w:] - c[:-w]) / w).max() + 1e-20) if len(x) > w else np.sqrt(np.mean(x ** 2) + 1e-20)
    ceiling = rms * 10 ** (crest_db / 20)
    need = np.minimum(1.0, ceiling / (np.abs(x) + 1e-12))
    h = int(0.003 * R)
    g = uniform_filter1d(minimum_filter1d(need, size=2 * h + 1, mode='nearest'), size=h, mode='nearest')
    return x * g


# per layer kind: (crest cap dB over its own 50 ms RMS, peak cap dB relative to the body peak)
LAYER_CAPS = {'crack': (12.0, -1.5), 'debris': (9.0, -4.0), 'whomp': (None, 2.0), 'sub': (None, 0.0)}


def scale_layer(x, spec, body, lname):
    mode, db = spec[1], spec[2]
    crest, cap = LAYER_CAPS[lname]
    if crest:
        x = tame_crest(x, crest)
    bpk = np.abs(body).max()
    if mode == 'pk':
        y = norm_pk(x) * bpk * 10 ** (db / 20)
    else:
        y = norm_pk(x) * 10 ** ((D.kweight_st(body) + db - D.kweight_st(norm_pk(x))) / 20)
    lim = bpk * 10 ** (cap / 20)
    pk = np.abs(y).max()
    return y * (lim / pk) if pk > lim else y


def render_take(surf, sz, idx, rng):
    """One take: body + every variant's layers (dict name -> array), each on the blast timeline."""
    wave, p, body = body_take(surf, idx, rng)
    stems = {'body': body, 'meta': {'whomp_t': sz['whomp']}}
    for vk, v in VARIANTS.items():
        for lname, spec in v['layers'].items():
            stems[vk + '_' + lname] = scale_layer(build_layer(spec, surf, sz, rng), spec, body, lname)
    return wave, p, stems


def variant_parts(stems, vk):
    """name -> array for one variant before level/limiter (body high-passed as in the page)."""
    if vk == 'cur':
        return {'body': stems['body']}
    v = VARIANTS[vk]
    body = hp_biquad(stems['body'], v['body_hp'])
    if v.get('duck'):
        body = duck_lows(body, *v['duck'])
    if v.get('gap'):
        body = breath_gap(body, stems['meta']['whomp_t'], *v['gap'])
    parts = {'body': body}
    for k in v['layers']:
        parts[k] = stems[vk + '_' + k]
    return parts


def duck_lows(x, depth_db, hold, release, split=150):
    """Turn the body's lows down under the new thump/whomp (highs untouched): the layer replaces the original's
    smeared low end for the first ~0.2 s instead of stacking on it. low + (x - low) == x, so no phase seam."""
    low = D.filt(x, 'lowpass', split, 4)
    t = np.arange(len(x)) / R
    w = np.where(t < hold, 1.0, np.where(t < hold + release, np.cos(np.clip((t - hold) / release, 0, 1) * np.pi / 2) ** 2,
                                         0.0))
    g = 1 - (1 - 10 ** (-depth_db / 20)) * w
    return x - low + low * g


def breath_gap(x, t_whomp, depth_db, width):
    """Short full-band dip in the body just before the whomp lands, so the pressure wave reads as a second hit
    instead of disappearing into the body's rumble."""
    t = np.arange(len(x)) / R
    centre = t_whomp - width * 0.6
    w = np.exp(-0.5 * ((t - centre) / (width / 2.355)) ** 2)
    return x * (1 - (1 - 10 ** (-depth_db / 20)) * w)


def summed(parts):
    n = max(len(x) for x in parts.values())
    out = np.zeros(n)
    for x in parts.values():
        out[:len(x)] += x
    return out


def limiter_gain(x, ceiling):
    """Look-ahead brickwall gain curve: hold (min filter 25 ms) then smooth (12 ms average). Because the min window
    covers the average window, the curve never exceeds the gain a sample needs, so the result stays under ceiling."""
    need = np.minimum(1.0, ceiling / (np.abs(x) + 1e-12))
    w = int(0.012 * R)
    g = minimum_filter1d(need, size=2 * w + 1, mode='nearest')
    return uniform_filter1d(g, size=w, mode='nearest')


def finish(parts, master, ceiling):
    """Apply master gain + the limiter curve of the whole mix to every stem (toggling a stem keeps the others
    exactly as they sit in the mix). Returns (stems, mix, max gain reduction dB)."""
    mix = summed(parts) * master
    g = limiter_gain(mix, ceiling)
    out = {}
    for k, x in parts.items():
        out[k] = x * master * g[:len(x)]
    return out, mix * g, float(-20 * np.log10(g.min()))


def match_variant(rolls, vk, cur_kw, ceiling):
    """Master gain so the limited mix matches the current cue's mean K-weighted loudness."""
    m = 10 ** ((cur_kw - np.mean([D.kweight_st(summed(variant_parts(r, vk))) for r in rolls])) / 20)
    for _ in range(4):
        kws = [D.kweight_st(finish(variant_parts(r, vk), m, ceiling)[1]) for r in rolls]
        m *= 10 ** ((cur_kw - np.mean(kws)) / 20)
    for _ in range(6):  # never squash more than MAX_GR_DB: then the variant stays a little quieter (reported)
        gr = max(finish(variant_parts(r, vk), m, ceiling)[2] for r in rolls)
        if gr <= MAX_GR_DB + 0.05:
            break
        m *= 10 ** (-(gr - MAX_GR_DB) / 20)
    return m


def band_db(x, lo, hi):
    from scipy import signal
    f, pw = signal.welch(x, R, nperseg=8192)
    m = (f >= lo) & (f < hi)
    return 10 * np.log10(pw[m].sum() + 1e-20)


# ---------------------------------------------------------------- encode
def to_mp3_b64(x, name):
    os.makedirs(TMP, exist_ok=True)
    wav, mp3 = TMP + name + '.wav', TMP + name + '.mp3'
    # stems can individually exceed the mix peak (new lows partly cancel the body), so encode 3 dB down; the page
    # multiplies its master gain by 1 / STEM_SCALE.
    sf.write(wav, np.clip(x * STEM_SCALE, -1, 1).astype(np.float32), R, subtype='FLOAT')
    subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', wav, '-ac', '1', '-ar', str(R), '-c:a', 'libmp3lame',
                    '-q:a', '3', mp3], check=True)
    with open(mp3, 'rb') as f:
        return base64.b64encode(f.read()).decode('ascii')


CEILING = 10 ** (-1 / 20)
MAX_GR_DB = 6.0


def crop_tail(x, floor_db=-66):
    env = np.abs(x)
    above = np.where(env > env.max() * 10 ** (floor_db / 20))[0]
    end = min(len(x), (above[-1] if len(above) else 0) + int(0.05 * R))
    y = x[:end].copy()
    f = min(len(y), int(0.03 * R))
    y[-f:] *= np.linspace(1, 0, f)
    return y


def surface_report(g, s, rolls, masters, cur_kw):
    rep = dict(group=g['id'], surface=s['id'], cue=s['cue'], current_kw=round(float(cur_kw), 2))
    for vk in VARIANTS:
        res = [finish(variant_parts(r, vk), masters[vk], CEILING) for r in rolls]
        mixes = [x[1] for x in res]
        cur = summed(variant_parts(rolls[0], 'cur'))
        rep[vk] = dict(master_db=round(20 * np.log10(masters[vk]), 2),
                       kw_vs_current=round(float(np.mean([D.kweight_st(m) for m in mixes]) - cur_kw), 2),
                       worst_peak_db=round(float(20 * np.log10(max(np.abs(m).max() for m in mixes))), 2),
                       max_gr_db=round(max(x[2] for x in res), 1),
                       sub_lt60_db=round(band_db(mixes[0], 20, 60) - band_db(cur, 20, 60), 1),
                       low_60_250_db=round(band_db(mixes[0], 60, 250) - band_db(cur, 60, 250), 1),
                       high_1k_8k_db=round(band_db(mixes[0], 1000, 8000) - band_db(cur, 1000, 8000), 1),
                       first150ms_lt80_db=round(band_db(mixes[0][:int(0.15 * R)], 20, 80)
                                                - band_db(cur[:int(0.15 * R)], 20, 80), 1))
    return rep


def encode_take(g, s, t, stems, masters):
    out = {'cur': {'body': to_mp3_b64(crop_tail(stems['body']), f"{g['id']}_{s['id']}_{t}_cur_body")}}
    for vk in VARIANTS:
        fin = finish(variant_parts(stems, vk), masters[vk], CEILING)[0]
        out[vk] = {k: to_mp3_b64(crop_tail(x), f"{g['id']}_{s['id']}_{t}_{vk}_{k}") for k, x in fin.items()}
    return out


def main(metrics_only=False):
    rng = np.random.default_rng(1930)
    data, report = [], []
    for g in GROUPS:
        sz = SIZE[g['size']]
        gout = dict(id=g['id'], title=g['title'], users=g['users'], surfaces=[])
        for s in g['surfaces']:
            rolls = [render_take(s, sz, i, rng)[2] for i in range(ROLLS)]
            cur_kw = np.mean([D.kweight_st(r['body']) for r in rolls])
            masters = {vk: float(match_variant(rolls, vk, cur_kw, CEILING)) for vk in VARIANTS}
            rep = surface_report(g, s, rolls, masters, cur_kw)
            report.append(rep)
            print(g['id'], s['id'], ' | '.join(f"{vk} " + ' '.join(f"{k.split('_')[0]}={v}" for k, v in rep[vk].items())
                                             for vk in VARIANTS), flush=True)
            if metrics_only:
                continue
            takes = []
            for t in range(TAKES):
                wave, p, stems = render_take(s, sz, t, rng)
                takes.append(dict(wave=wave, pitch=p, stems=encode_take(g, s, t, stems, masters)))
            gout['surfaces'].append(dict(id=s['id'], label=s['label'], cue=s['cue'], users=s.get('users', g['users']),
                                         levels={vk: rep[vk]['kw_vs_current'] for vk in VARIANTS}, takes=takes))
        data.append(gout)
    if metrics_only:
        return
    variants = {k: dict(name=v['name'], blurb=v['blurb'], body_hp=v['body_hp'], layers=['body'] + list(v['layers']))
                for k, v in VARIANTS.items()}
    with open(OUT + 'design.json', 'w') as f:
        json.dump(dict(size=SIZE, ceiling_db=-1, variants={k: dict(v, specs={a: list(b) for a, b in
                                                                             VARIANTS[k]['layers'].items()})
                                                           for k, v in variants.items()},
                       groups=[dict(id=g['id'], surfaces=[dict((k, v) for k, v in s.items() if k != 'users')
                                                          for s in g['surfaces']]) for g in GROUPS],
                       report=report), f, indent=1)
    page = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'il_page.html'), encoding='utf-8').read()
    page = page.replace('/*__DATA__*/null', json.dumps(dict(groups=data, variants=variants, stem_scale=STEM_SCALE)))
    with open(OUT + 'listen.html', 'w', encoding='utf-8') as f:
        f.write(page)
    print('page', OUT + 'listen.html', round(os.path.getsize(OUT + 'listen.html') / 1e6, 1), 'MB')


if __name__ == '__main__':
    main(metrics_only='--metrics' in sys.argv)
