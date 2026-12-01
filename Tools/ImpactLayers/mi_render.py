"""Medium-calibre (50-75 mm) impact prototypes: 5 directions per surface cue, rendered as stems + listening page.

Offline only (numpy/scipy + ffmpeg). Nothing in Content is touched. Reuses il_render's layers, limiter and level match
(the 88/128/artillery prototype); its own outputs stay untouched.
  python mi_render.py            -> Saved/ImpactLayers/medium/listen.html (self-contained) + design.json
  python mi_render.py --metrics  -> level / band report only

Measured gap that drives the designs: the current MediumCaliber_* waves are ~5 dB darker (1-8 kHz) and ~4 dB lighter
below 60 Hz than the 88 mm waves, so the five directions go after bite, weight, tail, pressure and density/space.
"""
import json
import os
import sys

import numpy as np
from scipy.signal import fftconvolve

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import il_render as I  # noqa: E402

D = I.D
R = I.R
ROOT = I.ROOT
OUT = ROOT + 'Saved/ImpactLayers/medium/'
I.TMP = OUT + 'tmp/'
TAKES = 3
ROLLS = 12

USERS = ('Pz III J / M, Pz IV F1 / F2, Pz 38(t), StuG III, Hetzer, Marder (+ dual), E-25, Puma 5 cm, Sd.Kfz 234/3, '
         '251 75 mm stubby, sIG direct fire, Pak 38 / Pak 40 (towed, pit, rail), T-34/76, KV-1 76, SMK 76, T-28, T-35, '
         'SU-76, ZiS-3, Rus ball 50 mm')
OUTSIDE = ('also shared outside 50-75 mm: 37 mm (Flak 37 towed/pit/Sd.Kfz 7, Sd.Kfz 9, SD Flakstand, KV-2 37), Bofors 40, '
           '45 mm (53-K + pits, T-26, BT-7, T-70, T-50, SMK 45, BA-11, MS-1), BS-3 100 mm (+pit), SU-85, '
           'E-100 / Maus secondary, PTRS 50 / Dyakonov / rifle grenades, ME4 / ME5 / FW 189 guns; sand cue also on '
           'Panzerfaust. A punchier cue changes these too unless they get split off.')

SURFACES = [
    dict(id='sand', label='Sand / default / air / flesh', cue='Cue_MediumCaliber_SandImpact', mat='sand', vol=0.65,
         pitch=(0.85, 1.05), waves=['MediumCaliber_SandImpact_1', 'MediumCaliber_SandImpact_2',
                                    'MediumCaliber_SandImpact_3'],
         ref=dict(cue='Cue_HeavyCaliber_SandImpact', vol=0.70,
                  waves=['S_HeavyCaliber_ImpactSand_1', 'S_HeavyCaliber_ImpactSand_2', 'S_HeavyCaliber_ImpactSand_3'])),
    dict(id='stone', label='Stone', cue='Cue_MediumCaliber_StoneImpact', mat='stone', vol=0.65, pitch=(0.85, 1.05),
         waves=['MediumCaliber_StoneImpact_1', 'MediumCaliber_StoneImpact_2', 'MediumCaliber_StoneImpact_3'],
         ref=dict(cue='Cue_HeavyCaliber_StoneImpact', vol=0.70,
                  waves=['S_HeavyCaliber_ImpactStone_1', 'S_HeavyCaliber_ImpactStone_2',
                         'S_HeavyCaliber_ImpactStone_4'])),
    dict(id='metal', label='Metal (armour hit)', cue='Cue_MediumCaliber_MetalImapact', mat='metal', vol=0.65,
         pitch=(0.85, 1.05), waves=['MediumCaliber_MetalImpact_1', 'MediumCaliber_MetalImpact_2',
                                    'MediumCaliber_MetalImpact_3'],
         ref=dict(cue='Cue_HeavyCaliber_MetalImpact', vol=0.70,
                  waves=['S_HeavyCaliber_ImpactMetal_1', 'S_HeavyCaliber_ImpactMetal_2',
                         'S_HeavyCaliber_ImpactMetal_3'])),
]

# Medium class: higher, shorter thump than 88 mm (54 Hz / 0.11 s), shorter debris, early small whomp, no clods.
SZ = dict(f0=58, sub_decay=0.075, debris=0.7, whomp=0.062, clods=0)

# Layer level specs as in il_render: (kind, 'pk' | 'kw', dB relative to the body).
# Body fx: body_hp (Hz), duck (dB, hold s, release s), gap (dB, width s), drive (0..1 tanh saturation).
VARIANTS = {
    'A': dict(name='Punch', blurb='Tight 58 Hz thump + crack; the body\'s lows are ducked so the thump owns them. '
              'Short grit sprinkle. Goes after the missing sub weight.', body_hp=30, duck=(5.0, 0.06, 0.14),
              layers=dict(sub=('tight', 'pk', 2.0), crack=('crack', 'kw', -5.0), debris=('short', 'kw', -12.0))),
    'B': dict(name='Bite', blurb='Brighter, harder hit: driven 1.5 kHz+ copy of the body, hard crack and a surface '
              'detail (dirt spray / stone chips / armour "tonk" ring). Lows untouched. Goes after the missing 1-8 kHz.',
              body_hp=0, layers=dict(bite=('bite', 'kw', -4.0), crack=('crack', 'kw', -2.0),
                                     detail=('detail', 'kw', -7.0))),
    'C': dict(name='Aftermath', blurb='Original body + light sub, then a medium-length surface tail: dirt rain on '
              'earth, stone rattle on stone, metal rattle on armour.', body_hp=0,
              layers=dict(sub=('tight_soft', 'pk', -7.0), debris=('full', 'kw', -3.0))),
    'D': dict(name='Shockwave', blurb='Deep natural boom (pitched up for medium) + small pressure "whomp" ~60 ms '
              'after the hit with a breath dip before it, crack and short debris.', body_hp=40,
              duck=(6.0, 0.10, 0.18), gap=(4.0, 0.04),
              layers=dict(sub=('natural', 'pk', 0.0), crack=('crack', 'kw', -5.0), whomp=('whomp', 'pk', 1.0),
                          debris=('medium', 'kw', -9.0))),
    'E': dict(name='Concussion', blurb='Saturated, denser body + 110 Hz chest punch, then terrain slap-back echoes '
              '(~150 / 300 ms) so the hit has size and space instead of sub.', body_hp=0, drive=0.35,
              layers=dict(chest=('chest', 'pk', -3.0), crack=('crack', 'kw', -6.0), slap=('slap', 'kw', -9.0))),
}
VKEYS = list(VARIANTS)

# per layer kind: (crest cap dB over its own 50 ms RMS, peak cap dB relative to the body peak)
I.LAYER_CAPS.update({'bite': (14.0, -2.0), 'detail': (12.0, -3.0), 'chest': (None, -1.0), 'slap': (None, -6.0)})


# ---------------------------------------------------------------- new layers
def layer_sub_natural_medium(rng):
    src = ['cinematic_deep_boom_impact_01', 'explosion_deep_low_1'][rng.integers(2)]
    x = I.trim(D.load(src), 0.003)
    x = D.pitch(x, rng.uniform(1.12, 1.25))
    x = D.filt(x, 'lowpass', 170, 4)
    return D.taper(x, 0.35, 0.4)


def layer_chest(rng):
    """Short low-mid punch (90-130 Hz) with a fast pitch drop: reads as weight on small speakers, unlike a sub."""
    f0 = rng.uniform(98, 118)
    n = int(0.45 * R)
    t = np.arange(n) / R
    f = f0 * (1 + 0.9 * np.exp(-t / 0.012))
    s = np.sin(2 * np.pi * np.cumsum(f) / R) * (1 - np.exp(-t / 0.0015)) * np.exp(-t / 0.055)
    s = np.tanh(3.0 * s) / np.tanh(3.0)
    return D.filt(D.filt(s, 'lowpass', 600, 2), 'highpass', 55, 2)


def armour_ring(rng):
    """Heavy plate 'tonk': short inharmonic modal ring excited by a noise burst + a trimmed metal hit on top."""
    n = int(0.8 * R)
    t = np.arange(n) / R
    k = rng.uniform(0.9, 1.1)
    modes = [(310, 0.30, 1.0), (742, 0.22, 0.8), (1290, 0.16, 0.6), (1985, 0.11, 0.45), (2870, 0.08, 0.35),
             (4120, 0.05, 0.25)]
    ring = np.zeros(n)
    for f, dec, a in modes:
        f = f * k * rng.uniform(0.97, 1.03)
        for det in (1.0, 1.004):  # detuned pair -> slight beating like a real plate
            ring += a * np.sin(2 * np.pi * f * det * t + rng.uniform(0, 6.28)) * np.exp(-t / dec)
    ring *= 1 - np.exp(-t / 0.0008)
    burst = D.filt(rng.standard_normal(int(0.012 * R)), 'highpass', 1800, 2) * np.linspace(1, 0, int(0.012 * R)) ** 2
    out = I.norm_pk(ring) * 0.8
    out[:len(burst)] += I.norm_pk(burst) * 0.6
    hit = I.trim(D.load('S_MetalObj_Destruction_%d' % rng.integers(1, 4)), 0.001)
    hit = D.taper(D.filt(hit, 'highpass', 500, 2), 0.12, 0.2)
    I.place(out, I.norm_pk(hit) * 0.7, 0.002)
    return out


def stone_chips(rng):
    c = I.trim(D.load('S_SmallStoneObj_Collapse_%d' % rng.integers(1, 5)), 0.001)
    c = D.taper(D.filt(D.pitch(c, rng.uniform(1.1, 1.35)), 'highpass', 1200, 2), 0.22, 0.25)
    buf = np.zeros(len(c) + int(0.6 * R))
    I.place(buf, I.norm_pk(c), 0.004)
    for t in 0.03 + rng.gamma(2.0, 0.07, 7):
        gr = D.filt(I.grain(rng, rng.uniform(1.8, 2.6)), 'highpass', 1800, 2)
        I.place(buf, I.norm_pk(gr) * rng.uniform(0.2, 0.5) * np.exp(-t / 0.3), t)
    return buf


def layer_detail(mat, rng):
    if mat == 'metal':
        return armour_ring(rng)
    if mat == 'stone':
        return stone_chips(rng)
    return I.dirt_rain(SZ, 0.22, rng, fine=True)


def build_layer(spec, surf, sz, rng):
    kind = spec[0]
    if kind == 'natural':
        return layer_sub_natural_medium(rng)
    if kind == 'chest':
        return layer_chest(rng)
    if kind == 'detail':
        return layer_detail(surf['mat'], rng)
    return ORIG_BUILD(spec, surf, sz, rng)


ORIG_BUILD = I.build_layer
I.build_layer = build_layer


# ---------------------------------------------------------------- body-derived layers
def layer_bite(body):
    """Parallel 'exciter': high band of the body, saturated, so the hit gets edge without adding level to the lows."""
    hb = D.filt(body, 'highpass', 1500, 2)
    return D.filt(D.drive(hb, 0.6), 'lowpass', 9000, 2)


def layer_slap(body, rng):
    """Terrain slap-back: two low-passed, delayed copies of the hit + a short diffuse tail (open field + treeline)."""
    hit = D.taper(body, 0.25, 0.15)
    out = np.zeros(len(body) + int(0.9 * R))
    for delay, g, lp in ((rng.uniform(0.13, 0.17), 1.0, 2600), (rng.uniform(0.28, 0.34), 0.55, 1500)):
        I.place(out, D.filt(D.filt(hit, 'lowpass', lp, 2), 'highpass', 120, 2) * g, delay)
    ir = D.outdoor_ir(rng, 1.0, 0.45, 1.2, 0.03, [], early=4, early_gain=(0.1, 0.25), swell=0.05)
    ir[0] = 0.0
    tail = fftconvolve(D.filt(hit, 'highpass', 150, 2), ir)[:len(out)] * 0.03
    out[:len(tail)] += tail
    return out


def render_take(surf, idx, rng):
    wave, p, body = I.body_take(surf, idx, rng)
    stems = {'body': body, 'meta': {'whomp_t': SZ['whomp']}}
    for vk, v in VARIANTS.items():
        for lname, spec in v['layers'].items():
            if lname == 'bite':
                raw = layer_bite(body)
            elif lname == 'slap':
                raw = layer_slap(body, rng)
            else:
                raw = build_layer(spec, surf, SZ, rng)
            stems[vk + '_' + lname] = I.scale_layer(raw, spec, body, lname)
    return wave, p, stems


def variant_parts(stems, vk):
    if vk == 'cur':
        return {'body': stems['body']}
    v = VARIANTS[vk]
    body = I.hp_biquad(stems['body'], v['body_hp'])
    if v.get('drive'):
        pk = np.abs(body).max()
        body = D.drive(body, v['drive']) * (pk / (np.abs(D.drive(body, v['drive'])).max() + 1e-12))
    if v.get('duck'):
        body = I.duck_lows(body, *v['duck'])
    if v.get('gap'):
        body = I.breath_gap(body, stems['meta']['whomp_t'], *v['gap'])
    parts = {'body': body}
    for k in v['layers']:
        parts[k] = stems[vk + '_' + k]
    return parts


I.variant_parts = variant_parts
I.VARIANTS = VARIANTS  # match_variant / finish look these up as module globals


def ref_take(surf, idx, rng):
    r = surf['ref']
    w = r['waves'][idx % len(r['waves'])]
    x = I.trim(D.load(w), 0.005)
    p = rng.uniform(0.85, 1.05)
    return w, round(p, 3), D.pitch(x, p) * 1.05 * r['vol']


def surface_report(s, rolls, masters, cur_kw):
    rep = dict(surface=s['id'], cue=s['cue'], current_kw=round(float(cur_kw), 2))
    cur = I.summed(variant_parts(rolls[0], 'cur'))
    for vk in VARIANTS:
        res = [I.finish(variant_parts(r, vk), masters[vk], I.CEILING) for r in rolls]
        mixes = [x[1] for x in res]
        rep[vk] = dict(master_db=round(20 * np.log10(masters[vk]), 2),
                       kw_vs_current=round(float(np.mean([D.kweight_st(m) for m in mixes]) - cur_kw), 2),
                       worst_peak_db=round(float(20 * np.log10(max(np.abs(m).max() for m in mixes))), 2),
                       max_gr_db=round(max(x[2] for x in res), 1),
                       sub_lt60_db=round(I.band_db(mixes[0], 20, 60) - I.band_db(cur, 20, 60), 1),
                       low_60_250_db=round(I.band_db(mixes[0], 60, 250) - I.band_db(cur, 60, 250), 1),
                       high_1k_8k_db=round(I.band_db(mixes[0], 1000, 8000) - I.band_db(cur, 1000, 8000), 1),
                       tail_05_2s_db=round(I.band_db(mixes[0][int(0.5 * R):int(2 * R)], 200, 8000)
                                           - I.band_db(cur[int(0.5 * R):int(2 * R)], 200, 8000), 1))
    return rep


def main(metrics_only=False):
    rng = np.random.default_rng(5075)
    os.makedirs(I.TMP, exist_ok=True)
    out, report = [], []
    for s in SURFACES:
        rolls = [render_take(s, i, rng)[2] for i in range(ROLLS)]
        cur_kw = np.mean([D.kweight_st(r['body']) for r in rolls])
        masters = {vk: float(I.match_variant(rolls, vk, cur_kw, I.CEILING)) for vk in VARIANTS}
        rep = surface_report(s, rolls, masters, cur_kw)
        ref_kw = np.mean([D.kweight_st(ref_take(s, i, rng)[2]) for i in range(6)])
        rep['ref_88_kw_vs_current'] = round(float(ref_kw - cur_kw), 2)
        report.append(rep)
        print(s['id'], 'ref88', rep['ref_88_kw_vs_current'], flush=True)
        for vk in VARIANTS:
            print('  ', vk, VARIANTS[vk]['name'], rep[vk], flush=True)
        if metrics_only:
            continue
        takes = []
        for t in range(TAKES):
            wave, p, stems = render_take(s, t, rng)
            enc = {'cur': {'body': I.to_mp3_b64(I.crop_tail(stems['body']), f"m_{s['id']}_{t}_cur_body")}}
            for vk in VARIANTS:
                fin = I.finish(variant_parts(stems, vk), masters[vk], I.CEILING)[0]
                enc[vk] = {k: I.to_mp3_b64(I.crop_tail(x), f"m_{s['id']}_{t}_{vk}_{k}") for k, x in fin.items()}
            rw, rp, rx = ref_take(s, t, rng)
            enc['ref'] = {'body': I.to_mp3_b64(I.crop_tail(rx), f"m_{s['id']}_{t}_ref_body")}
            takes.append(dict(wave=wave, pitch=p, ref_wave=rw, stems=enc))
        out.append(dict(id=s['id'], label=s['label'], cue=s['cue'], ref_cue=s['ref']['cue'],
                        levels={vk: rep[vk]['kw_vs_current'] for vk in VARIANTS},
                        ref_level=rep['ref_88_kw_vs_current'], takes=takes))
    if metrics_only:
        return
    variants = {k: dict(name=v['name'], blurb=v['blurb'], layers=['body'] + list(v['layers']))
                for k, v in VARIANTS.items()}
    with open(OUT + 'design.json', 'w') as f:
        json.dump(dict(size=SZ, ceiling_db=-1, variants={k: dict(variants[k], specs={a: list(b) for a, b in
                                                                                     VARIANTS[k]['layers'].items()},
                                                                 body={x: VARIANTS[k].get(x) for x in
                                                                       ('body_hp', 'duck', 'gap', 'drive')})
                                                         for k in VARIANTS},
                       surfaces=[dict((k, v) for k, v in s.items()) for s in SURFACES], report=report), f, indent=1)
    page = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mi_page.html'), encoding='utf-8').read()
    page = page.replace('/*__DATA__*/null', json.dumps(dict(surfaces=out, variants=variants, users=USERS,
                                                            outside=OUTSIDE, stem_scale=I.STEM_SCALE)))
    with open(OUT + 'listen.html', 'w', encoding='utf-8') as f:
        f.write(page)
    print('page', OUT + 'listen.html', round(os.path.getsize(OUT + 'listen.html') / 1e6, 1), 'MB')


if __name__ == '__main__':
    main(metrics_only='--metrics' in sys.argv)
