"""Long-range rollout, step 3: render the 3 distant-sound directions (A/B/C) of a launch cue from its spec.

  python lr_rollout_render.py <id> [<id> ...]        (or --all)

Reads   Saved/LongRangeAudio/rollout/specs/<id>.json   (written by the designer, see SPEC FORMAT below)
        Saved/LongRangeAudio/rollout/catalog.json      (cue, size class, cue level, main waves)
Writes  rollout/out/<id>/<KEY>_v<k>.wav    far-layer waves (PCM16, -1 dBFS peak) = what gets imported in game
        rollout/web/<id>/near.mp3          the original close-up sound (for the picker page)
        rollout/web/<id>/<KEY>_v<k>.mp3    each variation of each direction, at the level it plays in game
        rollout/web/<id>/<KEY>_walk.mp3    "camera pulls away": original cue + this far layer at 20/60/120/250/far m
        rollout/out/<id>/metrics.json      per option: far_gain (cue input volume), describe(), distances between
                                            options (should be clearly different) and between variations (close)

SPEC FORMAT (json):
{
  "id": "<catalog id>", "label": "short human name, e.g. 'Tiger I 8.8 cm KwK 36'",
  "about": "one line: what the original sounds like / which units use it",
  "sources": ["<wave stems>"]                 optional, default = catalog main_waves (rollout/src/<stem>.wav)
  "preview_pattern": {"shots": 1, "interval": 0.0}   how the cue fires in game (MG per-shot cues: e.g. 10 x 0.07)
  "options": [ {"key": "A", "name": "2-4 words", "blurb": "one sentence for the owner", "recipe": {...}}, B, C ]
}
RECIPE keys (all optional; unspecified = class preset CLASS_PRESETS[cls]):
  keep, fade        s of the source body kept before the taper (bursts baked in one wave: keep the whole burst)
  pitch             overall pitch factor (0.9 = darker/bigger)
  drive             0..1 soft saturation before filtering (grit, 'torn' blast)
  hp, lp            air absorption band (Hz). Lower lp = farther/duller
  soften            dB the crack is pulled down (fast compressor)
  crack             {"gain_db": -18, "hp": 2500}  keep a thin high-passed snap (supersonic crack at range)
  sub               {"freq": 40, "decay": 0.4, "gain_db": -12}  synthetic sub thump under big guns
  ir                {"t60_low": s, "t60_high": s, "length": s, "predelay": s, "early": n, "early_gain": [lo, hi],
                     "swell": s, "flutter": [rate_hz, depth 0..1] (rolling thunder), "slap": [[t, dB], ...] (urban)}
  echoes            [[delay_s, gain_db, lowpass_hz], ...]   distinct terrain echoes
  wet, dry          mix of reverberant tail and the filtered dry shot
  boom              {"srcs": [stems], "gain_db": -6, "lp": 800, "delay": 0.012}  distant-boom bed (library in
                     Saved/LongRangeAudio/src: 75mm_Far1/2, Explosion_Distant_BG_01..04, Explosion_Distant_BGv2_01..04,
                     Explosion_VeryDistant1..4, ExplosionDistant_01/02, explosion_far_distant_08,
                     324277__kostrava__distant-explosion, gun_rifle_shot_01..04, gun_submachine_auto_shot_00_tail_only,
                     S_Aircraft20mm/30mm/MG_FireTail_1..3)
  total             s length of the far wave;  fade_out s (default min(0.35, 0.3*total))
  level_db          offset of the far layer vs the default match (far sits 1.5 dB under the close shot), -4..+2
  n_variants        default 4;  variation {"pitch": 0.015, "t60": 0.03, "echo_time": 0.03, "gain_db": 0.5,
                     "lp": 0.04}  = how far variations may wander from the direction (keep them CLOSE)
"""
import copy
import json
import os
import sys
import zlib

import numpy as np
import soundfile as sf
from scipy import signal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lr_dsp as D  # noqa: E402

RATE = D.RATE
ROOT = D.LR + 'rollout/'

# distance model in game (same as the demo; SuperHeavy new). att: (m, dB) keys, silent after the last.
# 2026-11-30 owner: every weapon heard 50 % further -> long-range curve distances and LPF radii x RANGE_SCALE;
# the close/far handover (near_out / far_in) stays where it is.
RANGE_SCALE = 1.5


def _scaled(classes):
    for c in classes.values():
        c['att'] = [(round(d * RANGE_SCALE, 1), db) for d, db in c['att']]
        lo, hi, f = c['lpf']
        c['lpf'] = (lo * RANGE_SCALE, hi * RANGE_SCALE, f)
    return classes


CLASSES = {
    'SmallArms': dict(near_out=(2500, 6000), far_in=(2000, 5000),
                      att=[(15, 0), (30, -1.5), (50, -3.5), (80, -7), (120, -11), (170, -16), (220, -24), (260, -60)],
                      lpf=(3000, 25000, 4000)),
    'SmallCaliber': dict(near_out=(3000, 7000), far_in=(2500, 6000),
                         att=[(20, 0), (40, -1.5), (70, -4), (120, -8), (200, -14), (280, -22), (330, -60)],
                         lpf=(4000, 32000, 3000)),
    'Medium': dict(near_out=(4000, 9000), far_in=(3000, 7000),
                   att=[(40, 0), (80, -2.5), (150, -6), (250, -11), (380, -18), (480, -60)],
                   lpf=(6000, 45000, 2200)),
    'Heavy': dict(near_out=(4000, 9000), far_in=(3000, 7000),
                  att=[(60, 0), (120, -2.5), (200, -5.5), (320, -10), (480, -17), (620, -60)],
                  lpf=(8000, 60000, 2000)),
    'SuperHeavy': dict(near_out=(5000, 11000), far_in=(4000, 9000),
                       att=[(80, 0), (150, -2), (250, -5), (400, -9), (600, -16), (800, -60)],
                       lpf=(10000, 80000, 1800)),
}
CLASSES = _scaled(CLASSES)
BOOM_M = ['75mm_Far1', '75mm_Far2', 'Explosion_VeryDistant1', 'Explosion_VeryDistant3']
BOOM_H = ['75mm_Far1', '75mm_Far2', 'Explosion_Distant_BG_01', 'Explosion_Distant_BG_03']
CLASS_PRESETS = {
    'SmallArms': dict(keep=0.12, fade=0.08, hp=180, lp=2500, soften=7, wet=1.0, dry=0.55, total=1.7,
                      ir=dict(t60_low=1.1, t60_high=0.4, length=1.5, predelay=0.02),
                      echoes=[[0.32, -10, 1300], [0.75, -15, 900]]),
    'SmallCaliber': dict(keep=0.2, fade=0.15, hp=90, lp=1900, soften=6, wet=1.0, dry=0.6, total=1.9,
                         ir=dict(t60_low=1.5, t60_high=0.5, length=1.7, predelay=0.028),
                         echoes=[[0.38, -9, 1100], [0.9, -15, 700]]),
    'Medium': dict(keep=0.45, fade=0.4, hp=40, lp=1500, soften=6, wet=1.0, dry=0.7, total=3.4,
                   ir=dict(t60_low=2.4, t60_high=0.7, length=3.0, predelay=0.035),
                   echoes=[[0.45, -8, 900], [1.1, -13, 600]], boom=dict(srcs=BOOM_M, gain_db=-8, lp=900)),
    'Heavy': dict(keep=0.6, fade=0.5, hp=30, lp=1300, soften=6, wet=1.0, dry=0.7, total=4.0,
                  ir=dict(t60_low=3.0, t60_high=0.8, length=3.6, predelay=0.04),
                  echoes=[[0.55, -7, 800], [1.3, -12, 550]], boom=dict(srcs=BOOM_H, gain_db=-5, lp=800)),
    'SuperHeavy': dict(keep=0.8, fade=0.6, hp=25, lp=1100, soften=6, wet=1.0, dry=0.75, total=5.0,
                       ir=dict(t60_low=3.6, t60_high=0.9, length=4.4, predelay=0.05),
                       echoes=[[0.7, -6, 700], [1.6, -11, 500], [2.6, -16, 400]],
                       boom=dict(srcs=BOOM_H, gain_db=-4, lp=700), sub=dict(freq=38, decay=0.5, gain_db=-12)),
}
PAGE_KW_DB = -14.0  # loudness all picker-page variation clips are matched to
VAR_DEFAULT = dict(pitch=0.015, t60=0.03, echo_time=0.03, gain_db=0.5, lp=0.04)


def merged_recipe(cls, recipe):
    r = copy.deepcopy(CLASS_PRESETS[cls])
    for k, v in (recipe or {}).items():
        if k == 'ir' and isinstance(v, dict):
            r.setdefault('ir', {}).update(v)
        else:
            r[k] = copy.deepcopy(v)
    r.setdefault('n_variants', 4)
    v = dict(VAR_DEFAULT)
    v.update(r.get('variation', {}))
    r['variation'] = v
    return r


def jitter(rng, scale):
    return 1 + rng.uniform(-scale, scale)


def make_variant(r, sources, k, seed, option_seed):
    """One far wave. Variant k uses source shot k (cycled) and small, bounded deviations from the recipe; the
    reverb/echo noise comes from one seed per option so all variations share the same 'place'."""
    rng = np.random.default_rng(seed)
    ir_rng = np.random.default_rng(option_seed)
    v = r['variation']
    x = D.onset_trim(D.load(sources[k % len(sources)]))
    p = r.get('pitch', 1.0) * jitter(rng, v['pitch'])
    x = D.pitch(x, p)
    body = D.taper(x, r['keep'], r['fade'])
    body = D.drive(body, r.get('drive', 0.0))
    lp = r['lp'] * jitter(rng, v['lp'])
    d = D.filt(body, 'highpass', r['hp'], 2)
    d = D.filt(d, 'lowpass', lp, r.get('lp_order', 2))
    d = D.soften(d, r['soften'])
    ir_p = r['ir']
    echoes = [[e[0] * jitter(rng, v['echo_time']), e[1], e[2]] for e in r.get('echoes', [])]
    slap = [[s[0] * jitter(rng, v['echo_time'] / 2), s[1]] for s in ir_p.get('slap', [])]
    ir = D.outdoor_ir(ir_rng, ir_p['t60_low'] * jitter(rng, v['t60']), ir_p['t60_high'] * jitter(rng, v['t60']),
                      ir_p['length'], ir_p['predelay'], echoes, early=ir_p.get('early', 6),
                      early_gain=tuple(ir_p.get('early_gain', (0.25, 0.55))), swell=ir_p.get('swell', 0.06),
                      flutter=ir_p.get('flutter'), slap=slap)
    wet = signal.fftconvolve(D.filt(d, 'lowpass', lp * 0.8, 2), ir)
    wet /= np.sqrt(np.mean(wet[:int(0.4 * RATE)] ** 2) + 1e-12)
    dry = d / (np.sqrt(np.mean(d[:int(0.15 * RATE)] ** 2)) + 1e-12)
    n = int(r['total'] * RATE)
    y = np.zeros(n)
    y[:min(n, len(dry))] += r['dry'] * 0.5 * dry[:n]
    y[:min(n, len(wet))] += r['wet'] * 0.5 * wet[:n]
    if r.get('crack'):
        c = D.crack_layer(D.pitch(D.onset_trim(D.load(sources[k % len(sources)])), p), r['crack'].get('gain_db', -18),
                          r['crack'].get('hp', 2500))
        c = c / (np.sqrt(np.mean(c ** 2)) + 1e-12) * 0.5
        y[:min(n, len(c))] += c[:n] * 10 ** (r['crack'].get('gain_db', -18) / 20) * 4
    if r.get('boom'):
        b = r['boom']
        srcs = b['srcs']
        bx = D.onset_trim(D.load(srcs[k % len(srcs)]))
        bx = D.pitch(bx, b.get('pitch', 1.0) * jitter(rng, v['pitch']))
        bx = D.filt(bx, 'lowpass', b.get('lp', 800), 2)
        bx /= np.sqrt(np.mean(bx[:int(0.4 * RATE)] ** 2)) + 1e-12
        bd = int(b.get('delay', 0.012) * RATE)
        seg = bx[:max(0, n - bd)]
        y[bd:bd + len(seg)] += 0.5 * 10 ** ((b.get('gain_db', -6) + rng.uniform(-v['gain_db'], v['gain_db'])) / 20) * seg
    if r.get('sub'):
        s = r['sub']
        th = D.sub_thump(s.get('freq', 40) * jitter(rng, v['pitch']), s.get('decay', 0.4), r['total'], 0)
        th *= np.sqrt(np.mean(y[:int(0.3 * RATE)] ** 2)) / (np.sqrt(np.mean(th[:int(0.3 * RATE)] ** 2)) + 1e-12)
        y += th * 10 ** (s.get('gain_db', -12) / 20) * 2
    fo = int(r.get('fade_out', min(0.35, r['total'] * 0.3)) * RATE)
    y[-fo:] *= np.cos(np.linspace(0, np.pi / 2, fo)) ** 2
    a = int(0.0015 * RATE)
    y[:a] *= np.linspace(0, 1, a)
    return y * 10 ** (rng.uniform(-v['gain_db'], v['gain_db']) / 20)


# ------------------------------------------------------------------------------------------- distance preview
def lin_fade(d, a, b, rising):
    t = np.clip((d - a) / max(b - a, 1e-6), 0, 1)
    return float(t if rising else 1 - t)


def att_gain(cls, dist_m):
    xs, ys = zip(*CLASSES[cls]['att'])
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
    fc = float(np.exp(np.log(20000) + t * (np.log(f_max) - np.log(20000))))
    b, a = signal.butter(1, min(fc, RATE / 2 - 100), fs=RATE)
    return signal.lfilter(b, a, x)


def near_sound(entry, k):
    w = entry['main_waves'][k % len(entry['main_waves'])]
    x = D.onset_trim(D.load(w['file']))
    pm = np.mean(w['pitch']) if w.get('pitch') else 1.0
    return D.pitch(x, pm) * (entry.get('cue_volume') or 1.0) * w['gain']


def event(entry, cls, far_waves, far_gain, near_ref, dist_m, rng, pattern):
    c = CLASSES[cls]
    shots, interval = pattern.get('shots', 1), pattern.get('interval', 0.0)
    total = int((shots * interval + 5.5) * RATE)
    y = np.zeros(total)
    d_cm = dist_m * 100
    for s in range(shots):
        start = int(s * interval * RATE)
        near = near_sound(entry, int(rng.integers(1 << 30)))
        far = far_waves[int(rng.integers(len(far_waves)))] * far_gain * near_ref
        wn, wf = lin_fade(d_cm, *c['near_out'], rising=False), lin_fade(d_cm, *c['far_in'], rising=True)
        n = max(len(near), len(far))
        layer = np.zeros(n)
        layer[:len(near)] += wn * near
        layer[:len(far)] += wf * far
        seg = att_lpf(cls, dist_m, layer)[:total - start] * att_gain(cls, dist_m)
        y[start:start + len(seg)] += seg
    return y


def walk(entry, cls, far_waves, far_gain, near_ref, pattern):
    last = CLASSES[cls]['att'][-1][0]
    dists = [20, 60, 120, 250, int(last * 0.8)]
    rng = np.random.default_rng(5)
    parts = []
    for d in dists:
        ev = event(entry, cls, far_waves, far_gain, near_ref, d, rng, pattern)
        ring = max(1.6, min(4.5, far_waves[0].shape[0] / RATE * 0.8))
        end = int((pattern.get('shots', 1) * pattern.get('interval', 0.0) + ring) * RATE)
        parts.append(ev[:end] if len(ev) > end else np.pad(ev, (0, end - len(ev))))
    return np.concatenate(parts), dists


def write_mp3(path, x, peak_norm=None):
    x = np.asarray(x, dtype=np.float64)
    if peak_norm:
        x = x / max(1e-9, np.abs(x).max()) * 10 ** (peak_norm / 20)
    x = np.clip(x, -1, 1)
    try:
        sf.write(path, x.astype(np.float32), RATE, format='MP3', subtype='MPEG_LAYER_III')
    except Exception:  # noqa: BLE001  (libsndfile without mp3: fall back to ogg)
        sf.write(path[:-4] + '.ogg', x.astype(np.float32), RATE, format='OGG', subtype='VORBIS')


def render(cid, catalog):
    entry = catalog[cid]
    spec = json.load(open(ROOT + 'specs/%s.json' % cid))
    cls = spec.get('cls', entry['cls'])
    sources = spec.get('sources') or [w['file'] for w in entry['main_waves']]
    pattern = spec.get('preview_pattern', {'shots': 1, 'interval': 0.0})
    out, web = ROOT + 'out/%s/' % cid, ROOT + 'web/%s/' % cid
    os.makedirs(out, exist_ok=True)
    os.makedirs(web, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith('.wav'):
            os.remove(out + f)
    near_ref = 1.0
    near_lv = np.mean([D.kweight_st(near_sound(entry, k)) for k in range(len(entry['main_waves']))])
    near0 = near_sound(entry, 0)
    write_mp3(web + 'near.mp3', near0 / max(1e-9, np.abs(near0).max()) * 0.89)
    metrics = dict(id=cid, cls=cls, label=spec.get('label'), near_kw_db=round(float(near_lv), 2),
                   near=D.describe(near0), options={})
    reps = {}
    seed_base = zlib.crc32(cid.encode()) % 100000
    for oi, opt in enumerate(spec['options']):
        key = opt['key']
        r = merged_recipe(cls, opt.get('recipe'))
        waves = [make_variant(r, sources, k, seed_base + 97 * oi + 13 * k, seed_base + 7919 * (oi + 1))
                 for k in range(r['n_variants'])]
        # loudness-match the variations of a direction (the recordings differ by a few dB; the direction should not)
        lvs = [D.kweight_st(w) for w in waves]
        waves = [w * 10 ** ((np.mean(lvs) - l) / 20) for w, l in zip(waves, lvs)]
        lv = np.mean(lvs)
        peak = max(np.abs(w).max() for w in waves)
        waves = [w / peak * 10 ** (-1 / 20) for w in waves]
        lv_written = lv + 20 * np.log10(10 ** (-1 / 20) / peak)
        far_gain = float(10 ** ((near_lv - 1.5 + r.get('level_db', 0.0) - lv_written) / 20))
        for k, w in enumerate(waves, 1):
            sf.write(out + '%s_v%d.wav' % (key, k), w.astype(np.float32), RATE, subtype='PCM_16')
        # page: every variation loudness-matched (so the pick is about character, not level); the walk keeps the
        # in-game balance between close shot and distant layer
        for k, w in enumerate(waves, 1):
            g = 10 ** ((PAGE_KW_DB - D.kweight_st(w)) / 20)
            g = min(g, 10 ** (-1 / 20) / max(1e-9, np.abs(w).max()))
            write_mp3(web + '%s_v%d.mp3' % (key, k), w * g)
        y, dists = walk(entry, cls, waves, far_gain, near_ref, pattern)
        write_mp3(web + '%s_walk.mp3' % key, y, peak_norm=-1.0)
        desc = [D.describe(w) for w in waves]
        spread = [D.distance(waves[i], waves[j]) for i in range(len(waves)) for j in range(i + 1, len(waves))]
        reps[key] = waves[0]
        metrics['options'][key] = dict(name=opt.get('name'), blurb=opt.get('blurb'), far_gain=round(far_gain, 4),
                                       variants=len(waves), walk_distances_m=dists,
                                       first=desc[0], len_s=desc[0]['len_s'],
                                       ring_s=round(float(np.mean([d['ring_s'] for d in desc])), 2),
                                       centroid_hz=int(np.mean([d['centroid_hz'] for d in desc])),
                                       sub150_share=round(float(np.mean([d['sub150_share'] for d in desc])), 3),
                                       variant_spread=round(float(np.mean(spread)) if spread else 0.0, 2),
                                       recipe=r)
    keys = list(reps)
    metrics['option_distance'] = {'%s-%s' % (a, b): D.distance(reps[a], reps[b])
                                  for i, a in enumerate(keys) for b in keys[i + 1:]}
    json.dump(metrics, open(out + 'metrics.json', 'w'), indent=1, default=float)
    return metrics


def main():
    catalog = {e['id']: e for e in json.load(open(ROOT + 'catalog.json'))}
    ids = sys.argv[1:]
    if ids == ['--all']:
        ids = sorted(f[:-5] for f in os.listdir(ROOT + 'specs') if f.endswith('.json'))
    for cid in ids:
        m = render(cid, catalog)
        o = m['options']
        print('%s [%s] near %.1f dB | ' % (cid, m['cls'], m['near_kw_db']) + ' | '.join(
            '%s %s: gain %.2f ring %.1fs cen %d Hz sub %.2f spread %.2f' % (
                k, v['name'], v['far_gain'], v['ring_s'], v['centroid_hz'], v['sub150_share'], v['variant_spread'])
            for k, v in o.items()) + ' | dist ' + str(m['option_distance']))


if __name__ == '__main__':
    main()
