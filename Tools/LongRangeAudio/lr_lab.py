"""Long-range weapon audio demo, step 2: offline design of the distant ("far") layers + before/after previews.

Plain Python + numpy + scipy + soundfile. Reads Saved/LongRangeAudio/src (lr_export.py), writes:
  Saved/LongRangeAudio/far/<Weapon>_Far_<n>.wav     mono 48 kHz far-layer waves (imported by lr_build.py)
  Saved/LongRangeAudio/preview/<Weapon>_AB.wav      OLD then NEW, shots at camera distances 10..300 m
  Saved/LongRangeAudio/preview/OffscreenBattle_AB.wav   mixed fight 120-300 m away, OLD then NEW
  Saved/LongRangeAudio/design.json                  crossfade/attenuation/levels shared with lr_build.py

Far layer recipe (per weapon, from the weapon's OWN waves so it keeps its identity):
  mono -> trim to onset -> keep the attack/body, taper the baked tail -> air absorption (low pass, small arms also
  lose their sub) -> crack softened (fast peak compressor) -> synthetic outdoor tail: early ground/treeline
  reflections + diffuse decay whose highs die first + 1-2 low-passed terrain echoes -> mostly-wet mix -> fade.
  Cannons also get a quiet layer of the project's distant boom library underneath (rolling thunder weight).
"""
import json
import os
from math import gcd

import numpy as np
import soundfile as sf
from scipy import signal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/'
SRC, FAR, PREV = ROOT + 'src/', ROOT + 'far/', ROOT + 'preview/'
RATE = 48000
RNG = np.random.default_rng(1945)


_CACHE = {}


def load(name):
    if name in _CACHE:
        return _CACHE[name]
    x, sr = sf.read(SRC + name + '.wav', always_2d=True)
    m = x.mean(1)
    if sr != RATE:
        g = gcd(sr, RATE)
        m = signal.resample_poly(m, RATE // g, sr // g)
    _CACHE[name] = m.astype(np.float64)
    return _CACHE[name]


def onset_trim(x, pre=0.002):
    thr = np.abs(x).max() * 0.08
    i = max(0, int(np.argmax(np.abs(x) > thr)) - int(pre * RATE))
    return x[i:]


def sos(kind, fc, order=2):
    return signal.butter(order, fc, btype=kind, fs=RATE, output='sos')


def filt(x, kind, fc, order=2):
    return signal.sosfilt(sos(kind, fc, order), x)


def taper(x, keep, fade):
    n, f = int(keep * RATE), int(fade * RATE)
    y = x[:n + f].copy()
    if len(y) > n:
        y[n:] *= np.cos(np.linspace(0, np.pi / 2, len(y) - n)) ** 2
    return y


def soften(x, amount_db, attack=0.0008, release=0.06):
    """Fast peak compressor: pulls the crack down by up to amount_db, keeps the body."""
    env = np.zeros_like(x)
    a, r = np.exp(-1 / (attack * RATE)), np.exp(-1 / (release * RATE))
    e = 0.0
    ax = np.abs(x)
    for i in range(len(x)):
        c = ax[i]
        e = a * e + (1 - a) * c if c > e else r * e + (1 - r) * c
        env[i] = e
    ref = np.percentile(env[env > 1e-6], 70) if np.any(env > 1e-6) else 1
    over = np.maximum(env / (ref + 1e-12), 1.0)
    gain = over ** (-0.75)  # 4:1 above the body level
    return x * np.clip(gain, 10 ** (-amount_db / 20), 1.0)


def outdoor_ir(t60_low, t60_high, length, predelay, echoes, early=6):
    n = int(length * RATE)
    t = np.arange(n) / RATE
    noise_l = filt(RNG.standard_normal(n), 'lowpass', 700, 4)
    noise_h = filt(RNG.standard_normal(n), 'highpass', 700, 4)
    diffuse = noise_l * 10 ** (-3 * t / t60_low) + 0.6 * noise_h * 10 ** (-3 * t / t60_high)
    # slow swell: distant tails bloom a little instead of starting at full level
    diffuse *= np.clip(t / 0.06, 0, 1)
    ir = np.zeros(n + int(predelay * RATE))
    p = int(predelay * RATE)
    ir[p:p + n] += diffuse / np.sqrt(np.mean(diffuse ** 2) * RATE * 0.1)
    for k in range(early):  # ground / treeline reflections 8-90 ms
        d = int(RNG.uniform(0.008, 0.09) * RATE)
        ir[d] += RNG.uniform(0.25, 0.55) * (-1 if RNG.random() < 0.3 else 1)
    ir[0] += 1.0
    for delay, gain_db, lp in echoes:  # distinct terrain echoes, each darker than the last
        d = int(delay * RATE)
        tap = np.zeros(int(0.08 * RATE))
        tap[0] = 10 ** (gain_db / 20)
        tap = filt(tap, 'lowpass', lp, 2)
        ir[d:d + len(tap)] += tap[:max(0, len(ir) - d)]
    return ir


def kweight_st(x, win=0.4):
    """Approximate K-weighted short-term loudness max (dB): HP 60 Hz + high shelf, 400 ms windows."""
    y = filt(x, 'highpass', 60, 2)
    b, a = signal.iirfilter(1, 1500, btype='highpass', fs=RATE)
    y = y + 0.58 * signal.lfilter(b, a, y)
    w = int(win * RATE)
    if len(y) < w:
        y = np.pad(y, (0, w - len(y)))
    c = np.concatenate([[0.0], np.cumsum(y ** 2)])
    p = (c[w:] - c[:-w]) / w
    return 10 * np.log10(p.max() + 1e-12)


# ----------------------------------------------------------------------------------------------- weapon designs
# near: original cue waves + cue volume (+ modulator volume range mean). far: recipe.
# xfade (cm): near fades out between near_out; far fades in between far_in (listener = RTS camera, arm 1-52 m).
# att: new long-range attenuation curve [(m, dB)], inner radius = first key, silent after last key.
WEAPONS = {
    'Kar98': dict(
        near=['Kar_1', 'Kar_2', 'Kar_3', 'Kar_4'], near_vol=0.40, cls='SmallArms',
        far=dict(srcs=['Kar_1', 'Kar_2', 'Kar_3', 'Kar_4'], keep=0.14, fade=0.10, hp=180, lp=2600, soften=7,
                 t60=(1.25, 0.45), length=1.7, predelay=0.022, wet=1.0, dry=0.55,
                 echoes=[(0.34, -9, 1400), (0.78, -15, 900)], total=1.9, n=4),
        pattern=dict(shots=1, interval=0.0)),
    'MP40': dict(
        near=['MP40_1', 'MP40_2', 'MP40_3'], near_vol=0.45, cls='SmallArms',
        far=dict(srcs=['MP40_1', 'MP40_2', 'MP40_3'], keep=0.07, fade=0.05, hp=200, lp=2400, soften=6,
                 t60=(0.75, 0.3), length=0.9, predelay=0.018, wet=0.9, dry=0.6,
                 echoes=[(0.27, -11, 1300)], total=0.85, n=3),
        pattern=dict(shots=7, interval=0.11)),
    'TankMG': dict(
        near=['S_MG42_Single1', 'S_MG42_Single2', 'S_MG42_Single3', 'S_MG42_SingleDistorted_2'], near_vol=0.40 * 0.30,
        cls='SmallArms',
        far=dict(srcs=['S_MG42_Single1', 'S_MG42_Single2', 'S_MG42_Single3', 'S_MG42_SingleDistorted_2'],
                 keep=0.06, fade=0.04, hp=170, lp=2200, soften=6, t60=(0.7, 0.28), length=0.8, predelay=0.018,
                 wet=0.9, dry=0.6, echoes=[(0.3, -12, 1200)], total=0.75, n=4),
        pattern=dict(shots=12, interval=0.065)),
    'PzII_20mm': dict(
        near=['20mmAutocannon1', '20mmAutocannon2', '20mmAutocannon3', '20mmAutocannon4', '20mmAutocannon5'],
        near_vol=0.60, cls='SmallCaliber',
        far=dict(srcs=['20mmAutocannon1', '20mmAutocannon2', '20mmAutocannon3', '20mmAutocannon4'], keep=0.22,
                 fade=0.15, hp=90, lp=1900, soften=6, t60=(1.5, 0.5), length=1.7, predelay=0.028, wet=1.0,
                 dry=0.6, echoes=[(0.38, -9, 1100), (0.9, -15, 700)], total=1.9, n=4),
        pattern=dict(shots=5, interval=0.24)),
    'T34_76': dict(
        near=['Medium_general_1', 'Medium_general_2', 'Medium_general_3'], near_vol=0.60 * 1.5, near_pitch=1.15,
        cls='Medium',
        far=dict(srcs=['Medium_general_1', 'Medium_general_2', 'Medium_general_3'], keep=0.45, fade=0.4, hp=35,
                 lp=1500, soften=6, t60=(2.6, 0.7), length=3.2, predelay=0.035, wet=1.0, dry=0.7,
                 echoes=[(0.45, -8, 900), (1.1, -13, 600)], total=3.6, n=3,
                 boom=dict(srcs=['75mm_Far1', '75mm_Far2', 'Explosion_VeryDistant1', 'Explosion_VeryDistant3'],
                           gain_db=-7, lp=900)),
        pattern=dict(shots=1, interval=0.0)),
    'Tiger_88': dict(
        near=['S_FireFlak_1', 'S_FireFlak_2', 'S_FireFlak_3', 'S_FireFlak_4'], near_vol=0.80, cls='Heavy',
        far=dict(srcs=['S_FireFlak_1', 'S_FireFlak_2', 'S_FireFlak_3', 'S_FireFlak_4'], keep=0.6, fade=0.5,
                 hp=30, lp=1300, soften=6, t60=(3.0, 0.8), length=3.6, predelay=0.04, wet=1.0, dry=0.7,
                 echoes=[(0.55, -7, 800), (1.3, -12, 550)], total=4.0, n=4,
                 boom=dict(srcs=['75mm_Far1', '75mm_Far2', 'Explosion_Distant_BG_01', 'Explosion_Distant_BG_03'],
                           gain_db=-5, lp=800)),
        pattern=dict(shots=1, interval=0.0)),
}

# Crossfade (cm) and long-range attenuation (m, dB) per class. Old = the current shared linear assets.
CLASSES = {
    'SmallArms': dict(near_out=(2500, 6000), far_in=(2000, 5000),
                      att=[(15, 0), (30, -1.5), (50, -3.5), (80, -7), (120, -11), (170, -16), (220, -24), (260, -60)],
                      old=(15, 75), lpf=(3000, 25000, 4000)),
    'SmallCaliber': dict(near_out=(3000, 7000), far_in=(2500, 6000),
                         att=[(20, 0), (40, -1.5), (70, -4), (120, -8), (200, -14), (280, -22), (330, -60)],
                         old=(20, 80), lpf=(4000, 32000, 3000)),
    'Medium': dict(near_out=(4000, 9000), far_in=(3000, 7000),
                   att=[(40, 0), (80, -2.5), (150, -6), (250, -11), (380, -18), (480, -60)],
                   old=(40, 160), lpf=(6000, 45000, 2200)),
    'Heavy': dict(near_out=(4000, 9000), far_in=(3000, 7000),
                  att=[(60, 0), (120, -2.5), (200, -5.5), (320, -10), (480, -17), (620, -60)],
                  old=(60, 200), lpf=(8000, 60000, 2000)),
}


def make_far(name, spec):
    f = spec['far']
    out = []
    srcs = f['srcs']
    for k in range(f['n']):
        x = onset_trim(load(srcs[k % len(srcs)]))
        body = taper(x, f['keep'], f['fade'])
        d = filt(body, 'highpass', f['hp'], 2)
        d = filt(d, 'lowpass', f['lp'], 2)
        d = soften(d, f['soften'])
        ir = outdoor_ir(f['t60'][0], f['t60'][1], f['length'], f['predelay'], f['echoes'])
        wet = signal.fftconvolve(filt(d, 'lowpass', f['lp'] * 0.8, 2), ir)
        wet /= np.sqrt(np.mean(wet[:int(0.4 * RATE)] ** 2) + 1e-12)
        dry = d / (np.sqrt(np.mean(d[:int(0.15 * RATE)] ** 2)) + 1e-12)
        n = int(f['total'] * RATE)
        y = np.zeros(n)
        y[:min(n, len(dry))] += f['dry'] * 0.5 * dry[:n]
        y[:min(n, len(wet))] += f['wet'] * 0.5 * wet[:n]
        if 'boom' in f:
            b = f['boom']
            bx = onset_trim(load(b['srcs'][k % len(b['srcs'])]))
            bx = filt(bx, 'lowpass', b['lp'], 2)
            bx /= np.sqrt(np.mean(bx[:int(0.4 * RATE)] ** 2)) + 1e-12
            bd = int(0.012 * RATE)
            seg = bx[:max(0, n - bd)]
            y[bd:bd + len(seg)] += 0.5 * 10 ** (b['gain_db'] / 20) * seg
        fade = int(min(0.35, f['total'] * 0.3) * RATE)
        y[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
        y[:int(0.0015 * RATE)] *= np.linspace(0, 1, int(0.0015 * RATE))
        out.append(y)
    return out


def near_level(spec):
    return np.mean([kweight_st(onset_trim(load(w))) for w in spec['near']])


def lin_fade(d, a, b, rising):
    if b <= a:
        return 1.0 if rising == (d >= a) else 0.0
    t = np.clip((d - a) / (b - a), 0, 1)
    return float(t if rising else 1 - t)


def att_gain(cls, dist_m, old):
    c = CLASSES[cls]
    if old:
        inner, end = c['old']
        return float(np.clip(1 - (dist_m - inner) / (end - inner), 0, 1)) if dist_m > inner else 1.0
    xs = [k[0] for k in c['att']]
    ys = [k[1] for k in c['att']]
    if dist_m <= xs[0]:
        return 1.0
    if dist_m >= xs[-1]:
        return 0.0
    return float(10 ** (np.interp(dist_m, xs, ys) / 20))


def att_lpf(cls, dist_m, x):
    lo, hi, f_max = CLASSES[cls]['lpf']
    d = dist_m * 100
    if d <= lo:
        return x
    t = min(1.0, (d - lo) / (hi - lo))
    fc = float(np.exp(np.log(20000) + t * (np.log(f_max) - np.log(20000))))  # UE interpolates the cutoff
    b, a = signal.butter(1, min(fc, RATE / 2 - 100), fs=RATE)
    return signal.lfilter(b, a, x)


def pitch(x, p):
    if abs(p - 1) < 1e-3:
        return x
    n = int(len(x) / p)
    return np.interp(np.linspace(0, len(x) - 1, n), np.arange(len(x)), x)


def render_event(name, spec, far_waves, dist_m, old, rng):
    """One trigger of the weapon's cue at listener distance dist_m (pattern = burst of shots)."""
    c = CLASSES[spec['cls']]
    pat = spec['pattern']
    total = int((pat['shots'] * pat['interval'] + 4.5) * RATE)
    y = np.zeros(total)
    d_cm = dist_m * 100
    for s in range(pat['shots']):
        start = int(s * pat['interval'] * RATE)
        near = onset_trim(load(spec['near'][int(rng.integers(len(spec['near'])))]))
        near = pitch(near, spec.get('near_pitch', 1.0)) * spec['near_vol']
        if old:
            layer = near
        else:
            wn = lin_fade(d_cm, *c['near_out'], rising=False)
            wf = lin_fade(d_cm, *c['far_in'], rising=True)
            far = far_waves[rng.integers(len(far_waves))] * spec['far_gain'] * spec['near_vol']
            n = max(len(near), len(far))
            layer = np.zeros(n)
            layer[:len(near)] += wn * near
            layer[:len(far)] += wf * far
        g = att_gain(spec['cls'], dist_m, old)
        layer = att_lpf(spec['cls'], dist_m, layer) if not old else layer
        seg = layer[:total - start] * g
        y[start:start + len(seg)] += seg
    return y


def main():
    for d in (FAR, PREV):
        os.makedirs(d, exist_ok=True)
    design = {'classes': CLASSES, 'weapons': {}}
    fars = {}
    for name, spec in WEAPONS.items():
        waves = make_far(name, spec)
        ref = near_level(spec)
        lv = np.mean([kweight_st(w) for w in waves])
        # far wave written ~-1 dBFS peak; level relative to near is carried by the cue input volume (far_gain)
        peak = max(np.abs(w).max() for w in waves)
        waves = [w / peak * 10 ** (-1 / 20) for w in waves]
        lv_written = lv + 20 * np.log10(10 ** (-1 / 20) / peak)
        far_gain = 10 ** ((ref - 1.5 - lv_written) / 20)  # far sits 1.5 dB under the near shot
        spec['far_gain'] = far_gain
        fars[name] = waves
        files = []
        for i, w in enumerate(waves, 1):
            fn = '%s_Far_%d' % (name, i)
            sf.write(FAR + fn + '.wav', w.astype(np.float32), RATE, subtype='PCM_16')
            files.append(fn)
        design['weapons'][name] = dict(cls=spec['cls'], far_files=files, far_gain=round(float(far_gain), 3),
                                       near_level_db=round(float(ref), 2), far_level_db=round(float(lv_written), 2))
        print('%-10s far_gain=%.3f near=%.1f far=%.1f files=%d' % (name, far_gain, ref, lv_written, len(files)))
    # previews: OLD sequence then NEW sequence, same distances
    dists = [10, 30, 50, 80, 120, 180, 250, 350]
    for name, spec in WEAPONS.items():
        parts = []
        for old in (True, False):
            rng = np.random.default_rng(7)
            for d in dists:
                ev = render_event(name, spec, fars[name], d, old, rng)
                gap = int((1.4 if spec['pattern']['shots'] == 1 else 1.0) * RATE)
                end = int((spec['pattern']['shots'] * spec['pattern']['interval']) * RATE) + gap
                if spec['cls'] in ('Medium', 'Heavy'):
                    end += int(1.2 * RATE)
                parts.append(ev[:end] if len(ev) > end else np.pad(ev, (0, end - len(ev))))
            parts.append(np.zeros(int(1.5 * RATE)))
        y = np.concatenate(parts)
        sf.write(PREV + name + '_AB.wav', (y / max(1.0, np.abs(y).max() / 0.98)).astype(np.float32), RATE,
                 subtype='PCM_16')
    # off-screen battle: 25 s of a mixed fight 120-300 m away, OLD then NEW
    length = 25
    for tag, old in (('OLD', True), ('NEW', False)):
        rng = np.random.default_rng(11)
        y = np.zeros(int((length + 5) * RATE))
        for name, spec in WEAPONS.items():
            rate = dict(Kar98=1.2, MP40=0.35, TankMG=0.25, PzII_20mm=0.3, T34_76=0.12, Tiger_88=0.1)[name]
            t = rng.uniform(0, 2)
            while t < length:
                d = rng.uniform(120, 300)
                ev = render_event(name, spec, fars[name], d, old, rng)
                s = int(t * RATE)
                seg = ev[:len(y) - s]
                y[s:s + len(seg)] += seg
                t += rng.exponential(1 / rate)
        sf.write(PREV + 'OffscreenBattle_%s.wav' % tag, (y / 1.0).clip(-1, 1).astype(np.float32), RATE,
                 subtype='PCM_16')
        print('battle', tag, 'peak dB %.1f' % (20 * np.log10(np.abs(y).max() + 1e-9)))
    with open(ROOT + 'design.json', 'w') as h:
        json.dump(design, h, indent=1)
    # level table: perceived level at distance (dB re near @10 m), OLD vs NEW
    print('\nlevel vs distance (dB, K-weighted short-term max, re OLD @10 m):')
    for name, spec in WEAPONS.items():
        rng = np.random.default_rng(3)
        base = kweight_st(render_event(name, spec, fars[name], 10, True, rng))
        row = []
        for d in dists:
            o = kweight_st(render_event(name, spec, fars[name], d, True, np.random.default_rng(3))) - base
            n = kweight_st(render_event(name, spec, fars[name], d, False, np.random.default_rng(3))) - base
            row.append('%d:%s/%s' % (d, 'off' if o < -55 else '%.0f' % o, 'off' if n < -55 else '%.0f' % n))
        print('%-10s' % name, '  '.join(row))


if __name__ == '__main__':
    main()
