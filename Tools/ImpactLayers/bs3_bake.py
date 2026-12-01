"""BS-3 impacts, step 1 (offline): bake the page takes to stereo WAVs + write the wire plan. Content untouched.

  python bs3_bake.py   -> Saved/ImpactLayers/bs3/bake/<Surface>/*.wav + plan.json
PICKS = the owner's direction per surface (2026-12-01: sand/default E Whine, stone B Shrapnel, metal F = B + D). Same seed / draw order as
bs3_render.py (the page), body pitch forced to 1.0 (the cue's modulator rolls pitch). In game a wave plays at
data x Volume x modulator x cue volume 0.70, so wave data = mix / (0.70 x 1.05), normalised to -0.5 dBFS, rest in Volume.
Cues: one per surface, a copy of the medium base cue layout (Modulator -> Random no-repeat), volume 0.70.
Far layer: each BS-3 cue reuses the 88 mm cue's far layer (Heavy size class: heavy near attenuation, carries further).
"""
import json
import os
import sys
from math import gcd

import numpy as np
import soundfile as sf
from scipy import signal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bs3_render as B  # noqa: E402

I, D, R = B.I, B.D, B.R
BAKE = B.OUT + 'bake/'
GAME = '/Game/RTS_Survival/ImpactSfxVfx/BS3_100mm/'
CUE_VOLUME = 0.70
CUE_GAIN = CUE_VOLUME * 1.05
PEAK = 10 ** (-0.5 / 20)
SURF = {'sand': 'Sand', 'stone': 'Stone', 'metal': 'Metal'}
HEAVY = {'sand': '/Game/RTS_Survival/ImpactSfxVfx/3HeavyCalibre/Sand/Cue_HeavyCaliber_SandImpact',
         'stone': '/Game/RTS_Survival/ImpactSfxVfx/3HeavyCalibre/Stone/Cue_HeavyCaliber_StoneImpact',
         'metal': '/Game/RTS_Survival/ImpactSfxVfx/3HeavyCalibre/Metal/Cue_HeavyCaliber_MetalImpact'}
MEDIUM_BASE = {'sand': '/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/Sand/Cue_MediumCaliber_SandImpact',
               'stone': '/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/Stone/Cue_MediumCaliber_StoneImpact',
               'metal': '/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/Metal/Cue_MediumCaliber_MetalImapact'}
BPS = ['Rus_TW_BS3_100mm', 'RTS_BP_EmbTurret_RusBS3Pit']
PICKS = {'sand': 'E', 'stone': 'B', 'metal': 'F'}


def stereo_source(name):
    for d in D.SRC_DIRS:
        p = d + name + '.wav'
        if os.path.isfile(p):
            x, sr = sf.read(p, always_2d=True)
            chans = []
            for c in x.T[:2]:
                if sr != R:
                    g = gcd(int(sr), R)
                    c = signal.resample_poly(c, R // g, int(sr) // g)
                chans.append(c.astype(np.float64))
            return chans
    raise FileNotFoundError(name)


def bake_take(surf, idx, rng):
    """Mirrors bs3_render.render_take's rng use; mono stems + per-channel stems (echo per channel, same rolls)."""
    w = surf['waves'][idx % len(surf['waves'])]
    mono = D.load(w)
    start = max(0, I.onset(mono) - int(0.005 * R))
    rng.uniform(*surf['pitch'])
    gain = 1.05 * surf['vol']
    body = mono[start:] * gain
    chans = [c[start:start + len(body)] * gain for c in stereo_source(w)]
    stems = {'body': body, 'meta': {'whomp_t': B.SZ['whomp']}}
    ch = [{'body': c, 'meta': stems['meta']} for c in chans]
    for vk, v in B.VARIANTS.items():
        for lname, spec in v['layers'].items():
            key = vk + '_' + lname
            if lname == 'echo':
                state = rng.bit_generator.state
                stems[key] = I.scale_layer(B.layer_echo(body, rng), spec, body, lname)
                for cs in ch:
                    r2 = np.random.default_rng()
                    r2.bit_generator.state = state
                    cs[key] = I.scale_layer(B.layer_echo(cs['body'], r2), spec, body, lname)
            else:
                stems[key] = I.scale_layer(B.build_layer(spec, surf, B.SZ, rng), spec, body, lname)
                for cs in ch:
                    cs[key] = stems[key]
    return w, stems, ch


def bake_variant(stems, ch, vk, master):
    mix = I.summed(B.variant_parts(stems, vk)) * master
    g = I.limiter_gain(mix, I.CEILING)
    end = len(I.crop_tail(mix * g))
    out = []
    for cs in ch:
        y = I.summed(B.variant_parts(cs, vk)) * master
        n = min(len(y), len(g))
        out.append(y[:n] * g[:n])
    n = min(end, min(len(c) for c in out))
    st = np.stack([c[:n] for c in out], 1)
    f = min(n, int(0.03 * R))
    st[-f:] *= np.linspace(1, 0, f)[:, None]
    return st


def main(picked):
    rng = np.random.default_rng(B.SEED)
    waves = {}
    for s in B.SURFACES:
        sid = s['id']
        os.makedirs(BAKE + SURF[sid], exist_ok=True)
        rolls = [B.render_take(s, i, rng)[2] for i in range(B.ROLLS)]
        cur_kw = np.mean([D.kweight_st(r['body']) for r in rolls])
        masters = {vk: float(I.match_variant(rolls, vk, cur_kw, I.CEILING)) for vk in B.VARIANTS}
        for t in range(B.TAKES):
            w, stems, ch = bake_take(s, t, rng)
            for vk in B.VARIANTS:
                if vk != picked[sid]:
                    continue
                name = 'BS3_%sImpact_%s_%d' % (SURF[sid], B.VARIANTS[vk]['name'].replace(' ', ''), t + 1)
                st = bake_variant(stems, ch, vk, masters[vk]) / CUE_GAIN
                vol = float(np.abs(st).max() / PEAK)
                path = BAKE + SURF[sid] + '/' + name + '.wav'
                sf.write(path, (st / vol).astype(np.float32), R, subtype='PCM_16')
                waves[name] = dict(surface=sid, set=vk, base=w, file=path, volume=round(vol, 4),
                                   asset=GAME + SURF[sid] + '/' + name, kw_vs_88=round(
                                       D.kweight_st(st.mean(1) * CUE_GAIN) - D.kweight_st(body_of(w, s)), 2))
                print(name, 'vol %.3f' % vol, 'kw vs 88 %+.1f' % waves[name]['kw_vs_88'], flush=True)
    medium = json.load(open(I.ROOT + 'Saved/ImpactLayers/medium/plan.json'))
    insp = json.load(open(I.ROOT + 'Saved/ImpactLayers/medium/inspect.json'))
    old = {sid: medium['assign']['BS3'][sid] for sid in SURF}
    cues = {sid: dict(name='Cue_BS3_%sImpact' % SURF[sid], asset=GAME + SURF[sid] + '/Cue_BS3_%sImpact' % SURF[sid],
                      source=MEDIUM_BASE[sid], volume=CUE_VOLUME, far_source=HEAVY[sid],
                      waves=[w['asset'] for w in waves.values() if w['surface'] == sid and w['set'] == picked[sid]])
            for sid in SURF}
    swaps = {}
    for bp, v in insp['bps'].items():
        if bp.split('/')[-1] not in BPS:
            continue
        for h in v['hits']:
            if h['pin'] != 'ImpactSound':
                continue
            sid = [k for k, base in MEDIUM_BASE.items() if h['default'].split('.')[0] == base][0]
            swaps.setdefault(bp, []).append(dict(graph=h['graph'], node=h['node'], pin='ImpactSound',
                                                 old=old[sid] + '.' + old[sid].split('/')[-1],
                                                 new=cues[sid]['asset'] + '.' + cues[sid]['name']))
    plan = dict(picked=picked, waves=waves, cues=cues, swaps=swaps)
    json.dump(plan, open(B.OUT + 'plan.json', 'w'), indent=1)
    print('plan: picked %s, %d waves, cue sizes %s, %d BPs / %d pins' % (
        picked, len(waves), {k: len(c['waves']) for k, c in cues.items()}, len(swaps),
        sum(len(x) for x in swaps.values())))


def body_of(w, s):
    return I.trim(D.load(w), 0.005) * 1.05 * s['vol']


if __name__ == '__main__':
    main(PICKS)
