"""B-4 203 mm howitzer fire sound: 6 directions remixed from exported project waves.

Owner (2026-12-03): the B-4 "does not sound powerful enough", wants a special artillery sound, 6 examples, very powerful.
Today the B-4 team weapon (BP_TW_B4) fires S_BrummbarFire (Druckschlag, shared by 18 weapons) and the B-4 gun pits
(RTS_BP_EmbTurret_B4Pit / _Concrete) fire Cue_Morser_Mortar (s_Morser_1-3, ~90 % energy below 150 Hz).

Why it can't just be louder: Calibre Loudness levels every launch cue by its 50 ms shot peak and the calibre boost
stops at 152 mm, so in game the 203 mm shot peak lands where every 150 mm shot peak lands. The power has to come from
what follows the peak: a long, dense body in the 150 Hz - 1.5 kHz range (heard on every speaker), not more sub bass.
So every recipe runs through `compress` (bus compressor) and long mid-range sustain, and the page ranks them on
weight (loudest 3 s loudness minus shot level) at the same shot level. At the hit itself (400 ms) nothing beats the
current sound: the gain is all sustain.

None of these recipes leads with the Druckschlag sources (KV-1 L-11, Flak 37, 128 mm, 122 mm, 320 mm rocket) or the
Bollwerk Gewitter sources (T-34-100, ViolentExpl, 75mm_Far).

Same chain as bw_lab.py / jp_lab.py: bb_lab.render + shot-level matching.
  python b4_lab.py          -> Saved/B4Sound/out/B4_<key>_<name>.wav x6, references, A/B file, report.json
  python b4_lab.py C 4      -> 4 variations of recipe C (variation 1 = the auditioned take)
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/JagdpantherSound')
import jp_lab as J  # noqa: E402

B, E, R = J.B, J.E, J.R
OUT = B.ROOT + 'Saved/B4Sound/out/'
B.SRC_DIRS += [B.ROOT + 'Saved/BrummbarSound/import/', B.ROOT + 'Saved/BollwerkSound/import/']
SEED = 203
ENV_SECONDS = 5.0
# One shot level for every clip (the in-game Calibre Loudness balance); low enough that no clip hits the -1 dB
# ceiling limiter hard, so all of them really reach it.
TARGET_SHOT_DB = -6.5

GRAINS_DIRT = B.GRAINS_DIRT
GRAINS_GRAVEL = B.GRAINS_GRAVEL
SUPER = R('S_SuperHeavy_Fire_', 4)

RECIPES = {
    'A': dict(
        name='Kuvalda', blurb='Sledgehammer. A hard crack, then 35 ms later the whole 203 mm charge blooms '
        'out behind it: two heavy blasts stacked, a deep punch and a wide, long roar. The heaviest of the six.',
        length=4.8, low=0.52, low_t60=1.0, presence=1.0, drive=1.3,
        layers=[
            dict(name='crack', waves=R('S_PzIII_Flak41_Recorded_', 8), gain=-2, pitch=(0.50, 0.55), hp=300,
                 env=[(0, 1), (0.07, 1), (0.25, 0)]),
            dict(name='bloom', waves=R('Explosion_Heavy_0', 3), gain=0, pitch=(0.70, 0.75), hp=45, delay=(0.032, 0.038),
                 env=[(0, 1), (1.8, 1), (2.8, 0)]),
            dict(name='bloom2', waves=['SturmTigerFIre'], gain=-1, pitch=(0.80, 0.85), hp=60, delay=(0.034, 0.040),
                 env=[(0, 1), (2.2, 0.8), (3.6, 0)]),
            dict(name='punch', waves=['cinematic_deep_boom_impact_01'], gain=-3, pitch=(0.95, 1.0), lp=130,
                 delay=(0.030, 0.036), env=[(0, 1), (0.25, 1), (0.6, 0)]),
            dict(name='roar', waves=['Explosion_City_Slow_Large_Pure-01', 'Explosion_City_Slow_Large_Pure-02',
                                     'Explosion_City_Slow_Large_Pure-03', 'Explosion_City_Slow_Large_Pure-04'],
                 gain=0, pitch=(0.88, 0.94), hp=120, lp=2200, delay=(0.05, 0.07),
                 env=[(0, 0.6), (0.2, 1), (2.6, 0.6), (4.4, 0)]),
        ]),
    'B': dict(
        name='Raskat', blurb='Thunder peal. A huge flat bang, then the report slaps back off the terrain three '
        'times and keeps rolling in the mids for seconds, like a thunderclap right overhead. The widest and longest.',
        length=5.0, low=0.50, low_t60=0.9, presence=1.0, drive=1.25,
        layers=[
            dict(name='bang', waves=['SW_cannon21'], gain=0, pitch=(0.76, 0.80), hp=55,
                 env=[(0, 1), (1.2, 1), (2.0, 0)]),
            dict(name='body', waves=R('explosion_large_0', 9), gain=-1, pitch=(0.66, 0.72), hp=60,
                 delay=(0.003, 0.006)),
            dict(name='slap1', waves=R('SuperHeavy_', 3), gain=1, pitch=(0.84, 0.88), hp=220, lp=2200,
                 delay=(0.20, 0.24), env=[(0, 1), (0.6, 0.5), (1.4, 0)]),
            dict(name='slap2', waves=R('SuperHeavy_', 3), gain=-2, pitch=(0.80, 0.84), hp=260, lp=1600,
                 delay=(0.52, 0.60), env=[(0, 1), (1.2, 0)]),
            dict(name='slap3', waves=R('SuperHeavy_', 3), gain=-6, pitch=(0.78, 0.82), hp=300, lp=1100,
                 delay=(1.05, 1.20), env=[(0, 1), (1.2, 0)]),
            dict(name='roll', waves=['Explosion_City_Fast_Large_Distorted-01', 'Explosion_City_Fast_Large_Distorted-02',
                                     'Explosion_City_Fast_Large_Distorted-03'],
                 gain=-2, pitch=(0.78, 0.84), hp=150, lp=1500, delay=(0.10, 0.14),
                 env=[(0, 0.3), (0.35, 1), (2.6, 0.6), (4.4, 0)]),
        ]),
    'C': dict(
        name='Lafet', blurb='The carriage. A massive blast, then you hear the 17-tonne gun itself: the barrel '
        'grinding back on its recoil slide, the tracked carriage groaning, a heavy steel clunk as it runs out again '
        'and the breech block slamming. Physical and mechanical.',
        length=4.6, low=0.50, low_t60=0.9, presence=1.0, drive=1.3,
        layers=[
            dict(name='blast', waves=SUPER, gain=0, pitch=(0.74, 0.78), hp=50, env=[(0, 1), (1.6, 1), (3.4, 0)]),
            dict(name='body', waves=['DT_Heavy'], gain=-1, pitch=(0.70, 0.74), hp=70, delay=(0.003, 0.006)),
            dict(name='recoil', waves=R('metal_scrape_deep_grind_squeak_0', 7), gain=-1, pitch=(0.42, 0.48),
                 hp=90, lp=2500, delay=(0.05, 0.07), env=[(0, 1), (0.5, 0.8), (1.1, 0)]),
            dict(name='groan', waves=R('metal_low_creaking_ship_structure_0', 9), gain=-3,
                 pitch=(0.55, 0.62), hp=120, lp=2000, delay=(0.12, 0.16), env=[(0, 1), (1.2, 0.6), (2.0, 0)]),
            dict(name='runout', waves=['HeavyDrop03', 'HeavyDrop04', 'HeavyDrop05'], gain=-5, pitch=(0.48, 0.54),
                 lp=2500, delay=(0.95, 1.05), env=[(0, 1), (0.5, 0.6), (1.3, 0)]),
            dict(name='breech', waves=['BM203_ShellOnGround'], gain=-7, pitch=(0.62, 0.66), hp=200,
                 delay=(1.70, 1.80)),
            dict(name='dirt', scatter=dict(pool=GRAINS_DIRT, n=(12, 16), t=(0.15, 1.4), pitch=(0.6, 1.0), skew=1.4),
                 gain=-7),
            dict(name='roll', waves=['Explosion_General_Slow_Large_FarDist-02', 'Explosion_General_Slow_Large_FarDist-03',
                                     'Explosion_General_Slow_Large_FarDist-04'],
                 gain=-7, pitch=(0.88, 0.94), hp=120, lp=1500, delay=(0.08, 0.10),
                 env=[(0, 0.3), (0.4, 1), (2.4, 0.5), (4.2, 0)]),
        ]),
    'D': dict(
        name='Davlenie', blurb='Overpressure. A saturated, distorted pressure wave that hits like a wall: a dull '
        'fireball whoomp, a rush of air and dust blown outwards, grit raining down. The rawest and most violent.',
        length=4.4, low=0.52, low_t60=0.9, presence=0.5, drive=1.6,
        layers=[
            dict(name='wall', waves=['Explosion_General_Fast_Large_Distorted-01',
                                     'Explosion_General_Fast_Large_Distorted-02',
                                     'Explosion_General_Fast_Large_Distorted-03',
                                     'Explosion_General_Fast_Large_Distorted-04'],
                 gain=0, pitch=(0.80, 0.86), hp=60, drive=2.2, env=[(0, 1), (2.2, 0.85), (4.1, 0)]),
            dict(name='blast', waves=['SturmTigerFIre'], gain=-1, pitch=(0.72, 0.76), hp=70, drive=1.8,
                 env=[(0, 1), (1.0, 1), (1.8, 0)]),
            dict(name='whoomp', waves=['gas_large_flame_ignite_01', 'gas_large_flame_ignite_02'], gain=-1,
                 pitch=(0.42, 0.48), lp=1200, delay=(0.004, 0.008)),
            dict(name='rush', waves=['gas_leak_long_burst_01'], gain=-1, pitch=(0.50, 0.55), hp=250, lp=4000,
                 delay=(0.02, 0.04), env=[(0, 0.4), (0.08, 1), (0.7, 0.4), (1.6, 0)]),
            dict(name='grit', scatter=dict(pool=GRAINS_GRAVEL + GRAINS_DIRT, n=(26, 32), t=(0.25, 1.8),
                                           pitch=(0.7, 1.2), skew=1.5), gain=-3, hp=250),
            dict(name='tail', waves=R('Explosion_City_Slow_Large_Modern-0', 4), gain=-4, pitch=(0.84, 0.90), hp=120,
                 lp=1600, drive=1.6, delay=(0.05, 0.07), env=[(0, 0.5), (0.25, 1), (2.4, 0.5), (3.9, 0)]),
        ]),
    'E': dict(
        name='Snaryad', blurb='The shell leaves. A heavy blast, and then the 100 kg shell is heard tearing away '
        'up into the sky: a deep ripping rush and a falling whine that fade as it climbs. Says "huge round incoming".',
        length=4.8, low=0.50, low_t60=0.9, presence=1.0, drive=1.3,
        layers=[
            dict(name='blast', waves=SUPER, gain=0, pitch=(0.70, 0.74), hp=50, env=[(0, 1), (1.2, 1), (3.2, 0)]),
            dict(name='bark', waves=['120Mortar', '120Mortar_2', '120Mortar_3'], gain=-2, pitch=(0.66, 0.72),
                 hp=80, delay=(0.002, 0.005)),
            dict(name='tear', waves=['SturmTigerRocketFlight'], gain=-2, pitch=(0.70, 0.75), hp=180, lp=3000,
                 delay=(0.10, 0.14), env=[(0, 0.2), (0.3, 1), (1.4, 0.5), (4.3, 0)]),
            dict(name='rush', waves=R('bullet_flyby_deep_0', 4), gain=-3, pitch=(0.26, 0.30), hp=100, lp=2200,
                 delay=(0.14, 0.18), env=[(0, 0.3), (0.3, 1), (1.0, 0.6), (3.8, 0)]),
            dict(name='whine', waves=['BombLaunch1', 'BombLaunch2', 'BombLaunch3'], gain=-14, pitch=(0.42, 0.46),
                 hp=300, lp=3000, delay=(0.25, 0.30), env=[(0, 0), (0.3, 1), (1.6, 0.5), (3.0, 0)]),
            dict(name='tail', waves=R('Explosion_Distant_BGv2_0', 4), gain=-3, lp=1500, delay=(0.04, 0.06)),
        ]),
    'F': dict(
        name='Stalinskaya', blurb='The real gun, reinforced. Built on the B-4 recording that already sits in the '
        'project (never used), with a super-heavy blast and a hard crack layered into it and a long roll behind. '
        'The most authentic-sounding of the six.',
        length=4.6, low=0.50, low_t60=1.0, presence=1.5, drive=1.3,
        layers=[
            dict(name='core', waves=['BM203_FireWeapon'], gain=0, pitch=(0.92, 0.96), hp=45),
            dict(name='weight', waves=SUPER, gain=-2, pitch=(0.76, 0.80), hp=60, lp=1500, delay=(0.002, 0.004),
                 env=[(0, 1), (1.4, 1), (2.4, 0)]),
            dict(name='crack', waves=R('gun_tank_cannon_turret_shot_0', 4), gain=-4, pitch=(0.66, 0.72), hp=400,
                 env=[(0, 1), (0.08, 1), (0.3, 0)]),
            dict(name='punch', waves=['cinematic_deep_boom_impact_01'], gain=-5, lp=120,
                 env=[(0, 1), (0.2, 1), (0.5, 0)]),
            dict(name='roll', waves=['Explosion_General_Slow_Large_MedDist-01', 'Explosion_General_Slow_Large_MedDist-02'],
                 gain=-2, pitch=(0.86, 0.92), hp=130, lp=1800, delay=(0.06, 0.09),
                 env=[(0, 0.4), (0.3, 1), (2.6, 0.5), (4.2, 0)]),
        ]),
}
# Reference = what the B-4 plays today, plus the Bollwerk's 150 mm (to hear "bigger than the 150").
REFERENCES = [
    ('Current B-4 team weapon (S_BrummbarFire, Druckschlag)', 'BrummbarLaunch_Druckschlag_1'),
    ('Current B-4 gun pit (Cue_Morser_Mortar)', 's_Morser_1'),
    ('Bollwerk 150 mm (Gewitter)', 'S_BW_Gewitter_1'),
]
# Variations 2-4 of the picked recipe (variation 1 = the auditioned seed-203 take). Owner picked F Stalinskaya
# (2026-12-03); its take: core BM203_FireWeapon @0.951, weight S_SuperHeavy_Fire_2 @0.773 +3.7 ms, crack
# gun_tank_cannon_turret_shot_01 @0.686, punch @1.0, roll MedDist-02 @0.872 +89 ms. The core is one recording, so
# each variation nudges its pitch (+-1.5 %) and swaps the weight, crack and roll waves.
VARIATION_PLANS = {
    'F': [
        dict(core=dict(pitch=0.936), weight=dict(wave='S_SuperHeavy_Fire_3', pitch=0.765, delay=0.003),
             crack=dict(wave='gun_tank_cannon_turret_shot_02', pitch=0.70), punch=dict(pitch=0.97),
             roll=dict(wave='Explosion_General_Slow_Large_MedDist-01', pitch=0.89, delay=0.075)),
        dict(core=dict(pitch=0.962), weight=dict(wave='S_SuperHeavy_Fire_4', pitch=0.785, delay=0.0025),
             crack=dict(wave='gun_tank_cannon_turret_shot_03', pitch=0.675), punch=dict(pitch=0.985),
             roll=dict(wave='Explosion_General_Slow_Large_MedDist-02', pitch=0.90, delay=0.07)),
        dict(core=dict(pitch=0.943), weight=dict(wave='S_SuperHeavy_Fire_2', pitch=0.758, delay=0.0035),
             crack=dict(wave='gun_tank_cannon_turret_shot_04', pitch=0.712), punch=dict(pitch=1.0),
             roll=dict(wave='Explosion_General_Slow_Large_MedDist-01', pitch=0.865, delay=0.082)),
    ],
}


def compress(data, threshold_db=-14.0, ratio=4.0, rms_ms=15.0, attack=0.003, release=0.3):
    """Bus compressor (15 ms RMS detector, threshold relative to the loudest moment): pulls the first hit down
    and lets the body come up after match_shot, so more of the sound carries weight at the same in-game shot level.
    A sample-peak limiter (bw_lab's `tame`) does not do this: the shot level is a 50 ms K-weighted measure."""
    power = (data ** 2).mean(axis=1)
    width = int(rms_ms / 1000.0 * B.RATE)
    level_db = 10 * np.log10(np.convolve(power, np.ones(width) / width, 'same') + 1e-20)
    reduction = np.minimum(0.0, (level_db.max() + threshold_db - level_db) * (1 - 1 / ratio))
    a, r = np.exp(-1 / (attack * B.RATE)), np.exp(-1 / (release * B.RATE))
    smooth = np.zeros_like(reduction)
    state = 0.0
    for i, value in enumerate(reduction):
        coeff = a if value < state else r
        state = coeff * state + (1 - coeff) * value
        smooth[i] = state
    return data * (10 ** (smooth / 20))[:, None]


def render(recipe, rng, plan=None):
    data, picks, shelf_db = B.render(recipe, rng, plan=plan)
    return compress(data), picks, shelf_db


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    B.sf.write(OUT + name, np.clip(data, -1.0, 1.0), B.RATE, subtype='PCM_16')


def entry(data, extra):
    out = J.entry(data, extra)
    out['envelope'] = B.envelope_points(data, seconds=ENV_SECONDS)
    out['body_minus_shot_db'] = round(out['lufs'] - out['shot_db'], 2)
    # Weight: loudness over the loudest 3 s window minus the shot level. The game evens out shot levels, so this is
    # how much sound each shot carries after its peak in game.
    out['weight_db'] = round(E.loudness(data, 3.0) - out['shot_db'], 2)
    return out


def build_candidates():
    raw = {key: render(recipe, np.random.default_rng(SEED)) for key, recipe in RECIPES.items()}
    target = TARGET_SHOT_DB
    report = dict(target_shot_db=round(target, 2), candidates={}, references=[])
    for key, (data, picks, shelf_db) in raw.items():
        reduction = round(20 * np.log10(np.abs(data * 10 ** ((target - J.shot_db(data)) / 20)).max() / E.CEILING), 1)
        data = J.match_shot(data, target)
        name = 'B4_%s_%s.wav' % (key, RECIPES[key]['name'])
        write(name, data)
        report['candidates'][key] = entry(data, dict(file=name, name=RECIPES[key]['name'], blurb=RECIPES[key]['blurb'],
                                                     limiter_gr_db=max(0.0, reduction), low_shelf_db=shelf_db,
                                                     picks=picks))
    for label, wave_name in REFERENCES:
        data = J.match_shot(B.load(wave_name), target)
        name = 'B4_Ref_%s.wav' % wave_name
        write(name, data)
        report['references'].append(entry(data, dict(file=name, name=label)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    sequence = [B.sf.read(OUT + report['references'][0]['file'], always_2d=True)[0], gap]
    for key in RECIPES:
        sequence += [B.sf.read(OUT + report['candidates'][key]['file'], always_2d=True)[0], gap]
    write('B4_AB_current_then_A_to_F.wav', np.concatenate(sequence))
    with open(OUT + 'report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return report


def print_report(report):
    J.print_report(report)
    for label, m in [(r['name'][:26], r) for r in report['references']] + \
                    [(k + ' ' + c.get('name', ''), c) for k, c in report['candidates'].items()]:
        print('%-28s body-shot %5.2f dB   weight (3 s) %5.2f dB' % (label, m['body_minus_shot_db'], m['weight_db']))


def build_variations(key, count):
    with open(OUT + 'report.json') as handle:
        report = json.load(handle)
    plans = VARIATION_PLANS.get(key, [])
    out = {}
    for n in range(1, count + 1):
        rng = np.random.default_rng(SEED if n == 1 else SEED + 100 * n)
        data, picks, _ = render(RECIPES[key], rng, plan=None if n == 1 else plans[n - 2])
        data = J.match_shot(data, report['target_shot_db'])
        name = 'B4_%s_var%d.wav' % (key, n)
        write(name, data)
        out[name] = entry(data, dict(picks=picks))
    with open(OUT + 'variations_%s.json' % key, 'w') as handle:
        json.dump(out, handle, indent=1)
    return dict(target_shot_db=report['target_shot_db'], candidates=out, references=report['references'])


if __name__ == '__main__':
    if len(sys.argv) == 1:
        print_report(build_candidates())
    else:
        print_report(build_variations(sys.argv[1].upper(), int(sys.argv[2]) if len(sys.argv) > 2 else 4))
