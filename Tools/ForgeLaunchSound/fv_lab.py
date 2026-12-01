"""Soviet Forge variants: more powerful, unique launch sounds that stay clearly based on their originals.

Owner 2026-12-01: BT-7-4 Soviet (HEAT, short 76 mm), KV-1 L-11 Soviet + Siege (APCR) and SU-85 Soviet (APCR) each
get their own launch sound. Today they share the standard tanks' cues:
  BT-7-4  S_FireWeapon_Rus76_SmallBarrel  Rus_76mm_SmallBarrel_1/2wav/3wav x node 1.5 x cue 0.65
  KV-1    Cue_KV1_L11_76mm                S_KV1_L11_76mm_1-8              x node 0.96 x cue 0.75
  SU-85   S_FireWeapon_Su85               Zis_1-3                         x node 1.5 x cue 0.6
Every recipe keeps the original wave as the lead at 0 dB (pitch 0.90-0.98) and the bass share near the original's,
then adds power by direction (1 Kulak = punch, 2 Molot = weight + steel, 3 Grom = size + rolling tail) and the
round's flavour (HEAT = fire whump, APCR = supersonic snap).
Chain and levels as jp_lab.py: bb_lab.render, then each tank's takes AND its original matched to one shot level
(MeasuredShotLevelDb, which the Calibre Loudness system trims every launch cue to), so the comparison is in-game.
  python fv_lab.py              -> Saved/ForgeLaunchSound/out/<TANK>_<n>_<name>.wav, originals, A/B per tank, report.json
  python fv_lab.py KV 3 4       -> 4 variations of KV-1 direction 3 (variation 1 = the auditioned take)
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/JagdpantherSound')
import jp_lab as J  # noqa: E402

B, E, R = J.B, J.E, J.R
OUT = B.ROOT + 'Saved/ForgeLaunchSound/out/'
SEED = 76
THUMP = R('explosion_large_no_tail_0', 6)
HEAT_WHUMP = dict(name='heat', waves=['gas_large_flame_ignite_01', 'gas_large_flame_ignite_02'], gain=-4,
                  pitch=(0.60, 0.68), lp=1800)
APCR_SNAP = dict(name='apcr', waves=R('gun_semi_auto_rifle_shot_0', 8), gain=-4, pitch=(0.48, 0.55), hp=1300,
                 env=[(0, 1), (0.04, 1), (0.14, 0)])
CLANK = dict(name='clank', waves=['metal_med_impact_02', 'metal_med_impact_03'], gain=-9, pitch=(0.70, 0.78),
             hp=200, delay=(0.28, 0.34))


def hull(gain=-2):
    return dict(name='hull', waves=R('metal_drum_impact_thud_0', 8), gain=gain, pitch=(0.60, 0.68), hp=120, lp=1200,
                delay=(0.003, 0.006))


def tank(lead, lead_pitch, body, low, flavour, grom_tail, boost=0.0):
    """Three directions around one original lead wave pool; `boost` dB lifts body, thump, hull and tail (for an
    original whose own body is already full, so the extra power has to come from louder support layers)."""
    lead_layer = dict(name='lead', waves=lead, gain=0, pitch=lead_pitch, hp=40)
    return {
        '1': dict(name='Kulak', blurb='Punch: the original shot with a dense second body right behind it and a sub '
                  'punch under it. Tight and dry, hits much harder.',
                  length=2.8, low=low, low_t60=0.55, presence=1.5, drive=1.35, tame=4.0,
                  layers=[lead_layer, dict(body, gain=-1 + boost), dict(name='thump', waves=THUMP, gain=-2 + boost, pitch=(0.58, 0.66),
                                                                lp=140, env=[(0, 1), (0.14, 1), (0.35, 0)]), flavour]),
        '2': dict(name='Molot', blurb='Hammer: the original shot with the hull ringing like steel, a heavier body '
                  'and the breech clanking open. Weighty and mechanical.',
                  length=3.0, low=low, low_t60=0.6, presence=1.0, drive=1.3, tame=4.0,
                  layers=[lead_layer, dict(body, gain=-3 + boost), hull(-2 + boost), dict(CLANK), flavour,
                          dict(name='thump', waves=THUMP, gain=-3 + boost, pitch=(0.58, 0.64), lp=140,
                               env=[(0, 1), (0.14, 1), (0.35, 0)])]),
        '3': dict(name='Grom', blurb='Thunder: the original shot made bigger - a deep sub punch and a long tail '
                  'rolling away behind it. The largest of the three.',
                  length=3.6, low=min(low + 0.06, 0.9), low_t60=0.9, presence=0.5, drive=1.3, tame=3.0,
                  layers=[lead_layer, dict(body, gain=-4 + boost), flavour,
                          dict(name='thump', waves=['explosion_deep_low_1'], gain=-1 + boost, pitch=(0.80, 0.86),
                               lp=120),
                          dict(grom_tail, name='tail', gain=grom_tail['gain'] + boost)]),
    }


TANKS = {
    'BT': dict(
        label='BT-7-4 Soviet (HEAT, short 76 mm)', cue='S_FireWeapon_Rus76_SmallBarrel',
        refs=['Rus_76mm_SmallBarrel_1', 'Rus_76mm_SmallBarrel_2wav', 'Rus_76mm_SmallBarrel_3wav'], ref_gain=1.5 * 0.65,
        recipes=tank(['Rus_76mm_SmallBarrel_1', 'Rus_76mm_SmallBarrel_2wav', 'Rus_76mm_SmallBarrel_3wav'], (0.92, 0.96),
                     dict(name='body', waves=R('Medium_general_', 3), pitch=(0.86, 0.92), delay=(0.004, 0.008)),
                     0.78, dict(HEAT_WHUMP),
                     dict(waves=['Explosion_City_Fast_Small_Pure-02', 'Explosion_City_Fast_Small_Pure-03'], gain=-2,
                          pitch=(0.84, 0.90), lp=2200, delay=(0.04, 0.06), env=[(0, 0.6), (0.2, 1), (2.6, 0)]),
                     boost=3.0)),
    'KV': dict(
        label='KV-1 L-11 Soviet + Siege (APCR, 76 mm L-11)', cue='Cue_KV1_L11_76mm',
        refs=R('S_KV1_L11_76mm_', 8), ref_gain=0.96 * 0.75,
        recipes=tank(R('S_KV1_L11_76mm_', 8), (0.94, 0.98),
                     dict(name='body', waves=R('S_StuG_Hetzer_L48_', 8), pitch=(0.84, 0.90), delay=(0.003, 0.006)),
                     0.62, dict(APCR_SNAP),
                     dict(waves=R('Explosion_Distant_BG_0', 4), gain=-2, pitch=(0.90, 0.95), lp=2000,
                          delay=(0.04, 0.06), env=[(0, 0.6), (0.2, 1), (2.4, 0)]))),
    'SU': dict(
        label='SU-85 Soviet (APCR, 85 mm)', cue='S_FireWeapon_Su85',
        refs=R('Zis_', 3), ref_gain=1.5 * 0.6,
        recipes=tank(R('Zis_', 3), (0.93, 0.97),
                     dict(name='body', waves=['85_1', '85_2'], pitch=(0.92, 0.97), delay=(0.003, 0.006)),
                     0.80, dict(APCR_SNAP),
                     dict(waves=['Explosion_City_Fast_Large_FarDist-01', 'Explosion_City_Fast_Large_FarDist-02'],
                          gain=-3, pitch=(0.92, 0.96), lp=1600, delay=(0.05, 0.07), env=[(0, 0.5), (0.2, 1), (2.8, 0)]))),
}
# Owner picks 2026-12-01: BT 2 Molot, KV 3 Grom, SU 3 Grom. Variation 1 = the auditioned seed-76 take; 2-4 swap
# the lead / body / tail waves to their siblings and nudge pitches (+-2-4 %), so each shot is the same gun again.
P = lambda **kw: kw  # noqa: E731
VARIATION_PLANS = {
    ('BT', '2'): [
        P(lead=dict(wave='Rus_76mm_SmallBarrel_1', pitch=0.95), body=dict(wave='Medium_general_1', pitch=0.88),
          hull=dict(wave='metal_drum_impact_thud_05', pitch=0.64), clank=dict(wave='metal_med_impact_02', pitch=0.72,
                                                                              delay=0.31),
          heat=dict(wave='gas_large_flame_ignite_01', pitch=0.64), thump=dict(wave='explosion_large_no_tail_04',
                                                                              pitch=0.61)),
        P(lead=dict(wave='Rus_76mm_SmallBarrel_3wav', pitch=0.945), body=dict(wave='Medium_general_2', pitch=0.87),
          hull=dict(wave='metal_drum_impact_thud_07', pitch=0.60), clank=dict(wave='metal_med_impact_03', pitch=0.74,
                                                                              delay=0.33),
          heat=dict(wave='gas_large_flame_ignite_02', pitch=0.66), thump=dict(wave='explosion_large_no_tail_05',
                                                                              pitch=0.65)),
        P(lead=dict(wave='Rus_76mm_SmallBarrel_2wav', pitch=0.935), body=dict(wave='Medium_general_1', pitch=0.855),
          hull=dict(wave='metal_drum_impact_thud_02', pitch=0.66), clank=dict(wave='metal_med_impact_02', pitch=0.70,
                                                                              delay=0.29),
          heat=dict(wave='gas_large_flame_ignite_01', pitch=0.62), thump=dict(wave='explosion_large_no_tail_06',
                                                                              pitch=0.60)),
    ],
    ('KV', '3'): [
        P(lead=dict(wave='S_KV1_L11_76mm_2', pitch=0.97), body=dict(wave='S_StuG_Hetzer_L48_3', pitch=0.85),
          apcr=dict(wave='gun_semi_auto_rifle_shot_06', pitch=0.51), thump=dict(pitch=0.82),
          tail=dict(wave='Explosion_Distant_BG_01', pitch=0.93)),
        P(lead=dict(wave='S_KV1_L11_76mm_7', pitch=0.96), body=dict(wave='S_StuG_Hetzer_L48_5', pitch=0.86),
          apcr=dict(wave='gun_semi_auto_rifle_shot_01', pitch=0.49), thump=dict(pitch=0.79),
          tail=dict(wave='Explosion_Distant_BG_02', pitch=0.90)),
        P(lead=dict(wave='S_KV1_L11_76mm_3', pitch=0.975), body=dict(wave='S_StuG_Hetzer_L48_1', pitch=0.84),
          apcr=dict(wave='gun_semi_auto_rifle_shot_08', pitch=0.52), thump=dict(pitch=0.81),
          tail=dict(wave='Explosion_Distant_BG_03', pitch=0.92)),
    ],
    ('SU', '3'): [
        P(lead=dict(wave='Zis_1', pitch=0.96), body=dict(wave='85_1', pitch=0.93),
          apcr=dict(wave='gun_semi_auto_rifle_shot_05', pitch=0.50), thump=dict(pitch=0.82),
          tail=dict(wave='Explosion_City_Fast_Large_FarDist-01', pitch=0.94)),
        P(lead=dict(wave='Zis_3', pitch=0.955), body=dict(wave='85_2', pitch=0.94),
          apcr=dict(wave='gun_semi_auto_rifle_shot_07', pitch=0.51), thump=dict(pitch=0.79),
          tail=dict(wave='Explosion_City_Fast_Large_FarDist-02', pitch=0.95)),
        P(lead=dict(wave='Zis_1', pitch=0.97), body=dict(wave='85_1', pitch=0.92),
          apcr=dict(wave='gun_semi_auto_rifle_shot_02', pitch=0.49), thump=dict(pitch=0.81),
          tail=dict(wave='Explosion_City_Fast_Large_FarDist-01', pitch=0.925)),
    ],
}


def render(recipe, rng, plan=None):
    data, picks, shelf_db = B.render(recipe, rng, plan=plan)
    if recipe.get('tame'):  # take `tame` dB off the first hit only, so the body sits closer to the 50 ms shot peak
        data = E.limiter(data, ceiling=np.abs(data).max() * 10 ** (-recipe['tame'] / 20), release=0.15)
    return data, picks, shelf_db


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    B.sf.write(OUT + name, np.clip(data, -1.0, 1.0), B.RATE, subtype='PCM_16')


def build_tank(key, spec):
    raw = {n: render(r, np.random.default_rng(SEED)) for n, r in spec['recipes'].items()}
    refs = [B.load(w) * spec['ref_gain'] for w in spec['refs'][:3]]
    target = min(J.headroom_shot(x) for x, _, _ in raw.values()) + 2.0  # new takes limited <= ~2 dB; originals have room
    block = dict(label=spec['label'], cue=spec['cue'], target_shot_db=round(target, 2), candidates={}, references=[],
                 reference_ingame_shot_db=round(float(np.mean([J.shot_db(r) for r in refs])), 2))
    # Match everything to the target, then pull the whole set down (pure gain) to the lowest shot level actually
    # reached: dense takes can saturate the limiter before the target, and the set must stay equal.
    matched = {n: J.match_shot(data, target) for n, (data, _, _) in raw.items()}
    matched_refs = [J.match_shot(data, target) for data in refs]
    final = min(J.shot_db(d) for d in list(matched.values()) + matched_refs)
    matched = {n: d * 10 ** ((final - J.shot_db(d)) / 20) for n, d in matched.items()}
    matched_refs = [d * 10 ** ((final - J.shot_db(d)) / 20) for d in matched_refs]
    block['target_shot_db'] = round(final, 2)
    for n, (_, picks, shelf_db) in raw.items():
        data = matched[n]
        name = '%s_%s_%s.wav' % (key, n, spec['recipes'][n]['name'])
        write(name, data)
        block['candidates'][n] = J.entry(data, dict(file=name, name=spec['recipes'][n]['name'],
                                                    blurb=spec['recipes'][n]['blurb'], low_shelf_db=shelf_db,
                                                    picks=picks))
    for wave_name, data in zip(spec['refs'][:3], matched_refs):
        name = '%s_Original_%s.wav' % (key, wave_name)
        write(name, data)
        block['references'].append(J.entry(data, dict(file=name, name=wave_name)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    sequence = [B.sf.read(OUT + block['references'][0]['file'], always_2d=True)[0], gap]
    for n in spec['recipes']:
        sequence += [B.sf.read(OUT + block['candidates'][n]['file'], always_2d=True)[0], gap]
    write('%s_AB_original_then_1_2_3.wav' % key, np.concatenate(sequence))
    return block


def build_all():
    report = {key: build_tank(key, spec) for key, spec in TANKS.items()}
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return report


def print_block(block):
    print('== %s  target shot %.2f (original in game %.2f)' % (block['label'], block['target_shot_db'],
                                                            block['reference_ingame_shot_db']))
    rows = [('orig ' + r['name'], r) for r in block['references']] + \
           [('%s %s' % (n, c.get('name', '')), c) for n, c in block['candidates'].items()]
    for label, m in rows:
        print('  %-30s shot %6.2f body-shot %5.2f pk %6.2f t20 %4.2fs low %4.1f%% mid %4.1f%% len %.1f' % (
            label, m['shot_db'], m['lufs'] - m['shot_db'], m['peak_db'], m['t20_s'], m['low_pct'], m['mid_pct'],
            m['length_s']))


def build_variations(key, direction, count=4):
    """Variation 1 = the auditioned take; all four matched to the shot level the audition was played at."""
    with open(OUT + 'report.json') as handle:
        block = json.load(handle)[key]
    recipe, plans = TANKS[key]['recipes'][direction], VARIATION_PLANS[(key, direction)]
    # Same level path as the audition (build_tank): limit toward the tank's raw target, then pure gain down to the
    # final shot level, so variation 1 is the auditioned take and 2-4 get the same amount of limiting.
    raw_target = min(J.headroom_shot(render(r, np.random.default_rng(SEED))[0])
                     for r in TANKS[key]['recipes'].values()) + 2.0
    final = block['target_shot_db']
    out = {}
    for n in range(1, count + 1):
        rng = np.random.default_rng(SEED if n == 1 else SEED + 100 * n)
        data, picks, _ = render(recipe, rng, plan=None if n == 1 else plans[n - 2])
        data = J.match_shot(data, raw_target)
        data = data * 10 ** ((final - J.shot_db(data)) / 20)
        name = '%s_%s_var%d.wav' % (key, direction, n)
        write(name, data)
        out[name] = J.entry(data, dict(picks=picks))
    with open(OUT + 'variations_%s_%s.json' % (key, direction), 'w') as handle:
        json.dump(out, handle, indent=1)
    return dict(block, candidates=out)


if __name__ == '__main__':
    if len(sys.argv) >= 3:
        print_block(build_variations(sys.argv[1].upper(), sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 4))
    else:
        for blk in build_all().values():
            print_block(blk)
