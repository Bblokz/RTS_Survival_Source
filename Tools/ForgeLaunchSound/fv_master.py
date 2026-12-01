"""Forge launch sounds, step 3: master the picked variations and render their far layers (offline).

  python fv_master.py  -> Saved/ForgeLaunchSound/import/<TANK>/S_Forge_<Tank>_<n>.wav, SW_Far_Forge_<Tank>_<n>.wav and
                          import.json (per tank: MeasuredShotLevelDb, far cue volume, source cue + far recipe)
Near: one shared gain per tank puts its loudest peak at -0.3 dBFS. The near cue will be a copy of
S_FireWeapon_Jagdpanther_Raubtier (Random of 4 x Modulator volume 1.0-1.05, cue volume 0.8), so
MeasuredShotLevelDb = power mean of the waves' 50 ms K-weighted peaks at 1.025 x 0.8.
Far: the rollout far recipe the owner picked for each ORIGINAL cue (Rus76_SmallBarrel A, KV1_L11_76mm A, Su85 C,
Medium class), fed with the new waves, so each tank keeps its own far character. Far volume: 1.5 dB under the near.
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

import fv_lab as F

B, J = F.B, F.J
sys.path.insert(0, B.ROOT + 'Source/Tools/LongRangeAudio')
sys.path.insert(0, B.ROOT + 'Source/Tools/JagdpantherSound')
import lr_dsp as D  # noqa: E402
import lr_rollout_render as R  # noqa: E402
import jp_master  # noqa: E402  (mean_db)

IMPORT = B.ROOT + 'Saved/ForgeLaunchSound/import/'
ROLLOUT = B.ROOT + 'Saved/LongRangeAudio/rollout/'
NODE_GAIN, CUE_VOLUME = 1.025, 0.8
# tank key -> (picked direction, asset stem, original cue id in the rollout, weapon name the behaviour filters on)
PICKS = {
    'BT': ('2', 'BT74_Molot', 'Rus76_SmallBarrel', 'KT_28_76MM_BT'),
    'KV': ('3', 'KV1L11_Grom', 'KV1_L11_76mm', 'L_11_76MM'),
    'SU': ('3', 'SU85_Grom', 'Su85', 'D_5S_85MM_SU85'),
}


def master_tank(key):
    direction, stem, rollout_id, weapon = PICKS[key]
    folder = IMPORT + key + '/'
    os.makedirs(folder, exist_ok=True)
    takes = [sf.read(F.OUT + '%s_%s_var%d.wav' % (key, direction, n), always_2d=True)[0] for n in range(1, 5)]
    gain = 10 ** (-0.3 / 20) / max(np.abs(t).max() for t in takes)
    near_names = []
    for n, take in enumerate(takes, 1):
        near_names.append('S_Forge_%s_%d' % (stem, n))
        sf.write(folder + near_names[-1] + '.wav', take * gain, B.RATE, subtype='PCM_16')
    shots = [J.shot_db(take * gain * NODE_GAIN * CUE_VOLUME) for take in takes]

    D.SRC_DIRS.insert(0, folder)
    spec = json.load(open(ROLLOUT + 'specs/%s.json' % rollout_id))
    pick = json.load(open(ROLLOUT + 'picks.json'))['picks'][rollout_id]['pick']
    option = next(o for o in spec['options'] if o['key'] == pick)
    recipe = R.merged_recipe('Medium', option['recipe'])
    far = [R.make_variant(recipe, near_names, k, 8100 + 13 * k + len(stem), 76123) for k in range(4)]
    levels = [D.kweight_st(w) for w in far]
    far = [w * 10 ** ((np.mean(levels) - level) / 20) for w, level in zip(far, levels)]
    peak = max(np.abs(w).max() for w in far)
    far = [w / peak * 10 ** (-1 / 20) for w in far]
    far_level = float(np.mean([D.kweight_st(w) for w in far]))
    near_level = float(np.mean([D.kweight_st(D.onset_trim(D.load(s)) * NODE_GAIN * CUE_VOLUME) for s in near_names]))
    far_names = []
    for n, wave in enumerate(far, 1):
        far_names.append('SW_Far_Forge_%s_%d' % (stem, n))
        sf.write(folder + far_names[-1] + '.wav', wave, D.RATE, subtype='PCM_16')
    shares = [B.band_shares(np.repeat(w[:, None], 2, axis=1)) for w in far]
    return dict(direction=direction, stem=stem, rollout_id=rollout_id, weapon_name=weapon,
                near=dict(waves=near_names, gain_db=round(20 * np.log10(gain), 2),
                          shot_levels=[round(s, 2) for s in shots],
                          measured_shot_level_db=round(jp_master.mean_db(shots), 2), cue_volume=CUE_VOLUME,
                          node_gain=NODE_GAIN),
                far=dict(waves=far_names, recipe='%s option %s (%s)' % (rollout_id, pick, option['name']),
                         far_gain=round(float(10 ** ((near_level - 1.5 - far_level) / 20)), 3),
                         near_kw_db=round(near_level, 2), far_kw_db=round(far_level, 2),
                         low_pct=round(100 * float(np.mean([s[0] for s in shares])), 1),
                         length_s=round(len(far[0]) / D.RATE, 2)))


def main():
    info = {key: master_tank(key) for key in PICKS}
    with open(IMPORT + 'import.json', 'w') as handle:
        json.dump(info, handle, indent=1)
    for key, tank in info.items():
        print(key, tank['stem'], 'shot', tank['near']['measured_shot_level_db'], '| far', tank['far']['recipe'],
              'gain', tank['far']['far_gain'], 'low', tank['far']['low_pct'], 'len', tank['far']['length_s'])


if __name__ == '__main__':
    main()
