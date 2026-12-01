"""Brummbar sounds: far layers (what is heard zoomed out / far away) for the new launch and impact cues.

  python bb_far.py   -> Saved/BrummbarSound/import/SW_Far_BrummbarFire_Druckschlag_<n>.wav,
                        SW_FarImp_BrummbarImpact_Truemmer_<n>.wav and far.json (far cue volumes)
Same DSP as the long-range rollout (lr_rollout_render.make_variant, owner's pick A "distant howitzer roll" and the
faithful far impact), fed with the new waves. The old far layers were ~90 % bass like their sources: here the
synthetic sub is dropped, the boom bed is lower, a little more of the crack is kept, and a low shelf holds the share
of energy below 150 Hz at the target. Far cue volume: far layer 1.5 dB under the close shot, as in the rollout.
"""
import json
import sys

import numpy as np
import soundfile as sf

import bb_lab as B

sys.path.insert(0, B.ROOT + 'Source/Tools/LongRangeAudio')
import lr_dsp as D  # noqa: E402
import lr_imp_render as IMP  # noqa: E402  (also swaps in the impact presets)
import lr_rollout_render as R  # noqa: E402

IMPORT = B.ROOT + 'Saved/BrummbarSound/import/'
D.SRC_DIRS.insert(0, IMPORT)
IMPACT_PRESETS = dict(R.CLASS_PRESETS)

JOBS = {
    'launch': dict(
        prefix='SW_Far_BrummbarFire_Druckschlag_', low=0.55, impact=False,
        recipe=dict(keep=1.2, fade=0.8, hp=50, lp=1400, soften=5, crack=dict(gain_db=-17, hp=2200), sub=None,
                    ir=dict(t60_low=3.0, t60_high=0.9, length=4.6),
                    echoes=[[0.75, -6, 800], [1.7, -10, 600], [2.8, -15, 450]],
                    boom=dict(srcs=['75mm_Far1', '75mm_Far2', 'Explosion_Distant_BG_01', 'Explosion_Distant_BG_03'],
                              gain_db=-9, lp=700), total=5.0)),
    'impact': dict(
        prefix='SW_FarImp_BrummbarImpact_Truemmer_', low=0.60, impact=True,
        recipe=dict(keep=1.0, hp=45, lp=1300, sub=None, total=4.8,
                    boom=dict(srcs=None, gain_db=-9, lp=400, pitch=0.82, delay=0.018))),
}


def main():
    report = {}
    for kind, job in JOBS.items():
        info = json.load(open(IMPORT + kind + '.json'))
        sources = [w['asset'] for w in info['waves']]
        R.CLASS_PRESETS = IMPACT_PRESETS if job['impact'] else LAUNCH_PRESETS
        recipe = dict(job['recipe'])
        if job['impact']:
            recipe['boom'] = dict(recipe['boom'], srcs=sources)
        r = R.merged_recipe('SuperHeavy', recipe)
        waves = [R.make_variant(r, sources, k, 5100 + 13 * k, 77123) for k in range(4)]
        waves = [B.solve_low_shelf(np.repeat(w[:, None], 2, axis=1), job['low'])[0][:, 0] for w in waves]
        levels = [D.kweight_st(w) for w in waves]
        waves = [w * 10 ** ((np.mean(levels) - l) / 20) for w, l in zip(waves, levels)]
        peak = max(np.abs(w).max() for w in waves)
        waves = [w / peak * 10 ** (-1 / 20) for w in waves]
        level = float(np.mean([D.kweight_st(w) for w in waves]))
        near = float(np.mean([D.kweight_st(D.onset_trim(D.load(s)) * info['cue_volume']) for s in sources]))
        far_gain = round(float(10 ** ((near - 1.5 - level) / 20)), 3)
        names = []
        for n, wave in enumerate(waves, 1):
            names.append(job['prefix'] + str(n))
            sf.write(IMPORT + names[-1] + '.wav', wave, D.RATE, subtype='PCM_16')
        shares = [B.band_shares(np.repeat(w[:, None], 2, axis=1)) for w in waves]
        report[kind] = dict(waves=names, far_gain=far_gain, near_kw_db=round(near, 2), far_kw_db=round(level, 2),
                            low_pct=round(100 * float(np.mean([s[0] for s in shares])), 1),
                            length_s=round(len(waves[0]) / D.RATE, 2))
    with open(IMPORT + 'far.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    print(json.dumps(report, indent=1))


# lr_imp_render replaced R.CLASS_PRESETS on import; the launch presets are the module's originals.
import importlib  # noqa: E402

_saved = R.CLASS_PRESETS
LAUNCH_PRESETS = importlib.reload(R).CLASS_PRESETS
R.CLASS_PRESETS = _saved

if __name__ == '__main__':
    main()
