"""B-4 fire sound, step 3: master the 4 picked Stalinskaya (F) variations and render their far layers (offline).

  python b4_master.py  -> Saved/B4Sound/import/S_B4_Stalinskaya_<n>.wav (near), SW_Far_B4_Stalinskaya_<n>.wav (far)
                          and import.json (cue volumes, MeasuredShotLevelDb)
Same recipe as bw_master.py (Bollwerk). Near: one shared gain puts the loudest peak at -0.3 dBFS. The near cue is a
copy of S_FireWeapon_Bollwerk_Gewitter (Random of 4 x Modulator volume 1.0-1.05, cue volume 0.8), so
MeasuredShotLevelDb = power mean of the waves' 50 ms K-weighted peaks at 1.025 x 0.8.
Far: the Brummbar launch far recipe ("distant howitzer roll", SuperHeavy class), fed with the new waves; bass share
held at Stalinskaya's ~50 %. Far cue volume: far layer 1.5 dB under the close shot.
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

import b4_lab as L

B, J = L.B, L.J
sys.path.insert(0, B.ROOT + 'Source/Tools/BrummbarSound')
import bb_far  # noqa: E402
import jp_master  # noqa: E402  (mean_db)

D, R = bb_far.D, bb_far.R
IMPORT = B.ROOT + 'Saved/B4Sound/import/'
NODE_GAIN, CUE_VOLUME = 1.025, 0.8
FAR_LOW_SHARE = 0.50
NEAR_PREFIX, FAR_PREFIX = 'S_B4_Stalinskaya_', 'SW_Far_B4_Stalinskaya_'


def master_near():
    takes = [sf.read(L.OUT + 'B4_F_var%d.wav' % n, always_2d=True)[0] for n in range(1, 5)]
    gain = 10 ** (-0.3 / 20) / max(np.abs(t).max() for t in takes)
    names = []
    for n, take in enumerate(takes, 1):
        names.append(NEAR_PREFIX + str(n))
        sf.write(IMPORT + names[-1] + '.wav', take * gain, B.RATE, subtype='PCM_16')
    shots = [J.shot_db(take * gain * NODE_GAIN * CUE_VOLUME) for take in takes]
    return names, dict(gain_db=round(20 * np.log10(gain), 2), shot_levels=[round(s, 2) for s in shots],
                       measured_shot_level_db=round(jp_master.mean_db(shots), 2), cue_volume=CUE_VOLUME,
                       node_gain=NODE_GAIN)


def render_far(near_names):
    R.CLASS_PRESETS = bb_far.LAUNCH_PRESETS
    recipe = R.merged_recipe('SuperHeavy', dict(bb_far.JOBS['launch']['recipe']))
    waves = [R.make_variant(recipe, near_names, k, 7100 + 13 * k, 203123) for k in range(4)]
    waves = [B.solve_low_shelf(np.repeat(w[:, None], 2, axis=1), FAR_LOW_SHARE)[0][:, 0] for w in waves]
    levels = [D.kweight_st(w) for w in waves]
    waves = [w * 10 ** ((np.mean(levels) - level) / 20) for w, level in zip(waves, levels)]
    peak = max(np.abs(w).max() for w in waves)
    waves = [w / peak * 10 ** (-1 / 20) for w in waves]
    far_level = float(np.mean([D.kweight_st(w) for w in waves]))
    near_level = float(np.mean([D.kweight_st(D.onset_trim(D.load(s)) * NODE_GAIN * CUE_VOLUME) for s in near_names]))
    names = []
    for n, wave in enumerate(waves, 1):
        names.append(FAR_PREFIX + str(n))
        sf.write(IMPORT + names[-1] + '.wav', wave, D.RATE, subtype='PCM_16')
    shares = [B.band_shares(np.repeat(w[:, None], 2, axis=1)) for w in waves]
    return names, dict(recipe='Brummbar launch far (distant howitzer roll)',
                       far_gain=round(float(10 ** ((near_level - 1.5 - far_level) / 20)), 3),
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
