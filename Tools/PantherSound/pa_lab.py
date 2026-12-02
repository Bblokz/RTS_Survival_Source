"""Panther 7.5 cm KwK 42 L/70 fire sound: 5 directions remixed from exported project waves (owner 2026-12-02:
"the panther cannon sounds too soft; more dangerous and high velocity").

Today S_FireWeapon_PantherG_75mm (Panther D, Panther G, JagdPanzer IV/70) plays 75mm_Shot1-4 through mixer gains
0.79 / 1.68 / 1.10 / 1.94 x cue volume 0.7. Those waves are 78-92 % energy below 150 Hz with ~3 % in 1.5-6 kHz:
a thud with no crack. The gains also spread the four shots ~8 dB apart, so some shots are simply quiet.

Same chain as jp_lab.py / bw_lab.py: bb_lab.render (bass share target, short lows, presence) and shot-level matching
(MeasuredShotLevelDb, the K-weighted 50 ms peak the Calibre Loudness system evens every launch cue out to).
Sources avoid the leads of other rebuilt guns (Raubtier: Zis/100MM/L60, Gewitter: T34_100/ViolentExpl, Druckschlag:
KV1 L11/Flak37/128/122, Donnerschlag: BM203) and the JagdPzIV70 APCR waves.
  python pa_lab.py           -> Saved/PantherSound/out/PA_<key>_<name>.wav x5, current refs, A/B file, report.json
  python pa_lab.py C 4       -> 4 variations of recipe C (variation 1 = the auditioned take)
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/JagdpantherSound')
import jp_lab as J  # noqa: E402

B, E, R = J.B, J.E, J.R
OUT = B.ROOT + 'Saved/PantherSound/out/'
SEED = 75
THUMP = R('explosion_large_no_tail_0', 6)
PANTHER = R('75mm_Shot', 4)
REFERENCE = PANTHER
REFERENCE_GAINS = [0.7875 * 0.7, 1.68 * 0.7, 1.1025 * 0.7, 1.9425 * 0.7]  # mixer x modulator gain x cue volume

RECIPES = {
    'A': dict(
        name='Ueberschall', blurb='Supersonic: today\'s Panther weight kept underneath, a hard sniper-rifle '
        'supersonic crack ripping over the top and a tight KwK 40 bark between them. Clean, fast, dry tail.',
        length=3.2, low=0.58, low_t60=0.8, presence=2.5, drive=1.3, tame=4.0,
        layers=[
            dict(name='crack', waves=R('S_FireM920_Sniper_', 4), gain=-3, pitch=(0.56, 0.62), hp=900,
                 env=[(0, 1), (0.05, 1), (0.22, 0)]),
            dict(name='bark', waves=R('S_PzIV_G_KwK40_L48_', 8), gain=0, pitch=(0.92, 0.98), hp=140,
                 delay=(0.002, 0.004), env=[(0, 1), (0.5, 0.8), (1.4, 0)]),
            dict(name='weight', waves=PANTHER, gain=1, pitch=(0.94, 1.0), lp=320, delay=(0.003, 0.005)),
            dict(name='thump', waves=THUMP, gain=-4, pitch=(0.66, 0.72), lp=130, env=[(0, 1), (0.1, 1), (0.25, 0)]),
            dict(name='tail', waves=R('Explosion_City_Fast_Medium_Pure-0', 3), gain=-9, pitch=(0.9, 0.96), hp=300,
                 lp=4000, delay=(0.03, 0.045)),
        ]),
    'B': dict(
        name='Geschossbahn', blurb='Shell path: a hard blast, then you hear the 935 m/s round tear away downrange - '
        'a fast, ripping air rush that is gone in half a second. Says "something just flew past at you".',
        length=3.2, low=0.50, low_t60=0.6, presence=2.0, drive=1.3, tame=3.0,
        layers=[
            dict(name='blast', waves=R('gun_tank_cannon_turret_shot_0', 4), gain=0, pitch=(0.86, 0.92), hp=60),
            dict(name='crack', waves=R('S_JaguarFlanker_60mm_APCR_', 8), gain=-3, pitch=(0.84, 0.90), hp=700,
                 env=[(0, 1), (0.08, 1), (0.3, 0)]),
            dict(name='rip', waves=R('bullet_flyby_fast_0', 9), gain=-2, pitch=(0.44, 0.50), hp=180, lp=6000,
                 delay=(0.025, 0.04), env=[(0, 1), (0.12, 0.9), (0.55, 0)]),
            dict(name='rip2', waves=['bullet_flyby_fast_10', 'bullet_flyby_fast_11', 'bullet_flyby_fast_12', 'bullet_flyby_fast_14'], gain=-8, pitch=(0.36, 0.40), hp=150,
                 lp=3000, delay=(0.06, 0.08), env=[(0, 1), (0.6, 0)]),
            dict(name='thump', waves=THUMP, gain=-3, pitch=(0.62, 0.68), lp=140, env=[(0, 1), (0.12, 1), (0.3, 0)]),
            dict(name='tail', waves=R('explosion_far_distant_0', 8), gain=-10, hp=150, lp=1600, delay=(0.08, 0.11),
                 env=[(0, 0.3), (0.3, 1), (1.6, 0.4), (2.6, 0)]),
        ]),
    'C': dict(
        name='Stahlhieb', blurb='Steel strike: a sharp crack with the whole tank ringing like struck armour plate '
        'behind it, then the breech slamming open and the hot case clanging out. Mechanical and mean.',
        length=3.2, low=0.45, low_t60=0.5, presence=1.5, drive=1.3, tame=3.0,
        layers=[
            dict(name='crack', waves=R('S_StuG_Hetzer_L48_', 8), gain=0, pitch=(0.88, 0.94), hp=110),
            dict(name='ring', waves=R('metal_tin_impacts_hit_hard_0', 6), gain=-6, pitch=(0.40, 0.46), hp=250,
                 lp=5000, delay=(0.004, 0.008)),
            dict(name='plate', waves=R('bullet_impact_metal_heavy_0', 8), gain=-4, pitch=(0.48, 0.54), hp=300,
                 lp=6000, env=[(0, 1), (0.08, 1), (0.3, 0)]),
            dict(name='body', waves=['85_1', '85_2', '85_3'], gain=-1, pitch=(0.94, 1.0), hp=60, delay=(0.003, 0.006),
                 env=[(0, 1), (0.6, 0.7), (1.6, 0)]),
            dict(name='breech', waves=R('metal_med_impact_0', 3), gain=-12, pitch=(0.70, 0.78), hp=250,
                 delay=(0.38, 0.44)),
            dict(name='case', waves=R('BulletShellCasing', 4), gain=-16, pitch=(0.42, 0.48), hp=200,
                 delay=(0.62, 0.72)),
            dict(name='thump', waves=THUMP, gain=-5, pitch=(0.66, 0.72), lp=130, env=[(0, 1), (0.1, 1), (0.25, 0)]),
        ]),
    'D': dict(
        name='Druckwelle', blurb='Pressure wave: a dense, saturated slam that hits like a door kicked in, with one '
        'hard slap echo off nearby walls. Loudest-feeling of the five at the same game level.',
        length=3.2, low=0.62, low_t60=0.8, presence=1.5, drive=1.6, tame=5.0,
        layers=[
            dict(name='slam', waves=R('weapon_cannon_shot_0', 4), gain=0, pitch=(0.84, 0.90), hp=50, drive=2.0),
            dict(name='bite', waves=R('S_PzII_Luchs_KwK38_', 8), gain=-4, pitch=(0.60, 0.66), hp=400, drive=1.8,
                 env=[(0, 1), (0.06, 1), (0.25, 0)]),
            dict(name='body', waves=R('Medium_general_', 3), gain=-2, pitch=(0.80, 0.86), hp=60,
                 delay=(0.002, 0.004)),
            dict(name='thump', waves=['explosion_deep_low_1'], gain=-2, pitch=(0.86, 0.92), lp=120,
                 env=[(0, 1), (0.14, 1), (0.35, 0)]),
            dict(name='slap', waves=R('weapon_cannon_shot_0', 4), gain=-10, pitch=(0.80, 0.84), hp=300, lp=2500,
                 delay=(0.11, 0.14), env=[(0, 1), (0.3, 0.4), (0.8, 0)]),
            dict(name='tail', waves=R('explosion_med_long_tail_0', 2), gain=-9, pitch=(0.84, 0.90), hp=150,
                 lp=2500, delay=(0.03, 0.05)),
        ]),
    'E': dict(
        name='Grosskatze', blurb='Big cat: the heaviest - a deep cinematic boom and a fireball blast under a hard '
        'crack, today\'s Panther low end kept for weight, and a long growl rolling away. Menacing.',
        length=3.6, low=0.70, low_t60=1.2, presence=1.5, drive=1.35, tame=2.0,
        layers=[
            dict(name='crack', waves=R('S_FireM920_Sniper_', 4), gain=-4, pitch=(0.48, 0.52), hp=1200,
                 env=[(0, 1), (0.05, 1), (0.2, 0)]),
            dict(name='blast', waves=['rocket_tank_fireball_blast_projectile1', 'rocket_tank_fireball_blast_projectile3',
                                      'rocket_tank_fireball_blast_projectile5'], gain=0, pitch=(0.70, 0.76), hp=70),
            dict(name='weight', waves=PANTHER, gain=0, pitch=(0.86, 0.92), lp=400),
            dict(name='boom', waves=['cinematic_deep_boom_impact_01'], gain=-2, pitch=(0.92, 0.98), lp=300),
            dict(name='growl', waves=R('Explosion_General_Slow_Large_MedDist-0', 2), gain=-4, pitch=(0.82, 0.88),
                 lp=900, delay=(0.05, 0.07), env=[(0, 0), (0.18, 1), (2.4, 0.5), (3.3, 0)]),
        ]),
}
# Variations 2-4 of the picked recipe; filled after the owner's pick (variation 1 = the auditioned seed-75 take).
VARIATION_PLANS = {}


def render(recipe, rng, plan=None):
    """bb_lab.render, then the optional attack tame (bw_lab): a fast limiter takes `tame` dB off the first hit only,
    so the body sits closer to the 50 ms shot peak the game levels every launch cue by."""
    data, picks, shelf_db = B.render(recipe, rng, plan=plan)
    if recipe.get('tame'):
        data = E.limiter(data, ceiling=np.abs(data).max() * 10 ** (-recipe['tame'] / 20), release=0.15)
    return data, picks, shelf_db


def attack_presence(data):
    """Share of 1.5-6 kHz energy in the first 50 ms after onset (%): how much crack the shot has."""
    mono = data.mean(axis=1) if data.ndim > 1 else data
    start = int(np.argmax(np.abs(mono) > np.abs(mono).max() * 0.1))
    head = mono[start:start + int(0.05 * B.RATE)]
    spec = np.abs(np.fft.rfft(head * np.hanning(len(head)))) ** 2
    freqs = np.fft.rfftfreq(len(head), 1.0 / B.RATE)
    return round(100.0 * spec[(freqs >= 1500) & (freqs < 6000)].sum() / (spec[freqs >= 20].sum() + 1e-12), 1)


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    B.sf.write(OUT + name, np.clip(data, -1.0, 1.0), B.RATE, subtype='PCM_16')


def entry(data, extra):
    return J.entry(data, dict(attack_presence_pct=attack_presence(data), **extra))


def build_candidates():
    raw = {key: render(recipe, np.random.default_rng(SEED)) for key, recipe in RECIPES.items()}
    refs = [B.load(name) * gain for name, gain in zip(REFERENCE, REFERENCE_GAINS)]
    ref_db = [J.shot_db(r) for r in refs]
    ref_mean = 10 * np.log10(np.mean([10 ** (d / 10) for d in ref_db]))  # power mean, like lr_loudness_analyze
    target = min(J.headroom_shot(data) for data, _, _ in raw.values()) + 2.0
    # Dense takes can't always be limited up to that; aim everyone at the lowest level all of them reach.
    target = min(target, min(J.shot_db(J.match_shot(data, target)) for data, _, _ in raw.values()))
    report = dict(target_shot_db=round(target, 2), candidates={}, references=[],
                  reference_shot_db=[round(d, 2) for d in ref_db], reference_mean_shot_db=round(float(ref_mean), 2))
    for key, (data, picks, shelf_db) in raw.items():
        reduction = round(20 * np.log10(np.abs(data * 10 ** ((target - J.shot_db(data)) / 20)).max() / E.CEILING), 1)
        data = J.match_shot(data, target)
        name = 'PA_%s_%s.wav' % (key, RECIPES[key]['name'])
        write(name, data)
        report['candidates'][key] = entry(data, dict(file=name, name=RECIPES[key]['name'], blurb=RECIPES[key]['blurb'],
                                                     limiter_gr_db=max(0.0, reduction), low_shelf_db=shelf_db,
                                                     picks=picks))
    # Current shots keep their in-game spread: one common gain puts their power mean on the target.
    common = 10 ** ((target - ref_mean) / 20)
    for wave_name, data in zip(REFERENCE, refs):
        data = E.limiter(data * common)
        name = 'PA_Current_%s.wav' % wave_name
        write(name, data)
        report['references'].append(entry(data, dict(file=name, name=wave_name)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    loudest = int(np.argmax(ref_db))
    sequence = [B.sf.read(OUT + report['references'][loudest]['file'], always_2d=True)[0], gap]
    for key in RECIPES:
        sequence += [B.sf.read(OUT + report['candidates'][key]['file'], always_2d=True)[0], gap]
    write('PA_AB_current_then_A_to_E.wav', np.concatenate(sequence))
    sequence = []
    for ref in report['references']:
        sequence += [B.sf.read(OUT + ref['file'], always_2d=True)[0], gap]
    write('PA_Current_all_four_as_in_game.wav', np.concatenate(sequence))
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
        name = 'PA_%s_var%d.wav' % (key, n)
        write(name, data)
        out[name] = entry(data, dict(picks=picks))
    with open(OUT + 'variations_%s.json' % key, 'w') as handle:
        json.dump(out, handle, indent=1)
    return dict(target_shot_db=report['target_shot_db'], candidates=out, references=report['references'])


def print_report(report):
    print('target shot %.2f dB; current shots %s (power mean %s)' % (
        report['target_shot_db'], report.get('reference_shot_db'), report.get('reference_mean_shot_db')))
    rows = [('cur ' + r['name'], r) for r in report['references']]
    rows += [('%s %s' % (key, c.get('name', '')), c) for key, c in report['candidates'].items()]
    for label, m in rows:
        print('%-22s shot %6.2f pk %6.2f on %5.1fms t20 %4.2fs L %6.2f low %4.1f%% mid %4.1f%% crack50 %4.1f%% '
              'GR %s shelf %s' % (label, m['shot_db'], m['peak_db'], m['onset_ms'], m['t20_s'], m['lufs'],
                                  m['low_pct'], m['mid_pct'], m['attack_presence_pct'], m.get('limiter_gr_db', '-'),
                                  m.get('low_shelf_db', '-')))


if __name__ == '__main__':
    if len(sys.argv) == 1:
        print_report(build_candidates())
    else:
        print_report(build_variations(sys.argv[1].upper(), int(sys.argv[2]) if len(sys.argv) > 2 else 4))
