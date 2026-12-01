"""Calibre loudness analysis of launch cues (offline, no engine).  python lr_loudness_analyze.py

Inputs: Saved/LongRangeAudio/loudness/cues.json (lr_loudness_dump.py), rollout/inventory.json (wave path -> exported
file in rollout/src), rollout/specs/<id>.json (labels). Per wave: K-weighted momentary max (400 ms) = how loud the
shot hits, and sample peak. Per cue outcome: layers summed by power with their cue gains; per cue: weighted power mean
over outcomes, plus the cue volume. Writes loudness/analysis.json.
"""
import glob
import json
import math
import re

import numpy as np
import soundfile as sf
from scipy import signal

R = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/'


def kweight(x, sr):
    # BS.1770 pre-filter (shelf + highpass), coefficients recomputed for sr
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = math.tan(math.pi * f0 / sr)
    Vh, Vb = 10 ** (G / 20), (10 ** (G / 20)) ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a1 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    f0, Q = 38.13547087602444, 0.5003270373238773
    K = math.tan(math.pi * f0 / sr)
    a0 = 1 + K / Q + K * K
    b2 = [1, -2, 1]
    a2 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    return signal.lfilter(b2, a2, signal.lfilter(b1, a1, x, axis=0), axis=0)


_cache = {}


def wave_metrics(path):
    if path in _cache:
        return _cache[path]
    x, sr = sf.read(path, always_2d=True)
    y = kweight(x, sr)
    p = (y ** 2).sum(1)  # channel sum (L+R weights 1)
    w = int(0.4 * sr)
    if len(p) < w:
        p = np.pad(p, (0, w - len(p)))
    cs = np.concatenate([[0.0], np.cumsum(p)])
    mom = (cs[w:] - cs[:-w]) / w
    m = dict(mom_max=float(-0.691 + 10 * np.log10(mom.max() + 1e-12)),
             peak=float(20 * np.log10(np.abs(x).max() + 1e-12)),
             dur=len(x) / sr)
    _cache[path] = m
    return m


def calibre_from(cid, label):
    for s in (label or '', cid):
        m = re.search(r'(\d+(?:[.,]\d+)?)\s*(?:mm|MM|cm|CM)', s)
        if m:
            v = float(m.group(1).replace(',', '.'))
            return v * 10 if 'cm' in m.group(0).lower() else v
    m = re.match(r'(\d+)', cid)
    return float(m.group(1)) if m else None


def main():
    cues = json.load(open(R + 'loudness/cues.json'))
    inv = json.load(open(R + 'rollout/inventory.json'))
    wfile = {k: v['file'] for k, v in inv['waves'].items()}
    labels = {}
    for f in glob.glob(R + 'rollout/specs/*.json'):
        d = json.load(open(f))
        labels[d['id']] = d.get('label', '')
    out = {}
    missing = set()
    for cid, c in cues.items():
        if 'error' in c:
            continue
        pw_mom, pk = 0.0, -99.0
        for weight, layers in c['outcomes']:
            e = 0.0
            for wp, g in layers:
                f = wfile.get(wp)
                if f is None or g <= 0:
                    if g > 0:
                        missing.add(wp)
                    continue
                m = wave_metrics(R + 'rollout/src/' + f)
                e += (g ** 2) * 10 ** (m['mom_max'] / 10)
                pk = max(pk, m['peak'] + 20 * math.log10(g))
            pw_mom += weight * e
        vol_db = 20 * math.log10(max(c['volume'], 1e-6))
        src = 10 * math.log10(pw_mom + 1e-12)
        out[cid] = dict(label=labels.get(cid, ''), cls=c['cls'], calibre=calibre_from(cid, labels.get(cid)),
                        cue_volume=round(c['volume'], 3), cue_volume_db=round(vol_db, 1),
                        src_db=round(src, 1), eff_db=round(src + vol_db, 1), peak_db=round(pk + vol_db, 1),
                        sound_class=c['sound_class'], n_outcomes=len(c['outcomes']))
    json.dump(out, open(R + 'loudness/analysis.json', 'w'), indent=1)
    print('missing waves:', len(missing))
    for cid, a in sorted(out.items(), key=lambda kv: (kv[1]['calibre'] or 0)):
        print('%-26s %-11s cal=%-6s vol=%5.2f src=%6.1f eff=%6.1f  %s' % (
            cid, a['cls'], a['calibre'], a['cue_volume'], a['src_db'], a['eff_db'], a['label'][:50]))


if __name__ == '__main__':
    main()
