"""Jagdpanther Bollwerk sFH 18 150 mm (arcing artillery) fire sound: 5 directions remixed from exported project waves.

The Bollwerk fires S_BrummbarFire (Druckschlag, owner pick 2026-12-01, shared by 18 weapons). The owner wants the
Bollwerk to sound like artillery and different from that. None of these recipes leads with the Druckschlag sources
(KV-1 L-11, Flak 37, 128 mm, 122 mm) or the Jagdpanther Raubtier sources (ZiS, 100 mm, L/60).

Same chain as jp_lab.py: bb_lab.render (bass share target, short lows, presence) and shot-level matching
(MeasuredShotLevelDb, the 50 ms K-weighted peak the Calibre Loudness system trims every launch cue to). Reference =
the Druckschlag waves at the S_BrummbarFire gains (modulator ~1.0, cue volume 0.8).
  python bw_lab.py           -> Saved/BollwerkSound/out/BW_<key>_<name>.wav x5, current reference, A/B file, report.json
  python bw_lab.py C 4       -> 4 variations of recipe C (variation 1 = the auditioned take)
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/JagdpantherSound')
import jp_lab as J  # noqa: E402

B, E, R = J.B, J.E, J.R
OUT = B.ROOT + 'Saved/BollwerkSound/out/'
B.SRC_DIRS.append(B.ROOT + 'Saved/BrummbarSound/import/')
SEED = 150
THUMP = R('explosion_large_no_tail_0', 6)
GRAINS_DIRT = B.GRAINS_DIRT
REFERENCE = R('BrummbarLaunch_Druckschlag_', 3)
REFERENCE_GAIN = 1.0 * 0.8  # S_BrummbarFire: modulator volume 0.97-1.03, cue volume 0.8

RECIPES = {
    'A': dict(
        name='Feldhaubitze', blurb='Classic field howitzer: a huge, round concussive WHUMP with little crack, then '
        'the report rolling down the valley for seconds. The most "artillery battery" of the five.',
        length=4.2, low=0.55, low_t60=0.9, presence=0.5, drive=1.25,
        layers=[
            dict(name='blast', waves=['S_Fire155Howitzer_KV2_2'], gain=0, pitch=(0.78, 0.84), hp=50),
            dict(name='whump', waves=R('MedBombOnSand_', 4), gain=2, pitch=(0.70, 0.76), lp=900,
                 env=[(0, 1), (0.5, 0.8), (1.4, 0)]),
            dict(name='thump', waves=THUMP, gain=-2, pitch=(0.55, 0.60), lp=130, env=[(0, 1), (0.15, 1), (0.4, 0)]),
            dict(name='roll', waves=['Explosion_City_Slow_Medium_Modern-01', 'Explosion_City_Slow_Medium_Modern-02',
                                     'Explosion_City_Slow_Medium_Soft-03', 'Explosion_City_Slow_Medium_Soft-04'],
                 gain=5, pitch=(0.86, 0.92), lp=1000, delay=(0.08, 0.12), env=[(0, 0), (0.2, 1), (2.6, 0.6), (3.9, 0)]),
        ]),
    'B': dict(
        name='Granatenflug', blurb='Shell flight: a heavy blast, then you hear the 43 kg shell tear away up into '
        'the sky - a deep, whirring rush that fades as it climbs. Says "artillery round on its way".',
        length=4.0, low=0.50, low_t60=0.8, presence=1.0, drive=1.3,
        tame=5.0,
        layers=[
            dict(name='blast', waves=R('S_SuperHeavy_Fire_', 4), gain=0, pitch=(0.78, 0.84), hp=50),
            dict(name='thump', waves=THUMP, gain=-2, pitch=(0.56, 0.62), lp=130, env=[(0, 1), (0.15, 1), (0.4, 0)]),
            dict(name='rush', waves=R('bullet_flyby_deep_0', 4), gain=3, pitch=(0.30, 0.34), hp=90, lp=2400,
                 delay=(0.10, 0.14), env=[(0, 0.3), (0.25, 1), (0.9, 0.7), (2.4, 0)]),
            dict(name='whirr', waves=R('bullet_flyby_designed_0', 5), gain=-3, pitch=(0.42, 0.48), hp=200, lp=3000,
                 delay=(0.16, 0.22), env=[(0, 0.2), (0.3, 1), (1.6, 0)]),
            dict(name='tail', waves=R('Explosion_Distant_BG_0', 4), gain=-1, lp=1500, delay=(0.04, 0.06)),
        ]),
    'C': dict(
        name='Erdstoss', blurb='Ground shock: a hard, dry 150 mm report that shakes the ground - the hull rattles, '
        'dirt and grit rain down around the gun for a second afterwards. Heavy and physical.',
        length=3.6, low=0.48, low_t60=0.7, presence=1.0, drive=1.3,
        tame=5.0,
        layers=[
            dict(name='blast', waves=R('Medium_general_', 3), gain=0, pitch=(0.64, 0.70), hp=50),
            dict(name='body', waves=R('85_', 3), gain=0, pitch=(0.78, 0.84), delay=(0.003, 0.006)),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-2, pitch=(0.80, 0.86), lp=120),
            dict(name='rattle', waves=['metal_tin_impacts_movement_rattle_01', 'metal_tin_impacts_movement_rattle_02'],
                 gain=-2, pitch=(0.55, 0.62), hp=150, lp=3500, delay=(0.03, 0.05)),
            dict(name='dirt', scatter=dict(pool=GRAINS_DIRT, n=(14, 18), t=(0.12, 1.2), pitch=(0.7, 1.1), skew=1.4),
                 gain=-4),
            dict(name='tail', waves=['explosion_med_long_tail_01', 'explosion_med_long_tail_02'], gain=-3,
                 pitch=(0.80, 0.86), lp=2000, delay=(0.05, 0.07)),
        ]),
    'D': dict(
        name='Stummel', blurb='Short-barrel howitzer bark: a hollow, boxy "BOMF" like a giant stubby gun - '
        'lower and rounder than a tank cannon, with a heavy body underneath and a short outdoor tail.',
        length=3.4, low=0.45, low_t60=0.6, presence=1.0, drive=1.3,
        tame=5.0,
        layers=[
            dict(name='bark', waves=R('S_PzIV_F1_Stummel_', 8), gain=2, pitch=(0.58, 0.64), hp=60),
            dict(name='body', waves=['85_3'], gain=2, pitch=(0.76, 0.82), delay=(0.004, 0.008)),
            dict(name='hollow', waves=R('metal_drum_impact_thud_0', 8), gain=0, pitch=(0.42, 0.48), hp=80, lp=700),
            dict(name='thump', waves=THUMP, gain=-3, pitch=(0.56, 0.62), lp=130, env=[(0, 1), (0.15, 1), (0.4, 0)]),
            dict(name='tail', waves=R('75mm_Shot', 4), gain=-1, pitch=(0.82, 0.88), lp=2200, delay=(0.02, 0.03),
                 env=[(0, 0), (0.1, 0), (0.22, 1)]),
        ]),
    'E': dict(
        name='Gewitter', blurb='Thunderstorm: the darkest and slowest - a deep boom that turns into long rolling '
        'thunder with echoes off far hills. Felt more than heard; the gun fires from far behind the line.',
        length=4.4, low=0.62, low_t60=1.2, presence=0.0, drive=1.25,
        layers=[
            dict(name='boom', waves=R('S_T34_100_', 8), gain=0, pitch=(0.66, 0.72), hp=40),
            dict(name='thunder', waves=R('ViolentExpl_', 4), gain=0, pitch=(0.78, 0.84), lp=700,
                 delay=(0.05, 0.08), env=[(0, 0.4), (0.25, 1), (2.8, 0.6), (4.0, 0)]),
            dict(name='echo', waves=['75mm_Far1', '75mm_Far2'], gain=0, pitch=(0.84, 0.90), hp=80, lp=1200,
                 delay=(0.55, 0.70)),
            dict(name='echo2', waves=['75mm_Far1', '75mm_Far2'], gain=-5, pitch=(0.80, 0.86), hp=80, lp=900,
                 delay=(1.35, 1.55)),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-2, pitch=(0.72, 0.78), lp=110),
        ]),
}
# Variations 2-4 of the picked recipe (variation 1 = the auditioned seed-150 take). Owner picked E Gewitter
# (2026-12-01); its take: boom T34_100_5 @0.716, thunder ViolentExpl_1 @0.821 +72 ms, echo 75mm_Far2 @0.859 +597 ms,
# echo2 75mm_Far1 @0.837 +1533 ms, thump @0.743. Each variation swaps boom + thunder waves, nudges pitches and moves
# the hill echoes, so it is the same gun from a slightly different spot.
VARIATION_PLANS = {
    'E': [
        dict(boom=dict(wave='S_T34_100_2', pitch=0.70), thunder=dict(wave='ViolentExpl_3', pitch=0.81, delay=0.065),
             echo=dict(wave='75mm_Far1', pitch=0.87, delay=0.64), echo2=dict(wave='75mm_Far2', pitch=0.83, delay=1.42),
             thump=dict(pitch=0.73)),
        dict(boom=dict(wave='S_T34_100_7', pitch=0.725), thunder=dict(wave='ViolentExpl_4', pitch=0.83, delay=0.075),
             echo=dict(wave='75mm_Far2', pitch=0.85, delay=0.57), echo2=dict(wave='75mm_Far1', pitch=0.845, delay=1.60),
             thump=dict(pitch=0.76)),
        dict(boom=dict(wave='S_T34_100_3', pitch=0.705), thunder=dict(wave='ViolentExpl_2', pitch=0.80, delay=0.07),
             echo=dict(wave='75mm_Far1', pitch=0.84, delay=0.68), echo2=dict(wave='75mm_Far2', pitch=0.82, delay=1.48),
             thump=dict(pitch=0.75)),
    ],
}


def render(recipe, rng, plan=None):
    """bb_lab.render, then the optional attack tame: a fast limiter (150 ms release) takes `tame` dB off the first
    hit only, so the body sits closer to the 50 ms shot peak the game levels every launch cue by."""
    data, picks, shelf_db = B.render(recipe, rng, plan=plan)
    if recipe.get('tame'):
        data = E.limiter(data, ceiling=np.abs(data).max() * 10 ** (-recipe['tame'] / 20), release=0.15)
    return data, picks, shelf_db


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    B.sf.write(OUT + name, np.clip(data, -1.0, 1.0), B.RATE, subtype='PCM_16')


def build_candidates():
    raw = {key: render(recipe, np.random.default_rng(SEED)) for key, recipe in RECIPES.items()}
    refs = [B.load(name) * REFERENCE_GAIN for name in REFERENCE]
    target = min(J.headroom_shot(data) for data, _, _ in raw.values()) + 2.0
    report = dict(target_shot_db=round(target, 2), candidates={}, references=[],
                  reference_ingame_shot_db=round(float(np.mean([J.shot_db(r) for r in refs])), 2))
    for key, (data, picks, shelf_db) in raw.items():
        reduction = round(20 * np.log10(np.abs(data * 10 ** ((target - J.shot_db(data)) / 20)).max() / E.CEILING), 1)
        data = J.match_shot(data, target)
        name = 'BW_%s_%s.wav' % (key, RECIPES[key]['name'])
        write(name, data)
        report['candidates'][key] = J.entry(data, dict(file=name, name=RECIPES[key]['name'],
                                                       blurb=RECIPES[key]['blurb'], limiter_gr_db=max(0.0, reduction),
                                                       low_shelf_db=shelf_db, picks=picks))
    for wave_name, data in zip(REFERENCE, refs):
        data = J.match_shot(data, target)
        name = 'BW_Current_%s.wav' % wave_name
        write(name, data)
        report['references'].append(J.entry(data, dict(file=name, name=wave_name)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    sequence = [B.sf.read(OUT + report['references'][0]['file'], always_2d=True)[0], gap]
    for key in RECIPES:
        sequence += [B.sf.read(OUT + report['candidates'][key]['file'], always_2d=True)[0], gap]
    write('BW_AB_current_then_A_to_E.wav', np.concatenate(sequence))
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return report


def build_variations(key, count):
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    recipe = RECIPES[key]
    plans = VARIATION_PLANS.get(key, [])
    out = {}
    for n in range(1, count + 1):
        rng = np.random.default_rng(SEED if n == 1 else SEED + 100 * n)
        data, picks, _ = render(recipe, rng, plan=None if n == 1 else plans[n - 2])
        data = J.match_shot(data, report['target_shot_db'])
        name = 'BW_%s_var%d.wav' % (key, n)
        write(name, data)
        out[name] = J.entry(data, dict(picks=picks))
    with open(OUT + 'variations_%s.json' % key, 'w') as handle:
        json.dump(out, handle, indent=1)
    return dict(target_shot_db=report['target_shot_db'], candidates=out, references=report['references'])


if __name__ == '__main__':
    if len(sys.argv) == 1:
        J.print_report(build_candidates())
    else:
        J.print_report(build_variations(sys.argv[1].upper(), int(sys.argv[2]) if len(sys.argv) > 2 else 4))
