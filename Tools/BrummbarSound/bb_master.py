"""Brummbar sounds: master picked variations for import and work out the cue volume.

  python bb_master.py impact D:6 Truemmer 0.85          -> import/BrummbarImpact_Truemmer_<n>.wav
  python bb_master.py launch EF1,EF2,EF3 Druckschlag 0.8 -> import/BrummbarLaunch_Druckschlag_<n>.wav
(last argument = cue volume; left out, the matched volume is used)
One shared gain puts the loudest peak at -0.3 dBFS (variations stay equally loud). The cue volume makes the new cue
as loud in game (K-weighted, 400 ms) as the LOUDEST wave of the cue it replaces, cue volume and node gain included.
The old waves are almost pure bass, which K-weighting discounts, so equal K-loudness means clearly less bass energy.
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

import bb_lab as B

IMPORT = B.ROOT + 'Saved/BrummbarSound/import/'
# current cues: (waves, node gain, cue volume), from the cue dumps in Saved/LongRangeAudio
OLD = {'impact': (['BrummbarImpact_1', 'BrummbarImpact_2'], 1.05, 0.5),
       'launch': (['BrummbarLaunch_1', 'BrummbarLaunch_2', 'BrummbarLaunch_3'], 0.67, 1.0)}


def shot_level_db(data, gain=1.0):
    """MeasuredShotLevelDb as the Calibre Loudness data defines it: BS.1770 K-weighted 50 ms peak of one shot (dB),
    channel powers summed, cue gain included. Reproduces the stored value of the old cue (see main)."""
    import math
    from scipy import signal
    sr = B.RATE
    f0, g, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / sr)
    vh, vb = 10 ** (g / 20), (10 ** (g / 20)) ** 0.4996667741545416
    a0 = 1 + k / q + k * k
    b1 = [(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0]
    a1 = [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / sr)
    a0 = 1 + k / q + k * k
    a2 = [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    y = signal.lfilter([1, -2, 1], a2, signal.lfilter(b1, a1, data * gain, axis=0), axis=0)
    power = (y ** 2).sum(axis=1)
    window = int(0.05 * sr)
    sums = np.concatenate([[0.0], np.cumsum(power)])
    return float(-0.691 + 10 * np.log10(((sums[window:] - sums[:-window]) / window).max() + 1e-12))


def mean_db(levels):
    return float(10 * np.log10(np.mean([10 ** (v / 10) for v in levels])))


def main(kind, spec, name, cue_volume=None):
    """spec: '<recipe>:<count>' (BB_<Kind>_<recipe>_var<n>.wav) or 'EF1,EF2,EF3' (BB_<Kind>_<key>.wav)."""
    os.makedirs(IMPORT, exist_ok=True)
    if ':' in spec:
        key, count = spec.split(':')
        files = ['BB_%s_%s_var%d.wav' % (kind.capitalize(), key, n) for n in range(1, int(count) + 1)]
    else:
        files = ['BB_%s_%s.wav' % (kind.capitalize(), key) for key in spec.split(',')]
    takes = [sf.read(B.OUT + f, always_2d=True)[0] for f in files]
    gain = 10 ** (-0.3 / 20) / max(np.abs(t).max() for t in takes)
    waves, node_gain, old_volume = OLD[kind]
    old_levels = [B.E.loudness(B.load(w) * node_gain * old_volume) for w in waves]
    info = dict(kind=kind, source=files, gain_db=round(20 * np.log10(gain), 2),
                old_ingame_lufs=[round(v, 2) for v in old_levels],
                old_shot_level_db=round(mean_db([shot_level_db(B.load(w), node_gain * old_volume) for w in waves]), 2),
                waves=[])
    masters = []
    for n, data in enumerate(takes, 1):
        master = data * gain
        masters.append(master)
        asset = 'Brummbar%s_%s_%d' % (kind.capitalize(), name, n)
        sf.write(IMPORT + asset + '.wav', master, B.RATE, subtype='PCM_16')
        info['waves'].append(dict(asset=asset, peak_db=round(20 * np.log10(np.abs(master).max()), 2),
                                  lufs=round(B.E.loudness(master), 2), length_s=round(len(master) / B.RATE, 2)))
    mean = float(np.mean([w['lufs'] for w in info['waves']]))
    info['cue_volume_matched'] = round(10 ** ((max(old_levels) - mean) / 20), 3)
    info['cue_volume'] = cue_volume if cue_volume is not None else info['cue_volume_matched']
    info['shot_level_db'] = round(mean_db([shot_level_db(m, info['cue_volume']) for m in masters]), 2)
    with open(IMPORT + '%s.json' % kind, 'w') as handle:
        json.dump(info, handle, indent=1)
    print(json.dumps({k: v for k, v in info.items() if k != 'waves'}, indent=1))


if __name__ == '__main__':
    main(sys.argv[1].lower(), sys.argv[2], sys.argv[3], float(sys.argv[4]) if len(sys.argv) > 4 else None)
