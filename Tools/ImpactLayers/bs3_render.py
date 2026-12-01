"""BS-3 (100 mm) impact prototypes: 5 "dangerous" directions per surface, offline listening page. Content untouched.

  python bs3_render.py            -> Saved/ImpactLayers/bs3/listen.html + design.json
  python bs3_render.py --metrics  -> report only

Body = the 88 mm cue waves (T-34/100 already uses the heavy cues: precedent for 100 mm); every direction is
level-matched to that 88 mm cue. The page also plays what the BS-3 has in game now (its three medium pair cues).
Danger cues: a supersonic snap before the slam, fragments whizzing past, armour tearing, a thunderclap rolling off the
terrain, and a fragment whine after the hit (never on metal: there a whine would read as a bounce).
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mi_render as M  # noqa: E402  (helpers: armour_ring, stone_chips, layer_slap ...; it patches il_render, re-patched below)

I, D, R = M.I, M.D, M.R
OUT = I.ROOT + 'Saved/ImpactLayers/bs3/'
TAKES = 3
ROLLS = 12
SEED = 1003
FLYBY = ['bullet_flyby_fast_04', 'bullet_flyby_fast_08', 'bullet_flyby_fast_12', 'bullet_flyby_fast_14']
D.SRC_DIRS[:] = D.SRC_DIRS + [I.ROOT + 'Saved/LongRangeAudio/rollout/src/']

SURFACES = [
    dict(id='sand', label='Sand / default / air / flesh', cue='Cue_HeavyCaliber_SandImpact', mat='sand', vol=0.70,
         pitch=(0.85, 1.05), waves=['S_HeavyCaliber_ImpactSand_1', 'S_HeavyCaliber_ImpactSand_2',
                                    'S_HeavyCaliber_ImpactSand_3'],
         shrapnel=['S_ShrapnellExpl_1', 'S_ShrapnellExpl_2', 'S_ShrapnellExpl_3', 'S_ShrapnellExpl_4']),
    dict(id='stone', label='Stone', cue='Cue_HeavyCaliber_StoneImpact', mat='stone', vol=0.70, pitch=(0.85, 1.05),
         waves=['S_HeavyCaliber_ImpactStone_1', 'S_HeavyCaliber_ImpactStone_2', 'S_HeavyCaliber_ImpactStone_4'],
         shrapnel=['S_ShrapnellExpl_Stone1', 'S_ShrapnellExpl_Stone2', 'S_ShrapnellExpl_Stone3']),
    dict(id='metal', label='Metal (armour hit)', cue='Cue_HeavyCaliber_MetalImpact', mat='metal', vol=0.70,
         pitch=(0.85, 1.05), waves=['S_HeavyCaliber_ImpactMetal_1', 'S_HeavyCaliber_ImpactMetal_2',
                                    'S_HeavyCaliber_ImpactMetal_3'],
         shrapnel=['S_ShrapnellExpl_Metal1', 'S_ShrapnellExpl_Metal2', 'S_ShrapnellExpl_Metal3']),
]
SZ = dict(f0=50, sub_decay=0.10, debris=1.0, whomp=0.08, clods=2)

VARIANTS = {
    'A': dict(name='Hammer', blurb='Supersonic snap 12 ms BEFORE the slam (the shell outruns its sound), then a tight '
              '50 Hz thump + 80 Hz slam; the body\'s lows are ducked under them. Short, brutal.', body_hp=40,
              body_delay=0.012, duck=(6.0, 0.07, 0.16),
              layers=dict(snap=('snap', 'kw', -5.0), sub=('tight', 'pk', 1.0), slam=('slam', 'pk', -4.0),
                          debris=('short', 'kw', -12.0))),
    'B': dict(name='Shrapnel', blurb='The blast throws fragments: a fragment-cloud layer (blast cut off) and 4-7 '
              'fragments whizzing past over ~0.5 s, light sub, debris.', body_hp=0,
              layers=dict(shrapnel=('shrapnel', 'kw', -5.0), whiz=('whiz', 'kw', -7.0),
                          sub=('tight_soft', 'pk', -6.0), debris=('medium', 'kw', -10.0))),
    'C': dict(name='Penetrator', blurb='Something gives way: armour tears (low plate ring + shear screech + spall '
              'rattle) / earth caves in with heavy clods / stone splits. Crack + sub on top.', body_hp=35,
              duck=(5.0, 0.08, 0.16),
              layers=dict(crack=('crack', 'kw', -4.0), pen=('pen', 'kw', -4.0), sub=('tight', 'pk', -1.0),
                          debris=('short', 'kw', -12.0))),
    'D': dict(name='Thunderclap', blurb='Hard snap + deep natural boom + pressure whomp, then the bang rolls off the '
              'terrain (echoes at ~0.2 / 0.4 / 0.7 s + a long tail). Feels big and far-reaching.', body_hp=35,
              duck=(6.0, 0.12, 0.2), gap=(4.0, 0.05),
              layers=dict(snap=('snap', 'kw', -7.0), sub=('natural', 'pk', 0.0), whomp=('whomp', 'pk', 1.0),
                          echo=('echo', 'kw', -8.0))),
    'E': dict(name='Whine', blurb='Crack + slam, then a fragment screams away (ricochet whine, blast cut off); on '
              'armour a fragment whizz + spall pings instead, so it never sounds like a bounce.', body_hp=0,
              layers=dict(crack=('crack', 'kw', -4.0), whine=('whine', 'kw', -6.0), sub=('tight', 'pk', -3.0),
                          debris=('short', 'kw', -12.0))),
    # Owner pick for armour hits (2026-12-01): B + D combined. Reuses the exact B and D layers of each take (no new
    # random draws, so every other take stays as heard); body treatment of D; its own level match.
    'F': dict(name='Shrapnel Thunderclap', blurb='B + D combined (owner pick for armour hits): Thunderclap\'s snap, '
              'boom, whomp and terrain echo with Shrapnel\'s fragment cloud and whizzes.', body_hp=35,
              duck=(6.0, 0.12, 0.2), gap=(4.0, 0.05), layers={},
              compose=dict(snap='D', sub='D', whomp='D', echo='D', shrapnel='B', whiz='B')),
}
VKEYS = list(VARIANTS)
CAPS = {'snap': (12.0, -1.0), 'slam': (None, -1.0), 'shrapnel': (12.0, -3.0), 'whiz': (14.0, -5.0),
        'pen': (12.0, -2.0), 'echo': (None, -6.0), 'whine': (14.0, -4.0)}


# ---------------------------------------------------------------- layers
def cut_onset(x, skip, hp, keep, fade):
    """Drop a recording's own blast: skip its first `skip` s after onset, high-pass, fade in, taper."""
    x = I.trim(x, 0.0)[int(skip * R):]
    return I.fade_in(D.taper(D.filt(x, 'highpass', hp, 2), keep, fade), 0.025)


def layer_snap(rng):
    """Ballistic N-wave crack + hiss + its ground reflection ~20 ms later."""
    n = int(0.08 * R)
    out = np.zeros(n)
    w = int(rng.uniform(0.0009, 0.0014) * R)
    out[:w] = np.linspace(1, -1, w)
    hiss = D.filt(rng.standard_normal(int(0.012 * R)), 'highpass', 3000, 2) * np.exp(
        -np.arange(int(0.012 * R)) / (0.003 * R))
    out[:len(hiss)] += I.norm_pk(hiss) * 0.6
    out = D.filt(out, 'highpass', 400, 2)
    refl = D.filt(out.copy(), 'lowpass', 3500, 2) * 0.3
    I.place(out, refl, rng.uniform(0.016, 0.024))
    return out


def layer_slam(rng):
    f0 = rng.uniform(76, 90)
    n = int(0.5 * R)
    t = np.arange(n) / R
    f = f0 * (1 + 0.8 * np.exp(-t / 0.015))
    s = np.sin(2 * np.pi * np.cumsum(f) / R) * (1 - np.exp(-t / 0.0015)) * np.exp(-t / 0.075)
    s = np.tanh(2.6 * s) / np.tanh(2.6)
    return D.filt(D.filt(s, 'lowpass', 500, 2), 'highpass', 45, 2)


def layer_shrapnel(surf, rng):
    src = surf['shrapnel'][rng.integers(len(surf['shrapnel']))]
    return cut_onset(D.pitch(D.load(src), rng.uniform(0.9, 1.05)), 0.05, 600, 1.3, 0.6)


def whiz_one(rng):
    if rng.random() < 0.7:
        x = I.trim(D.load(FLYBY[rng.integers(len(FLYBY))]), 0.0)
        x = D.pitch(x, rng.uniform(0.75, 1.4))
        x = D.filt(D.filt(x, 'highpass', 1100, 2), 'lowpass', 9000, 2)
        return D.taper(x, 0.18, 0.12)
    # synthetic fragment whine: falling tone with doppler drop and rough AM
    n = int(rng.uniform(0.18, 0.3) * R)
    t = np.arange(n) / R
    f = rng.uniform(1800, 3200) * (1 - 0.45 * t / t[-1])
    am = 1 + 0.5 * np.sin(2 * np.pi * rng.uniform(40, 90) * t)
    env = np.sin(np.pi * t / t[-1]) ** 2
    return np.sin(2 * np.pi * np.cumsum(f) / R) * am * env


def layer_whiz(rng, count=None):
    count = count or int(rng.integers(4, 8))
    buf = np.zeros(int(0.9 * R))
    for k, t in enumerate(np.sort(0.03 + rng.gamma(1.6, 0.12, count))):
        if t < 0.7:
            I.place(buf, I.norm_pk(whiz_one(rng)) * rng.uniform(0.45, 1.0) * np.exp(-t / 0.5), t)
    return buf


def shear_screech(rng):
    """Tearing steel: narrow-band noise around a carrier sweeping ~1.9 -> 0.8 kHz, with a rough 55-80 Hz grind."""
    n = int(rng.uniform(0.28, 0.4) * R)
    t = np.arange(n) / R
    f = rng.uniform(1700, 2100) * (1 - 0.58 * t / t[-1])
    band = D.filt(rng.standard_normal(n), 'lowpass', 260, 4)
    out = band * np.sin(2 * np.pi * np.cumsum(f) / R)
    grit = 1 + 0.7 * np.sign(np.sin(2 * np.pi * rng.uniform(55, 80) * t))
    return out * grit * np.exp(-t / 0.18) * (1 - np.exp(-t / 0.01))


def layer_pen(surf, rng):
    buf = np.zeros(int(1.6 * R))
    if surf['mat'] == 'metal':
        ring = D.pitch(M.armour_ring(rng), rng.uniform(0.72, 0.8))  # p < 1 = longer + lower (heavier plate)
        I.place(buf, I.norm_pk(ring), 0.0)
        tear = I.trim(D.load('S_MetalObj_Destruction_%d' % rng.integers(1, 4)), 0.001)
        tear = D.taper(D.filt(D.pitch(tear, 0.72), 'highpass', 250, 2), 0.45, 0.4)
        I.place(buf, I.norm_pk(tear) * 0.8, 0.006)
        I.place(buf, I.norm_pk(shear_screech(rng)) * 0.55, 0.03)
        spall = I.trim(D.load('MetalDebrisCollapse_%d' % rng.integers(1, 6)), 0.002)
        I.place(buf, I.norm_pk(D.taper(D.filt(D.pitch(spall, 1.15), 'highpass', 900, 2), 0.5, 0.4)) * 0.4, 0.12)
    elif surf['mat'] == 'stone':
        ch = M.stone_chips(rng)
        I.place(buf, I.norm_pk(D.pitch(ch, 0.85)), 0.0)
        split = I.trim(D.load('S_SmallStoneObj_Collapse_%d' % rng.integers(1, 5)), 0.001)
        I.place(buf, I.norm_pk(D.taper(D.filt(D.pitch(split, 0.7), 'highpass', 300, 2), 0.6, 0.5)) * 0.8, 0.01)
    else:
        n = int(0.35 * R)
        t = np.arange(n) / R
        crump = D.filt(D.filt(rng.standard_normal(n), 'lowpass', 220, 4), 'highpass', 55, 2) * np.exp(-t / 0.07)
        I.place(buf, I.norm_pk(crump), 0.0)
        I.place(buf, I.norm_pk(I.dirt_rain(dict(SZ, clods=6), 0.6, rng, fine=False)) * 0.9, 0.0)
    return buf


def layer_echo(body, rng):
    hit = D.taper(body, 0.3, 0.2)
    out = np.zeros(len(body) + int(2.4 * R))
    for delay, g, lp in ((rng.uniform(0.17, 0.22), 0.9, 2400), (rng.uniform(0.36, 0.44), 0.6, 1600),
                         (rng.uniform(0.62, 0.78), 0.4, 1000)):
        I.place(out, D.filt(D.filt(hit, 'lowpass', lp, 2), 'highpass', 90, 2) * g, delay)
    ir = D.outdoor_ir(rng, 1.8, 0.6, 2.2, 0.04, [], early=5, early_gain=(0.1, 0.25), swell=0.08)
    ir[0] = 0.0
    tail = M.fftconvolve(D.filt(hit, 'highpass', 120, 2), ir)[:len(out)] * 0.035
    out[:len(tail)] += tail
    return out


def layer_whine(surf, rng):
    if surf['mat'] == 'metal':  # no ricochet on armour: whizz + spall pings
        buf = layer_whiz(rng, count=int(rng.integers(2, 4)))
        for t in 0.02 + rng.gamma(2.0, 0.05, 3):
            p = I.trim(D.load('BulletMetalImpact%d' % rng.integers(1, 7)), 0.0005)
            I.place(buf, I.norm_pk(D.taper(D.filt(D.pitch(p, rng.uniform(0.8, 1.1)), 'highpass', 1500, 2), 0.15,
                                           0.1)) * rng.uniform(0.3, 0.6), t)
        return buf
    src = ['HeavyBounce_1', 'HeavyBounce_3', 'HeavyBounce_4', 'Medium_Ricochet1', 'Medium_Ricochet2',
           'Medium_Ricochet3', 'Medium_Ricochet4', 'Medium_Ricochet5'][rng.integers(8)]
    x = cut_onset(D.pitch(D.load(src), rng.uniform(0.9, 1.2)), 0.06, 1200, 0.9, 0.5)
    buf = np.zeros(len(x) + int(0.1 * R))
    I.place(buf, x, rng.uniform(0.04, 0.09))
    return buf


def build_layer(spec, surf, sz, rng):
    kind = spec[0]
    if kind == 'snap':
        return layer_snap(rng)
    if kind == 'slam':
        return layer_slam(rng)
    if kind == 'shrapnel':
        return layer_shrapnel(surf, rng)
    if kind == 'whiz':
        return layer_whiz(rng)
    if kind == 'pen':
        return layer_pen(surf, rng)
    if kind == 'whine':
        return layer_whine(surf, rng)
    if kind == 'natural':
        x = I.trim(D.load(['cinematic_deep_boom_impact_01', 'explosion_deep_low_1'][rng.integers(2)]), 0.003)
        return D.taper(D.filt(D.pitch(x, rng.uniform(0.95, 1.05)), 'lowpass', 150, 4), 0.9, 0.6)
    return M.ORIG_BUILD(spec, surf, sz, rng)  # tight / tight_soft / crack / whomp / debris (il_render)


def variant_parts(stems, vk):
    if vk == 'cur':
        return {'body': stems['body']}
    v = VARIANTS[vk]
    body = I.hp_biquad(stems['body'], v['body_hp'])
    if v.get('duck'):
        body = I.duck_lows(body, *v['duck'])
    if v.get('gap'):
        body = I.breath_gap(body, stems['meta']['whomp_t'] + v.get('body_delay', 0), *v['gap'])
    if v.get('body_delay'):
        body = np.concatenate([np.zeros(int(v['body_delay'] * R)), body])
    parts = {'body': body}
    for k in v['layers']:
        parts[k] = stems[vk + '_' + k]
    for k, src in v.get('compose', {}).items():
        parts[k] = stems[src + '_' + k]
    return parts


def patch():
    I.VARIANTS = VARIANTS
    I.build_layer = build_layer
    I.variant_parts = variant_parts
    I.TMP = OUT + 'tmp/'
    I.LAYER_CAPS.update(CAPS)


patch()


def render_take(surf, idx, rng, pitch=None):
    w = surf['waves'][idx % len(surf['waves'])]
    x = I.trim(D.load(w), 0.005)
    p = rng.uniform(*surf['pitch'])
    body = D.pitch(x, p if pitch is None else pitch) * 1.05 * surf['vol']
    stems = {'body': body, 'meta': {'whomp_t': SZ['whomp']}}
    for vk, v in VARIANTS.items():
        for lname, spec in v['layers'].items():
            raw = layer_echo(body, rng) if lname == 'echo' else build_layer(spec, surf, SZ, rng)
            stems[vk + '_' + lname] = I.scale_layer(raw, spec, body, lname)
    return w, round(p, 3), stems


# ---------------------------------------------------------------- "in game now" = the BS-3's medium pair cues
def current_bs3_take(sid, t):
    plan = json.load(open(I.ROOT + 'Saved/ImpactLayers/medium/plan.json'))
    cue = plan['assign']['BS3'][sid]
    members = [c for c in plan['cues'][sid] if c['asset'] == cue][0]['waves']
    asset = members[(2 * t + 1) % len(members)]
    name = asset.split('/')[-1]
    if name in plan['waves']:
        w = plan['waves'][name]
        x, _ = sf.read(w['file'], always_2d=True)
        return cue.split('/')[-1], name, x.mean(1) * w['volume'] * 0.65 * 1.05
    return cue.split('/')[-1], name, I.trim(D.load(name), 0.005) * 0.65 * 1.05


def early_lows(x, body):
    n = int(0.15 * R)
    return I.band_db(x[:n], 20, 80) - I.band_db(body[:n], 20, 80)


def mid_highs(x, body):
    a, b = int(0.05 * R), int(0.5 * R)
    return I.band_db(x[a:b], 2000, 8000) - I.band_db(body[a:b], 2000, 8000)


def main(metrics_only=False):
    rng = np.random.default_rng(SEED)
    os.makedirs(I.TMP, exist_ok=True)
    out, report = [], []
    for s in SURFACES:
        rolls = [render_take(s, i, rng)[2] for i in range(ROLLS)]
        cur_kw = np.mean([D.kweight_st(r['body']) for r in rolls])
        masters = {vk: float(I.match_variant(rolls, vk, cur_kw, I.CEILING)) for vk in VARIANTS}
        rep = dict(surface=s['id'])
        for vk in VARIANTS:
            res = [I.finish(variant_parts(r, vk), masters[vk], I.CEILING) for r in rolls[:6]]
            rep[vk] = dict(kw=round(float(np.mean([D.kweight_st(x[1]) for x in res]) - cur_kw), 2),
                           peak=round(float(20 * np.log10(max(np.abs(x[1]).max() for x in res))), 2),
                           gr=round(max(x[2] for x in res), 1),
                           lows_0_150ms=round(float(np.mean([early_lows(x[1], r['body']) for x, r in
                                                             zip(res, rolls)])), 1),
                           highs_50_500ms=round(float(np.mean([mid_highs(x[1], r['body']) for x, r in
                                                               zip(res, rolls)])), 1))
        cur_now = [current_bs3_take(s['id'], t)[2] for t in range(3)]
        rep['bs3_now_kw_vs_88'] = round(float(np.mean([D.kweight_st(x) for x in cur_now]) - cur_kw), 2)
        report.append(rep)
        print(s['id'], json.dumps(rep), flush=True)
        if metrics_only:
            continue
        takes = []
        for t in range(TAKES):
            wave, p, stems = render_take(s, t, rng)
            enc = {'cur': {'body': I.to_mp3_b64(I.crop_tail(stems['body']), f"b_{s['id']}_{t}_cur_body")}}
            for vk in VARIANTS:
                fin = I.finish(variant_parts(stems, vk), masters[vk], I.CEILING)[0]
                enc[vk] = {k: I.to_mp3_b64(I.crop_tail(x), f"b_{s['id']}_{t}_{vk}_{k}") for k, x in fin.items()}
            cue_now, wave_now, x_now = current_bs3_take(s['id'], t)
            enc['ref'] = {'body': I.to_mp3_b64(I.crop_tail(x_now), f"b_{s['id']}_{t}_ref_body")}
            takes.append(dict(wave=wave, pitch=p, ref_wave=wave_now, stems=enc))
        out.append(dict(id=s['id'], label=s['label'], cue=s['cue'], ref_cue=cue_now,
                        levels={vk: rep[vk]['kw'] for vk in VARIANTS}, ref_level=rep['bs3_now_kw_vs_88'],
                        takes=takes))
    if metrics_only:
        return
    variants = {k: dict(name=v['name'], blurb=v['blurb'], layers=['body'] + list(v['layers']) + list(v.get('compose', {})))
                for k, v in VARIANTS.items()}
    with open(OUT + 'design.json', 'w') as f:
        json.dump(dict(seed=SEED, size=SZ, variants={k: dict(variants[k], specs={a: list(b) for a, b in
                                                                                 VARIANTS[k]['layers'].items()}, compose=VARIANTS[k].get('compose'))
                                                     for k in VARIANTS}, report=report), f, indent=1)
    page = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bs3_page.html'), encoding='utf-8').read()
    page = page.replace('/*__DATA__*/null', json.dumps(dict(surfaces=out, variants=variants, stem_scale=I.STEM_SCALE)))
    with open(OUT + 'listen.html', 'w', encoding='utf-8') as f:
        f.write(page)
    print('page', OUT + 'listen.html', round(os.path.getsize(OUT + 'listen.html') / 1e6, 1), 'MB')


if __name__ == '__main__':
    main(metrics_only='--metrics' in sys.argv)
