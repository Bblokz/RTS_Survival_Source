"""Jagdpanther 8.8 cm Pak 43/3 L/71 fire sound: 5 directions remixed from exported project waves.

The Jagdpanther (and the Pfeil variant) fires S_FireWeapon_Flak88, shared with every other 88 (S_FireFlak_1-4,
cue volume 0.8, node 1.025). None of these recipes uses those waves, so the Jagdpanther stands apart.

Reuses the Brummbar lab render chain (bb_lab.render: onset-trimmed layers -> pitch -> filters -> drive -> envelope
-> bus 38 Hz HP -> lows forced short -> low shelf solved to a target bass share -> presence shelf -> drive -> fade).
Previews are level-matched on MeasuredShotLevelDb (BS.1770 K-weighted 50 ms peak, bb_master.shot_level_db): the
in-game Calibre Loudness system trims every launch cue to its shot level, so equal shot level = the in-game balance.
  python jp_lab.py           -> Saved/JagdpantherSound/out/JP_<key>_<name>.wav x5 + current reference + report.json
  python jp_lab.py round2    -> E1-E4: E with more bass, toward the current sound (owner round 2)
  python jp_lab.py C 4       -> 4 variations of recipe C (variation 1 = the auditioned take)
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/BrummbarSound')
import bb_lab as B  # noqa: E402
import bb_master  # noqa: E402

E = B.E
R = B.R
OUT = B.ROOT + 'Saved/JagdpantherSound/out/'
SEED = 88
THUMP = R('explosion_large_no_tail_0', 6)
REFERENCE = R('S_FireFlak_', 4)
REFERENCE_GAIN = 1.025 * 0.8  # node volume x cue volume of S_FireWeapon_Flak88

RECIPES = {
    'A': dict(
        name='Peitsche', blurb='High-velocity whip: a long-barrel supersonic crack in front, a tight 76 mm body behind '
        'it, short punch, dry tail. The fastest and sharpest of the five.',
        length=3.2, low=0.38, low_t60=0.5, presence=2.0, drive=1.3,
        layers=[
            dict(name='crack', waves=R('S_PzIII_J_KwK42_L60_', 8), gain=0, pitch=(0.78, 0.84), hp=80),
            dict(name='snap', waves=R('gun_semi_auto_rifle_shot_0', 8), gain=0, pitch=(0.50, 0.56), hp=1200,
                 env=[(0, 1), (0.04, 1), (0.15, 0)]),
            dict(name='body', waves=R('Zis_', 3), gain=-1, pitch=(0.86, 0.92), delay=(0.004, 0.008),
                 env=[(0, 1), (0.6, 0.7), (2.0, 0)]),
            dict(name='thump', waves=THUMP, gain=-3, pitch=(0.62, 0.70), lp=140, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=['Explosion_City_Fast_Small_Pure-02', 'Explosion_City_Fast_Small_Pure-03'],
                 gain=-9, pitch=(0.88, 0.94), lp=3000, delay=(0.03, 0.04)),
        ]),
    'B': dict(
        name='Kasemattenhall', blurb='Fired from inside the casemate: a tight blast, the hull ringing like a steel '
        'drum, the mantlet slap, a boxy early echo and the breech clanking open. Mechanical and heavy.',
        length=3.2, low=0.40, low_t60=0.5, presence=1.0, drive=1.25,
        layers=[
            dict(name='blast', waves=R('S_KV1_L11_76mm_', 8), gain=0, pitch=(0.76, 0.82), hp=70),
            dict(name='hull', waves=R('metal_drum_impact_thud_0', 8), gain=2, pitch=(0.62, 0.70), hp=120, lp=1200,
                 delay=(0.003, 0.006)),
            dict(name='slap', waves=R('bullet_impact_metal_heavy_0', 8), gain=-3, pitch=(0.40, 0.46), hp=150,
                 lp=2500, delay=(0.005, 0.009)),
            dict(name='box', waves=R('100MM_', 3), gain=-3, pitch=(0.88, 0.92), hp=250, lp=1800,
                 delay=(0.009, 0.012), env=[(0, 1), (0.2, 0.6), (0.6, 0)]),
            dict(name='clank', waves=['metal_med_impact_02', 'metal_med_impact_03'], gain=-8, pitch=(0.66, 0.74),
                 hp=200, delay=(0.30, 0.36)),
            dict(name='tail', waves=R('75mm_Shot', 4), gain=-6, lp=2400, delay=(0.02, 0.03),
                 env=[(0, 0), (0.1, 0), (0.22, 1)]),
        ]),
    'C': dict(
        name='Mündungsbremse', blurb='Muzzle-brake blast: a bright, hard crack with gas jets ripping sideways out '
        'of the double-baffle brake, a fire whump, an 85 mm body and a heavy blast tail. Violent up front.',
        length=3.2, low=0.40, low_t60=0.5, presence=1.5, drive=1.3,
        layers=[
            dict(name='crack', waves=R('S_PzIII_Flak41_50mm_', 8), gain=-6, pitch=(0.70, 0.76), hp=90),
            dict(name='jets', waves=R('gas_leak_short_burst_0', 3), gain=-3, pitch=(0.55, 0.62), hp=250,
                 delay=(0.012, 0.018), env=[(0, 0.5), (0.05, 1), (0.16, 0.8), (0.5, 0)]),
            dict(name='whump', waves=['gas_large_flame_ignite_01', 'gas_large_flame_ignite_02'], gain=0,
                 pitch=(0.55, 0.62), lp=1500),
            dict(name='body', waves=['85_1', '85_2'], gain=2, pitch=(0.86, 0.92), delay=(0.003, 0.006)),
            dict(name='thump', waves=THUMP, gain=-4, pitch=(0.60, 0.66), lp=140, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=R('Explosion_Heavy_0', 3), gain=1, pitch=(0.84, 0.90), lp=2500,
                 delay=(0.015, 0.025), env=[(0, 0.5), (0.1, 1), (1.6, 0.5), (2.6, 0)]),
        ]),
    'D': dict(
        name='Doppelknall', blurb='Double report: the shell\'s supersonic crack snaps first, the heavy gun boom '
        'lands 50 ms behind it. Crack-BOOM, a rhythm no other gun in the game has.',
        length=3.3, low=0.40, low_t60=0.5, presence=1.5, drive=1.3,
        layers=[
            dict(name='snap', waves=R('gun_pistol_shot_0', 5), gain=-3, pitch=(0.45, 0.50), hp=700,
                 env=[(0, 1), (0.06, 1), (0.25, 0)]),
            dict(name='crack', waves=R('gun_semi_auto_rifle_shot_0', 8), gain=-4, pitch=(0.42, 0.48), hp=900),
            dict(name='boom', waves=['Kwk36_50MM_1', 'Kwk36_50MM_2'], gain=0, pitch=(0.70, 0.76),
                 delay=(0.045, 0.055)),
            dict(name='body', waves=['75mm_Shot2', '75mm_Shot4'], gain=0, pitch=(0.86, 0.90), delay=(0.05, 0.06)),
            dict(name='thump', waves=THUMP, gain=-3, pitch=(0.60, 0.66), lp=140, delay=(0.05, 0.06),
                 env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=['Explosion_City_Fast_Small_Pure-02', 'Explosion_City_Fast_Small_Pure-03'],
                 gain=-9, lp=2500, delay=(0.07, 0.08)),
        ]),
    'E': dict(
        name='Raubtier', blurb='Predator: a dark, heavy 76/100 mm roar pitched down with a crack kept on top for '
        'definition, and a long low growl rolling away. The heaviest and most menacing of the five.',
        length=3.6, low=0.46, low_t60=0.7, presence=0.5, drive=1.35,
        layers=[
            dict(name='crack', waves=R('S_PzIII_J_KwK42_L60_', 8), gain=-3, pitch=(0.85, 0.90), hp=1500),
            dict(name='body', waves=R('Zis_', 3), gain=0, pitch=(0.70, 0.75)),
            dict(name='double', waves=R('100MM_', 3), gain=-3, pitch=(0.74, 0.78), delay=(0.003, 0.006)),
            dict(name='growl', waves=R('Explosion_General_Fast_Large_Modern-0', 4), gain=-1, pitch=(0.80, 0.86),
                 lp=800, delay=(0.04, 0.06), env=[(0, 0), (0.15, 1), (2.4, 0.5), (3.3, 0)]),
            dict(name='thump', waves=THUMP, gain=-2, pitch=(0.55, 0.60), lp=120, env=[(0, 1), (0.15, 1), (0.4, 0)]),
        ]),
}
# Variations 2-4 of the picked recipe (variation 1 = the auditioned seed-88 take). Owner picked round-2 E2
# (2026-12-01); its take: crack L60_5 @0.885, body Zis_1 @0.733, double 100MM_3 @0.748 +3 ms, growl Modern-02 @0.841
# +52 ms, thump no_tail_04 @0.564. Each variation swaps every pool wave and nudges the pitches (+-2-4 %).
VARIATION_PLANS = {
    'E2': [
        dict(crack=dict(wave='S_PzIII_J_KwK42_L60_2', pitch=0.87), body=dict(wave='Zis_2', pitch=0.72),
             double=dict(wave='100MM_1', pitch=0.76), growl=dict(wave='Explosion_General_Fast_Large_Modern-01'),
             thump=dict(wave='explosion_large_no_tail_01', pitch=0.57)),
        dict(crack=dict(wave='S_PzIII_J_KwK42_L60_7', pitch=0.89), body=dict(wave='Zis_3', pitch=0.745),
             double=dict(wave='100MM_2', pitch=0.74), growl=dict(wave='Explosion_General_Fast_Large_Modern-03'),
             thump=dict(wave='explosion_large_no_tail_06', pitch=0.55)),
        dict(crack=dict(wave='S_PzIII_J_KwK42_L60_3', pitch=0.86), body=dict(wave='Zis_1', pitch=0.71),
             double=dict(wave='100MM_3', pitch=0.77), growl=dict(wave='Explosion_General_Fast_Large_Modern-04'),
             thump=dict(wave='explosion_large_no_tail_02', pitch=0.58)),
    ],
}

# Round 2 (owner 2026-12-01): "E with some more bass like the current sound". Same E take on top (same seed, the
# extra layer of E4 comes last so the earlier picks don't change); only the bass share and how long the lows ring
# move toward the current Flak 88 (76-85 % below 150 Hz, lows ringing 1.5-1.9 s).
FLAK_BASS = dict(name='flakbass', waves=R('S_FireFlak_', 4), gain=-2, pitch=(0.96, 1.0), lp=160)
ROUND2 = {
    'E1': dict(RECIPES['E'], name='Raubtier Bass 1', low=0.60, low_t60=0.9,
               blurb='E with clearly more bass (60 % below 150 Hz, E had 47 %), lows ring a little longer.'),
    'E2': dict(RECIPES['E'], name='Raubtier Bass 2', low=0.70, low_t60=1.2,
               blurb='Halfway to the current sound: 70 % bass, a longer low rumble under the roar.'),
    'E3': dict(RECIPES['E'], name='Raubtier Bass 3', low=0.80, low_t60=1.6,
               blurb='As bassy as the current Flak 88 (80 %), with lows ringing as long as it does.'),
    'E4': dict(RECIPES['E'], name='Raubtier Flak-Bass', low=0.70, low_t60=1.2,
               layers=RECIPES['E']['layers'] + [FLAK_BASS],
               blurb='E2 plus the current Flak 88\'s own low end underneath (its waves low-passed at 160 Hz): '
               'the familiar 88 weight under the new roar.'),
}


def build_round2():
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    target = report['target_shot_db']
    entries = {}
    for key, recipe in ROUND2.items():
        data, picks, shelf_db = B.render(recipe, np.random.default_rng(SEED))
        reduction = round(20 * np.log10(np.abs(data * 10 ** ((target - shot_db(data)) / 20)).max() / E.CEILING), 1)
        data = match_shot(data, target)
        name = 'JP_%s_%s.wav' % (key, recipe['name'].replace(' ', '_'))
        write(name, data)
        entries[key] = entry(data, dict(file=name, name=recipe['name'], blurb=recipe['blurb'],
                                        limiter_gr_db=max(0.0, reduction), low_shelf_db=shelf_db, picks=picks))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    files = [report['references'][0]['file'], report['candidates']['E']['file']] + [e['file'] for e in entries.values()]
    sequence = []
    for file in files:
        sequence += [B.sf.read(OUT + file, always_2d=True)[0], gap]
    write('JP_AB_round2_current_E_then_E1_to_E4.wav', np.concatenate(sequence))
    report['round2'] = dict(target_shot_db=target, candidates=entries)
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return dict(target_shot_db=target, candidates=dict(E=report['candidates']['E'], **entries),
                references=report['references'])


def shot_db(data):
    return bb_master.shot_level_db(data)


def headroom_shot(data):
    """Shot level this take reaches when its raw peak sits on the -1 dBFS ceiling (no limiting)."""
    return shot_db(data) + 20 * np.log10(E.CEILING / (np.abs(data).max() + 1e-12))


def match_shot(data, target):
    """Gain to the target shot level, then the look-ahead limiter; re-aimed because limiting costs a little."""
    data = data * 10 ** ((target - shot_db(data)) / 20.0)
    for _ in range(6):
        data = data * 10 ** ((target - shot_db(E.limiter(data))) / 20.0)
    return E.limiter(data)


def entry(data, extra):
    return dict(B.metrics(data), shot_db=round(shot_db(data), 2), envelope=B.envelope_points(data), **extra)


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    B.sf.write(OUT + name, np.clip(data, -1.0, 1.0), B.RATE, subtype='PCM_16')


def build_candidates():
    raw = {key: B.render(recipe, np.random.default_rng(SEED)) for key, recipe in RECIPES.items()}
    refs = [B.load(name) * REFERENCE_GAIN for name in REFERENCE]
    # One shot level for all: 2 dB above what the peakiest take reaches unlimited (nobody limited more than ~2 dB).
    target = min(headroom_shot(data) for data, _, _ in raw.values()) + 2.0
    report = dict(target_shot_db=round(target, 2), candidates={}, references=[],
                  reference_ingame_shot_db=round(float(np.mean([shot_db(r) for r in refs])), 2))
    for key, (data, picks, shelf_db) in raw.items():
        reduction = round(20 * np.log10(np.abs(data * 10 ** ((target - shot_db(data)) / 20)).max()
                                        / E.CEILING), 1)
        data = match_shot(data, target)
        name = 'JP_%s_%s.wav' % (key, RECIPES[key]['name'].replace('ü', 'ue'))
        write(name, data)
        report['candidates'][key] = entry(data, dict(file=name, name=RECIPES[key]['name'], blurb=RECIPES[key]['blurb'],
                                                     limiter_gr_db=max(0.0, reduction), low_shelf_db=shelf_db,
                                                     picks=picks))
    for wave_name, data in zip(REFERENCE, refs):
        data = match_shot(data, target)
        name = 'JP_Current_%s.wav' % wave_name
        write(name, data)
        report['references'].append(entry(data, dict(file=name, name=wave_name)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    sequence = [B.sf.read(OUT + report['references'][0]['file'], always_2d=True)[0], gap]
    for key in RECIPES:
        sequence += [B.sf.read(OUT + report['candidates'][key]['file'], always_2d=True)[0], gap]
    write('JP_AB_current_then_A_to_E.wav', np.concatenate(sequence))
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return report


def build_variations(key, count):
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    if key in RECIPES:
        recipe, picked = RECIPES[key], report['candidates'][key]
    else:  # a round-2 key (ROUND2 is defined further down; looked up at call time)
        recipe, picked = ROUND2[key], report['round2']['candidates'][key]
    plans = VARIATION_PLANS.get(key, [])
    out = {}
    for n in range(1, count + 1):
        if n == 1:
            data, picks, _ = B.render(recipe, np.random.default_rng(SEED))
        else:
            data, picks, _ = B.render(recipe, np.random.default_rng(SEED + 100 * n), plan=plans[n - 2])
        data = match_shot(data, report['target_shot_db'])
        name = 'JP_%s_var%d.wav' % (key, n)
        write(name, data)
        out[name] = entry(data, dict(picks=picks))
    with open(OUT + 'variations_%s.json' % key, 'w') as handle:
        json.dump(out, handle, indent=1)
    return {'target_shot_db': report['target_shot_db'], 'candidates': out, 'references': report['references'],
            'auditioned': picked['picks']}


def print_report(report):
    print('target shot level %.2f dB   current in-game shot level %.2f dB' % (
        report['target_shot_db'], report.get('reference_ingame_shot_db', float('nan'))))
    rows = [('cur ' + r['name'], r) for r in report['references']]
    rows += [('%s %s' % (key, c.get('name', '')), c) for key, c in report['candidates'].items()]
    for label, m in rows:
        print('%-26s shot %6.2f pk %6.2f on %5.1fms t20 %4.2fs L %6.2f low %4.1f%% mid %4.1f%% GR %s shelf %s len %.1f' % (
            label, m['shot_db'], m['peak_db'], m['onset_ms'], m['t20_s'], m['lufs'], m['low_pct'], m['mid_pct'],
            m.get('limiter_gr_db', '-'), m.get('low_shelf_db', '-'), m['length_s']))


if __name__ == '__main__':
    if len(sys.argv) == 1:
        print_report(build_candidates())
    elif sys.argv[1] == 'round2':
        print_report(build_round2())
    else:
        print_report(build_variations(sys.argv[1].upper(), int(sys.argv[2]) if len(sys.argv) > 2 else 4))
