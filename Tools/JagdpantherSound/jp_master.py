"""Jagdpanther fire sound, step 3: master the 4 picked E2 variations and render their far layers (offline).

  python jp_master.py  -> Saved/JagdpantherSound/import/S_JP_Raubtier_<n>.wav (near), SW_Far_JP_Raubtier_<n>.wav
                          (far) and import.json (cue volumes, MeasuredShotLevelDb)
Near: one shared gain puts the loudest peak at -0.3 dBFS (the four stay equally loud). The near cue is a copy of
S_FireWeapon_Flak88 (Random of 4 x node volume 1.025, cue volume 0.8), so MeasuredShotLevelDb = power mean of the
four waves' 50 ms K-weighted peaks at gain 1.025 x 0.8 - the same definition the Calibre Loudness data uses.
Far: the rollout recipe the owner picked for the 88s (Flak88 option A "Far thunder", Heavy class), fed with the new
waves, so the Jagdpanther stays recognisable when zoomed out. Far cue volume: far layer 1.5 dB under the close shot
(same rule as the rollout and bb_far.py).
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

import jp_lab as J

B = J.B
ROOT = B.ROOT
sys.path.insert(0, ROOT + 'Source/Tools/LongRangeAudio')
import lr_dsp as D  # noqa: E402
import lr_rollout_render as R  # noqa: E402

IMPORT = ROOT + 'Saved/JagdpantherSound/import/'
NODE_GAIN, CUE_VOLUME = 1.025, 0.8
FLAK88_SPEC = ROOT + 'Saved/LongRangeAudio/rollout/specs/Flak88.json'


def mean_db(levels):
    return float(10 * np.log10(np.mean([10 ** (v / 10) for v in levels])))


def master_near():
    takes = [sf.read(J.OUT + 'JP_E2_var%d.wav' % n, always_2d=True)[0] for n in range(1, 5)]
    gain = 10 ** (-0.3 / 20) / max(np.abs(t).max() for t in takes)
    names = []
    for n, take in enumerate(takes, 1):
        names.append('S_JP_Raubtier_%d' % n)
        sf.write(IMPORT + names[-1] + '.wav', take * gain, B.RATE, subtype='PCM_16')
    shots = [J.shot_db(take * gain * NODE_GAIN * CUE_VOLUME) for take in takes]
    return names, dict(gain_db=round(20 * np.log10(gain), 2), shot_levels=[round(s, 2) for s in shots],
                       measured_shot_level_db=round(mean_db(shots), 2), cue_volume=CUE_VOLUME, node_gain=NODE_GAIN)


def render_far(near_names):
    spec = json.load(open(FLAK88_SPEC))
    option = next(o for o in spec['options'] if o['key'] == 'A')
    recipe = R.merged_recipe('Heavy', option['recipe'])
    waves = [R.make_variant(recipe, near_names, k, 6100 + 13 * k, 88123) for k in range(4)]
    levels = [D.kweight_st(w) for w in waves]
    waves = [w * 10 ** ((np.mean(levels) - level) / 20) for w, level in zip(waves, levels)]
    peak = max(np.abs(w).max() for w in waves)
    waves = [w / peak * 10 ** (-1 / 20) for w in waves]
    far_level = float(np.mean([D.kweight_st(w) for w in waves]))
    near_level = float(np.mean([D.kweight_st(D.onset_trim(D.load(s)) * NODE_GAIN * CUE_VOLUME) for s in near_names]))
    names = []
    for n, wave in enumerate(waves, 1):
        names.append('SW_Far_JP_Raubtier_%d' % n)
        sf.write(IMPORT + names[-1] + '.wav', wave, D.RATE, subtype='PCM_16')
    shares = [B.band_shares(np.repeat(w[:, None], 2, axis=1)) for w in waves]
    return names, dict(option=option['name'], far_gain=round(float(10 ** ((near_level - 1.5 - far_level) / 20)), 3),
                       near_kw_db=round(near_level, 2), far_kw_db=round(far_level, 2),
                       low_pct=round(100 * float(np.mean([s[0] for s in shares])), 1),
                       length_s=round(len(waves[0]) / D.RATE, 2))


def main():
    os.makedirs(IMPORT, exist_ok=True)
    D.SRC_DIRS.insert(0, IMPORT)
    near_names, near = master_near()
    far_names, far = render_far(near_names)
    info = dict(near=dict(near, waves=near_names), far=dict(far, waves=far_names))
    with open(IMPORT + 'import.json', 'w') as handle:
        json.dump(info, handle, indent=1)
    print(json.dumps(info, indent=1))


if __name__ == '__main__':
    main()
